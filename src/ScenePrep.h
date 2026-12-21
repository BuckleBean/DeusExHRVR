#pragma once
#include "SlowFrame.h"

// Camera-thread metadata only. Stage times are disjoint. A join includes any
// work taken off the queue by this thread and any calls to the native wait.
namespace SlowFrame::Scene {
enum Stage : unsigned { Other, Effects, UI, ClothJoin, ClothApply, Cleanup, World, Assembly, Count };
enum Metric : unsigned { Total, Join, Work, Wait, Metrics };
constexpr unsigned JoinBit=1u<<8, WorkBit=1u<<9, WaitBit=1u<<10;
inline std::atomic<unsigned> coverage{};
inline void available(Stage s){coverage.fetch_or(1u<<s);}
struct Sample {
    U ticks{},cycles{};
    unsigned count{};
};
struct Clock {
    U ticks,cycles;
    static Clock read(){
        U c=0;
        QueryThreadCycleTime(GetCurrentThread(),&c);
        return {now(),c};
    }
};
struct Window {
    unsigned token{},mask{},missed{},depth[Metrics]{};
    U seq{},frame{};
    Stage stage{};
    Clock begin{},changed{};
    Sample samples[Count][Metrics]{};
    bool invalid{},finished{};
    void add(Stage s,Metric m,Clock a,Clock b){
        auto& v=samples[s][m];
        if(b.ticks<a.ticks||!a.cycles||b.cycles<a.cycles||v.count>=65535){invalid=true;return;}
        ++v.count;v.ticks+=b.ticks-a.ticks;v.cycles+=b.cycles-a.cycles;
    }
    void enter(Stage next,Clock at){
        add(stage,Total,changed,at);
        stage=next;changed=at;
    }
};
inline thread_local Window gap{};
inline void reset(){gap.token=0;}
inline void arm(unsigned token,U frame,U seq,DWORD flags){
    reset();
    if(flags!=1||!seq||!sceneMode(token)||token!=live())return;
    DWORD error=GetLastError();
    gap={};gap.mask=coverage.load();gap.token=token;gap.frame=frame;gap.seq=seq;
    gap.begin=gap.changed=Clock::read();
    SetLastError(error);
}
inline bool active(){return gap.token&&!gap.finished&&gap.token==live();}
// Nested callbacks stay with the outer phase. Calls outside an armed gap,
// including worker threads, do not read clocks or publish anything.
struct Phase {
    U seq{};
    Stage prior{};
    explicit Phase(Stage s){
        if(!active()||gap.stage!=Other||gap.depth[Join])return;
        const DWORD e=GetLastError();
        seq=gap.seq;prior=gap.stage;gap.enter(s,Clock::read());
        SetLastError(e);
    }
    ~Phase(){
        if(!seq||seq!=gap.seq||!active())return;
        DWORD e=GetLastError();gap.enter(prior,Clock::read());SetLastError(e);
    }
};
inline void assembly(){
    if(!active()||gap.stage!=Other||gap.depth[Join])return;
    DWORD e=GetLastError();gap.enter(Assembly,Clock::read());SetLastError(e);
}
struct Nested {
    U seq{};
    Metric kind{};
    Clock begin{};
    bool owner{};
    explicit Nested(Metric k){
        if(!active())return;
        // Work can itself join another chain. Keep the outer work inclusive
        // and count nested waits separately, flag overlap for the report.
        DWORD e=GetLastError();
        seq=gap.seq;kind=k;owner=gap.depth[k]++==0;
        if(owner)begin=Clock::read();
        if(k==Wait&&gap.depth[Work])gap.mask|=1u<<11;
        if(k!=Join&&!gap.depth[Join])gap.invalid=true;
        SetLastError(e);
    }
    ~Nested(){
        if(!seq||gap.seq!=seq||!active())return;
        DWORD e=GetLastError();
        if(owner)gap.add(gap.stage,kind,begin,Clock::read());
        --gap.depth[kind];SetLastError(e);
    }
};
// The footer counts the rows so the reader can reject drops and bank splits.
// Record only after the first native create has returned, outside its timer.
inline bool matched(bool tracked,U seq,Clock& at){
    if(!active())return false;
    if(!tracked){++gap.missed;return false;}
    if(seq!=gap.seq){reset();return false;}
    DWORD e=GetLastError();at=Clock::read();gap.finished=true;SetLastError(e);
    return true;
}
inline void publish(U seq,Clock at){
    if(!gap.finished||!gap.token||gap.token!=live()||gap.seq!=seq)return;
    DWORD e=GetLastError();
    unsigned token=gap.token;
    reset();
    gap.add(gap.stage,Total,gap.changed,at);
    const auto tid=GetCurrentThreadId();
    unsigned n=0;
    for(unsigned i=0;i<Count;++i)for(unsigned j=0;j<Metrics;++j){
        const auto& v=gap.samples[i][j];if(!v.count)continue;
        const DWORD tag=i|(j<<8)|(v.count<<16);
        record({0,ScenePhase,tid,tag,gap.frame,seq,at.ticks,at.ticks,
                0,0,0,0,v.ticks,v.cycles},token);
        ++n;
    }
    const bool open=gap.depth[Join]||gap.depth[Wait]||gap.depth[Work];
    const DWORD flags=gap.mask|((open||gap.invalid)?0x80000000u:0);
    record({0,SceneGap,tid,flags,gap.frame,seq,gap.begin.ticks,at.ticks,
            gap.begin.cycles,at.cycles,0,0,gap.missed,n},token);
    SetLastError(e);
}
}
