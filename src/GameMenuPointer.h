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
// MenuState::pointerEligible bits (game -> companion). ButtonsInCharge: the game-side pointer has
// handed the menu to the controller (NativeMenuPointer::CursorState not engaged), so the right
// trigger belongs to the game (scrolling notes and e-mails, zooming the map).
inline constexpr uint32_t FlatScreen=1,InGameMenu=2,ButtonsInCharge=4;
// Exactly the in-game menu: not with a reader, the weapon wheel or any flat-screen reason.
inline bool Eligible(unsigned reasons){return reasons==32u;}
inline Transport::Pose Plane(Transport::Pose head) {
    auto forward=SettingsMenu::Rotate(head.orientation,{0,0,-2});
    head.position.x+=forward.x;head.position.y+=forward.y;head.position.z+=forward.z;
    return head;
}
// Companion side: whether the pointer is on the menu, and who owns each right-trigger press. A press
// that starts with the pointer on the menu and in use is the pointer's click, kept from the game until
// released (also past leaving the menu). Any other press goes to the game (December 7, Mark: "with
// the pointer inactive, a right click should scroll down"; the October port kept it from the game
// while the menu was open). A trigger already held when the menu opens goes to neither until released.
struct State {
    bool pointer{},down{},clicking{},entryGate{},toGame{},wasActive{};
    void Update(bool active,bool ray,float trigger,bool buttons) {
        const bool pressed=trigger>.05f;
        pointer=active&&ray;down=false;
        if(!pressed){clicking=entryGate=toGame=false;}
        if(!active){wasActive=false;return;}
        if(!wasActive){wasActive=true;if(pressed&&!clicking)entryGate=true;}
        if(pressed&&!clicking&&!entryGate&&!toGame){if(pointer&&!buttons)clicking=true;else toGame=true;}
        down=clicking&&pointer&&trigger>.5f;
    }
    bool Blocks() const {return clicking||entryGate;}
    void Filter(Transport::Gamepad& pad) const {if(Blocks())pad.rightTrigger=0;}
};
}
