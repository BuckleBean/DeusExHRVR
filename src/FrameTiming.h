#pragma once
#include "SharedPair.h"
#include "LogState.h"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <optional>

// Local to each process. No images, positions, raw controller inputs or shared wire changes.
// QPC is the common clock. Never compare its raw ticks directly to an XrTime.
namespace FrameTiming {
constexpr unsigned Index=30, Bit=1u<<Index, HostError=1u<<31;
using U=uint64_t;
inline U clockTicks(){LARGE_INTEGER q{};QueryPerformanceCounter(&q);return U(q.QuadPart);}
inline std::atomic<bool> enabled{},failed{},requested{};
inline bool live(){return enabled.load(std::memory_order_relaxed);}
inline U mark(){return live()?clockTicks():0;}

// Each row has a fixed schema for its event type, documented in frame-timing.md.
// Multiple producers never wait for the writer. Dropped rows are explicitly counted.
struct Row {char kind;DWORD tid;unsigned lost;U value[20];};
constexpr unsigned Batch=128, Capacity=512, Limit=300000;
inline SRWLOCK gate=SRWLOCK_INIT;
inline Row queue[Capacity],batch[Batch];
inline unsigned head{},size{},accepted{};
inline bool busy{},started{};
inline std::atomic<unsigned> drops{};
inline void error(){
    failed=true;enabled=false;LogState::error(Index);
}
inline bool writeRows(unsigned count){
    char name[112]{};
    sprintf_s(name,"DeusExHRVR-frame-timing-%s-%lu.csv",sizeof(void*)==4?"game":"xr",GetCurrentProcessId());
    FILE* file{};
    if(fopen_s(&file,name,started?"a":"w")||!file)return false;
    if(!started){
        LARGE_INTEGER freq{};QueryPerformanceFrequency(&freq);
        fprintf(file,"# FrameTimingLog v1 pid=%lu qpcHz=%lld\n",GetCurrentProcessId(),freq.QuadPart);
        fputs("kind,thread,drops,qpc,source,sequence,pose,displayTime,a,b,c,d,e,f,g,h,i,j,k,l,m,n,o\n",file);
    }
    for(unsigned i=0;i<count;i++){
        const auto& r=batch[i];
        fprintf(file,"%c,%lu,%u",r.kind,r.tid,r.lost);
        for(auto x:r.value)fprintf(file,",%llu",static_cast<unsigned long long>(x));
        fputc('\n',file);
    }
    bool ok=ferror(file)==0;
    if(fclose(file)||!ok)return false;
    started=true;LogState::note(Index);return true;
}
inline void CALLBACK drain(PTP_CALLBACK_INSTANCE instance,void* module){
    FreeLibraryWhenCallbackReturns(instance,static_cast<HMODULE>(module));
    for(;;){
        AcquireSRWLockExclusive(&gate);
        if(!size||(size<Batch&&live())){
            busy=false;ReleaseSRWLockExclusive(&gate);return;
        }
        const unsigned n=size<Batch?size:Batch;
        for(unsigned i=0;i<n;i++)batch[i]=queue[(head+i)%Capacity];
        head=(head+n)%Capacity;size-=n;
        ReleaseSRWLockExclusive(&gate);
        if(!writeRows(n)){
            AcquireSRWLockExclusive(&gate);error();busy=false;size=0;
            ReleaseSRWLockExclusive(&gate);return;
        }
    }
}
// Keep the callback code loaded until its last use, including during a late disable.
inline void kickLocked(){
    if(busy||!size||(size<Batch&&live()))return;
    HMODULE module{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           reinterpret_cast<LPCWSTR>(&gate),&module)){error();return;}
    busy=true;
    if(!TrySubmitThreadpoolCallback(drain,module,nullptr)){
        busy=false;FreeLibrary(module);error();
    }
}
inline void configure(bool on){
    if(requested.exchange(on)==on)return;
    AcquireSRWLockExclusive(&gate);
    if(on&&failed.load())LogState::error(Index);
    enabled=on&&!failed.load()&&accepted<Limit;
    kickLocked();
    ReleaseSRWLockExclusive(&gate);
}
inline void push(Row row){
    if(!TryAcquireSRWLockExclusive(&gate)){++drops;return;}
    if(live()){
        if(size==Capacity)++drops;
        else{
            row.tid=GetCurrentThreadId();row.lost=drops.load();
            queue[(head+size)%Capacity]=row;++size;
            if(++accepted==Limit){enabled=false;LogState::note(Index,true);}
            kickLocked();
        }
    }
    ReleaseSRWLockExclusive(&gate);
}

// Game. These two counters are protected by the existing camera state lock.
inline U nextCamera{},pairCamera{};
inline thread_local U presentCamera{},presentStamp{};
inline bool cameraRead(std::optional<Row>& pending,Transport::TrackingReader& reader,Transport::Header* channel,
                       Transport::Tracking& result,const std::atomic<U>& frame,
                       U& sequence,U entered,U originalDone,U locked,U scopeSample,
                       bool scopeFallback,unsigned flags){
    sequence=0;
    if(!entered||!live())return reader.Read(channel,result,GetTickCount64());
    const auto before=reader.reused;
    const U frameBefore=frame.load(),start=clockTicks();
    const bool ok=reader.Read(channel,result,GetTickCount64());
    const U end=clockTicks(),frameAfter=frame.load();
    const U id=++nextCamera;
    if(ok)sequence=id;
    pending=Row{'C',0,0,{start,frameBefore,id,result.id,result.displayTime,end,frameAfter,
         U(ok),U(reader.reused!=before),entered,originalDone,locked,scopeSample,U(scopeFallback),flags}};
    return ok;
}
struct Producer {
    U start,source,sequence{},pose{},display{},mode{},mask{},acquire{},acquired{},released{},
      wait{},done{},read{},observed{},result{},capture{},key{},release{},outcome{},frameSet{};
    Producer(U t,U f):start(t),source(f){}
    ~Producer(){
        push({'P',0,0,{start,source,sequence,pose,display,mode,mask,acquire,acquired,released,
             wait,done,read,observed,result,capture,key,release,outcome,frameSet}});
    }
};
inline U hostAcquire{},hostAcquired{};
struct Submission {
    U start,source,pose,display,fresh,mode,mask,gamePid,located{},predicted{},period{},
      waitDone{},locateDone{},sampleDone{},menuStart{},publishStart{},publishDone{},wrote{},signalBegin{},signal{},projection{},layers{},
      shouldRender{},ended{},endResult{},endStart{},endDone{},focused{},headValid{},earlyWait{},earlyPublication{};
    Submission(U t,U f,bool isFresh,const Transport::RenderInfo& r,DWORD pid):
        start(t),source(f),pose(r.tracking.id),display(r.tracking.displayTime),
        fresh(isFresh),mode(r.mode),mask(r.eyeMask),gamePid(pid){}
    ~Submission(){
        push({'X',0,0,{start,source,located,pose,display,predicted,period,fresh,mode,mask,
             projection,layers,shouldRender,ended,endResult,gamePid,focused,headValid,endStart,endDone}});
        push({'H',0,0,{start,source,located,pose,display,hostAcquire,hostAcquired,waitDone,
             publishStart,publishDone,wrote,signal,gamePid,signalBegin,locateDone,sampleDone,menuStart,U(fresh),earlyWait,earlyPublication}});
    }
};
}
