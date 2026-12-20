#pragma once
#include "SettingsMenu.h"
#include <cmath>

// The controller pointer on the in-game menu (inventory, map, objectives; CurrentScreenReasons bit 32).
// Ported from the October 21 experiment (pr-repo feature/inventory-pointer, e672be4), which Mark rolled
// back mainly because RB tab switching fought the pointer; that was the game's mouse mode staying on
// while the pointer kept sending mouse moves, which NativeMenuPointer::CursorState removes (December 7).
// The in-game menu is drawn in 3D on the HUD plane (CameraMath::HudClipTransform, full size while the
// menu is open: 3.2 x 1.8 m, 2 m ahead of the rendered head), so the companion hit-tests that plane
// instead of the virtual screen. [VR] GameMenuPointer=0 turns it off (game side).
namespace GameMenuPointer {
// MenuState::pointerEligible bits (game -> companion).
inline constexpr uint32_t FlatScreen=1,InGameMenu=2;
// Exactly the in-game menu: not with a reader, the weapon wheel or any flat-screen reason.
inline bool Eligible(unsigned reasons){return reasons==32u;}
inline Transport::Pose Plane(Transport::Pose head) {
    auto forward=SettingsMenu::Rotate(head.orientation,{0,0,-2});
    head.position.x+=forward.x;head.position.y+=forward.y;head.position.z+=forward.z;
    return head;
}
// The right stick's up/down scrolls on the in-game menu as mouse-wheel notches (December 7, Mark:
// "right analog stick up = scroll up and down = scroll down? Same with the map zoom"). The game adds
// raw wheel input to its own total and takes it as mouse use (DXHRDC.exe 0x4B2E72); a SendInput wheel
// notch arrives as raw input (offline test, December 7). Which screens act on the wheel is not
// verified. The vertical push is kept from the game. [VR] StickScroll=0 turns it off (game side).
struct StickScroll {
    uint64_t next{};bool held{};
    // Returns +1 (wheel up) / -1 (wheel down) / 0, and clears the stick's vertical part when it scrolls.
    int Step(short& rx,short& ry,uint64_t now) {
        const float x=rx/32767.f,y=ry/32767.f,m=std::sqrt(x*x+y*y);
        if(m<.5f||std::abs(y)<m*.7f){held=false;return 0;}
        ry=0;rx=0;
        if(held&&now<next)return 0;
        next=now+(held?(m>.9f?90u:160u):350u);held=true;
        return y>0?1:-1;
    }
};
// Companion side: whether the pointer is on the menu and the trigger click, with the same gates as
// the settings menu: a trigger held on entry does not click, and a press made here is kept from the
// game until it is released.
struct State {
    bool pointer{},down{},captured{},armed{},releaseGate{};
    bool deviceReady{},nativeTrigger{};
    void Update(bool active,bool ray,float trigger,bool device=false,bool usePad=false) {
        pointer=down=false;
        // Decide once per pull. A held zoom cannot wake the mouse, and a
        // click dragged off the device cannot turn into zoom or gameplay fire.
        if(!active||!device||trigger<.05f){
            if(nativeTrigger&&trigger>=.05f)releaseGate=true;
            nativeTrigger=false;
            deviceReady=active&&device&&trigger<.05f;
        }else if(deviceReady&&trigger>.05f){
            deviceReady=false;
            nativeTrigger=usePad&&!releaseGate;
        }
        if(nativeTrigger){armed=captured=false;return;}
        if(!active||!ray) {
            if(captured||(active&&trigger>.05f))releaseGate=true;
            captured=armed=false;
            if(trigger<.05f)releaseGate=false;
            return;
        }
        if(trigger<.05f){armed=true;captured=false;releaseGate=false;}
        pointer=true;
        if(armed&&!releaseGate&&trigger>.05f){captured=true;releaseGate=true;}
        down=captured&&trigger>.5f;
        if(trigger>.05f)releaseGate=true;
    }
    // Only an explicitly controller-owned device press passes through.
    void Filter(Transport::Gamepad& pad,bool active) const {
        if(!nativeTrigger&&(active||releaseGate||captured))pad.rightTrigger=0;
    }
};
}
