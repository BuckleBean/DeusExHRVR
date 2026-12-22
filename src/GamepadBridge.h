#pragma once
#include "SharedPair.h"
namespace GamepadBridge {
void NoteDialogue(bool active);
void EnableInteractionVisual(bool enabled);
bool InteractionVisualHeld(uint64_t now);
// Interact is down, from either hand, whether or not the finger curl is enabled.
bool InteractionHeld(uint64_t now);
// The most recent Interact press came from the left grip.
bool LastInteractWasLeft();
bool CarriedBoxGripEnabled();
struct MovementAxes {
    int x,y;
    bool neutral()const{return x>-6000&&x<6000&&y>-6000&&y<6000;}
};
MovementAxes MovementStick(const Transport::Gamepad& pad);
// Opt-in observation only. The native input adapter must match output buffer,
// producer, accepted ring serial and action; this is NOT an admitted pickup.
struct PickupInputDelivery {
    uint64_t sequence{};uintptr_t output{};uint32_t index{};
    uint16_t buttons{};unsigned sources{}; // 1 left, 2 right, 4 unknown; bitwise
    bool success{},physicalInteract{};
};
void EnablePickupInputObservation(bool enabled);
PickupInputDelivery LastPickupInputDelivery(); // calling thread's most recent poll
// Development independent-reader input handoff. Default off through
// PocketSecretaryIndependentExperiment. No engine calls while its mailbox locks.
enum class PageInputStatus { Ended, Requested, Owned, Rejected };
enum class PageInputCommand { None, Previous, Next, Close, Cancel };
uint64_t RequestIndependentPageInput();
bool ReleaseIndependentPageInput(uint64_t token);
PageInputStatus IndependentPageInputStatus(uint64_t token);
PageInputCommand TakeIndependentPageCommand(uint64_t token);
bool IndependentPageCommandPending(uint64_t token);
uint64_t IndependentPageCommandQueuedAt();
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
