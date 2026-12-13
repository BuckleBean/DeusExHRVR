#pragma once
#include "HeadCenteredTurning.h"

// Camera, look and velocity callbacks share this state under stateMutex.
// Tracking plane is (right, forward), in metres. Native XY is in game units.
namespace PhysicalFollow {
constexpr float Tau=6.28318530718f,Deg=Tau/360;
struct XY {
    float x{},y{};
    XY operator-(XY b)const{return {x-b.x,y-b.y};}
    XY operator+(XY b)const{return {x+b.x,y+b.y};}
    XY operator*(float k)const{return {x*k,y*k};}
    float length()const{return std::hypot(x,y);}
    float dot(XY b)const{return x*b.x+y*b.y;}
    XY rotated(float a)const{
        const float c=std::cos(a),s=std::sin(a);
        return {x*c-y*s,x*s+y*c};
    }
};
struct Feedback {
    float turned{},travel{},speed{};
    unsigned calls{},issued{};
    bool blocked{};
};
struct State {
    uintptr_t actor{},manager{};
    uint64_t tick{},id{},sample{},waiting{};
    XY lastHead{},anchor{},player{},velocity{};
    float heading{},turn{},mapping{},scale{},applied{};
    bool level{};
    unsigned calls{},issued{};
    void pause(){*this={};}
    bool ready(uintptr_t a,uintptr_t m,uint64_t now)const{
        return a&&a==actor&&m==manager&&now>=sample&&now-sample<100&&now>=tick&&now-tick<100;
    }
    float takeTurn(){
        const float step=turn;turn=0;return step;
    }
    // Remove only a verified native look change. A simultaneous stick turn
    // still goes through the normal pivot calculation.
    float settle(Transport::Pose& ref,HeadCenteredTurning::Pivot& pivot){
        const float step=applied;applied=0;
        if(step){
            const float half=std::atan2(ref.orientation.y,ref.orientation.w)+step*.5f;
            ref.orientation={0,std::sin(half),0,std::cos(half)};
            if(pivot.last.actor==actor)pivot.last.yaw+=step;
        }
        return step;
    }
    bool offer(float* v){
        ++calls;
        if(!std::isfinite(v[0])||!std::isfinite(v[1])||std::hypot(v[0],v[1])>1||
           !(velocity.length()>0))return false;
        v[0]=velocity.x;v[1]=velocity.y;++issued;return true;
    }
    void update(const HeadCenteredTurning::Sample& s,uint64_t poseId,uint64_t stamp,
                const Transport::Pose& head,Transport::Pose& ref,HeadCenteredTurning::Pivot& pivot,
                bool rotate,bool walk,Feedback& log,bool snapAlign=false){
        const XY h{head.position.x,-head.position.z},p{s.base.x,s.base.y};
        const auto f=CameraMath::Rotate(head.orientation,{0,0,-1});
        const float yaw=std::atan2(-f.x,-f.z);
        const bool horizontal=std::hypot(f.x,f.z)>.25f;
        if(!s.actor||!s.manager||!poseId||s.tick<stamp||s.tick-stamp>=100||
           !std::isfinite(h.length())||!std::isfinite(p.length())||!std::isfinite(yaw)||
           !std::isfinite(s.yaw)||!std::isfinite(s.scale)||s.scale<=0){pause();return;}
        // A pause invalidates input, not the actual headset-to-body relationship.
        // Compute the signed residual afresh, including the first pose after a pause.
        const float residual=std::remainder(yaw-2*std::atan2(ref.orientation.y,ref.orientation.w),Tau);
        const bool fresh=poseId!=id;
        const float delta=std::remainder(yaw-heading,Tau);
        if(!ready(s.actor,s.manager,s.tick)||scale!=s.scale||poseId<id||stamp<sample||
           (h-lastHead).length()>.25f||(p-player).length()>.25f*s.scale||
           (horizontal&&level&&std::abs(delta)>60*Deg)){
            pause();actor=s.actor;manager=s.manager;scale=s.scale;anchor=h;
        }else{
            // Multiple native reads are one request. Credit measured motion
            // only once, in the coordinate frame used to request it.
            log.calls=calls;log.issued=issued;
            if(issued&&walk){
                const XY d=(p-player)*(1.f/scale);
                const float distance=d.length();
                const float bound=.012f+2.2f*float(s.tick-tick)*.001f;
                if(distance<=bound&&d.dot(velocity)>.4f*distance*velocity.length()){
                    const XY moved=d.rotated(-mapping);
                    anchor=anchor+moved;
                    pivot.originX+=moved.x;pivot.originZ-=moved.y;
                    ref.position.x=float(pivot.originX);ref.position.z=float(pivot.originZ);
                    log.travel=distance;
                    if(distance>.0001f)waiting=0;
                }
            }
        }
        if(fresh){
            turn=(rotate||snapAlign)&&horizontal&&std::isfinite(residual)&&std::abs(residual)>.00001f?residual:0;
        }
        if(!walk){anchor=h;waiting=0;}
        const XY error=h-anchor;
        const float distance=error.length();
        velocity={};calls=issued=0;
        if(distance>.145f){
            if(!waiting)waiting=s.tick;
            if(s.tick-waiting>=220){
                anchor=h;waiting=0;log.blocked=true;
            }else{
                mapping=s.yaw-2*std::atan2(ref.orientation.y,ref.orientation.w);
                log.speed=std::fmin(1.6f,10.f*(distance-.14f));
                velocity=error.rotated(mapping)*(log.speed*scale/distance);
            }
        }else waiting=0;
        tick=s.tick;id=poseId;sample=stamp;heading=yaw;level=horizontal;lastHead=h;player=p;
    }
    void confirmed(float step){applied+=step;}
};
}
