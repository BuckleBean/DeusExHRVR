#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>

// One bounded file per enabled process. Open only on the game thread at
// shop entry. The render thread publishes fixed numeric fields and literal
// reason names. No file calls, saved pointers, image reads or input data.
namespace ShopLog {
struct Row {
    LONG serial{};
    DWORD tick{},tag{},frame{},flags{},age{},detail{},missed{};
    DWORD scene{},left{},right{},tracking{};
    float projection[4]{};
    char result[40]{},eye[2][32]{},source[32]{},transfer[24]{};
};
static_assert(sizeof(Row)==224);
inline constexpr unsigned capacity=4096;
inline Row* storage{};
inline std::atomic<Row*> active{};
inline std::atomic<unsigned> drops{};
inline LONG serial{};
inline SRWLOCK writer=SRWLOCK_INIT;
inline bool live(){return active.load(std::memory_order_relaxed)!=nullptr;}
template<size_t N> inline void label(char (&dst)[N],const char* text){
    if(!text)return;
    for(size_t i=0;i+1<N&&text[i];++i)dst[i]=text[i];
}
inline void emit(Row& row,const char* result,unsigned tag){
    auto dest=active.load();
    if(!dest)return;
    row.tick=GetTickCount();row.tag=tag;
    label(row.result,result);
    if(!TryAcquireSRWLockExclusive(&writer)){++drops;return;}
    if(active.load()==dest){
        row.missed=drops.load();
        const auto number=InterlockedIncrement(&serial);
        auto& out=dest[(DWORD(number)-1)%capacity];
        InterlockedExchange(&out.serial,0);
        memcpy(&out.tick,&row.tick,sizeof(Row)-sizeof(LONG));
        InterlockedExchange(&out.serial,number);
    }
    ReleaseSRWLockExclusive(&writer);
}
inline void event(const char* result,unsigned tag,unsigned frame=0,unsigned detail=0,unsigned flags=0){
    if(!live())return;
    Row row{};row.frame=frame;row.detail=detail;row.flags=flags;
    emit(row,result,tag);
}
// The same per-process mapping stays alive until process exit, including
// across close and reopen, so a render callback cannot use a freed buffer.
inline void open(unsigned tag){
    active=nullptr;
    wchar_t path[MAX_PATH]{};
    auto n=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,path,nullptr);
    if(!n||n>=MAX_PATH||GetPrivateProfileIntW(L"VR",L"DeviceShopLog",0,path)!=1)return;
    if(!storage){
        wchar_t name[96]{};
        swprintf_s(name,L"DeusExHRVR-shop-%lu-%llu.bin",GetCurrentProcessId(),GetTickCount64());
        HANDLE f=CreateFileW(name,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return;
        HANDLE map=CreateFileMappingW(f,nullptr,PAGE_READWRITE,0,sizeof(Row)*capacity,nullptr);
        CloseHandle(f);
        if(!map)return;
        storage=static_cast<Row*>(MapViewOfFile(map,FILE_MAP_WRITE,0,0,0));
        CloseHandle(map);
    }
    active=storage;
    event("open",tag);
}
inline void close(unsigned tag){
    event("close",tag);
    active=nullptr;
}
// Coalesce repeated submissions and failed camera gates. Include the
// per-visit tag so a later shop cannot inherit the previous outcome.
struct Change {
    unsigned tag{},code{},flags{};
    DWORD last{};
    bool take(unsigned t,unsigned c,unsigned f){
        const DWORD now=GetTickCount();
        if(tag==t&&code==c&&flags==f&&now-last<500)return false;
        tag=t;code=c;flags=f;last=now;
        return true;
    }
};
}
