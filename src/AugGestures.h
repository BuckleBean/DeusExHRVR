#pragma once
#include "CameraMath.h"
#include <cmath>
#include <Xinput.h>

// Decide at the same instant as the normal grip binding, on the game side.
// Claim only a fresh press. A grip already in use never changes jobs mid-hold.
namespace AugGestures {
using Transport::Vector;
constexpr WORD Right=XINPUT_GAMEPAD_RIGHT_SHOULDER,Left=XINPUT_GAMEPAD_LEFT_SHOULDER;
constexpr WORD Both=Right|Left;
constexpr WORD Manual=XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|
    XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT|XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK;
constexpr uint64_t PulseMs=120,TyphoonHoldMs=400,MaxGapMs=150;
constexpr WORD Vision=XINPUT_GAMEPAD_DPAD_DOWN,Cloak=XINPUT_GAMEPAD_DPAD_UP;
constexpr WORD Silent=XINPUT_GAMEPAD_DPAD_LEFT,Typhoon=XINPUT_GAMEPAD_DPAD_RIGHT;
struct Position {
    Vector local{},level{};
    bool valid{};
    bool beside(bool right)const{
        const float side=right?local.x:-local.x;
        // Grip origin, not the fingertips. Allow room for the headset and controller.
        return valid&&side>=.09f&&side<=.32f&&local.y>=-.20f&&local.y<=.19f&&
               local.z>=-.21f&&local.z<=.16f;
    }
    bool across(bool right)const{
        const float side=right?-level.x:level.x;
        return valid&&side>=.09f&&side<=.34f&&level.y>=-.38f&&level.y<=-.11f&&
               level.z>=-.22f&&level.z<=.16f;
    }
};
inline Position Locate(const Transport::Tracking& t,bool right){
    const auto& grip=right?t.rightGrip:t.leftGrip;
    const auto q=t.head.orientation;
    const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    if(!grip.valid||!t.valid||!(norm>=.99f&&norm<=1.01f))return {};
    const auto p=grip.pose.position,h=t.head.position;
    const Vector delta{p.x-h.x,p.y-h.y,p.z-h.z};
    const Vector v=CameraMath::Rotate(CameraMath::Inverse(q),delta);
    // Shoulders follow heading, but don't tip up or down with the headset.
    const auto f=CameraMath::Rotate(q,{0,0,-1});
    const float length=std::sqrt(f.x*f.x+f.z*f.z);
    Vector level{};
    if(length>.35f)level={(-f.z*delta.x+f.x*delta.z)/length,delta.y,
                         -(f.x*delta.x+f.z*delta.z)/length};
    return {v,level,std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)};
}
inline unsigned Location(const Position& pos,bool right){
    using namespace PlayerPages;
    if(pos.beside(right))return right?AugRight:AugLeft;
    if(pos.across(right))return right?AugTyphoon:AugSilent;
    return Count;
}
inline WORD Match(unsigned location,unsigned flags){
    constexpr WORD buttons[]={0,Vision,Cloak,Silent,Typhoon};
    return buttons[unsigned(PlayerPages::assigned(flags,location))];
}

struct Router {
    WORD ready{},captured{},direction{},pressed{},candidate{};
    unsigned holdLocation{};
    bool commandRight{};
    uint64_t until{},holdStart{},lastSample{};
    Transport::AugFeedback feedback{};
    const char* result{};
    void block(){direction=candidate=0;until=holdStart=lastSample=0;}
    void interrupt(){block();ready=pressed=0;result=nullptr;feedback={};} // keep claimed presses swallowed
    void filter(XINPUT_GAMEPAD& vr,const Transport::Tracking& t,unsigned flags,uint64_t now,
                bool available,const char* blocked){
        candidate=pressed=0;result=nullptr;
        if(!available){
            const bool holding=holdStart!=0;
            interrupt();
            if(holding)result="hold-interrupted";
            return;
        }
        // The companion may blank the mapped gamepad during a menu or chord.
        // The analog grip values survive that suppression. Rearm below 35%.
        WORD held=WORD(t.gamepad.buttons&Both);
        if(Transport::RightGrip(t.reserved)>.35f)held|=Right;
        if(Transport::LeftGrip(t.reserved)>.35f)held|=Left;
        captured&=held;
        const WORD down=vr.wButtons&Both;
        pressed=down&ready;
        ready=WORD((ready|(~held&Both))&~(t.gamepad.buttons&Both));
        vr.wButtons&=~captured;
        if(blocked){
            if(pressed||holdStart)result=blocked;
            block();
            return;
        }
        if(!pressed&&!holdStart)return;
        const unsigned r=((pressed&Right)||(holdStart&&commandRight))?Location(Locate(t,true),true):PlayerPages::Count;
        const unsigned l=((pressed&Left)||(holdStart&&!commandRight))?Location(Locate(t,false),false):PlayerPages::Count;
        const WORD right=Match(r,flags),left=Match(l,flags);
        // Claim a matching grip before normal bindings see it, even for an aborted hold.
        if(right&&(pressed&Right))captured|=Right;
        if(left&&(pressed&Left))captured|=Left;
        vr.wButtons&=~captured;
        if(holdStart){
            // A hold cannot transfer to another hand or a second Typhoon location.
            const bool conflict=commandRight?left!=0:right!=0;
            if(conflict||!(down&(commandRight?Right:Left))||(commandRight?r:l)!=holdLocation||
               (commandRight?right:left)!=Typhoon||t.tick<lastSample||t.tick-lastSample>=MaxGapMs){
                result=conflict?"both":"hold-cancelled";block();return;
            }
            lastSample=t.tick;
            if(t.tick-holdStart<TyphoonHoldMs)return;
            // A frozen runtime estimate alone cannot complete a deliberate hold.
            const unsigned tracked=Transport::HeadTracked|(commandRight?Transport::RightTracked:Transport::LeftTracked);
            if((t.reserved&tracked)!=tracked){result="hold-untracked";block();return;}
            holdStart=lastSample=0;candidate=Typhoon;
            return;
        }
        if(!left&&!right){result="outside-disabled-or-invalid";return;}
        if((right&&left)||now<until){result=(right&&left)?"both":"debounce";return;}
        commandRight=right!=0;
        if(right==Typhoon||left==Typhoon){
            holdLocation=commandRight?r:l;
            holdStart=lastSample=t.tick;result="typhoon-hold";return;
        }
        candidate=right?right:left;
    }
    // After merging the physical pad and remapped controls, manual input wins.
    void finish(XINPUT_GAMEPAD& pad,uint64_t now,unsigned flags,bool suppressed){
        if(suppressed||(pad.wButtons&Manual)){
            if(candidate||holdStart)result=suppressed?"menu-release":"manual";
            block();return;
        }
        if(candidate){
            until=now+PulseMs;
            direction=candidate;
            result=direction==Vision?"smart-vision":direction==Cloak?"cloak":direction==Silent?"move-silently":"typhoon";
            // Confirm the command once, after manual input and hold checks.
            if(flags&PlayerPages::bit(PlayerPages::AugVibration)){
                (commandRight?feedback.right:feedback.left)=now;
            }
            candidate=0;
        }
        if(now>=until)direction=0;
        pad.wButtons|=direction;
    }
};
}
