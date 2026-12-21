#pragma once
#include "SlowFrame.h"
#include "DeviceLighting.h"

// One in four frames. Only the render thread that offered the previous image
// arms these counters. No pointers, shader contents or coordinates are recorded.
namespace SlowFrame::Detail {
enum Counter : unsigned {
    Models,TwoSided,Forwarded,States,Resources,Samplers,Hands,Bodies,
    Indexed,Small,Indices,ModelSamples,StateSamples,IndexSamples,
    SelectTicks,StateTicks,NativeTicks,IndexTicks,Flushes,Mixed,Pending,FlushTicks,
    Slot0,Misses=Slot0+7,ModelStates,TerrainStates,Path0,End=Path0+24
};
struct Counts {
    U n[End];
    void add(const Counts& other){for(unsigned i=0;i<End;++i)n[i]+=other.n[i];}
};
struct Frame {
    U frame,phase;
    unsigned token;
    const void* context;
    Counts groups[4]; // other, first eye, second eye, scope
    U calls[9],ticks[9]; // distinct slots, mixed and empty
    U serial[3];
    uintptr_t expected;
    unsigned path;
    bool partial,capture;
};
inline thread_local Frame current{};
inline thread_local Counts* active{};
inline constexpr U pair(U lo,U hi){return DWORD(lo)|(U(DWORD(hi))<<32);}
inline void begin(U frame,unsigned token,const void* indexedContext,bool capture){
    active=nullptr;
    if(!token||(frame&3)!=1)return;
    current={};
    current.frame=frame;current.token=token;current.phase=(frame/4)%17;
    current.context=indexedContext;current.capture=capture;
    active=&current.groups[0];
}
inline void finish(U frame,unsigned token,U seq){
    if(!active)return;
    if(active!=&current.groups[0])current.partial=true;
    active=nullptr;
    if(!token||current.token!=token||current.frame!=frame||token!=live())return;
    const auto thread=GetCurrentThreadId();
    const U stamp=now();
    auto write=[&](Kind kind,DWORD flags,U a,U b,U c,U d,U e,U f){
        record({0,kind,thread,flags,frame,seq,stamp,stamp,a,b,c,d,e,f},token);
    };
    unsigned groups=0,slots=0;
    U selectors[4]{};
    for(unsigned i=0;i<4;++i){
        const auto& n=current.groups[i].n;
        if(!n[Models]&&!n[States]&&!n[Indexed]&&!n[Flushes]&&!n[Forwarded])continue;
        groups|=1u<<i;
        write(DrawWork,i,pair(n[Models],n[TwoSided]),pair(n[States],n[Forwarded]),
            pair(n[Indexed],n[Small]),pair(n[Resources],n[Samplers]),pair(n[Hands],n[Bodies]),n[Indices]);
        write(DrawTime,i,n[SelectTicks],n[StateTicks],n[NativeTicks],n[IndexTicks],
            pair(n[ModelSamples],n[StateSamples]),n[IndexSamples]);
        write(BufferWork,i,pair(n[Slot0],n[Slot0+1]),pair(n[Slot0+2],n[Slot0+3]),
            pair(n[Slot0+4],n[Slot0+5]),pair(n[Slot0+6],n[Flushes]),pair(n[Mixed],n[Pending]),n[FlushTicks]);
        // Four 16-bit counts per word. Reject the sample on overflow.
        if(n[ModelStates]>65535||n[TerrainStates]>65535||n[Misses]>UINT32_MAX)current.partial=true;
        selectors[i]=pair(n[Misses],n[ModelStates]|(n[TerrainStates]<<16));
        if(current.context && n[Indexed]){
            U packed[6]{};
            for(unsigned j=0;j<24;++j){
                const U value=n[Path0+j];
                if(value>65535)current.partial=true;
                packed[j/4]|=value<<((j%4)*16);
            }
            write(DrawPaths,i,packed[0],packed[1],packed[2],packed[3],packed[4],packed[5]);
        }
    }
    for(unsigned i=0;i<9;++i)if(current.calls[i]){
        slots|=1u<<i;
        write(BufferGroup,i,0,0,0,0,current.calls[i],current.ticks[i]);
    }
    // Last row carries presence masks. A reader must discard incomplete samples
    // after recorder contention, bank rotation or a live switch.
    if(groups)write(DrawSummary,8u|(current.context?1u:0u)|(current.partial?2u:0u)|(current.capture?4u:0u),
        selectors[0],selectors[1],selectors[2],selectors[3],groups,slots);
}
struct Scene {
    Counts* previous;
    Counts temp;
    explicit Scene(bool scope):previous(active){
        if(!previous)return;
        current.expected=0;
        if(scope)active=&current.groups[3];
        else {temp={};active=&temp;}
    }
    void end(unsigned eyes){
        if(!previous)return;
        current.expected=0;
        if(active==&temp)current.groups[eyes==1||eyes==2?eyes:0].add(temp);
        active=previous;previous=nullptr;
    }
    ~Scene(){end(0);}
};
inline unsigned dirty(const unsigned char* state){
    unsigned bits=0;
    for(unsigned i=0;i<7;++i)bits|=unsigned(state[0x5c4+i]!=0)<<i;
    return bits;
}
inline void flushed(unsigned before,unsigned after,U elapsed){
    if(!active)return;
    auto& n=active->n;
    ++n[Flushes];n[FlushTicks]+=elapsed;
    const unsigned completed=before&~after;
    unsigned group=8;
    for(unsigned i=0;i<7;++i)if(before&(1u<<i)){
        group=group==8?i:7;
        if(completed&(1u<<i))++n[Slot0+i];
        else ++n[Pending];
    }
    if(group==7)++n[Mixed];
    ++current.calls[group];current.ticks[group]+=elapsed;
}
// Rotate the sampled ordinal across frames. Each total has its own denominator.
// Time spent forwarding native draws is excluded from the selector.
inline U sample(unsigned i){return (current.serial[i]++ + current.phase)%17==0?now():0;}
struct Model {
    Counts* bucket;
    U start{},forward{};
    explicit Model(bool twice):bucket(active){
        if(!bucket)return;
        ++bucket->n[Models];bucket->n[TwoSided]+=twice;start=sample(0);
    }
    template<class F> void emit(unsigned selected,F run){
        if(!bucket){run();return;}
        ++bucket->n[Forwarded];
        if(selected==1)++bucket->n[Hands];
        if(selected==2)++bucket->n[Bodies];
        if(!start){run();return;}
        const U t=now();run();forward+=now()-t;
    }
    ~Model(){
        if(!start)return;
        const U span=now()-start;
        if(span<forward){current.partial=true;return;}
        ++bucket->n[ModelSamples];bucket->n[SelectTicks]+=span-forward;
    }
};
struct State {
    Counts* bucket;
    U start{},native{},flushedAtEntry{};
    explicit State(const unsigned char* state):bucket(active){
        if(!bucket)return;
        current.expected=0;
        auto& n=bucket->n;++n[States];
        n[Resources]+=state[0xce]!=0;n[Samplers]+=state[0xcf]!=0;
        start=sample(1);flushedAtEntry=n[FlushTicks];
    }
    template<class F> void apply(F run){
        if(!start){run();return;}
        const U t=now();run();native=now()-t;
    }
    ~State(){
        if(!start)return;
        auto& n=bucket->n;
        const U span=now()-start,buffer=n[FlushTicks]-flushedAtEntry;
        if(native<buffer||span<native){current.partial=true;return;}
        ++n[StateSamples];n[StateTicks]+=span-buffer;n[NativeTicks]+=native-buffer;
    }
};
// DXHRDC 2.0.66.0. Only attribute a draw when both the game state call
// and the corresponding indexed call match. Wrappers can obscure the latter.
// Store the expected return site in thread-local memory only, never in the log.
inline void prepared(uintptr_t base,uintptr_t caller,const unsigned char* state,U shader){
    if(!active)return;
    current.expected=0;
    unsigned origin=0,site=0;
    switch(caller-base+0x400000){
    case 0x540217:site=0x54022a;break;
    case 0x54024d:site=0x540260;break;
    case 0x542acd:origin=1;site=0x542b00;break;
    case 0x542b1c:origin=1;site=0x542b43;break;
    case 0x532f3c:origin=2;site=0x532f4f;break;
    case 0x532fd0:origin=2;site=0x532fe3;break;
    case 0x53b463:case 0x53b539:origin=2;site=0x539bd5;break;
    default:return;
    }
    if(origin==0)++active->n[ModelStates];
    if(origin==1)++active->n[TerrainStates];
    if(!current.context)return;
    // 0x551c70 passes state + 0x5c to CreateDepthStencilState.
    // These describe engine intent, before any per-draw overrides.
    DWORD depth[3];memcpy(depth,state+0x5c,sizeof depth);
    const unsigned pass=DeviceLighting::identify(shader)?1u:
        depth[0]&&depth[1]==1&&depth[2]==4?0u:
        depth[0]&&depth[1]==0&&depth[2]==3?2u:3u;
    current.path=Path0+8*origin+2*pass;
    current.expected=base+(site-0x400000);
}
template<class F> inline void indexed(const void* context,unsigned indices,F run,uintptr_t caller=0){
    if(!active||!context||context!=current.context){run();return;}
    auto& n=active->n;
    ++n[Indexed];n[Small]+=indices<=300;n[Indices]+=indices;
    if(current.expected && current.expected==caller)++n[current.path+(indices>300)];
    current.expected=0;
    const U start=sample(2);run();
    if(start){n[IndexTicks]+=now()-start;++n[IndexSamples];}
}
}
