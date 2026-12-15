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
constexpr uint64_t PulseMs=120;
struct Position {
    Vector local{};
    bool valid{};
    bool beside(bool right)const{
        const float side=right?local.x:-local.x;
        // Grip origin, not the fingertips. Allow room for the headset and controller.
        return valid&&side>=.09f&&side<=.32f&&local.y>=-.20f&&local.y<=.19f&&
               local.z>=-.21f&&local.z<=.16f;
    }
};
inline Position Locate(const Transport::Tracking& t,bool right){
    const auto& grip=right?t.rightGrip:t.leftGrip;
    const auto q=t.head.orientation;
    const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    if(!grip.valid||!t.valid||!(norm>=.99f&&norm<=1.01f))return {};
    const auto p=grip.pose.position,h=t.head.position;
    const Vector v=CameraMath::Rotate(CameraMath::Inverse(q),{p.x-h.x,p.y-h.y,p.z-h.z});
    return {v,std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)};
}

struct Router {
    WORD ready{},captured{},direction{},pressed{},candidate{};
    uint64_t until{};
    uint16_t practiceRight{},practiceLeft{};
    const char* result{};
    void block(){direction=candidate=0;until=0;}
    void interrupt(){block();ready=pressed=0;result=nullptr;} // keep claimed presses swallowed
    void filter(XINPUT_GAMEPAD& vr,const Transport::Tracking& t,unsigned flags,uint64_t now,
                bool available,const char* blocked){
        candidate=pressed=0;result=nullptr;
        if(!available){interrupt();return;}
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
            block();
            if(pressed)result=blocked;
            return;
        }
        if(!pressed)return;
        const WORD enabled=((flags&PlayerPages::bit(PlayerPages::AugRight))?Right:0)|
                           ((flags&PlayerPages::bit(PlayerPages::AugLeft))?Left:0);
        const WORD wanted=pressed&enabled;
        if(!wanted){result="side-off";return;}
        if((wanted&Right)&&Locate(t,true).beside(true))candidate|=Right;
        if((wanted&Left)&&Locate(t,false).beside(false))candidate|=Left;
        if(!candidate){result="outside-or-invalid";return;}
        // Hide the grip before contextual Interact, hold/tap timers and remapping.
        captured|=candidate;
        vr.wButtons&=~captured;
        if(candidate==Both||now<until){result=candidate==Both?"both":"debounce";candidate=0;}
    }
    // After merging the physical pad and remapped controls, manual input wins.
    void finish(XINPUT_GAMEPAD& pad,uint64_t now,unsigned flags,bool suppressed){
        if(suppressed||(pad.wButtons&Manual)){
            if(candidate)result=suppressed?"menu-release":"manual";
            block();return;
        }
        if(candidate){
            bool right=candidate==Right;
            candidate=0;
            until=now+PulseMs;
            if(flags&PlayerPages::bit(PlayerPages::AugPractice)){
                ++(right?practiceRight:practiceLeft);
                result="practice";direction=0;
            }else{
                direction=right?XINPUT_GAMEPAD_DPAD_DOWN:XINPUT_GAMEPAD_DPAD_UP;
                result=right?"smart-vision":"cloak";
            }
        }
        if(now>=until)direction=0;
        pad.wButtons|=direction;
    }
};
}
