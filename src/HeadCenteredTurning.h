#pragma once
#include "CameraMath.h"
#include <cstdint>

namespace HeadCenteredTurning {
// One sample per camera update, under stateMutex. Only compare consecutive
// player-owned gameplay headings. Never infer a stick turn from headset yaw.
struct Sample {
    uintptr_t actor{},manager{};
    uint64_t tick{};
    float yaw{},scale{};
    Transport::Vector base{};
};
struct Change {
    bool eligible{};
    float radians{},savedCm{};
};
struct Pivot {
    Sample last{};
    double originX{},originZ{};
    void reset(const Transport::Pose& ref){
        last={};originX=ref.position.x;originZ=ref.position.z;
    }
    void pause(){last={};}
    Change update(const Sample& s,const Transport::Pose& head,Transport::Pose& ref){
        const auto& h=head.position;
        if(!s.actor||!s.manager||!s.tick||!std::isfinite(s.yaw)||!std::isfinite(s.scale)||s.scale<=0||
           !std::isfinite(h.x)||!std::isfinite(h.z)||!std::isfinite(s.base.x)||!std::isfinite(s.base.y)){
            pause();return {};
        }
        const auto prev=last;last=s;
        if(prev.actor!=s.actor||prev.manager!=s.manager||s.tick<prev.tick||s.tick-prev.tick>=250||
           prev.scale!=s.scale||std::hypot(s.base.x-prev.base.x,s.base.y-prev.base.y)>s.scale*1.5f)
            return {};
        const double angle=std::remainder(double(s.yaw)-prev.yaw,6.283185307179586);
        if(angle==0)return {true};
        // OpenXR axes are right/up/back. Counter-rotate only the horizontal
        // head offset in tracking space. A level reference yaw commutes with
        // this rotation. The current head stays put while both hands and eyes
        // share the new pivot. Real steps and game translation remain intact.
        const double x=h.x-originX,z=h.z-originZ,c=std::cos(angle),sn=std::sin(angle);
        const double dx=x*(1-c)+sn*z,dz=z*(1-c)-sn*x;
        if(!std::isfinite(dx)||!std::isfinite(dz)){pause();return {};}
        originX+=dx;originZ+=dz;
        ref.position.x=float(originX);ref.position.z=float(originZ);
        return {true,float(angle),float(std::hypot(dx,dz)*100)};
    }
};
}
