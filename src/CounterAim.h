#pragma once
#include "ForgivingAim.h"

namespace CounterAim {
// Named scene variants and their base assets, verified in the game archives.
// Exclude the office and combat Tong variants. No generic NPC or guard rule.
inline bool Supported(unsigned id){
    switch(id){
    case 360: case 383: case 1477: case 1504: case 2371: case 2372:
    case 3166: case 3167: case 3168: // LIMB
    case 376: case 390: case 1910: case 1916: case 2100: case 2950:
    case 3047: case 3185: case 3280: case 3326: case 3527: // merchants
    case 2869: case 2873: case 3586: return true; // Hive
    default:return false;
    }
}
struct Target {uintptr_t owner{};float reach{};unsigned id{};};
struct List {
    Target entries[8]{};
    unsigned count{};
    void add(uintptr_t owner,float reach,unsigned id){
        if(!owner||!Supported(id)||!std::isfinite(reach)||reach<=0||count>=8)return;
        for(unsigned i=0;i<count;i++)if(entries[i].owner==owner)return;
        entries[count++]={owner,reach,id};
    }
};
// One plain native miss from this hand must precede each extra attempt.
// No pointers to game objects survive in this history.
struct Miss {
    uint64_t tick{};
    float dir[3]{},origin[3]{};
    void record(uint64_t now,const ForgivingAim::Frame& f){
        tick=now;
        for(int i=0;i<3;i++){dir[i]=f.dir[i];origin[i]=f.origin[i];}
    }
    bool recent(uint64_t now,const ForgivingAim::Frame& f,float scale)const{
        float d[3]{};
        for(int i=0;i<3;i++)d[i]=origin[i]-f.origin[i];
        return tick&&now>=tick&&now-tick<=ForgivingAim::GapMs&&
            ForgivingAim::Dot(dir,f.dir)>.99f&&ForgivingAim::Dot(d,d)<.01f*scale*scale;
    }
};
inline bool Point(const float* root,const float* spine,const float* neck,float scale,float* result){
    float delta[3]{},offset[3]{};
    for(int i=0;i<3;i++){
        delta[i]=neck[i]-spine[i];
        result[i]=spine[i]+.65f*delta[i];
        offset[i]=result[i]-root[i];
    }
    float length=std::sqrt(ForgivingAim::Dot(delta,delta));
    return std::isfinite(scale)&&scale>0&&length>.06f*scale&&length<.50f*scale&&
        offset[2]>.40f*scale&&ForgivingAim::Dot(offset,offset)<4.f*scale*scale;
}
template<class Read,class Clear>
inline ForgivingAim::Plan Choose(const List& list,int hand,const ForgivingAim::Frame& f,
                                 const ForgivingAim::ViewInput& view,Read read,Clear clear){
    using namespace ForgivingAim;
    Plan best{};float rank=1.f;
    if(!view.valid||!view.eyeAllowed)return best;
    for(unsigned i=0;i<list.count;i++){
        const auto& target=list.entries[i];
        float point[3]{},v[3]{},score{};
        if(!read(target,point)||!Score(f.origin,f.dir,point,target.reach,f.tanCone,f.minRadius,score)||score>rank)continue;
        for(int j=0;j<3;j++)v[j]=point[j]-view.eye[j];
        if(Dot(v,v)>target.reach*target.reach||!Normalize(v)||Dot(v,view.forward)<ViewCos)continue;
        if(!clear(target.owner,point))continue;
        rank=score;
        best={hand,target.owner,{point[0],point[1],point[2]},true,false,true};
    }
    return best;
}
}
