#pragma once
#include "ScenePrep.h"

// RenderPrepLog=3. The game thread retains the interval from its LAST tracked
// creation to entry into the next camera hook. No polling of engine events.
namespace SlowFrame::Loop {
using Scene::Clock;
enum Part : unsigned { Submit, PreviousResources, PreviousPresent, TickExit, TickEntry,
    UpdateEntry, Actors, Physics, JobWait, Parts };
constexpr unsigned BusyBit=1u<<Parts, QueueBit=BusyBit<<1, VSBit=QueueBit<<1, PSBit=VSBit<<1;
inline std::atomic<unsigned> coverage{};
inline void available(Part k){coverage.fetch_or(1u<<k);}
struct Errors {
    DWORD value=GetLastError();
    ~Errors(){SetLastError(value);}
};
struct Block {
    Clock first{},last{};
    U ticks{},cycles{};
    unsigned count{};
    void add(Clock a,Clock b){
        if(!count)first=a;
        last=b;++count;
        ticks+=b.ticks-a.ticks;cycles+=b.cycles-a.cycles;
    }
};
struct Window {
    unsigned token{},mask{};
    U seq{},frame{};
    Clock start{};
    Block blocks[Parts]{};
    bool invalid{};
    bool active()const{return token&&start.ticks&&token==live();}
    void add(Part k,Clock a,Clock b){
        auto& z=blocks[k];
        if(!a.cycles||a.ticks<start.ticks||a.cycles<start.cycles||b.ticks<a.ticks||
           b.cycles<a.cycles||z.last.ticks>a.ticks||z.count>=65535){invalid=true;return;}
        z.add(a,b);
    }
};
inline thread_local Window window{};
inline void arm(unsigned token,U seq,U frame,DWORD flags){
    window.token=0;
    if(!loopMode(token)||!seq||flags!=1||token!=live())return;
    window={};window.token=token;window.seq=seq;window.frame=frame;
    window.mask=coverage.load();
}
inline void created(unsigned token,U seq){
    if(!token||token!=window.token||seq!=window.seq||token!=live())return;
    Errors guard;
    // More than one tracked scene can be built during an update.
    if(window.start.ticks){
        for(auto& b:window.blocks)b={};
        window.invalid=false;
    }
    window.start=Clock::read();
}
inline void point(Part k){
    if(!window.active())return;
    Errors guard;const auto t=Clock::read();window.add(k,t,t);
}
struct Timed {
    Part k;
    U seq{};
    Clock begin{};
    explicit Timed(Part part):k(part){
        if(!window.active())return;
        Errors guard;seq=window.seq;begin=Clock::read();
    }
    ~Timed(){
        if(!seq||seq!=window.seq||!window.active())return;
        Errors guard;window.add(k,begin,Clock::read());
    }
};
inline void nextCamera(){
    if(!window.active()){window.token=0;return;}
    Errors guard;
    const auto end=Clock::read();
    const auto token=window.token;window.token=0;
    const auto tid=GetCurrentThreadId();
    if(!window.start.cycles||end.cycles<window.start.cycles||end.ticks<=window.start.ticks)return;
    unsigned rows=0;
    for(unsigned k=0;k<Parts;++k){
        auto& z=window.blocks[k];if(!z.count)continue;
        record({0,LoopPhase,tid,k|(z.count<<16),window.frame,window.seq,z.first.ticks,z.last.ticks,
                z.first.cycles,z.last.cycles,0,0,z.ticks,z.cycles},token);
        ++rows;
    }
    record({0,LoopGap,tid,window.mask|(window.invalid?0x80000000u:0u),window.frame,window.seq,
            window.start.ticks,end.ticks,window.start.cycles,end.cycles,0,0,rows,token},token);
}

// Only a temporary numeric ticket leaves this table. A collision loses the
// association and never requires a lock or a dereference of a game object.
#if defined(_M_IX86)
inline std::atomic<U> requests[4096]{};
inline std::atomic<unsigned> serial{};
inline auto& bucket(void* p){return requests[(uintptr_t(p)>>4)&4095];}
inline unsigned issue(void* p){
    if(!p)return 0;
    const auto id=++serial;
    bucket(p).store((U(uintptr_t(p))<<32)|id);
    return id;
}
inline unsigned lookup(void* p){
    const U v=bucket(p).load();
    return (v>>32)==uintptr_t(p)?unsigned(v):0;
}
enum Source : unsigned { Other, Pixel, Vertex };
struct Cost {
    U total{},cycles{},start{},end{},peakCycles{};
    unsigned count{},ticket{},source{};
    void add(Clock a,Clock b,unsigned id,unsigned type){
        const U d=b.ticks-a.ticks;
        if(!count||d>end-start){
            start=a.ticks;end=b.ticks;peakCycles=b.cycles-a.cycles;
            ticket=id;source=type;
        }
        ++count;total+=d;cycles+=b.cycles-a.cycles;
    }
};
struct Eye;
inline thread_local Eye* drawing{};
inline thread_local U firstSeq{};
inline thread_local unsigned seen{};
struct Eye {
    Eye* prior{};
    U frame{},seq{},key{};
    unsigned token{};
    Cost costs[2]{};
    bool invalid{};
    explicit Eye(const Span& span){
        if(!loopMode(span.token)||!span.seq||live()!=span.token)return;
        prior=drawing;drawing=this;
        if(prior)prior->invalid=true;
        token=span.token;seq=span.seq;frame=span.frame;key=span.start.qpc;
    }
    Eye(const Eye&)=delete;
    ~Eye(){if(drawing==this)drawing=prior;}
    void finish(unsigned eye){
        if(!token||drawing!=this)return;
        drawing=prior;
        if(token!=live()||(eye!=1&&eye!=2))return;
        if(firstSeq!=seq){firstSeq=seq;seen=0;}
        const bool main=!(seen&eye);seen|=eye;
        if(!main&&!costs[0].count&&!costs[1].count&&!invalid)return;
        Errors guard;const auto tid=GetCurrentThreadId();
        unsigned n=0;
        for(unsigned i=0;i<2;++i){
            const auto& z=costs[i];if(!z.count)continue;
            // The peak interval and ticket link to worker creation, if seen.
            record({0,ResourceCost,tid,eye|(i<<2)|(z.source<<3),frame,seq,z.start,z.end,
                    z.total,z.cycles,z.peakCycles,z.ticket,key,z.count},token);
            ++n;
        }
        record({0,ResourceEye,tid,eye|(main?4u:0u)|(invalid?8u:0u),frame,seq,key,key,
                0,0,0,0,n,token},token);
    }
};
struct Resource {
    Eye* eye{};
    unsigned index{},id{},source{};
    Clock begin{};
    Resource(unsigned which,unsigned ticket,unsigned type):index(which),id(ticket),source(type){
        if(!drawing||drawing->token!=live())return;
        Errors guard;eye=drawing;begin=Clock::read();
    }
    ~Resource(){
        if(!eye||drawing!=eye)return;
        Errors guard;const auto end=Clock::read();
        if(!begin.cycles||end.ticks<begin.ticks||end.cycles<begin.cycles){eye->invalid=true;return;}
        eye->costs[index].add(begin,end,id,source);
    }
};
#endif
}
