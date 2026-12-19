#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>

// Optional numerical flight recorder. No pictures, strings from movies, keys
// or credential data. Only active during an admitted DeviceLiveView visit.
// Consumers never wait for a producer. The camera owns begin/end/flush.
namespace DeviceTrace {
enum Kind : unsigned {Start=1,Page,Camera,Scene,Eye,Movie,Draw,Ray,Mouse,Pad,Pointer,Pair,End,Upload,RayCamera,Pass,View};
struct Row {
    unsigned type,tag,frame,ms;
    unsigned k[12];
    float v[112];
};
static_assert(sizeof(Row)==512);
constexpr unsigned capacity=8192,first=1536,visits=8;
inline std::atomic<unsigned> active{},frame{},tag{},drops{},applied{},hidden{},pages{};
// Do not retain a sequence of mouse or pointing coordinates on entry screens.
inline bool sensitive(){return (pages.load()&3u)!=0;}
inline SRWLOCK guard=SRWLOCK_INIT;
inline Row* buffer{};
inline unsigned total{},generation{},opened{},pending{},written{},faults{};
struct SampleKey { unsigned type,id,tag,at; };
inline SampleKey recent[512]{};
inline unsigned hash(unsigned v){
    v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);
}
inline unsigned key(const void* ptr){return ptr?hash(unsigned(uintptr_t(ptr))):0;}
inline unsigned slot(unsigned i){return i<capacity?i:first+(i-first)%(capacity-first);}
inline void append(const Row& row){buffer[slot(total++)]=row;}
inline bool live(){return active.load(std::memory_order_relaxed)!=0;}
inline Row make(Kind type){
    return Row{unsigned(type),tag.load(),frame.load(),GetTickCount(),{},{}};
}
// Rate limit by event and identity, while retaining edges and page changes.
inline bool reserve(unsigned session,Kind type,unsigned id=0,unsigned interval=8){
    if(!session||session!=active.load())return false;
    if(!TryAcquireSRWLockExclusive(&guard)){++drops;return false;}
    auto& s=recent[hash(id^unsigned(type)*0x9e3779b9u)%512];
    const unsigned now=frame.load(),rev=tag.load();
    const bool take=session==active.load() && (s.type!=type||s.id!=id||s.tag!=rev||now-s.at>=interval);
    if(take)s={unsigned(type),id,rev,now};
    ReleaseSRWLockExclusive(&guard);
    return take;
}
inline void emit(unsigned session,const Row& r){
    if(!session||session!=active.load())return;
    if(!TryAcquireSRWLockExclusive(&guard)){++drops;return;}
    if(session==active.load())append(r);
    ReleaseSRWLockExclusive(&guard);
}
inline void flushLocked(){
    if(!pending||!buffer)return;
    char name[128]{};
    sprintf_s(name,"DeusExHRVR-device-%lu-%u-%u.bin",GetCurrentProcessId(),opened,pending);
    FILE* file{};
    bool ok=false;
    if(!fopen_s(&file,name,"wb")){
        unsigned n=total<capacity?total:capacity;
        // Physical order is a contiguous prefix and a ring. End.k[0] gives
        // logical length. Write it in chronological order for offline replay.
        unsigned start=slot(total);
        if(total<=capacity)ok=fwrite(buffer,sizeof(Row),n,file)==n;
        else ok=fwrite(buffer,sizeof(Row),first,file)==first &&
            fwrite(buffer+start,sizeof(Row),capacity-start,file)==capacity-start &&
            fwrite(buffer+first,sizeof(Row),start-first,file)==start-first;
        ok=fclose(file)==0&&ok;
    }
    if(ok)++written;else ++faults;
    pending=0;
}
inline std::atomic<bool> ready{};
inline void flush(){
    if(!ready.load())return;
    AcquireSRWLockExclusive(&guard);
    flushLocked();ready=false;
    ReleaseSRWLockExclusive(&guard);
}
inline void begin(unsigned serial,unsigned current,unsigned hooks,unsigned reasons,unsigned mode,unsigned owners){
    AcquireSRWLockExclusive(&guard);
    flushLocked();ready=false;
    if(!active.load()&&generation<visits){
        if(!buffer)buffer=new(std::nothrow) Row[capacity];
        if(buffer){
            ++generation;total=0;tag=serial;frame=current;opened=GetTickCount();pages=owners;
            for(auto& s:recent)s={};
            drops=0;applied=0;hidden=0;
            auto r=make(Start);
            r.k[0]=1;r.k[1]=generation;r.k[2]=hooks;r.k[3]=reasons;r.k[4]=mode;r.k[5]=owners;
            r.k[6]=GetCurrentProcessId();r.k[7]=capacity;r.k[8]=first;
            append(r);active=generation;
        }
    }
    ReleaseSRWLockExclusive(&guard);
}
inline void end(unsigned reasons,unsigned mode,unsigned left,unsigned right,unsigned code=0){
    if(!live())return;
    AcquireSRWLockExclusive(&guard);
    if(active.exchange(0)){
        auto r=make(End);r.k[0]=total+1;r.k[1]=drops.load();r.k[2]=reasons;r.k[3]=mode;
        r.k[4]=applied.load();r.k[5]=hidden.load();r.k[6]=left;r.k[7]=right;r.k[8]=code;
        append(r);pending=generation;ready=true;
    }
    ReleaseSRWLockExclusive(&guard);
}
inline void page(unsigned serial,unsigned index,bool open,const void* owner,unsigned mask){
    const auto session=active.load();if(!session)return;
    tag=serial;pages=mask;
    auto r=make(Page);r.k[0]=index;r.k[1]=open;r.k[2]=key(owner);r.k[3]=mask;
    emit(session,r);
}
inline void axes(short rx,short ry,short physicalX,short physicalY,short beforeX,short beforeY,
                 short outX,short outY,int notch,unsigned reasons,unsigned age,bool focused,bool consume){
    const auto session=active.load();if(!session)return;
    if(!reserve(session,Pad,unsigned(consume)*2+(beforeX||beforeY),notch?0:5))return;
    auto r=make(Pad);r.k[0]=reasons;r.k[1]=age;r.k[2]=focused;r.k[3]=consume;
    const short values[]={rx,ry,physicalX,physicalY,beforeX,beforeY,outX,outY};
    for(int i=0;i<8;i++)r.v[i]=float(values[i]);
    r.v[8]=float(notch);emit(session,r);
}
inline void pointer(unsigned eligible,unsigned on,unsigned down,float x,float y,unsigned age,unsigned reasons){
    const auto session=active.load();if(!session)return;
    static thread_local unsigned previous=~0u;
    const unsigned state=on+2*down;
    const bool change=state!=previous;previous=state;
    if(!reserve(session,Pointer,0,change?0:5))return;
    auto r=make(Pointer);r.k[0]=eligible;r.k[1]=on;r.k[2]=down;r.k[3]=age;r.k[4]=reasons;
    if(!sensitive()){r.v[0]=x;r.v[1]=y;}else r.k[5]=1;
    emit(session,r);
}
inline void mouse(const void* wrapper,unsigned event,float x,float y){
    const auto session=active.load();if(!session||sensitive()||!reserve(session,Mouse,key(wrapper),event==1?6:0))return;
    auto r=make(Mouse);r.k[0]=key(wrapper);r.k[1]=event;r.v[0]=x;r.v[1]=y;emit(session,r);
}
}
