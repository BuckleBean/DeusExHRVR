#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include "LadderTrace.h"

namespace LadderGrip {
using LadderTrace::Point;
struct Pose {Point eye,palm,origin,dir;float scale{};};

// The traversal line has no rail width. Approximate a 60 cm wide target
// facing the validated entry side, including room above the landing.
inline bool owns(const Pose& p,const LadderTrace::Check& c){
    const float s=p.scale;
    if(!c.local||!c.id||!c.accepted||!c.points||!c.output||c.fault||
       !(s>0)||!std::isfinite(s)||!finitePoint(p.eye)||!finitePoint(p.palm)||
       !finitePoint(p.origin)||!finitePoint(p.dir))return false;
    const auto lo=c.a.z<c.b.z?c.a:c.b,hi=c.a.z<c.b.z?c.b:c.a;
    if(hi.z-lo.z<0.5f*s||std::hypot(hi.x-lo.x,hi.y-lo.y)>0.1f*s)return false;
    const auto end=std::abs(c.entry.z-lo.z)<std::abs(c.entry.z-hi.z)?lo:hi;
    const float x=c.entry.x-end.x,y=c.entry.y-end.y,d=std::hypot(x,y);
    if(!(d>0.05f*s))return false;
    const float nx=x/d,ny=y/d;
    auto depth=[&](Point a){return (a.x-end.x)*nx+(a.y-end.y)*ny;};
    auto height=[&](float z){return z>=lo.z-0.15f*s&&z<=hi.z+1.1f*s;};
    if(!(depth(p.eye)-depth(p.palm)>=0.18f*s))return false;
    if(height(p.palm.z)&&std::hypot(p.palm.x-end.x,p.palm.y-end.y)<=0.30f*s)return true;
    // The interaction line is normalized by ForgivingBegin.
    const float toward=-(p.dir.x*nx+p.dir.y*ny);
    if(!(toward>0.05f))return false;
    const float t=depth(p.origin)/toward;
    return t>=0&&t<=1.4f*s&&height(p.origin.z+t*p.dir.z)&&
        std::hypot(p.origin.x+t*p.dir.x-end.x,p.origin.y+t*p.dir.y-end.y)<=0.30f*s;
}

// Only the local type-7 request path is evidence. Other calls include
// animation and position queries during traversal. No native pointers kept
// for dereferencing, and no game calls while holding this lock.
struct Gate {
    static constexpr uintptr_t Request=0x69aa04;
    static constexpr uint64_t FreshMs=50;
    std::atomic<bool> enabled{};
    std::mutex guard;
    uintptr_t player{};
    uint64_t ready{},clear{};
    Pose pose{};
    LadderTrace::Check check{};
    static bool fresh(uint64_t now,uint64_t tick){
        return tick&&now>=tick&&now-tick<=FreshMs;
    }
    void reset(){
        std::lock_guard lock(guard);
        player=0;ready=clear=0;
    }
    void sense(uint64_t now,uintptr_t actor,bool free,Pose current={}){
        std::lock_guard lock(guard);
        pose=current;
        if(!free||!actor||actor!=player||!fresh(now,clear))ready=0;
        player=actor;
        clear=free&&actor?now:0;
    }
    void observe(uint64_t now,uintptr_t actor,bool accepted,LadderTrace::Check current={}){
        std::lock_guard lock(guard);
        if(actor&&actor==player){ready=accepted?now:0;check=current;}
    }
    bool available(uint64_t now,bool requireOwner=false){
        if(!enabled.load())return false;
        std::lock_guard lock(guard);
        return player&&fresh(now,ready)&&fresh(now,clear)&&
            (!requireOwner||(check.actor==player&&owns(pose,check)));
    }
};
inline Gate gate;
}
