#pragma once
#include <cmath>
#include <cstdint>

// December 7 (Mark: "Exiting menus sometimes (if not always) changes the direction the player
// is facing"). MenuFacingLog showed that every game-menu exit during which the VR menu pointer
// had moved the mouse turned the player 11-174 degrees within two frames of resuming, and that no
// exit without pointer moves did. The game is paused while its menu is up, so the player cannot
// have turned on purpose: while the menu is up and for windowMs after, the look hook puts the
// aiming yaw back to the last one seen in play. A snap turn ends the hold at once.
// [VR] MenuTurnGuard=0 turns this off.
namespace MenuTurnGuard {
struct Guard {
    const void* owner{};const void* instance{};
    float yaw{};bool haveYaw{},holding{};
    uint64_t lastMenu{};
    unsigned corrections{},menuCalls{},viewFrames{},positionFrames{};
    // A look-hook call while the game menu is up. Returns true when yaw was changed.
    bool Menu(const void* self,const void* player,uint64_t now,float& yawInOut) {
        ++menuCalls;
        if(!haveYaw||self!=owner||player!=instance)return false;
        holding=true;lastMenu=now;
        return Restore(yawInOut);
    }
    // A look-hook call in play, already checked to be the player's own look.
    bool Play(const void* self,const void* player,uint64_t now,unsigned windowMs,float& yawInOut) {
        if(holding&&self==owner&&player==instance&&now>=lastMenu&&now-lastMenu<=windowMs)return Restore(yawInOut);
        holding=false;
        if(std::isfinite(yawInOut)){owner=self;instance=player;yaw=yawInOut;haveYaw=true;}
        return false;
    }
    // For the camera: the yaw to build this frame's view from while the hold lasts. The game can
    // apply its turn after the look hook's last call in the first frame back, so without this that
    // frame is drawn turned and the next one snaps back (Mark, December 7: "the view visibly snaps").
    bool Holding(const void* player,uint64_t now,unsigned windowMs,float& yawOut) const {
        if(!holding||!haveYaw||player!=instance||now<lastMenu||now-lastMenu>windowMs||!std::isfinite(yaw))return false;
        yawOut=yaw;return true;
    }
    // The player turned on purpose (snap turn): keep the new yaw.
    void Release(const void* self,const void* player,float newYaw) {
        holding=false;
        if(std::isfinite(newYaw)){owner=self;instance=player;yaw=newYaw;haveYaw=true;}
    }
    void Forget(){const unsigned c=corrections,m=menuCalls,v=viewFrames,p=positionFrames;*this={};corrections=c;menuCalls=m;viewFrames=v;positionFrames=p;}
private:
    bool Restore(float& yawInOut) {
        if(!std::isfinite(yaw)||yawInOut==yaw)return false;
        yawInOut=yaw;++corrections;return true;
    }
};
}
