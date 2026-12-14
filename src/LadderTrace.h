#pragma once
#include "LogState.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>

// One chronological stream for input, player sense, native checks and camera.
// All addresses are opaque IDs. Serialized drains from sense or the stop request.
namespace LadderTrace {
struct Point {float x{},y{},z{};};
inline bool finitePoint(Point p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
}
inline Point transform(Point p,const float* m){
    auto axis=[&](int i){return ((p.z*m[8+i]+m[12+i])+p.y*m[4+i])+p.x*m[i];};
    return {axis(0),axis(1),axis(2)};
}
inline float distanceCm(Point p,Point a,Point b,float scale){
    if(!(scale>0)||!std::isfinite(scale)||!finitePoint(p)||!finitePoint(a)||!finitePoint(b))return -1;
    const float x=b.x-a.x,y=b.y-a.y,z=b.z-a.z;
    const float u=p.x-a.x,v=p.y-a.y,w=p.z-a.z;
    const float len=x*x+y*y+z*z;
    const float r=len>0?(x*u+y*v+z*w)/len:0;
    const float t=r<0?0:r>1?1:r;
    const float dx=u-x*t,dy=v-y*t,dz=w-z*t;
    const float d=std::sqrt(dx*dx+dy*dy+dz*dz)*100/scale;
    return std::isfinite(d)?d:-1;
}
struct Check {
    uintptr_t actor{},id{},site{};
    bool local{},accepted{},points{},output{},fault{};
    Point a{},b{},entry{};
};
struct Palms {
    uintptr_t player{},selected{};
    float scale{};
    unsigned mask{};
    Point pos[2]{};
    int mode{};
};
struct Input {
    bool left{},right{},mapped{},context{},wait{},other{},wheel{},screen{},ladder{};
    bool operator==(const Input&)const=default;
};
enum Kind {Sense,Native,Buttons,Enter,Leave};
struct Row {
    uint64_t tick{},frame{},palmTick{};
    Kind kind{};
    Check check{};
    Palms palms{};
    Input input{};
    void write(FILE* f)const{
        fprintf(f,"%llu ",tick);
        if(kind==Buttons){
            fprintf(f,"grips L=%d R=%d mappedX=%d leftInteract=%d wait=%d otherUse=%d wheel=%d screen=%d ladder=%d\n",
                input.left,input.right,input.mapped,input.context,input.wait,input.other,input.wheel,input.screen,input.ladder);
        }else if(kind==Native){
            const auto& c=check;
            fprintf(f,"check site=%X actor=%p local=%d id=%p ok=%d fault=%d palmTick=%llu points=%d output=%d",
                unsigned(c.site),(void*)c.actor,c.local,(void*)c.id,c.accepted,c.fault,palmTick,c.points,c.output);
            for(int h=0;h<2;h++){
                const bool fresh=c.local&&palms.player==c.actor&&(palms.mask&(1u<<h))&&tick>=palmTick&&tick-palmTick<=100;
                const auto p=palms.pos[h];
                fprintf(f," %cSegmentCm=%.2f %cEntryCm=%.2f",h?'L':'R',
                    fresh&&c.points?distanceCm(p,c.a,c.b,palms.scale):-1.f,h?'L':'R',
                    fresh&&c.output?distanceCm(p,c.entry,c.entry,palms.scale):-1.f);
            }
            fprintf(f," a=%.2f,%.2f,%.2f b=%.2f,%.2f,%.2f entry=%.2f,%.2f,%.2f\n",
                c.a.x,c.a.y,c.a.z,c.b.x,c.b.y,c.b.z,c.entry.x,c.entry.y,c.entry.z);
        }else if(kind==Sense){
            fprintf(f,"sense frame=%llu mode=%d player=%p selected=%p mask=%u scale=%.2f R=%.2f,%.2f,%.2f L=%.2f,%.2f,%.2f\n",
                frame,palms.mode,(void*)palms.player,(void*)palms.selected,palms.mask,palms.scale,
                palms.pos[0].x,palms.pos[0].y,palms.pos[0].z,palms.pos[1].x,palms.pos[1].y,palms.pos[1].z);
        }else fprintf(f,"%s frame=%llu\n",kind==Enter?"enter":"leave",frame);
    }
};
struct Recorder {
    static constexpr unsigned Capacity=192,Limit=16000;
    static constexpr const char* Path="DeusExHRVR-ladder.log";
    std::atomic<bool> active{};
    std::mutex guard,writer;
    Row rows[Capacity]{},batch[Capacity]{};
    unsigned head{},count{},written{},dropped{};
    uint64_t until{},nextWrite{},palmTick{},senseTick{};
    Palms palms{};
    Input last{};
    bool pending{};
    static constexpr unsigned Id=21;
    static constexpr const char* Previous="DeusExHRVR-ladder.previous.log";
    bool opened{},linked{};
    bool segment(bool resume){
        FILE* f{};
        if(fopen_s(&f,Path,resume?"a":"w"))return false;
        const bool ok=fprintf(f,"LadderInteractionLog v1 hook=%d cap=%u distances=-1_if_unavailable mask=1R+2L\n",linked,Limit)>0;
        if(fclose(f)||!ok)return false;
        opened=true;return true;
    }
    bool advance(){
        if(written<Limit)return true;
        if(!LogState::rotate(Path,Previous))return false;
        written=0;opened=false;
        return segment(false);
    }
    void fail(){active=false;LogState::error(Id);}
    void start(bool ready){
        std::lock_guard serial(writer);
        if(active.load()||!ready)return;
        linked=ready;
        if(!segment(opened)){fail();return;}
        std::lock_guard lock(guard);
        last={};palms={};palmTick=senseTick=until=nextWrite=0;pending=false;
        active=true;
    }
    void add(const Row& r,bool trigger){
        if(!active.load())return;
        if(trigger){pending=true;until=r.tick+400;}
        if(count==Capacity){head=(head+1)%Capacity;--count;++dropped;}
        rows[(head+count++)%Capacity]=r;
    }
    void buttons(uint64_t now,Input in){
        std::lock_guard lock(guard);
        if(in==last)return;
        last=in;Row r{};r.tick=now;r.kind=Buttons;r.input=in;add(r,true);
    }
    void camera(uint64_t now,uint64_t frame,bool enter){
        std::lock_guard lock(guard);
        Row r{};r.tick=now;r.frame=frame;r.kind=enter?Enter:Leave;add(r,true);
    }
    void native(uint64_t now,const Check& c){
        std::lock_guard lock(guard);
        Row r{};r.tick=now;r.kind=Native;r.check=c;r.palmTick=palmTick;r.palms=palms;add(r,false);
    }
    void sense(uint64_t now,uint64_t frame,const Palms& p){
        std::lock_guard serial(writer);
        if(active.load())flush(now,frame,&p);
    }
    void stop(){
        std::lock_guard serial(writer);
        if(active.exchange(false))flush(0,0,nullptr);
    }
    void flush(uint64_t now,uint64_t frame,const Palms* sample){
        unsigned n=0,lost=0;
        {
            std::lock_guard lock(guard);
            if(sample){
                palms=*sample;palmTick=now;
                while(count&&rows[head].tick+750<now){head=(head+1)%Capacity;--count;}
                if(pending||now-senseTick>=40){
                    Row r{};r.tick=now;r.kind=Sense;r.frame=frame;r.palms=*sample;add(r,false);senseTick=now;
                }
                if(!pending&&(!until||now<nextWrite))return;
                pending=false;nextWrite=now+120;
                if(now>=until)until=0;
            }else if(!count)return;
            lost=dropped;dropped=0;
            while(count){batch[n++]=rows[head];head=(head+1)%Capacity;--count;}
        }
        FILE* f{};
        if(!advance()||fopen_s(&f,Path,"a")){fail();return;}
        fprintf(f,"window=%llu rows=%u overwritten=%u\n",now,n,lost);
        for(unsigned j=0;j<n;j++)batch[j].write(f);
        written+=n;
        const bool failed=ferror(f)!=0;
        if(fclose(f)||failed)fail();
        else if(n)LogState::note(Id);
    }
};
inline Recorder log;
}
