#pragma once
#include "LoopTiming.h"

// RenderPrepLog=4. Only on the scene thread. No object identities leave the
// process. Batch boundaries are render-state entries, not object boundaries.
namespace SlowFrame::Eyes {
using Scene::Clock;
enum Part : unsigned { ModelPrep, TerrainPrep, ModelMaterial, TerrainMaterial,
    ModelSubmit, TerrainSubmit, StateHook, NativeState, Upload, Indexed, Parts };
enum Group : unsigned { Models, Terrain, Mixed, First, Peak, Last, Groups };
enum Observer : unsigned { Model=1, Flush=2, ModelSetup=4, GroundSetup=8, GroundDraw=16, D3D=32 };
inline std::atomic<unsigned> coverage{};
inline uintptr_t image{};
inline thread_local const void* context{};
inline thread_local unsigned observed{};
inline thread_local bool interfaceBusy{};
inline void observe(unsigned token,const void* ctx,bool capture){
    observed=token;context=ctx;interfaceBusy=capture;
}
inline unsigned caller(uintptr_t address){return unsigned(address-image+0x400000);}
inline unsigned partner(unsigned site){
    switch(site){
    case 0x540507:return 0x540570;
    case 0x5405b7:return 0x54063f;
    case 0x54068a:return 0x54070f;
    case 0x54075a:return 0x5407f9;
    case 0x540848:return 0x5408a9;
    case 0x5408e7:return 0x540947;
    case 0x542bb2:return 0x542bf7;
    case 0x542c13:return 0x542c7a;
    case 0x542c93:return 0x542cde;
    case 0x542d04:return 0x542d59;
    case 0x542d77:return 0x542df5;
    case 0x542e24:return 0x542e5f;
    default:return 0;
    }
}
struct Cost {
    unsigned count,samples;
    U total,peak;
    void add(U ticks){++samples;total+=ticks;if(ticks>peak)peak=ticks;}
};
struct Batch {
    U ticks,cycles;
    unsigned states,models,terrain,uploads,indexed,shortDraws;
    void add(const Batch& b){
        ticks+=b.ticks;cycles+=b.cycles;states+=b.states;models+=b.models;
        terrain+=b.terrain;uploads+=b.uploads;indexed+=b.indexed;shortDraws+=b.shortDraws;
    }
};
struct Pending {const void* self;unsigned site;U start;};
struct Scope;
struct Trace {
    Clock last;
    U indices;
    Batch batch,group[Groups];
    unsigned count,peak,phase;
    Cost costs[Parts];
    Pending pending;
    Scope* top;
    bool invalid;
    void close(Clock end){
        if(!last.cycles||end.cycles<last.cycles||end.ticks<last.ticks){invalid=true;return;}
        auto& b=batch;
        b.ticks=end.ticks-last.ticks;b.cycles=end.cycles-last.cycles;
        // The mix describes the whole group, never an isolated object cost.
        group[b.models>=96?Models:b.terrain>=96?Terrain:Mixed].add(b);
        if(!count)group[First]=b;
        if(!count||b.ticks>group[Peak].ticks){group[Peak]=b;peak=count;}
        group[Last]=b;
        ++count;last=end;batch={};
    }
};
inline thread_local Trace trace{};
inline thread_local Trace* active{};
inline thread_local U sequence{};
inline thread_local unsigned seen{};
inline U pair(unsigned a,unsigned b){return a|(U(b)<<32);}
inline unsigned phase(U f){return unsigned(((f>>2)*3+(f&3))&31);}
struct Eye {
    Trace* prior;
    unsigned mask{},token{};
    U frame{},seq{},key{},end{};
    explicit Eye(const Span& span):prior(active){
        if(prior){prior->invalid=true;active=nullptr;return;}
        if(!eyeMode(span.token)||!span.seq||span.token!=live())return;
        if(sequence!=span.seq){sequence=span.seq;seen=0;}
        if(seen==3)return;
        token=span.token;frame=span.frame;seq=span.seq;key=span.start.qpc;
        mask=coverage.load()|((observed==token&&context)?unsigned(D3D):0u);
        if(interfaceBusy||observed!=token)mask|=64;
        Loop::Errors guard;
        trace={};trace.phase=(frame&3)?phase(frame):32;trace.last=Clock::read();active=&trace;
    }
    Eye(const Eye&)=delete;
    ~Eye(){active=prior;}
    void stop(){
        if(!token)return;
        Loop::Errors guard;
        trace.close(Clock::read());active=nullptr;end=trace.last.ticks;
        if(trace.invalid||trace.top)mask|=128;
    }
    void finish(unsigned eye){
        if(!token||token!=live()||end<key||(eye!=1&&eye!=2)||(seen&eye))return;
        seen|=eye;
        Loop::Errors guard;
        const auto tid=GetCurrentThreadId();
        const bool detail=(frame&3)!=0;
        for(unsigned i=0;i<Parts;++i){
            const auto& z=trace.costs[i];
            record({0,EyeStage,tid,eye|(i<<2),frame,seq,key,end,z.count,z.samples,z.total,z.peak,
                    i==Indexed?trace.indices:0,token},token);
        }
        for(unsigned i=0;i<Groups;++i){
            const auto& b=trace.group[i];
            record({0,EyeBatch,tid,eye|(i<<2),frame,seq,key,end,b.ticks,b.cycles,
                    pair(b.states,b.models),pair(b.terrain,b.uploads),pair(b.indexed,b.shortDraws),token},token);
        }
        record({0,EyeSummary,tid,eye|(detail?4u:0u),frame,seq,key,end,mask,trace.count,
                trace.peak,trace.phase,unsigned(Parts)+unsigned(Groups),token},token);
    }
};

// Rotate one in 32 roots on detailed pairs. Inherit the selection through
// nested calls so each clocked chain splits into exclusive elapsed intervals.
// The complete 128-state groups get thread cycles, never one syscall per draw.
struct Scope {
    Trace* t;
    Scope* parent;
    Part part;
    U start,children;
    const void* object;
    unsigned site;
    explicit Scope(Part k,const void* self=nullptr,unsigned from=0):t(active){
        if(!t)return;
        part=k;parent=t->top;t->top=this;
        auto& b=t->batch;
        if(k==StateHook){
            if(b.states==128){Loop::Errors guard;t->close(Clock::read());}
            ++b.states;
        }else if(k==ModelSubmit)++b.models;
        else if(k==TerrainSubmit)++b.terrain;
        else if(k==Upload)++b.uploads;
        else if(k==Indexed){++b.indexed;b.shortDraws+=from<=300;t->indices+=from;}
        const auto ordinal=t->costs[k].count++;
        const bool sample=parent?parent->start!=0:((ordinal&31)==t->phase);
        start=sample?now():0;children=0;
        auto& p=t->pending;
        if(p.site){
            if(!parent&&self==p.self&&from==p.site&&(k==ModelSubmit||k==TerrainSubmit)){
                auto& gap=t->costs[k==ModelSubmit?ModelMaterial:TerrainMaterial];
                ++gap.count;
                if(p.start)gap.add((start?start:now())-p.start);
            }
            p.site=0;
        }
        if(k==ModelPrep||k==TerrainPrep){object=self;site=from;}
    }
    Scope(const Scope&)=delete;
    ~Scope(){
        if(!t)return;
        t->top=parent;
        const U stop=start?now():0;
        if(start){
            const U duration=stop-start;
            if(children>duration)t->invalid=true;
            else t->costs[part].add(duration-children);
            if(parent)parent->children+=duration;
        }
        if(!parent&&(part==ModelPrep||part==TerrainPrep))
            t->pending={object,partner(site),stop};
    }
};
}
