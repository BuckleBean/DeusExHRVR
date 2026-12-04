#pragma once
#include "SharedPair.h"
namespace GamepadBridge {
void EnableInteractionVisual(bool enabled);
bool InteractionVisualHeld(uint64_t now);
// Interact is down, from either hand, whether or not the finger curl is enabled.
bool InteractionHeld(uint64_t now);
// The most recent Interact press came from the left grip.
bool LastInteractWasLeft();
void SetChannel(Transport::Header* header);
void OnPresent(bool capture);
void MenuTick(unsigned screenReasons);
// Read only, for the shove log (HandPunchLog): the left stick the game was last given, the
// headset's left stick, and the gates that zero the pad. valid=false if the lock was busy.
struct StickState {
    bool valid{},enabled{},connected{},fresh{},headsetValid{},menuBlocked{},calibrationBlocked{},swapped{};
    int16_t sentX{},sentY{},headsetX{},headsetY{};unsigned long long polls{};
};
StickState LastStick();
}
