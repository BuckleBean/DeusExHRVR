#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "ModelFilter.h"

// Game only. No XR wait, image readback, addresses or controller data.
// The file is bounded even when left on for a long play session.
namespace SlowFrame {
using U=uint64_t;
enum Kind : DWORD { Camera=1,Original,CameraLock,Actor,Skeleton,PoseLock,Hand,Body,
    SceneCreate,SceneDraw,Offer,Acquire,Copy,Flush,Release,Event,Mirror,Desktop,
    Uploads,GpuScene,GpuCopy,GpuMissing,Trigger,Seal,Begin,Stop,CameraTail,SceneLock,
    GpuReady,BodyBuffer,PlayerEntry,DrawWork,DrawTime,BufferWork,BufferGroup,DrawSummary,GpuEye,DrawPaths,
    PrepCounts,PrepModel,PrepUpload,PrepSummary,ScenePhase,SceneGap,
    LoopPhase,LoopGap,ResourceCost,ResourceEye,ResourceBuild,
    EyeStage,EyeBatch,EyeSummary,PassRun,PassSummary };
struct Row {
    LONG serial;
    DWORD kind,thread,flags;
    U frame,sequence,start,end,cycles0,cycles1,cpu0,cpu1,a,b;
};
static_assert(sizeof(Row)==96);
constexpr unsigned Capacity=12288,Good=4096;
struct Header {
    DWORD magic,version,pid,rowBytes;
    U frequency;
    DWORD bankSize,goodSize,drops,bank;
    U first,latest;
    DWORD saved,reserved;
};
struct File {Header header;Row bank[3][Capacity];Row normal[Good];};
static_assert(sizeof(Header)==64&&sizeof(File)<4*1024*1024);
inline U now(){LARGE_INTEGER q;QueryPerformanceCounter(&q);return U(q.QuadPart);}
inline U frequency(){LARGE_INTEGER q;QueryPerformanceFrequency(&q);return U(q.QuadPart);}

// Non-overlapping blocks of 24 game-camera intervals. Mode 3 can also
// qualify on one long interval. Compare both scores in 24-interval units.
struct Detector {
    U previous{},sum{},until{},peak{},savedPeak[3]{};
    unsigned n{},slow{},fast{},bank{},saved{},cool{};
    bool steady{},single{};
    unsigned warm{};
    void reset(){previous=sum=n=slow=fast=warm=0;steady=false;}
    bool select(U tick,U hz,bool spike,bool bad,U value){
        if(until){if(bad&&value>peak){peak=value;single=spike;}return false;}
        if(steady)cool=0;
        // Keep the two worst episodes. Allow a distinctly worse escalation
        // during a long incident even before a return to steady play.
        if(!bad||(!spike&&cool&&value*10<=peak*12))return false;
        if(saved==2&&value<=savedPeak[(bank+1)%3]&&value<=savedPeak[(bank+2)%3])return false;
        single=spike;peak=value;until=tick+2*hz;cool=1;
        return true;
    }
    bool sample(U tick,U hz,bool play,bool targeted=false,bool hitches=false,bool eyes=false){
        if(!play||tick<=previous||!previous||tick-previous>hz/10){
            reset();if(eyes)cool=0;if(play)previous=tick;return false;
        }
        const U dt=tick-previous;previous=tick;
        // Keep transitions in the rolling buffer. Give both saved windows
        // to ordinary play even if the first shader requests are expensive.
        if(eyes&&warm<8){++warm;return false;}
        sum+=dt;slow+=dt*1000>=(targeted?11:13)*hz;fast+=dt*1000<=11*hz;
        const bool spike=hitches&&dt*1000>=20*hz;
        if(++n<24&&!spike)return false;
        const bool bad=spike||(slow>=18&&sum*1000>=24*(targeted?12:14)*hz);
        steady=!spike&&fast>=20&&sum*1000<=24*10*hz;
        const U value=spike?dt*24:sum;
        n=slow=fast=0;sum=0;
        return select(tick,hz,spike,bad,value);
    }
    void rotate(){
        savedPeak[bank]=peak;
        if(saved<2){++saved;++bank;}
        else {
            const unsigned x=(bank+1)%3,y=(bank+2)%3;
            bank=savedPeak[x]<=savedPeak[y]?x:y;
        }
        until=0;
    }
};

inline std::atomic<unsigned> generation{},drops{},nextSequence{};
inline std::atomic<unsigned> prepEpoch{};
inline std::atomic<unsigned> sceneEpoch{};
inline std::atomic<unsigned> loopEpoch{};
inline std::atomic<unsigned> eyeEpoch{};
inline std::atomic<unsigned> passEpoch{};
inline bool passMode(unsigned token){return token&&token==passEpoch.load(std::memory_order_relaxed);}
inline bool eyeMode(unsigned token){return token&&token==eyeEpoch.load(std::memory_order_relaxed);}
inline bool loopMode(unsigned token){return token&&token==loopEpoch.load(std::memory_order_relaxed);}
inline bool sceneMode(unsigned token){return token&&token==sceneEpoch.load(std::memory_order_relaxed);}
inline bool targeted(unsigned token){return token&&token==prepEpoch.load(std::memory_order_relaxed);}
inline unsigned live(){return generation.load(std::memory_order_relaxed);}
inline File* file{};
inline Detector detector{};
inline unsigned cursor[3]{},goodCursor{},serial{},epoch{},triggerCursor{};
inline std::atomic_flag gate=ATOMIC_FLAG_INIT;
inline void store(Row& slot,Row row){
    InterlockedExchange(&slot.serial,0);
    memcpy(&slot.kind,&row.kind,sizeof(Row)-sizeof(LONG));
    InterlockedExchange(&slot.serial,LONG(++serial));
}
inline void append(Row row){
    const unsigned i=detector.bank;
    store(file->bank[i][cursor[i]++%Capacity],row);
}
// Never wait for another producer. On a mapped-file I/O failure, stop this
// diagnostic without disturbing the render path.
inline void record(Row row,unsigned token){
    if(!token||token!=generation.load(std::memory_order_acquire))return;
    if(gate.test_and_set(std::memory_order_acquire)){++drops;return;}
    if(token==live()){
        __try {
            auto& h=file->header;
            h.drops=drops.load();if(row.end>h.latest)h.latest=row.end;
            // A fast recovery can fill the bank before two seconds elapse.
            // Keep a quarter for the 24-interval onset and the comparison lead-in.
            const bool full=cursor[detector.bank]-triggerCursor>=Capacity*3/4-1;
            if(detector.until&&(row.end>=detector.until||full)){
                append({0,Seal,row.thread,detector.bank|(detector.single?256u:0u),row.frame,row.sequence,row.end,row.end,
                        0,0,0,0,detector.peak,U(full)});
                detector.rotate();h.bank=detector.bank;h.saved=detector.saved;
            }
            const bool eyes=eyeMode(token);
            const bool hitch=eyes&&row.kind==EyeSummary&&detector.warm==8&&row.end>=detector.previous&&
                row.end-detector.previous<h.frequency/10&&(row.end-row.start)*1000>=12*h.frequency;
            if((hitch&&detector.select(row.end,h.frequency,true,true,(row.end-row.start)*24))||
               (row.kind==Camera&&detector.sample(row.start,h.frequency,
                (sceneMode(token)||loopMode(token))?row.flags==1:(row.flags&1)!=0,targeted(token),loopMode(token),eyes))){
                triggerCursor=cursor[detector.bank];
                append({0,Trigger,row.thread,detector.bank|(detector.single?256u:0u)|(hitch?512u:0u),row.frame,row.sequence,row.end,row.end,
                        0,0,0,0,detector.peak,0});
            }
            append(row);
            if(detector.steady&&!detector.until&&
               (row.end>=detector.previous?row.end-detector.previous<h.frequency/10:
                eyes&&detector.previous-row.end<h.frequency/10))
                store(file->normal[goodCursor++%Good],row);
        } __except(GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){
            generation=0;
        }
    }
    gate.clear(std::memory_order_release);
}
inline void mark(Kind kind,unsigned token,U frame=0,U seq=0,DWORD flags=0,U a=0,U b=0){
    if(!token)return;
    U t=now();record({0,kind,GetCurrentThreadId(),flags,frame,seq,t,t,0,0,0,0,a,b},token);
}
struct Stamp {
    U qpc{},cycles{},cpu{};
    static Stamp read(){
        Stamp s;FILETIME created,exited,k,u;
        const auto thread=GetCurrentThread();
        if(GetThreadTimes(thread,&created,&exited,&k,&u))
            s.cpu=(U(k.dwHighDateTime)<<32)+k.dwLowDateTime+(U(u.dwHighDateTime)<<32)+u.dwLowDateTime;
        QueryThreadCycleTime(thread,&s.cycles);
        s.qpc=now();return s;
    }
};
// All endpoints in a Span come from the same thread. CPU time is coarse.
// Compare deltas across sustained windows. Cycles are not elapsed time.
struct Span {
    unsigned token{};
    Kind kind;
    Stamp start{};
    U frame{},seq{};
    DWORD flags{};
    explicit Span(Kind k,U f=0,U s=0,bool use=true):token(use?live():0),kind(k),frame(f),seq(s){
        if(token)start=Stamp::read();
    }
    void end(DWORD status=0,U a=0,U b=0){
        if(!token)return;
        auto last=Stamp::read();
        record({0,kind,GetCurrentThreadId(),status,frame,seq,start.qpc,last.qpc,
            start.cycles,last.cycles,start.cpu,last.cpu,a,b},token);
        token=0;
    }
    ~Span(){end(flags);}
};
inline thread_local U offered{},sourceCamera{};
inline U pairCamera{}; // protected by the existing pair lock
struct UploadCount {
    U count{},total{},maximum{};
    void add(U d){++count;total+=d;if(d>maximum)maximum=d;}
    void report(U frame,unsigned token){
        if(count)mark(Uploads,token,frame,sourceCamera,DWORD(count),total,maximum);
        *this={};
    }
};
inline thread_local UploadCount uploads{};

inline bool create(){
    wchar_t name[112];
    swprintf_s(name,L"DeusExHRVR-slow-%lu-%llu.bin",GetCurrentProcessId(),GetTickCount64());
    HANDLE f=CreateFileW(name,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    HANDLE map=CreateFileMappingW(f,nullptr,PAGE_READWRITE,0,sizeof(File),nullptr);
    CloseHandle(f);
    if(!map)return false;
    file=static_cast<File*>(MapViewOfFile(map,FILE_MAP_WRITE,0,0,sizeof(File)));
    CloseHandle(map);
    if(!file)return false;
    __try {
        file->header={0x31465253,1,GetCurrentProcessId(),sizeof(Row),frequency(),Capacity,Good,0,0,now(),0,0,0};
    } __except(GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){
        UnmapViewOfFile(file);file=nullptr;return false;
    }
    return true;
}
// Only the camera thread changes the switch after startup. The mapping remains
// valid for in-flight events until process exit. No loader-lock teardown.
inline void configure(bool on,bool prep=false,bool scene=false,bool loop=false,bool eyes=false,bool passes=false){
    if(on==bool(live())&&targeted(live())==prep&&sceneMode(live())==scene&&loopMode(live())==loop&&
       eyeMode(live())==eyes&&passMode(live())==passes)return;
    if(!on){mark(Stop,live());generation.store(0);return;}
    if(!file&&!create())return;
    if(gate.test_and_set(std::memory_order_acquire))return;
    detector.reset();detector.cool=0;
    ++epoch;
    passEpoch.store(passes?epoch:0,std::memory_order_relaxed);
    eyeEpoch.store(eyes?epoch:0,std::memory_order_relaxed);
    sceneEpoch.store(scene?epoch:0,std::memory_order_relaxed);
    loopEpoch.store(loop?epoch:0,std::memory_order_relaxed);
    prepEpoch.store(prep?epoch:0,std::memory_order_relaxed);
    generation.store(epoch,std::memory_order_release);
    gate.clear(std::memory_order_release);
    mark(Begin,epoch,0,0,passes?5u:eyes?4u:loop?3u:scene?2u:unsigned(prep));
}
inline wchar_t path[MAX_PATH]{};
inline std::atomic<bool> ready{};
inline bool settings(){
    ModelFilter::enabled=GetPrivateProfileIntW(L"VR",L"EarlyModelFilter",1,path)!=0;
    const auto mode=GetPrivateProfileIntW(L"VR",L"RenderPrepLog",0,path);
    const bool prep=mode>=1&&mode<=5;
    const bool on=prep||GetPrivateProfileIntW(L"VR",L"SlowFrameLog",0,path)==1;
    const bool eyes=mode==4||mode==5;
    const bool loop=mode==3||eyes;
    configure(on,prep,mode==2,loop,eyes,mode==5);
    return on==bool(live())&&targeted(live())==prep&&sceneMode(live())==(mode==2)&&
        loopMode(live())==loop&&eyeMode(live())==eyes&&passMode(live())==(mode==5);
}
inline void init(const wchar_t* ini){
    wcscpy_s(path,ini);
    settings();
    ready.store(true,std::memory_order_release);
}
inline void reload(){
    static ULONGLONG last{};
    static FILETIME modified{};
    if(!ready.load(std::memory_order_acquire))return;
    const auto t=GetTickCount64();if(t-last<1000)return;
    last=t;
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if(!GetFileAttributesExW(path,GetFileExInfoStandard,&attr)||!CompareFileTime(&modified,&attr.ftLastWriteTime))return;
    if(settings())modified=attr.ftLastWriteTime;
}
}
