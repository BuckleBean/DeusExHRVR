#pragma once
#include "SlowFrame.h"

// Targeted mode uses the existing render callbacks. No new detours, readbacks,
// object addresses in the log or timers on every graphics call. Measure model
// chains and upload durations on different frames so the clocks don't nest.
namespace SlowFrame::Prep {
struct Distribution {
    U count{},samples{},ticks{},peak{},bins[6]{};
    void add(U dt,U hz){
        ++samples;ticks+=dt;if(dt>peak)peak=dt;
        const U n=dt*10000000;
        ++bins[n<3*hz?0:n<6*hz?1:n<10*hz?2:n<20*hz?3:n<50*hz?4:5];
    }
};
struct Eye {
    U models{},early{},fallback{},states{},calls{},eligible{};
    U timed{},beforeState{},state{},afterState{};
    U withMatrix{},beforeMatrix{},matrix{},afterMatrix{},withoutMatrix{},gap{};
    Distribution upload[4]{};
};
struct Frame {
    U frame{},hz{};
    unsigned token{},phase{},seen{};
    bool buffers{},capture{},scope{},partial{},inside{},filter{};
    Eye eyes[2]{},scene{};
};
struct Chain {
    uintptr_t site{};
    U start{},stateStart{},stateEnd{},last{},matrixStart{},matrixEnd{};
};
inline thread_local Frame current{};
inline thread_local Eye* active{};
inline thread_local Chain chain{};
inline void begin(U frame,unsigned token,bool capture){
    active=nullptr;current.token=0;
    if(!targeted(token)||sceneMode(token)||loopMode(token)||(frame&3)!=1)return;
    current={};current.token=token;current.frame=frame;current.capture=capture;
    current.filter=ModelFilter::enabled.load();current.hz=frequency();
    current.buffers=(frame&4)!=0;
    current.phase=unsigned((frame/8)%(current.buffers?17:31));
}
inline void startScene(bool visible,bool scope){
    if(!current.token)return;
    if(current.inside)current.partial=true;
    current.inside=true;
    if(scope)current.scope=true;
    chain={};active=nullptr;
    if(visible&&!scope&&current.seen!=3){current.scene={};active=&current.scene;}
}
inline void endScene(unsigned mask){
    if(!current.token)return;
    if(active&&(mask==1||mask==2)&&!(current.seen&mask)){
        current.eyes[mask-1]=*active;
        current.seen|=mask;
    }
    active=nullptr;current.inside=false;
}
inline bool handler(uintptr_t site){
    switch(site){
    case 0x540570:case 0x54063f:case 0x54070f:
    case 0x5407f9:case 0x5408a9:case 0x540947:return true;
    default:return false;
    }
}
// Time one in 31 unmodified model forwards, then examine the gap to the
// next model from the same handler. A different draw/state invalidates the
// gap. It can include traversal, constant setup and material selection.
inline void model(uintptr_t site,bool eligible){
    auto& e=*active;++e.models;
    if(current.buffers)return;
    if(!eligible||!handler(site)){chain={};return;}
    if(chain.last&&chain.site==site){
        const U t=now();
        if(!chain.matrixStart){++e.withoutMatrix;e.gap+=t-chain.last;}
        else if(chain.matrixEnd){
            ++e.withMatrix;e.beforeMatrix+=chain.matrixStart-chain.last;
            e.matrix+=chain.matrixEnd-chain.matrixStart;e.afterMatrix+=t-chain.matrixEnd;
        }
    }
    chain={};
    const U ordinal=e.eligible++;
    if((ordinal+current.phase)%31==0){chain.site=site;chain.start=now();}
}
inline void forwarded(bool early){
    auto& e=*active;
    if(early)++e.early;else ++e.fallback;
    if(!chain.start)return;
    if(!chain.stateEnd){chain={};return;}
    const auto t=now();
    ++e.timed;e.beforeState+=chain.stateStart-chain.start;
    e.state+=chain.stateEnd-chain.stateStart;e.afterState+=t-chain.stateEnd;
    const auto site=chain.site;chain={};chain.site=site;chain.last=t;
}
inline void matrixBegin(uintptr_t site){
    if(chain.last&&site==0x540427&&!chain.matrixStart)chain.matrixStart=now();
    else chain={};
}
inline void matrixEnd(){
    if(chain.matrixStart)chain.matrixEnd=now();
}
inline void stateBegin(uintptr_t site){
    ++active->states;
    if(current.buffers)return;
    if(chain.start&&!chain.stateStart&&site==0x540217)chain.stateStart=now();
    else chain={};
}
inline void stateEnd(){
    if(chain.stateStart&&!chain.stateEnd)chain.stateEnd=now();
}
template<class F> inline void flush(const unsigned char* state,F run){
    auto& e=*active;++e.calls;
    if(!current.buffers){run();return;}
    // Split the first 256 transform-only calls in each main view from the rest.
    unsigned bits=0;
    for(unsigned i=0;i<7;++i)bits|=unsigned(state[0x5c4+i]!=0)<<i;
    const unsigned group=bits==1?(e.upload[0].count<256?0:1):(bits&(bits-1))?2:3;
    auto& d=e.upload[group];
    const U index=d.count++;
    if((index+current.phase)%17){run();return;}
    const auto t=now();run();const auto dt=now()-t;
    d.add(dt,current.hz);
}
inline U pack(U a,U b){return DWORD(a)|(U(DWORD(b))<<32);}
inline void finish(U frame,unsigned token,U seq){
    auto& f=current;active=nullptr;
    if(!f.token)return;
    const auto armed=f.token;f.token=0;
    if(armed!=token||token!=live()||frame!=f.frame||!seq||f.inside||f.partial||f.seen!=3||
       f.filter!=ModelFilter::enabled.load())return;
    const auto thread=GetCurrentThreadId();
    const U t=now();
    auto write=[&](Kind kind,unsigned flags,U a,U b,U c,U d,U x,U y){
        record({0,kind,thread,flags,frame,seq,t,t,a,b,c,d,x,y},token);
    };
    for(unsigned i=1;i<=2;++i){
        const auto& e=f.eyes[i-1];
        write(PrepCounts,i,e.models,e.early,e.fallback,e.states,e.calls,e.eligible);
        if(!f.buffers){
            write(PrepModel,i,e.timed,e.beforeState,e.state,e.afterState,e.withoutMatrix,e.gap);
            write(PrepModel,i|4,e.withMatrix,e.beforeMatrix,e.matrix,e.afterMatrix,0,0);
        }else for(unsigned j=0;j<4;++j){
            const auto& u=e.upload[j];
            write(PrepUpload,i|(j<<2),pack(u.count,u.samples),u.ticks,u.peak,
                  pack(u.bins[0],u.bins[1]),pack(u.bins[2],u.bins[3]),pack(u.bins[4],u.bins[5]));
        }
    }
    write(PrepSummary,unsigned(f.buffers)|(unsigned(f.filter)<<1)|(unsigned(f.scope)<<2)|(unsigned(f.capture)<<3),
          f.phase,0,0,0,0,0);
}
}
