#pragma once
#include "BodyPose.h"
#include "ModelWristHud.h"

// Keep all six displays attached to the same rigid section as the
// metal ridges, including the final mirrored or weapon-supported palm pose.
namespace BodyView::BandHud {
using ModelWristHud::Cuff;
using ModelWristHud::Vector;
struct Pair {
    Frame band[2]; // back, across, up and centre in game world coordinates
    unsigned bones{},mode{};
};
using Grips=std::array<Frame,2>;
inline Pair place(const V* bind,const Pose& pose,const Grips& grips,unsigned bones,unsigned mode){
    Pair out{};
    if((bones!=162&&bones!=223)||(mode!=1&&mode!=2))return {};
    for(unsigned j=0;j<2;j++){
        const int h=j?101:130;
        const auto& grip=grips[j];
        const auto& bone=pose.bone[h-1];
        if(!grip.rigid()||!bone.rigid())return {};
        // prepareHands advances the metal strip in model coordinates. In
        // handVertices the palm-relative transform is undone by the hand draw.
        const auto offset=unit(bind[h]-bind[h-2])*wristAdvance;
        auto c=ModelWristHud::Measured(j!=0);
        auto direction=[&](Vector v){return pose.world.rotate(bone.rotate(grip.rotate({v.x,v.y,v.z})));};
        const V center=grip.apply({c.center.x,c.center.y,c.center.z})+offset;
        out.band[j]={direction(c.back),direction(c.across),direction(c.up),pose.world.apply(bone.apply(center))};
        if(!out.band[j].rigid())return {};
    }
    out.bones=bones;out.mode=mode;
    return out;
}
inline bool project(const Frame& band,const Frame& view,float scale,Cuff& out){
    if(!(scale>=10&&scale<=1000)||!view.rigid()||!band.rigid())return false;
    // PlayerCamera uses right/down/forward. BandFrame uses right/up/forward.
    const auto h=view.relative(band);
    auto head=[](V v)->Vector{return {v.x,-v.y,v.z};};
    out={head(h.p*(1/scale)),head(h.x),head(h.y),head(h.z)};
    return true;
}
// Draw and HUD submission share the render thread and its stereo snapshot.
// Latch the first HUD lookup for both eyes, including a missing hand draw.
struct Draws {
    Pair seen{},latched{};
    uint64_t seenFrame{},seenPose{},hudFrame{},hudPose{};
    void record(const Pair& pair,uint64_t frame,uint64_t tracking){
        if(!tracking)return;
        seen=pair;seenFrame=frame;seenPose=tracking;
    }
    const Pair* current(uint64_t frame,uint64_t tracking,unsigned mode){
        if(!tracking||!mode)return nullptr;
        if(hudFrame!=frame||hudPose!=tracking){
            hudFrame=frame;hudPose=tracking;
            latched=(seenPose==tracking&&frame>=seenFrame&&frame-seenFrame<=1)?seen:Pair{};
        }
        return latched.mode==mode?&latched:nullptr;
    }
};
inline thread_local Draws draws;
}
