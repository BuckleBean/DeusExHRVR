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
// Companion side: whether the pointer is on the menu and the trigger click, with the same gates as
// the settings menu: a trigger held on entry does not click, and a press made here is kept from the
// game until it is released.
struct State {
    bool pointer{},down{},captured{},armed{},releaseGate{};
    void Update(bool active,bool ray,float trigger) {
        pointer=down=false;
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
    // The trigger is the pointer's click on this menu; keep it from the game.
    void Filter(Transport::Gamepad& pad,bool active) const {
        if(active||releaseGate||captured)pad.rightTrigger=0;
    }
};
}
