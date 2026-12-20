#pragma once
#include "DeviceScreen.h"
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>

// An optional, numeric device history. No strings from the game, pointer
// positions, poses, process addresses or input. One mapping per process.
// Don't wait for a contended writer or do file I/O in a render callback.
namespace DeviceStatus {
enum Event : unsigned { Begin=1,End,Page,Movie,Login,Card,Player,Submit,Draw,Surface,Gate,Menu };
enum Outcome : unsigned { Queued=1,Already,Unsupported,Inactive,Suspended,Far,NoSample,
    NoGrip,OtherView,StalePage,WrongPlayer,WrongPose,Owner,Instance,Model,Skeleton,
    Masks,Allocation,Bones,Palette,InProgress,SkippedCopy };
enum Source : unsigned { NoSource, ActorRequest, ActorRetry, Automatic, Suppressed };
struct Row {
    LONG serial;
    DWORD ms,tag,pages,kind,frame,scene,a,b,c;
};
constexpr unsigned capacity=8192;
static_assert(sizeof(Row)==40);
inline Row* storage{};
inline std::atomic<Row*> active{};
inline std::atomic_flag writing=ATOMIC_FLAG_INIT;
inline std::atomic<DWORD> missed{};
inline std::atomic<ULONGLONG> hackClosed{};
inline LONG sequence{};
inline bool live(){return active.load(std::memory_order_relaxed)!=nullptr;}
inline unsigned owners(){
    unsigned bits=0;
    for(unsigned i=0;i<unsigned(DeviceScreen::Page::Count);++i)
        if(DeviceScreen::session.owners[i].load())bits|=1u<<i;
    return bits;
}
inline void publish(Row* dest,const Row& value){
    const LONG seq=InterlockedIncrement(&sequence);
    auto& row=dest[(DWORD(seq)-1)%capacity];
    InterlockedExchange(&row.serial,0);
    memcpy(&row.ms,&value.ms,sizeof(Row)-sizeof(LONG));
    InterlockedExchange(&row.serial,seq);
}
// Begin, end and presentation run under stateMutex. Keep the normal
// device writer off after exit. Follow only a nearby tabbed menu after a
// hack, including the camera change before opening and the first return.
struct MenuFollow {
    enum Phase : unsigned { Gap,Open,During,Close,Return };
    unsigned tag{},phase{},frames{},kept{},lastA{},lastB{};
    ULONGLONG until{},next{};
    void sample(ULONGLONG now,bool open,unsigned frame,unsigned a,unsigned b,unsigned tracking){
        if(!tag)return;
        if(now>until||kept>=384){tag=0;return;}
        if(open&&phase==Gap){phase=Open;frames=0;until=now+60000;}
        else if(!open&&phase==During){phase=Close;frames=0;until=now+1000;}
        else if(open&&phase==Return){tag=0;return;}
        if(frames<8||a!=lastA||b!=lastB||now>=next){
            if(!writing.test_and_set(std::memory_order_acquire)){
                publish(storage,{0,DWORD(now),tag,owners(),Menu,frame,phase,a,b,tracking});
                ++kept;lastA=a;lastB=b;next=now+250;
                writing.clear(std::memory_order_release);
            }else ++missed;
        }
        if(phase==Open)phase=During;
        if(phase==Close)phase=Return;
        if(++frames>=8&&phase==Return)tag=0;
    }
};
inline MenuFollow follow;
inline void event(Event kind,unsigned frame,unsigned scene=0,unsigned a=0,unsigned b=0,unsigned c=0){
    auto dest=active.load();
    if(!dest)return;
    const auto tag=DeviceScreen::session.serial.load();
    const auto now=GetTickCount();
    const unsigned mask=owners();
    if(kind==Page&&a==unsigned(DeviceScreen::Page::Hacking))hackClosed=b?0:GetTickCount64();
    // Keep changes, plus a heartbeat for a stationary screen. Scene is a
    // small ordinal in this builder frame, never a scene pointer.
    // Nine views per frame are common at security terminals. Keep each
    // eye separate so stable views don't evict earlier login events.
    static thread_local Row last[Menu+1][16]{},eyes[2][16][4]{};
    auto& prev=kind==Draw?eyes[0][scene%16][c&3u]:
               kind==Surface?eyes[1][scene%16][b&3u]:
               last[kind][(kind==Movie?a:scene)%16];
    if(kind!=Begin&&kind!=End&&kind!=Page&&prev.kind==kind&&prev.scene==scene&&
       prev.tag==tag&&prev.pages==mask&&prev.a==a&&prev.b==b&&prev.c==c&&now-prev.ms<1000)return;
    if(writing.test_and_set(std::memory_order_acquire)){++missed;return;}
    if(active.load()==dest){
        prev={0,now,tag,mask,kind,frame,scene,a,b,c};
        publish(dest,prev);
    }
    writing.clear(std::memory_order_release);
}
inline void begin(bool enabled,unsigned frame,unsigned hooks,bool hands){
    follow={};hackClosed=0;
    if(enabled&&!storage){
        wchar_t name[96];
        swprintf_s(name,L"DeusExHRVR-deviceStatus-%lu-%llu.bin",GetCurrentProcessId(),GetTickCount64());
        HANDLE file=CreateFileW(name,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return;
        HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(Row)*capacity,nullptr);
        CloseHandle(file);
        if(!map)return;
        storage=static_cast<Row*>(MapViewOfFile(map,FILE_MAP_WRITE,0,0,0));
        CloseHandle(map);
    }
    active.store(enabled?storage:nullptr);
    event(Begin,frame,0,1,hooks,hands);
}
inline void end(unsigned frame,unsigned reason){
    if(!live())return;
    event(End,frame,0,reason,missed.load());
    active=nullptr;
    const auto now=GetTickCount64(),closed=hackClosed.load();
    if((owners()&(1u<<unsigned(DeviceScreen::Page::Hacking)))||(closed&&now-closed<500)){
        follow={};follow.tag=DeviceScreen::session.serial.load();follow.until=now+2000;
    }
}
struct Results {
    unsigned hands{},body{},surface{};
    static constexpr unsigned Direct=1,OldOrMissing=2,NoRows=4,OtherMatrix=8,WrongTarget=16,Board=32;
};
inline thread_local Results* drawing{};
struct Scope {
    Results value;
    Results* saved=drawing;
    explicit Scope(bool on){drawing=on?&value:nullptr;}
    ~Scope(){drawing=saved;}
};
}
