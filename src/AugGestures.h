#pragma once
#include "CameraMath.h"
#include <algorithm>
#include <cmath>
#include <Xinput.h>

// Physical controller positions relative to the headset, in metres. Keep the
// recognizer on the XR clock so a slow game poll cannot skip the turnaround.
namespace AugGestures {
using Transport::Vector;
using Transport::AugTap;
constexpr uint64_t Ms=1000000, MaxGap=80, Pulse=100;
constexpr unsigned Manual=XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|
    XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT|XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK;
inline Vector Difference(Vector a,Vector b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline float Distance(Vector a,Vector b){
    auto d=Difference(a,b);
    return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
}
inline bool Finite(Vector p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
struct Position {
    Vector world,local;
    bool nearHead()const{
        return std::abs(local.x)<.25f&&std::abs(local.y)<.15f&&local.z>-.16f&&local.z<.10f;
    }
};

class Hand {
    uint64_t previous{},outside{},arrival{},startTick{};
    Vector last{};
    Position start{},atTemple{};
    // Reject an isolated jump into the zone, even at low tracking rates.
    struct Step {uint64_t time;float distance;};
    Step steps[40]{};
    unsigned next{};
    bool continuous(uint64_t time)const{
        float sum=0,largest=0;
        for(auto step:steps)if(time-step.time<250*Ms){
            sum+=step.distance;largest=std::max(largest,step.distance);
        }
        return sum-largest>=.035f;
    }
public:
    void reset(){if(previous)*this={};}
    uint64_t sample(uint64_t time,uint64_t tick,Position p,float side){
        if(previous){
            const auto dt=time-previous;
            const float distance=Distance(p.world,last);
            const float limit=std::clamp(.015f+6.f*float(dt)*1.e-9f,.17f,.32f);
            if(distance>limit){reset();return 0;}
            steps[next]={time,distance};
            next=(next+1)%40;
        }
        previous=time;last=p.world;
        const float x=p.local.x*side,y=p.local.y,z=p.local.z;
        if(z>.075f||y>.13f){reset();return 0;}
        if(!arrival&&(x>=.30f||y<-.16f||z<-.205f)){
            outside=time;startTick=tick;start=p;
            return 0;
        }
        if(!outside)return 0;
        if(!arrival){
            if(time-outside>580*Ms){reset();return 0;}
            if(x>=.115f&&x<=.22f&&y>=-.09f&&y<=.11f&&z>=-.13f&&z<=.065f){
                const float travel=Distance(p.world,start.world);
                if(time-outside>=35*Ms&&travel>=.065f&&
                   travel>=.55f*Distance(p.local,start.local)&&continuous(time)){
                    arrival=time;atTemple=p;
                }
            }
            return 0;
        }
        if(x<.085f||time-arrival>360*Ms){reset();return 0;}
        if((x>.248f||y<-.108f||z<-.16f)&&Distance(p.world,atTemple.world)>.045f&&
           Distance(p.local,atTemple.local)>.05f)return startTick;
        return 0;
    }
};

class Recognizer {
    Hand right,left;
    uint64_t lastTime{},lastTick{},coolUntil{};
    unsigned settings{};
    AugTap tap{};
    void cancel(){right.reset();left.reset();tap={};}
public:
    AugTap update(const Transport::Tracking& t,unsigned flags,bool allowed,bool rightTracked,bool leftTracked){
        flags&=PlayerPages::gestures;
        const uint64_t time=t.displayTime;
        const auto q=t.head.orientation;
        const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        if(!allowed||!(flags&PlayerPages::temples)||!time||!t.tick||!t.valid||!t.gamepad.valid||
           (t.controllerButtons&2u)||(t.gamepad.buttons&Manual)||!Finite(t.head.position)||
           !(norm>=.99f&&norm<=1.01f)){
            cancel();return {};
        }
        if(flags!=settings||time<lastTime||time-lastTime>MaxGap*Ms||t.tick<lastTick||t.tick-lastTick>MaxGap){
            cancel();
            if(time<lastTime)coolUntil=0;
            settings=flags;
        }
        auto pose=[&](const Transport::GripPose& grip){
            const auto p=grip.pose.position;
            return Position{p,CameraMath::Rotate(CameraMath::Inverse(q),Difference(p,t.head.position))};
        };
        const auto r=pose(t.rightGrip),l=pose(t.leftGrip);
        const bool rv=t.rightGrip.valid&&Finite(r.local),lv=t.leftGrip.valid&&Finite(l.local);
        // Even a disabled side can be the other hand holding the headset.
        if(rv&&lv&&r.nearHead()&&l.nearHead()){cancel();return {};}
        rightTracked=rightTracked&&rv&&(flags&PlayerPages::bit(PlayerPages::AugRight));
        leftTracked=leftTracked&&lv&&(flags&PlayerPages::bit(PlayerPages::AugLeft));
        if(!rightTracked)right.reset();
        if(!leftTracked)left.reset();
        if(tap.finished&&(t.tick-tap.finished>=Pulse||
           !(tap.option==PlayerPages::AugRight?rightTracked:leftTracked)))tap={};
        if(time==lastTime)return tap;
        lastTime=time;lastTick=t.tick;
        if(time<coolUntil)return tap;
        const auto a=rightTracked?right.sample(time,t.tick,r,1.f):0;
        const auto b=leftTracked?left.sample(time,t.tick,l,-1.f):0;
        if(a||b){
            cancel();coolUntil=time+650*Ms;
            if(!a||!b)tap={a?a:b,t.tick,a?PlayerPages::AugRight:PlayerPages::AugLeft,settings};
        }
        return tap;
    }
};

// The game can veto an entire approach, including the unexpired part of
// a press. Never replay a gesture on returning to gameplay or releasing a button.
struct Delivery {
    uint64_t since{},lastPoll{},lastPractice{};
    uint16_t practiceRight{},practiceLeft{};
    void block(){since=0;}
    WORD poll(AugTap tap,uint64_t now,unsigned flags,bool eligible){
        if(!eligible||!(flags&PlayerPages::temples)){block();return 0;}
        if(!since||now<lastPoll||now-lastPoll>MaxGap)since=now;
        lastPoll=now;
        if(!tap.finished||tap.started<=since||tap.started>=tap.finished||now<tap.finished||
           now-tap.finished>=Pulse||tap.settings!=(flags&PlayerPages::gestures)||
           (tap.option!=PlayerPages::AugRight&&tap.option!=PlayerPages::AugLeft)||
           !(flags&PlayerPages::bit(tap.option)))return 0;
        const bool right=tap.option==PlayerPages::AugRight;
        if(flags&PlayerPages::bit(PlayerPages::AugPractice)){
            if(lastPractice!=tap.finished){
                lastPractice=tap.finished;
                ++(right?practiceRight:practiceLeft);
            }
            return 0;
        }
        return right?XINPUT_GAMEPAD_DPAD_DOWN:XINPUT_GAMEPAD_DPAD_UP;
    }
};
}
