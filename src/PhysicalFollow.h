#pragma once
#include "HeadCenteredTurning.h"
#include <algorithm>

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
    bool blocked{},slide{},snapStart{},catching{};
    XY request{},measured{};
    float progress{};
    bool paced{},corner{},retreat{},overBound{};
    float elapsedMs{},gap{};
    bool continued{};float continuationMs{};
};
// All positions are in the unchanged horizontal tracking plane, in metres.
// Never replay a queue of steps. Only steer the current request toward a
// recent bend that still advances toward the headset.
struct Footpath {
    struct Point { XY h; double time; };
    Point history[48]{};
    XY route[18]{};
    unsigned first{},count{},begin{},size{};
    XY previous{};
    bool paced{},retreat{};
    void clear(){first=count=begin=size=0; paced=retreat=false;}
    XY at(unsigned i)const{return route[(begin+i)%18];}
    void sample(XY h,XY error,double now){
        const float gap=error.length();
        while(count&&now-history[first].time>.70){first=(first+1)%48;--count;}
        if(!count){previous=h;retreat=false;}
        const XY step=h-previous;previous=h;
        if(!count||now-history[(first+count-1)%48].time>=.016){
            if(count==48){first=(first+1)%48;--count;}
            history[(first+count)%48]={h,now};++count;
        }
        if(!size||(h-at(size-1)).length()>=(paced?.016f:.035f)){
            if(size==18){begin=(begin+1)%18;--size;}
            route[(begin+size)%18]=h;++size;
        }
        if(!paced&&gap>.145f&&(h-history[first].h).length()>.42f)paced=true;
        if(paced){
            XY recent=h,shortAgo=h;
            for(unsigned i=0;i<count;++i){
                const auto& p=history[(first+i)%48];
                if(now-p.time>=.18)recent=p.h;
                if(now-p.time>=.055)shortAgo=p.h;
            }
            const XY motion=h-shortAgo;
            if(gap<.008f||(now-history[first].time>=.18&&(h-recent).length()<.025f)){
                clear();return;
            }
            if(step.dot(error)<-.004f*gap||
               (motion.length()>.012f&&motion.dot(error)<-.4f*gap*motion.length())){
                clear();retreat=true;return;
            }
        }
        if(gap<.05f)size=0;
    }
    XY steer(XY anchor,XY dir,float gap,bool& corner){
        while(size>1){
            const XY next=at(0)-anchor;
            if(next.length()>=(paced?.015f:.065f)&&next.dot(dir)>0)break;
            begin=(begin+1)%18;--size;
        }
        if(size<2)return dir;
        const XY target=at(0)-anchor;
        const float len=target.length();
        if(len>=.23f||target.dot(dir)<=.10f*len)return dir;
        for(unsigned i=0;i<size;++i){
            const XY d=at(i)-anchor;
            if(d.dot(dir)>0&&d.dot(dir)<gap&&std::abs(d.x*dir.y-d.y*dir.x)>.012f){
                corner=true;return target*(1.f/len);
            }
        }
        return dir;
    }
};
// Only a confirmed physical step can start this short window. Observing
// additional travel never renews it. No velocity or actor position writes.
struct Continuation {
    XY command{};
    double started{};
    bool active{};
    void clear(){active=false;}
    void start(XY v,double now){command=v;started=now;active=true;}
    bool accepts(XY d,XY pending,double now,float dt){
        if(!active)return false;
        const float distance=d.length(),speed=command.length();
        if(!(now>=started&&now-started<=.035&&dt>=0&&dt<=.035f&&speed>0&&
             pending.dot(command)>0&&distance<=.012f+2.2f*dt&&
             distance<=.001f+speed*(.016f+dt))){
            clear();return false;
        }
        if(distance<=.00005f)return false;
        if(d.dot(command)<.8f*distance*speed||d.dot(pending)<=0){clear();return false;}
        return true;
    }
};
struct State {
    Continuation tail{};
    float playerZ{};
    Footpath path{};
    bool adaptive{};
    double precise{};
    uintptr_t actor{},manager{};
    uint64_t tick{},id{},sample{},waiting{};
    XY lastHead{},anchor{},player{},velocity{};
    float heading{},turn{},mapping{},scale{},applied{};
    bool level{},snapPending{},resumeWalk{},interrupted{};
    uint64_t retryAt{};
    uint64_t catchUntil{};
    float accumulated{};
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
    void cancelWalk(XY h){
        tail.clear();path.clear();
        anchor=h;waiting=catchUntil=0;accumulated=0;velocity={};snapPending=false;
    }
    void requestWalk(float yaw,const Transport::Pose& ref,Feedback& log){
        const XY error=lastHead-anchor;
        const float distance=error.length();
        velocity={};log.speed=0;log.catching=false;
        log.gap=distance;log.paced=adaptive&&path.paced;log.retreat=adaptive&&path.retreat;
        log.corner=false;
        if(log.retreat||!(distance>(log.paced?.008f:.145f))){waiting=catchUntil=0;accumulated=0;return;}
        if(!waiting)waiting=tick;
        if(tick-waiting>=220||(catchUntil&&tick>=catchUntil)){
            cancelWalk(lastHead);log.blocked=true;return;
        }
        mapping=yaw-2*std::atan2(ref.orientation.y,ref.orientation.w);
        log.catching=catchUntil!=0;
        log.speed=log.paced?std::fmin(2.1f,25.f*distance):std::fmin(1.6f,10.f*(distance-.14f));
        if(!adaptive)velocity=error.rotated(mapping)*(log.speed*scale/distance);
        else velocity=path.steer(anchor,error*(1.f/distance),distance,log.corner).rotated(mapping)*(log.speed*scale);
    }
    // Called after crediting the last movement and applying the headset pivot.
    // Realign via normal velocity only. Never relocate either the player or the eyes.
    void finishSnap(const HeadCenteredTurning::Sample& camera,const Transport::Pose& ref,Feedback& log){
        // A pause can discard the movement request, but the headset still uses
        // the shared render origin. Rebuild the gap only after pivot correction.
        const bool resume=resumeWalk;
        resumeWalk=false;
        if(!snapPending&&!resume)return;
        tail.clear();
        const bool snap=snapPending;
        path.clear();
        snapPending=false;
        if(!ready(camera.actor,camera.manager,camera.tick)||camera.scale!=scale||log.blocked)return;
        if(resume){
            const XY origin{ref.position.x,-ref.position.z};
            if(!std::isfinite(origin.length()))return;
            anchor=origin;
            waiting=catchUntil=0;accumulated=0;
            requestWalk(camera.yaw,ref,log);
            if(!snap)return;
        }
        const XY base{camera.base.x,camera.base.y};
        const XY offset=(base-player)*(1.f/scale);
        if(!std::isfinite(offset.length())||offset.length()>.15f)return;
        const float angle=camera.yaw-2*std::atan2(ref.orientation.y,ref.orientation.w);
        anchor=XY{ref.position.x,-ref.position.z}-offset.rotated(-angle);
        waiting=tick;accumulated=0;catchUntil=tick+750;log.snapStart=true;
        requestWalk(camera.yaw,ref,log);
    }
    void update(const HeadCenteredTurning::Sample& s,uint64_t poseId,uint64_t stamp,
                const Transport::Pose& head,Transport::Pose& ref,HeadCenteredTurning::Pivot& pivot,
                bool rotate,bool walk,Feedback& log,bool snapAlign=false,bool slides=false,bool recover=false,
                bool improve=false,double seconds=0,bool stabilize=false){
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
        const bool reset=!ready(s.actor,s.manager,s.tick)||scale!=s.scale||poseId<id||stamp<sample||
           (h-lastHead).length()>.25f||(p-player).length()>.25f*s.scale||
           (horizontal&&level&&std::abs(delta)>60*Deg);
        if(reset){
            pause();actor=s.actor;manager=s.manager;scale=s.scale;anchor=h;
        }else{
            // Multiple native reads are one request. Credit measured motion
            // only once, in the coordinate frame used to request it.
            log.calls=calls;log.issued=issued;
            const bool levelStep=std::abs(s.base.z-playerZ)<=.1f;
            const bool eligible=stabilize&&walk&&levelStep&&!snapPending&&!interrupted&&!retryAt&&!catchUntil&&
                seconds>0&&precise>0&&seconds>=precise&&seconds-precise<=.035&&
                std::abs(std::remainder(s.yaw-2*std::atan2(ref.orientation.y,ref.orientation.w)-mapping,Tau))<.01f;
            if(!eligible||issued)tail.clear();
            if(walk&&(issued||tail.active)){
                const XY d=(p-player)*(1.f/scale);
                const float distance=d.length();
                // A millisecond clock tick can span multiple camera updates.
                const float dt=improve&&precise>0&&seconds>=precise&&seconds-precise<.1?
                    float(seconds-precise):float(s.tick-tick)*.001f;
                log.elapsedMs=dt*1000;
                const float bound=.012f+2.2f*dt;
                log.overBound=distance>bound;
                const float speed=velocity.length();
                const float along=d.dot(velocity);
                log.request=velocity*(1.f/scale);log.measured=d;
                log.progress=speed>0?along/speed:0;
                const bool straight=along>.4f*distance*speed;
                // Sliding along an obstruction can be nearly perpendicular. Credit
                // the actual XY travel only on a plausible, forward-moving response.
                // The clock can repeat between updates, allow one extra tick.
                const float limit=.001f+(speed/scale)*(.016f+dt);
                const bool slide=slides&&!straight&&along>0&&distance<=limit;
                if(!issued){
                    log.continuationMs=float((seconds-tail.started)*1000);
                    const XY remaining=(h-anchor).rotated(mapping);
                    if(remaining.dot(velocity)<=0)tail.clear();
                    log.continued=tail.accepts(d,log.request,seconds,float(seconds-precise));
                }
                if((issued&&distance<=bound&&(straight||slide))||log.continued){
                    if(issued&&eligible&&straight&&distance>.00005f&&distance<=limit)
                        tail.start(log.request,seconds);
                    log.slide=issued&&slide;
                    const XY moved=d.rotated(-mapping);
                    anchor=anchor+moved;
                    pivot.originX+=moved.x;pivot.originZ-=moved.y;
                    ref.position.x=float(pivot.originX);ref.position.z=float(pivot.originZ);
                    log.travel=distance;
                    if(slides||catchUntil){
                        accumulated+=log.progress;
                        if(accumulated>=.001f){waiting=0;accumulated=0;}
                    }else if(distance>.0001f)waiting=0;
                }
            }
        }
        if(fresh){
            turn=(rotate||snapAlign)&&horizontal&&std::isfinite(residual)&&std::abs(residual)>.00001f?residual:0;
        }
        calls=issued=0;
        adaptive=improve;precise=seconds;
        if(!improve||!walk||snapPending||interrupted||retryAt||catchUntil)path.clear();
        else if(fresh)path.sample(h,h-anchor,seconds);
        tick=s.tick;id=poseId;sample=stamp;heading=yaw;level=horizontal;lastHead=h;player=p;playerZ=s.base.z;
        if(!recover){
            retryAt=0;interrupted=resumeWalk=false;
            if(!walk)cancelWalk(h);
            else requestWalk(s.yaw,ref,log);
        }else if(!walk){
            // Stick input and sprint take priority. Re-evaluate on release.
            cancelWalk(h);retryAt=0;interrupted=true;resumeWalk=false;
        }else if(reset||interrupted||retryAt){
            // Back off after collision. Never accumulate blocked velocity or
            // reverse it when the player physically steps back during the wait.
            if(tick<retryAt&&!snapPending){velocity={};resumeWalk=false;return;}
            retryAt=0;interrupted=false;resumeWalk=true;
        }else{
            requestWalk(s.yaw,ref,log);
            if(log.blocked)retryAt=tick+350;
        }
        if(!(velocity.length()>0)||velocity.dot(tail.command)<=0)tail.clear();
    }
    void confirmed(float step){applied+=step;}
};
}
