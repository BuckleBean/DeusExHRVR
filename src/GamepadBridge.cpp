#include "GamepadBridge.h"
#include "SearchMenuInput.h"
#include "HandWheel.h"
#include "AugGestures.h"
#include "AugView.h"
#include "PhysicalCrouch.h"
#include "LadderTrace.h"
#include "LogState.h"
#include "SessionTrace.h"
#include "RoomscaleTrace.h"
#include "LadderGrip.h"
#include "OwnedKeyState.h"
#include "PocketSecretary/InputControl.h"
#include "LeftCarry.h"
#include "DirectionConfig.h"
#include "EngineCamera.h"
#include "SettingsPersistence.h"
#include "SettingsMenu.h"
#include "NativeMenuPointer.h"
#include "GameMenuPointer.h"
#include "DeviceScreen.h"
#include "DeviceSurface.h"
#include "KeypadTouch.h"
#include "ShopPanel.h"
#include "DeviceTrace.h"
#include "ThrowAim.h"
#include "HandHitSound.h"
#include "ObjectHitSound.h"
#include <Xinput.h>
#include <mutex>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <algorithm>
#include <cstdlib>
namespace GamepadBridge {
namespace {
std::mutex guard;
std::atomic<bool> interactionVisualEnabled{};
std::atomic<uint64_t> interactionVisualPress{};
std::atomic<uint64_t> interactionPress{};
// `visual` drives the right hand's finger curl; a left-hand Interact must not curl it.
void PublishInteraction(bool down,uint64_t now,bool visual=true){
    interactionPress.store(down?now:0,std::memory_order_relaxed);
    if(interactionVisualEnabled.load(std::memory_order_relaxed))interactionVisualPress.store(down&&visual?now:0,std::memory_order_relaxed);
}
bool carryGripDrop=true;
std::atomic<bool> carriedBoxGrip{true};
LeftCarry::TriggerSwap carryTriggers;
std::atomic<bool> lastInteractLeft{};bool interactPrevious{};
std::atomic<bool> pickupInputObservation{};
std::atomic<uint64_t> pickupObservationRevision{};
thread_local PickupInputDelivery pickupDelivery;
thread_local uint64_t pickupDeliveryRevision{};
thread_local uint64_t pickupPollSequence{};
unsigned pickupMappedSources{};
unsigned ButtonHand(size_t i){return i==2||i==3||i==4||i==6?1u:2u;}
void RecordPickupDelivery(DWORD index,XINPUT_STATE* state,DWORD result,unsigned sources,bool physical){
    if(!pickupInputObservation.load(std::memory_order_relaxed))return;
    pickupDeliveryRevision=pickupObservationRevision.load();
    pickupDelivery={};
    if(pickupPollSequence==UINT64_MAX)return;
    pickupDelivery.sequence=++pickupPollSequence;pickupDelivery.output=reinterpret_cast<uintptr_t>(state);
    pickupDelivery.index=index;pickupDelivery.success=state&&result==ERROR_SUCCESS;
    if(pickupDelivery.success){
        pickupDelivery.buttons=state->Gamepad.wButtons;
        if(state->Gamepad.wButtons&XINPUT_GAMEPAD_X){pickupDelivery.sources=sources;pickupDelivery.physicalInteract=physical;}
    }
}
// Choose once on the physical down edge. Starting a carry cannot turn a held
// pickup into a drop, and ending it cannot fire the grip's normal tap binding.
struct GripState {
    enum Role { Binding,Prompt,Drop,Ladder,Weapon,Screen,Wait };
    Role role=Binding;
    bool down{};
    bool interacting()const{return role==Prompt||role==Drop||role==Ladder;}
    void cancel(){
        if(role==Weapon)EngineCamera::SetLeftHandOnWeapon(false);
        if(role!=Binding&&role!=Screen)role=Wait;
    }
    void screen(XINPUT_GAMEPAD& pad,WORD bit,bool carrying){
        cancel();
        const bool on=(pad.wButtons&bit)!=0;
        if(!on)role=Binding;
        else if(role==Wait||(role==Binding&&down&&carrying)){
            role=Wait;
            pad.wButtons&=~bit;
        }else role=Screen;
        down=on;
    }
    bool step(bool left,bool on,bool wheel,EngineCamera::CarryState carry,bool ladderAllowed){
        const bool fresh=on&&!down;
        const bool carrying=carryGripDrop&&carry.active&&carry.left==left;
        // A held menu selection must not become a fresh gameplay X on return.
        if(role==Screen)role=carrying?Wait:Binding;
        down=on;
        if(!on){
            const bool consumed=role!=Binding;
            if(role==Weapon)EngineCamera::SetLeftHandOnWeapon(false);
            role=Binding;
            return consumed;
        }
        if((role==Weapon&&EngineCamera::TwoHandSprintBlocked())||(role==Drop&&wheel))cancel();
        if(fresh&&!wheel){
            if(carrying)role=Drop;
            else if(left&&EngineCamera::LeftHandOwnsPrompt())role=Prompt;
            else if(left!=EngineCamera::LeftHanded()&&!EngineCamera::TwoHandSprintBlocked()){
                if(!carry.active&&EngineCamera::LeftHandNearWeapon()){
                    role=Weapon;
                    EngineCamera::SetLeftHandOnWeapon(true);
                }else if(left&&ladderAllowed&&!carry.active&&
                         EngineCamera::InteractionAim()==DirectionConfig::Interaction::Both&&
                         LadderGrip::gate.available(GetTickCount64()))role=Ladder;
            }
        }
        return role!=Binding;
    }
};
GripState leftGrip,rightGrip;
// If a poll was forced neutral, resuming the same squeeze would send another
// X edge. Also cover the original pickup made with a plain RightGrip=X binding.
void InterruptCarryGrip(){
    if(!leftGrip.down&&!rightGrip.down)return;
    const auto carry=EngineCamera::CurrentCarry();
    auto interrupt=[&](GripState& grip,bool left){
        if(grip.role==GripState::Drop||(grip.down&&carryGripDrop&&carry.active&&carry.left==left)){
            grip.cancel();
            grip.role=GripState::Wait;
        }
    };
    interrupt(leftGrip,true);
    interrupt(rightGrip,false);
}
Transport::Header* channel{};
Transport::Tracking latest{};
AugGestures::Router augDelivery;
bool developerEnabled{};uint32_t developerStartup{},developerConfigured{};
using GetState=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
using SetState=DWORD(WINAPI*)(DWORD,XINPUT_VIBRATION*);
GetState originalGet{};SetState originalSet{};
bool enabled{},configured{},installed{},connected{};
DWORD packet{};XINPUT_GAMEPAD previous{};
uint64_t polls{},changes{},retryTick{};
bool calibrationInputBlocked{},menuBlocked{};
std::atomic<bool> independentInputEnabled{};
SecretaryExperiment::InputControl independentInput;
bool independentExclusive{},independentScopeWait{},independentCalibrationWait{};
SettingsMenu::InputGate menuGate;
wchar_t configPath[MAX_PATH]{};
PlayerPages::Values playerPages{};
ImagePresets::Options imageNext{},imagePending{};
uint32_t imageSequence{};
// Host request numbers restart with each mapping. Writer tickets belong to
// the game process and outlive both a detached channel and an in-flight job.
uint64_t nextSaveTicket{},pendingSaveTicket{};
int imageBrightness{},imageContrast{}; // [VR] Brightness and Contrast

void InputLog(const char* format,...) {
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-input.log","a"))return;
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    fputc('\n',f);fclose(f);
}

// ---- Local patch: configurable button layout ([Buttons] in DeusExHRVR.ini) ----
// Targets: low 16 bits are XInput button bits; these flags select analog triggers.
constexpr uint32_t TargetLT=1u<<16, TargetRT=1u<<17;
// QuickSave presses the game's fixed quicksave key, F5, which has no gamepad
// binding. The key is held while the target is, and only while the game is in front.
constexpr uint32_t TargetQuickSave=1u<<18;
constexpr uint32_t TargetHandCalibrate=1u<<19;
bool quickSaveWanted{};OwnedKeyState::Key quickSaveKey;uint64_t quickSaveSyncAt{};
struct ButtonSource {const wchar_t* key;uint16_t bit;};
// "bit" is what the stock mapper emits for that physical control.
constexpr ButtonSource buttonSources[]={
    {L"RightA",XINPUT_GAMEPAD_A},{L"RightB",XINPUT_GAMEPAD_Y},
    {L"LeftX",XINPUT_GAMEPAD_X},{L"LeftY",XINPUT_GAMEPAD_B},
    {L"LeftGrip",XINPUT_GAMEPAD_LEFT_SHOULDER},{L"RightGrip",XINPUT_GAMEPAD_RIGHT_SHOULDER},
    {L"LeftStickClick",XINPUT_GAMEPAD_LEFT_THUMB},{L"RightStickClick",XINPUT_GAMEPAD_RIGHT_THUMB},
};
constexpr size_t buttonCount=sizeof(buttonSources)/sizeof(buttonSources[0]);
uint32_t buttonTarget[buttonCount]{};
// Optional hold-to-activate per input (<Key>HoldMs): the output starts only after
// the input has been held that long, so accidental taps send nothing.
int buttonHoldMs[buttonCount]{};uint64_t buttonDownAt[buttonCount]{};bool buttonWasDown[buttonCount]{};
// With a hold delay, <Key>Tap sends another button when the input is released
// before the delay (e.g. tap = jump, hold = grenade). Sent as a 120 ms pulse.
uint32_t buttonTapTarget[buttonCount]{};uint64_t buttonTapUntil[buttonCount]{};
// Grenade landing marker: an input whose quick press throws (tap target RB, or
// RB itself) and whose hold does nothing else becomes hold-to-aim: held past
// its hold delay it shows the marker, and any release throws (one RB pulse).
ThrowAim::HoldThrow throwHold[buttonCount]{};
// A press that starts while a thrown remote device waits for its detonate input
// sends RB from its first moment until release, with no hold delay (the game's
// own "hold RB" already needs about a second), whatever the layout's tap/hold
// targets. Decided once per press, so detonating while still holding never
// turns the rest of that press into a throw.
bool plainPress[buttonCount]{};
bool ThrowInput(size_t i) {
    constexpr uint32_t rb=XINPUT_GAMEPAD_RIGHT_SHOULDER;
    return EngineCamera::ThrowMarkerEnabled() && (buttonTapTarget[i]==rb||buttonTarget[i]==rb) &&
           (buttonTarget[i]==0||buttonTarget[i]==rb);
}
void ResetThrowHold(){for(auto& h:throwHold)h.Reset();EngineCamera::SetThrowAiming(false);}
uint32_t leftTriggerTarget=TargetLT,rightTriggerTarget=TargetRT;
// A carried object is thrown with the game's RT. While one hand carries, the triggers swap
// only if that puts RT on the carrying hand's own trigger: with the default layout a
// left-hand carry swaps; with LeftTrigger=RT and RightTrigger=LT (left-handed), a
// right-hand carry does.
bool CarrySwap(bool wheel,EngineCamera::CarryState carry) {
    if(wheel||!carry.active||!carry.handThrow)return false;
    if(carry.left)return leftTriggerTarget!=TargetRT&&rightTriggerTarget==TargetRT;
    return rightTriggerTarget!=TargetRT&&leftTriggerTarget==TargetRT;
}
bool remapActive{};
// [VR] SwapSticks=1 (default 0): the thumbsticks change roles (move with the right, turn
// with the left). Only the stick axes swap; the stick clicks keep their own bindings.
std::atomic<bool> swapSticks{}; // Also read on the camera thread for physical walking.
// [ScreenButtons]: layout for everything that is not gameplay (menus, readers,
// terminals, hacking, videos, game over, loading screens).
uint32_t screenTarget[buttonCount]{};uint32_t screenLeftTrigger=TargetLT,screenRightTrigger=TargetRT;
bool screenRemapActive{};
bool screenProfileFace{};
uint32_t ScreenTarget(size_t i){
    // Touch sends physical B as Y and Y as B for gameplay. Native Frame has
    // already matched the printed letters. Use the profile on this input sample.
    if(screenProfileFace&&(latest.reserved&Transport::FrameFaceButtons)&&(i==1||i==3))
        return buttonSources[i].bit;
    return screenTarget[i];
}
std::atomic<bool> inDialogue{};
bool menuWaitForRelease=true;
// Remember the physical VR source before either layout remaps it. Only that
// source waits for release, so another button can act on the very next poll.
struct MenuHandoff {
    uint32_t previousSources{},skip{},back{};
    bool interaction{},dialogue{},search{};
    int scroll{};
    void buttons(XINPUT_GAMEPAD& pad,unsigned reasons,bool gameplay,bool searching){
        constexpr unsigned accept=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_X;
        uint32_t down=pad.wButtons,selectSources=0,backSources=0;
        auto source=[&](uint32_t bit,uint32_t target){
            if(target&accept)selectSources|=bit;
            if(target&XINPUT_GAMEPAD_B)backSources|=bit;
        };
        for(size_t i=0;i<buttonCount;++i)
            source(buttonSources[i].bit,screenRemapActive?ScreenTarget(i):buttonSources[i].bit);
        if(pad.bLeftTrigger>127)down|=TargetLT;
        if(pad.bRightTrigger>127)down|=TargetRT;
        if(screenRemapActive){source(TargetLT,screenLeftTrigger);source(TargetRT,screenRightTrigger);}
        const bool entering=(reasons&1u)!=0;
        const bool talking=inDialogue.load();
        if(entering&&!interaction&&(dialogue||talking))
            skip=previousSources&selectSources;
        // Do not carry an opener into Take All or Back into a gameplay action.
        if(search!=searching){skip|=previousSources;search=searching;}
        skip&=down;
        back&=down;
        if(!gameplay&&(SettingsMenu::PointerEligible(reasons)||GameMenuPointer::Eligible(reasons)))
            back|=down&backSources;
        previousSources=down;interaction=entering;dialogue=talking;
        const uint32_t suppress=skip|(gameplay?back:0u);
        pad.wButtons&=~WORD(suppress);
        if(suppress&TargetLT)pad.bLeftTrigger=0;
        if(suppress&TargetRT)pad.bRightTrigger=0;
    }
    static int vertical(const XINPUT_GAMEPAD& pad){
        const float x=pad.sThumbRX/32767.f,y=pad.sThumbRY/32767.f,m=std::hypot(x,y);
        return m>=.5f&&std::abs(y)>=m*.7f?(y>0?1:-1):0;
    }
    void stick(XINPUT_GAMEPAD& pad,bool gameplay){
        if(scroll&&vertical(pad)!=scroll)scroll=0;
        if(gameplay&&scroll)pad.sThumbRX=pad.sThumbRY=0;
    }
};
MenuHandoff handoff;
uint32_t stickUpTarget{},stickDownTarget{}; // right stick up/down during gameplay (snap or smooth turn)
// [VR] ReaderCloseWaitsForRelease=1 (default; 0 = as before): a button still held when an e-book or
// newspaper closes is ignored in gameplay until it is released. Mark, December 8: "When interacting with
// the newspaper with a weapon equipped, it becomes unequipped after putting the paper down and vice
// versa". The reader closes on right B ([ScreenButtons] B); the layout then returns to [Buttons], where
// right B is Y (holster or draw), and the held button counted as a new press because the screen layout
// clears buttonWasDown every frame.
bool readerCloseWaitsForRelease=true;
bool heldFromReader[buttonCount]{};

uint32_t ParseTarget(const wchar_t* key,uint32_t fallback,const wchar_t* section=L"Buttons") {
    wchar_t value[32]{};GetPrivateProfileStringW(section,key,L"",value,32,configPath);
    if(!*value)return fallback;
    struct Name {const wchar_t* name;uint32_t target;};
    static constexpr Name names[]={
        {L"A",XINPUT_GAMEPAD_A},{L"B",XINPUT_GAMEPAD_B},{L"X",XINPUT_GAMEPAD_X},{L"Y",XINPUT_GAMEPAD_Y},
        {L"LB",XINPUT_GAMEPAD_LEFT_SHOULDER},{L"RB",XINPUT_GAMEPAD_RIGHT_SHOULDER},
        {L"LS",XINPUT_GAMEPAD_LEFT_THUMB},{L"L3",XINPUT_GAMEPAD_LEFT_THUMB},
        {L"RS",XINPUT_GAMEPAD_RIGHT_THUMB},{L"R3",XINPUT_GAMEPAD_RIGHT_THUMB},
        {L"LT",TargetLT},{L"RT",TargetRT},
        {L"Back",XINPUT_GAMEPAD_BACK},{L"Start",XINPUT_GAMEPAD_START},
        {L"DPadUp",XINPUT_GAMEPAD_DPAD_UP},{L"DPadDown",XINPUT_GAMEPAD_DPAD_DOWN},
        {L"DPadLeft",XINPUT_GAMEPAD_DPAD_LEFT},{L"DPadRight",XINPUT_GAMEPAD_DPAD_RIGHT},
        {L"QuickSave",TargetQuickSave},{L"HandCalibrate",TargetHandCalibrate},{L"None",0},
    };
    for(const auto& n:names)if(!_wcsicmp(value,n.name))return n.target;
    InputLog("[%ls] %ls=%ls not recognized; keeping default",section,key,value);
    return fallback;
}
void LoadCarrySettings(){
    carryGripDrop=GetPrivateProfileIntW(L"VR",L"CarryGripDrop",1,configPath)!=0;
    carriedBoxGrip=GetPrivateProfileIntW(L"VR",L"CarriedBoxGrip",1,configPath)!=0;
}
void LoadButtons() {
    LoadCarrySettings();
    readerCloseWaitsForRelease=GetPrivateProfileIntW(L"VR",L"ReaderCloseWaitsForRelease",1,configPath)!=0;
    menuWaitForRelease=GetPrivateProfileIntW(L"VR",L"MenuWaitForRelease",1,configPath)!=0;
    InputLog("reader close waits for release=%d",int(readerCloseWaitsForRelease));
    remapActive=screenRemapActive=false;
    for(size_t i=0;i<buttonCount;i++) {
        buttonTarget[i]=ParseTarget(buttonSources[i].key,buttonSources[i].bit);
        if(buttonTarget[i]!=buttonSources[i].bit)remapActive=true;
        wchar_t key[48]{};swprintf_s(key,L"%lsHoldMs",buttonSources[i].key);
        buttonHoldMs[i]=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Buttons",key,0,configPath)),0,5000);
        if(buttonHoldMs[i]>0){remapActive=true;InputLog("hold %ls=%dms",key,buttonHoldMs[i]);}
        swprintf_s(key,L"%lsTap",buttonSources[i].key);
        buttonTapTarget[i]=buttonHoldMs[i]>0?ParseTarget(key,0):0;
        if(buttonTapTarget[i])InputLog("tap %ls=%x",key,buttonTapTarget[i]);
    }
    leftTriggerTarget=ParseTarget(L"LeftTrigger",TargetLT);
    rightTriggerTarget=ParseTarget(L"RightTrigger",TargetRT);
    if(leftTriggerTarget!=TargetLT || rightTriggerTarget!=TargetRT)remapActive=true;
    swapSticks=GetPrivateProfileIntW(L"VR",L"SwapSticks",0,configPath)!=0;
    if(swapSticks)InputLog("swap sticks on");
    constexpr uint32_t missing=UINT32_MAX;
    for(size_t i=0;i<buttonCount;i++)
        screenTarget[i]=ParseTarget(buttonSources[i].key,missing,L"ScreenButtons");
    auto& rightB=screenTarget[1];
    auto& leftY=screenTarget[3];
    screenProfileFace=rightB==missing&&leftY==missing;
    // A partial legacy swap must not leave two Back buttons or two Hack buttons.
    if(rightB==missing)rightB=leftY==XINPUT_GAMEPAD_B?XINPUT_GAMEPAD_Y:XINPUT_GAMEPAD_B;
    if(leftY==missing)leftY=rightB==XINPUT_GAMEPAD_Y?XINPUT_GAMEPAD_B:XINPUT_GAMEPAD_Y;
    if(screenTarget[5]==missing)screenTarget[5]=XINPUT_GAMEPAD_X;
    for(size_t i=0;i<buttonCount;i++) {
        if(screenTarget[i]==missing)screenTarget[i]=buttonSources[i].bit;
        if(screenTarget[i]!=buttonSources[i].bit)screenRemapActive=true;
    }
    screenLeftTrigger=ParseTarget(L"LeftTrigger",TargetLT,L"ScreenButtons");
    screenRightTrigger=ParseTarget(L"RightTrigger",TargetRT,L"ScreenButtons");
    if(screenLeftTrigger!=TargetLT || screenRightTrigger!=TargetRT)screenRemapActive=true;
    InputLog("screen buttons remap=%d RightA=%x RightB=%x LeftX=%x LeftY=%x LeftTrigger=%x RightTrigger=%x",
        screenRemapActive,screenTarget[0],screenTarget[1],screenTarget[2],screenTarget[3],screenLeftTrigger,screenRightTrigger);
    stickUpTarget=ParseTarget(L"RightStickUp",0);
    stickDownTarget=ParseTarget(L"RightStickDown",0);
    InputLog("right stick up=%x down=%x",stickUpTarget,stickDownTarget);
    InputLog("buttons remap=%d RightA=%x RightB=%x LeftX=%x LeftY=%x LeftGrip=%x RightGrip=%x LeftStickClick=%x RightStickClick=%x LeftTrigger=%x RightTrigger=%x",
        remapActive,buttonTarget[0],buttonTarget[1],buttonTarget[2],buttonTarget[3],buttonTarget[4],buttonTarget[5],
        buttonTarget[6],buttonTarget[7],leftTriggerTarget,rightTriggerTarget);
}
void Emit(XINPUT_GAMEPAD& out,uint32_t target,bool pressed,BYTE analog,unsigned source=4) {
    if(pressed&&(target&XINPUT_GAMEPAD_X))pickupMappedSources|=source;
    if(pressed && (target&0xffff))out.wButtons|=static_cast<WORD>(target&0xffff);
    if(pressed && (target&TargetQuickSave))quickSaveWanted=true;
    // Idempotent while already armed, so a held button cannot starve the hold.
    if(pressed && (target&TargetHandCalibrate))EngineCamera::ArmHandCalibration();
    if(target&TargetLT)out.bLeftTrigger=std::max(out.bLeftTrigger,analog);
    if(target&TargetRT)out.bRightTrigger=std::max(out.bRightTrigger,analog);
}
void ApplyScreenButtons(XINPUT_GAMEPAD& pad) {
    if(!screenRemapActive)return;
    const XINPUT_GAMEPAD in=pad;
    WORD owned=0;for(const auto& s:buttonSources)owned|=s.bit;
    pad.wButtons=in.wButtons&~owned;
    pad.bLeftTrigger=pad.bRightTrigger=0;
    for(size_t i=0;i<buttonCount;i++) {
        bool on=(in.wButtons&buttonSources[i].bit)!=0;
        Emit(pad,ScreenTarget(i),on,on?BYTE(255):BYTE(0));
    }
    Emit(pad,screenLeftTrigger,in.bLeftTrigger>127,in.bLeftTrigger);
    Emit(pad,screenRightTrigger,in.bRightTrigger>127,in.bRightTrigger);
}
void ApplyButtons(XINPUT_GAMEPAD& pad,LadderTrace::Input* trace=nullptr,bool searching=SearchMenu::session.active()) {
    // Gameplay (and scoped aiming) use [Buttons]; everything else uses
    // [ScreenButtons]: menus (including the in-game menu), the e-reader and news
    // reader, terminals, hacking, videos, game over, and any state not recognized
    // as gameplay (loading screens, cutscenes). A reader sits over live gameplay,
    // so it takes [ScreenButtons] even though snap turn still works. A wheel screen
    // (bit 128) is the reverse: it pauses the game with the camera stopped, which
    // looks like a loading screen, but the layout must stay on [Buttons] or the
    // button being held to show the wheel would stop being held. The wheel's own
    // prompt asks for a left stick click to deselect the consumable, and nothing
    // else in the wheel uses that click, so it is sent as the game expects it
    // whatever [Buttons] maps it to; otherwise the consumable stays selected and is
    // used along with the weapon.
    float gameplayYaw=0;
    unsigned allReasons=EngineCamera::CurrentScreenReasons();
    // Search is drawn over the world without changing the camera's screen flags.
    bool gameplay=!searching&&((EngineCamera::SnapTurnView(gameplayYaw) && !(allReasons&64)) || (allReasons&128)!=0);
    unsigned reasons=gameplay?0:allReasons;
    if(SessionTrace::quick){
        static bool held[buttonCount]{};
        static uint64_t start[buttonCount]{};
        for(size_t i=0;i<buttonCount;++i){
            if(!((buttonTarget[i]|buttonTapTarget[i])&TargetQuickSave))continue;
            const bool on=(pad.wButtons&buttonSources[i].bit)!=0;
            if(on==held[i])continue;
            const auto tick=GetTickCount64();
            if(on)start[i]=tick;
            held[i]=on;
            SessionTrace::write(SessionTrace::Quick,"source=%u down=%d ms=%llu gameplay=%d screens=%x",
                unsigned(i),on,tick-start[i],gameplay,allReasons);
        }
    }
    if(menuWaitForRelease){
        handoff.buttons(pad,allReasons,gameplay,searching);
        handoff.stick(pad,gameplay);
    }else handoff={};
    if(trace){trace->wheel=(allReasons&128)!=0;trace->screen=!gameplay&&(searching||reasons!=16);}
    // ReaderCloseWaitsForRelease: note the buttons held while a reader is open; in gameplay each stays
    // ignored until released.
    for(size_t i=0;i<buttonCount;i++) {
        const bool on=(pad.wButtons&buttonSources[i].bit)!=0;
        if(!gameplay)heldFromReader[i]=readerCloseWaitsForRelease&&(allReasons&64)&&on;
        else if(heldFromReader[i]) {
            if(on){pad.wButtons&=~buttonSources[i].bit;static unsigned noted{};if(noted<20){++noted;InputLog("reader closed: held button %zu ignored until released",i);}}
            else heldFromReader[i]=false;
        }
    }
    const auto carry=EngineCamera::CurrentCarry();
    if(!gameplay && (searching||reasons!=16)) {
        for(size_t i=0;i<buttonCount;i++){buttonWasDown[i]=false;buttonTapUntil[i]=0;}ResetThrowHold();
        leftGrip.screen(pad,XINPUT_GAMEPAD_LEFT_SHOULDER,carryGripDrop&&carry.active&&carry.left);
        rightGrip.screen(pad,XINPUT_GAMEPAD_RIGHT_SHOULDER,carryGripDrop&&carry.active&&!carry.left);
        ApplyScreenButtons(pad);
        return;
    }
    const bool ladderFree=gameplay&&!allReasons&&
        !(pad.wButtons&(XINPUT_GAMEPAD_RIGHT_SHOULDER|XINPUT_GAMEPAD_X));
    const bool wheel=(allReasons&128)!=0;
    auto gripButton=[&](WORD bit,bool on,bool ladderAllowed){
        const bool left=bit==XINPUT_GAMEPAD_LEFT_SHOULDER;
        auto& grip=left?leftGrip:rightGrip;
        if(!grip.step(left,on,wheel,carry,ladderAllowed))return false;
        if(grip.interacting())Emit(pad,XINPUT_GAMEPAD_X,true,BYTE(255),left?1u:2u);
        return true;
    };
    if(!remapActive){
        if(pad.wButtons&XINPUT_GAMEPAD_X)pickupMappedSources|=1;
        ResetThrowHold();
        constexpr WORD grips[]{XINPUT_GAMEPAD_LEFT_SHOULDER,XINPUT_GAMEPAD_RIGHT_SHOULDER};
        for(WORD bit:grips)
            if(gripButton(bit,(pad.wButtons&bit)!=0,ladderFree))pad.wButtons&=~bit;
        carryTriggers.Apply(CarrySwap(wheel,carry),pad.bLeftTrigger,pad.bRightTrigger);
        return;
    }
    const XINPUT_GAMEPAD in=pad;
    WORD owned=0;for(const auto& s:buttonSources)owned|=s.bit;
    pad.wButtons=in.wButtons&~owned; // D-pad gestures, Back and Start pulses stay as-is
    pad.bLeftTrigger=pad.bRightTrigger=0;
    auto now=GetTickCount64();
    bool aiming=false;
    for(size_t i=0;i<buttonCount;i++) {
        bool on=(in.wButtons&buttonSources[i].bit)!=0;
        if(buttonSources[i].bit==XINPUT_GAMEPAD_LEFT_SHOULDER||buttonSources[i].bit==XINPUT_GAMEPAD_RIGHT_SHOULDER) {
            const bool unbound=buttonTarget[i]==0;
            const bool ladderAllowed=ladderFree&&!buttonHoldMs[i]&&!buttonTapTarget[i]&&
                (unbound||buttonTarget[i]==XINPUT_GAMEPAD_LEFT_SHOULDER);
            if(gripButton(buttonSources[i].bit,on,ladderAllowed)){
                buttonWasDown[i]=on;buttonTapUntil[i]=0;plainPress[i]=false;throwHold[i].Reset();
                continue;
            }
        }
        if(on && !buttonWasDown[i])plainPress[i]=EngineCamera::DetonateReady();
        if(!wheel && ThrowInput(i) && plainPress[i]) {
            if(on && !buttonWasDown[i])buttonDownAt[i]=now;
            if(!on && buttonWasDown[i]){plainPress[i]=false;EngineCamera::NoteDetonatePress(now-buttonDownAt[i]);}
            buttonWasDown[i]=on;buttonTapUntil[i]=0;
            Emit(pad,XINPUT_GAMEPAD_RIGHT_SHOULDER,on,on?BYTE(255):BYTE(0));
            continue;
        }
        if(!wheel && ThrowInput(i)) {
            // A quick press throws only if the layout makes a tap throw (RightATap=RB).
            // Any other tap action (e.g. RightATap=Back) is sent as the usual 120 ms
            // pulse; with no tap action (RightATap=None) a tap still does nothing.
            auto r=throwHold[i].Update(on,now,uint64_t(buttonHoldMs[i]),buttonTapTarget[i]==XINPUT_GAMEPAD_RIGHT_SHOULDER);
            aiming|=r.aiming;
            if(r.heldMs)EngineCamera::NoteThrowRelease(r.heldMs);
            if(r.throwPulse)Emit(pad,XINPUT_GAMEPAD_RIGHT_SHOULDER,true,BYTE(255));
            if(r.tapped&&buttonTapTarget[i])buttonTapUntil[i]=now+120;
            if(on)buttonTapUntil[i]=0;
            if(now<buttonTapUntil[i])Emit(pad,buttonTapTarget[i],true,BYTE(255),ButtonHand(i));
            buttonWasDown[i]=on;
            continue;
        }
        if(wheel && buttonSources[i].bit==XINPUT_GAMEPAD_LEFT_THUMB) { // the wheel's deselect
            buttonWasDown[i]=on;buttonTapUntil[i]=0;
            Emit(pad,XINPUT_GAMEPAD_LEFT_THUMB,on,on?BYTE(255):BYTE(0));
            continue;
        }
        if(on && !buttonWasDown[i])buttonDownAt[i]=now;
        if(!on && buttonWasDown[i])plainPress[i]=false;
        if(!on && buttonWasDown[i] && buttonTapTarget[i] && now-buttonDownAt[i]<uint64_t(buttonHoldMs[i]))
            buttonTapUntil[i]=now+120; // released before the hold delay: it was a tap
        buttonWasDown[i]=on;
        if(now<buttonTapUntil[i])Emit(pad,buttonTapTarget[i],true,BYTE(255),ButtonHand(i));
        if(on && buttonHoldMs[i]>0 && now-buttonDownAt[i]<uint64_t(buttonHoldMs[i]))on=false;
        Emit(pad,buttonTarget[i],on,on?BYTE(255):BYTE(0),ButtonHand(i));
    }
    EngineCamera::SetThrowAiming(aiming);
    BYTE leftValue=in.bLeftTrigger,rightValue=in.bRightTrigger;
    const bool swapCarry=CarrySwap(wheel,carry);
    carryTriggers.Apply(swapCarry,leftValue,rightValue);
    Emit(pad,leftTriggerTarget,leftValue>127,leftValue,swapCarry?4:1);
    Emit(pad,rightTriggerTarget,rightValue>127,rightValue,swapCarry?4:2);
}

// ---- Local patch: snap turn via one injected relative mouse move ----
// Direct native-angle snaps: no mouse input and no left-stick suppression.
bool snapEnabled{},snapArmed{};
float snapDegrees=30.f;
double snapCounts=300.; // Legacy settings serialization only; never used to turn.
uint64_t snapCooldown{};
void LoadSnap() {
    snapEnabled=GetPrivateProfileIntW(L"VR",L"SnapTurn",0,configPath)!=0;
    EngineCamera::SetDirectSnapEnabled(snapEnabled);
    wchar_t text[32]{};
    GetPrivateProfileStringW(L"VR",L"SnapTurnDegrees",L"30",text,32,configPath);
    float degrees=static_cast<float>(_wtof(text));
    if(std::isfinite(degrees) && degrees>=5 && degrees<=180)snapDegrees=degrees;
    GetPrivateProfileStringW(L"VR",L"SnapTurnMouseCounts",L"300",text,32,configPath);
    double counts=_wtof(text);
    if(std::isfinite(counts) && counts>=1 && counts<=20000)snapCounts=counts;
    InputLog("snapTurn directNative enabled=%d degrees=%.1f",snapEnabled,snapDegrees);
}
bool GameInForeground() {
    DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    return pid==GetCurrentProcessId();
}
// Presses or releases F5 to match the QuickSave target (by scan code, which the
// game's keyboard input and window messages both see).
bool SyncQuickSave() {
    quickSaveSyncAt=GetTickCount64();
    const bool want=quickSaveWanted && GameInForeground();
    if(SessionTrace::quick&&quickSaveWanted&&!want){
        static uint64_t last{};
        if(quickSaveSyncAt-last>200){
            SessionTrace::write(SessionTrace::Quick,"F5 suppressed foreground=0");
            last=quickSaveSyncAt;
        }
    }
    quickSaveWanted=false;
    return quickSaveKey.sync(want,[](bool down){
        INPUT input{};input.type=INPUT_KEYBOARD;input.ki.wScan=0x3f;
        input.ki.dwFlags=KEYEVENTF_SCANCODE|(down?0:KEYEVENTF_KEYUP);
        const bool sent=SendInput(1,&input,sizeof(input))==1;
        if(sent&&down&&SessionTrace::quick)++SessionTrace::quickTap;
        SessionTrace::write(SessionTrace::Quick,"F5 down=%d sent=%d menuBlocked=%d",down,sent,menuBlocked);
        InputLog("quickSave F5 %s%s",down?"down":"up",sent?"":" (SendInput failed)");
        return sent;
    });
}
void SnapTurn(XINPUT_GAMEPAD& pad) {
    auto now=GetTickCount64();float yaw=0;
    if(!EngineCamera::SnapTurnView(yaw) || !GameInForeground()){
        snapArmed=false;EngineCamera::CancelDirectSnap();return;
    }
    double rx=pad.sThumbRX/32767.,ry=pad.sThumbRY/32767.;
    double magnitude=std::hypot(rx,ry);
    pad.sThumbRX=pad.sThumbRY=0;
    if(magnitude>=.6 && std::abs(ry)>=magnitude*.866){
        auto target=ry>0?stickUpTarget:stickDownTarget;
        if(target)Emit(pad,target,true,BYTE(255));
    }
    // Cover aims with the controller (November 16). The right stick keeps its
    // first-person up/down buttons and does not aim; the game cannot apply a
    // direct snap outside first person, so none is queued, and the stick must
    // return to neutral after cover before the next snap.
    if(EngineCamera::NativeCoverControls()){snapArmed=false;EngineCamera::CancelDirectSnap();return;}
    if(magnitude<.35){snapArmed=true;return;}
    if(!snapArmed || now<snapCooldown || magnitude<.6 || std::abs(rx)<magnitude*.5)return;
    snapArmed=false;snapCooldown=now+60;
    EngineCamera::RequestDirectSnap(rx>0?snapDegrees:-snapDegrees);
}

// Without snap turn the right stick normally reaches the game untouched. When
// RightStickUp or RightStickDown is set, gameplay keeps the horizontal axis for
// smooth turning and gives the vertical axis to those buttons, with the same
// 30-degree cone as snap turn. A push inside the cone also holds the turn, so a
// jump or crouch doesn't drift the view.
void StickButtons(XINPUT_GAMEPAD& pad) {
    float yaw=0;
    if(!EngineCamera::SnapTurnView(yaw))return; // menus/terminals/scope keep the native right stick
    double rx=pad.sThumbRX/32767.,ry=pad.sThumbRY/32767.;
    double magnitude=std::hypot(rx,ry);
    pad.sThumbRY=0;
    if(magnitude>=.6 && std::abs(ry)>=magnitude*.866) {
        pad.sThumbRX=0;
        auto target=ry>0?stickUpTarget:stickDownTarget;
        if(target)Emit(pad,target,true,BYTE(255));
    }
}
void ResetPageScroll();
bool ClearIndependentPendingInput(){
    for(size_t i=0;i<buttonCount;++i){
        buttonWasDown[i]=false;buttonDownAt[i]=buttonTapUntil[i]=0;plainPress[i]=false;
    }
    ResetThrowHold();
    leftGrip.cancel();rightGrip.cancel();
    leftGrip={};rightGrip={};
    interactPrevious=false;PublishInteraction(false,0);
    snapArmed=false;EngineCamera::CancelDirectSnap();EngineCamera::SetGameSprintHeld(false);
    ResetPageScroll();quickSaveWanted=false;
    return SyncQuickSave(); // Failed key-up retains ownership and prevents acknowledgment.
}
SecretaryExperiment::PhysicalPad PagePad(const XINPUT_GAMEPAD& p){
    return {p.wButtons,p.bLeftTrigger,p.bRightTrigger,p.sThumbLX,p.sThumbLY,p.sThumbRX,p.sThumbRY};
}
XINPUT_GAMEPAD GamePad(const SecretaryExperiment::PhysicalPad& p){
    return {p.buttons,p.leftTrigger,p.rightTrigger,p.lx,p.ly,p.rx,p.ry};
}
void RouteIndependentInput(XINPUT_GAMEPAD& raw,bool vrAvailable,XINPUT_GAMEPAD& physical,bool physicalAvailable){
    if(!independentInput.needsRouting())return;
    const bool calibrationRequested=vrAvailable&&latest.controllerButtons==3&&!independentInput.ownsSources();
    const bool eligible=independentInputEnabled.load()&&enabled&&channel&&GameInForeground()&&!menuBlocked&&
        !calibrationInputBlocked&&!calibrationRequested&&!EngineCamera::IndependentPageCalibrationBusy();
    const auto routed=independentInput.step({PagePad(raw),vrAvailable},{PagePad(physical),physicalAvailable},
        eligible,ClearIndependentPendingInput,GetTickCount64());
    raw=GamePad(routed.vr);physical=GamePad(routed.physical);independentExclusive=routed.exclusive;
    if(independentExclusive){
        independentScopeWait=true;
        if(vrAvailable&&latest.controllerButtons)independentCalibrationWait=true;
        PublishInteraction(false,0);snapArmed=false;EngineCamera::CancelDirectSnap();
    }
}
const char* augBlocked{};
const char* AugBlock(uint64_t now,WORD physical){
    if(independentExclusive)return "page";
    if(menuBlocked||menuGate.physicalRelease)return "menu";
    if(calibrationInputBlocked||independentCalibrationWait)return "calibration";
    if(inDialogue.load())return "dialogue";
    if(!latest.tick||now<latest.tick||now-latest.tick>=150||!latest.gamepad.valid)return "input";
    if((latest.controllerButtons&2u)||((latest.gamepad.buttons|physical)&AugGestures::Manual))return "manual";
    if(!GameInForeground())return "foreground";
    return EngineCamera::AugGestureBlock(latest.tick);
}
// Called under guard after the final merge, including any manual override.
void LogAugGrip(WORD output,bool suppressed){
    if(AugView::enabled.load()!=bool(developerConfigured&DeveloperSettings::AugLogBit))
        AugView::enabled=bool(developerConfigured&DeveloperSettings::AugLogBit);
    if(!(developerConfigured&DeveloperSettings::AugLogBit))return;
    static unsigned lines{};
    static uint64_t next{};
    const auto now=GetTickCount64();
    static unsigned lastStance{},lastHeld{},lastStick{};
    const auto view=AugView::read(unsigned(now));
    const unsigned held=(Transport::RightGrip(latest.reserved)>.35f?1u:0u)|
                        (Transport::LeftGrip(latest.reserved)>.35f?2u:0u);
    const unsigned stick=output&XINPUT_GAMEPAD_LEFT_THUMB;
    const bool edge=(held&~lastHeld)||view.stance!=lastStance||(stick&&!lastStick);
    lastStance=view.stance;lastHeld=held;lastStick=stick;
    if(lines>=600||(!edge&&!augDelivery.pressed&&!augDelivery.result&&now<next))return;
    next=now+10000;
    const auto r=AugGestures::Locate(latest,true),l=AugGestures::Locate(latest,false);
    FILE* file{};
    if(LogState::open(DeveloperSettings::AugLog,&file,"DeusExHRVR-aug-gestures.log","a"))return;
    fprintf(file,"tick=%llu session=%lu flags=%04x pressed=%04x captured=%04x decision=%s output=%04x "
        "stance=%s height=%u viewAge=%u LS=%d raw=%04x gripRL=%.2f/%.2f menu=%d suppressed=%d block=%s feedbackRL=%llu/%llu "
        "head=%u/%d R=%d/%d %.1f,%.1f,%.1f L=%d/%d %.1f,%.1f,%.1f "
        "levelR=%.1f,%.1f,%.1f levelL=%.1f,%.1f,%.1f cm\n",
        now,GetCurrentProcessId(),unsigned(playerPages.flags&PlayerPages::gestureMask),unsigned(augDelivery.pressed),
        unsigned(augDelivery.captured),augDelivery.result?augDelivery.result:augBlocked?augBlocked:"ready",unsigned(output),
        view.stance==1?"crouched":view.stance==2?"standing":"unknown",view.height,view.age,int(stick!=0),
        unsigned(latest.gamepad.buttons),double(Transport::RightGrip(latest.reserved)),double(Transport::LeftGrip(latest.reserved)),
        int(menuBlocked),int(suppressed),augBlocked?augBlocked:"none",
        uint64_t(augDelivery.feedback.right),uint64_t(augDelivery.feedback.left),
        latest.valid,!!(latest.reserved&Transport::HeadTracked),
        r.valid,!!(latest.reserved&Transport::RightTracked),r.local.x*100.,r.local.y*100.,r.local.z*100.,
        l.valid,!!(latest.reserved&Transport::LeftTracked),l.local.x*100.,l.local.y*100.,l.local.z*100.,
        r.level.x*100.,r.level.y*100.,r.level.z*100.,l.level.x*100.,l.level.y*100.,l.level.z*100.);
    LogState::close(DeveloperSettings::AugLog,file,++lines>=600);
}
bool Read(XINPUT_GAMEPAD& pad,XINPUT_GAMEPAD& physical,bool physicalAvailable) {
    pickupMappedSources=0;
    independentExclusive=false;
    if(!enabled || !channel){
        RouteIndependentInput(pad,false,physical,physicalAvailable);
        PublishInteraction(false,0);return independentExclusive;
    }
    Transport::Tracking sample{};
    if(Transport::ReadTracking(channel,sample))latest=sample;
    auto now=GetTickCount64();
    bool fresh=latest.tick && now>=latest.tick && now-latest.tick<250;
    Transport::ReadMenu(channel,menuGate.latest);
    menuBlocked=menuGate.Blocked(now);
    XINPUT_GAMEPAD raw{};
    const bool vrAvailable=fresh&&latest.gamepad.valid;
    if(vrAvailable){
        static_assert(sizeof(raw)==sizeof(Transport::Gamepad)-sizeof(uint32_t));
        std::memcpy(&raw,&latest.gamepad.buttons,sizeof(raw));
    }
    RouteIndependentInput(raw,vrAvailable,physical,physicalAvailable);
    if((playerPages.flags&PlayerPages::augs)||augDelivery.captured||(developerConfigured&DeveloperSettings::AugLogBit)){
        augBlocked=AugBlock(now,physical.wButtons);
        augDelivery.filter(raw,latest,playerPages.flags,now,vrAvailable&&!menuBlocked,augBlocked);
    }
    if(independentExclusive){pad={};connected=true;return true;}
    if(vrAvailable&&!latest.controllerButtons)independentCalibrationWait=false;
    if(!vrAvailable||menuBlocked)InterruptCarryGrip();
    if(menuBlocked){
        PublishInteraction(false,0);
        pad={};quickSaveWanted=false;
        for(size_t i=0;i<buttonCount;i++){buttonWasDown[i]=false;buttonTapUntil[i]=0;}ResetThrowHold();
        snapArmed=false;EngineCamera::CancelDirectSnap();
        connected=true;return true;
    }
    if(fresh && latest.gamepad.valid) {
        static_assert(sizeof(pad)==sizeof(Transport::Gamepad)-sizeof(uint32_t));
        pad=raw;connected=true;
        if(swapSticks){std::swap(pad.sThumbLX,pad.sThumbRX);std::swap(pad.sThumbLY,pad.sThumbRY);}
        if(latest.controllerButtons==3&&!independentCalibrationWait)calibrationInputBlocked=true;
        if(calibrationInputBlocked){
            InterruptCarryGrip();
            PublishInteraction(false,0);
            pad={};
            for(size_t i=0;i<buttonCount;i++){buttonWasDown[i]=false;buttonTapUntil[i]=0;}ResetThrowHold();
            snapArmed=false;EngineCamera::CancelDirectSnap();
            if(!latest.controllerButtons)calibrationInputBlocked=false;
            return true;
        }
        const bool searching=SearchMenu::session.active();
        if(LadderTrace::log.active.load()){
            LadderTrace::Input in{};
            in.left=(raw.wButtons&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0;
            in.right=(raw.wButtons&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0;
            ApplyButtons(pad,&in,searching);
            in.context=leftGrip.interacting();in.wait=leftGrip.role==GripState::Wait;in.other=leftGrip.role==GripState::Weapon;
            in.ladder=leftGrip.role==GripState::Ladder;
            in.mapped=(pad.wButtons&XINPUT_GAMEPAD_X)!=0;
            LadderTrace::log.buttons(now,in);
        }else ApplyButtons(pad,nullptr,searching);
        if(RoomscaleTrace::log.active.load())RoomscaleTrace::log.button((pad.wButtons&XINPUT_GAMEPAD_X)!=0);
        const bool scopePulse=EngineCamera::ImmersiveScopeButton();
        if(independentScopeWait){if(!scopePulse)independentScopeWait=false;}
        else if(scopePulse&&!searching)pad.wButtons|=XINPUT_GAMEPAD_RIGHT_THUMB;
        if(searching){snapArmed=false;EngineCamera::CancelDirectSnap();}
        else if(snapEnabled)SnapTurn(pad);
        else if(stickUpTarget || stickDownTarget)StickButtons(pad);
    }
    if(!fresh || !latest.gamepad.valid || !GameInForeground()){snapArmed=false;EngineCamera::CancelDirectSnap();}
    {
        const bool interact=fresh&&latest.gamepad.valid&&(pad.wButtons&XINPUT_GAMEPAD_X)!=0;
        if(interact&&!interactPrevious)lastInteractLeft=leftGrip.interacting();
        interactPrevious=interact;
    }
    PublishInteraction(fresh && latest.gamepad.valid && (pad.wButtons&XINPUT_GAMEPAD_X)!=0,now,!leftGrip.interacting());
    // Keep the device connected after first activation, but release every
    // button/axis on focus loss, sleeping controllers or a stalled companion.
    return connected;
}
SHORT Stronger(SHORT a,SHORT b){return std::abs(int(a))>=std::abs(int(b))?a:b;}
namespace {
bool stickScroll=true; // [VR] StickScroll: right stick up/down sends mouse-wheel notches on the in-game menu
bool menuPointerLog=false; // [VR] MenuPointerLog: log each stick-scroll step (off by default)
bool stickScrollTerminal=true; // [VR] StickScrollTerminal: the same on computers, keypads and hacking, where the stick no longer looks around
std::atomic<unsigned> menuReasons{};std::atomic<uint64_t> menuReasonsAt{};
GameMenuPointer::StickScroll scroller;
void SendWheel(int notches){INPUT i{};i.type=INPUT_MOUSE;i.mi.dwFlags=MOUSEEVENTF_WHEEL;i.mi.mouseData=DWORD(notches*WHEEL_DELTA);SendInput(1,&i,sizeof(i));}
}
void ResetPageScroll(){scroller={};}
// GetHook and MenuTick share guard. Use the tracking sample's age just as
// Read does, so polling a stalled controller cannot prolong a hold.
bool menuPointerProtectAB=true;
uint64_t menuABTick{};
bool MenuABHeld(uint64_t now){
    return menuPointerProtectAB&&menuABTick&&now>=menuABTick&&now-menuABTick<250;
}
DWORD WINAPI GetHook(DWORD index,XINPUT_STATE* state) {
    DWORD result=originalGet(index,state);
    if(index || !state){RecordPickupDelivery(index,state,result,0,false);return result;}
    std::lock_guard lock(guard);XINPUT_GAMEPAD pad{};
    XINPUT_GAMEPAD physical=result==ERROR_SUCCESS?state->Gamepad:XINPUT_GAMEPAD{};
    bool active=Read(pad,physical,result==ERROR_SUCCESS);
    if(!active||independentExclusive)augDelivery.interrupt();
    const SHORT vrScrollY=pad.sThumbRY;
    const SHORT vrScrollX=pad.sThumbRX;
    if(!active||independentExclusive||menuBlocked||!latest.gamepad.valid||
       GetTickCount64()-latest.tick>=250)handoff={};
    menuABTick=0;
    if(result==ERROR_SUCCESS)state->Gamepad=physical;
    SyncQuickSave(); // also releases F5 when input stops or the game loses focus
    if(!active){EngineCamera::SetGameSprintHeld(false);RecordPickupDelivery(index,state,result,0,(physical.wButtons&XINPUT_GAMEPAD_X)!=0);return result;}
    ++polls;
    if(independentExclusive){
        EngineCamera::SetGameSprintHeld(false);
        pad={};if(std::memcmp(&pad,&previous,sizeof(pad))){previous=pad;++packet;++changes;}
        state->Gamepad=pad;state->dwPacketNumber=packet;RecordPickupDelivery(index,state,ERROR_SUCCESS,0,false);return ERROR_SUCCESS;
    }
    unsigned mappedSources=(pad.wButtons&XINPUT_GAMEPAD_X)?pickupMappedSources:0;
    if(result==ERROR_SUCCESS) {
        const auto& real=state->Gamepad;
        pad.wButtons|=real.wButtons;
        pad.bLeftTrigger=std::max(pad.bLeftTrigger,real.bLeftTrigger);
        pad.bRightTrigger=std::max(pad.bRightTrigger,real.bRightTrigger);
        pad.sThumbLX=Stronger(pad.sThumbLX,real.sThumbLX);pad.sThumbLY=Stronger(pad.sThumbLY,real.sThumbLY);
        pad.sThumbRX=Stronger(pad.sThumbRX,real.sThumbRX);pad.sThumbRY=Stronger(pad.sThumbRY,real.sThumbRY);
    }
    const XINPUT_GAMEPAD real=result==ERROR_SUCCESS?state->Gamepad:XINPUT_GAMEPAD{};
    const bool suppressed=menuGate.Physical(menuBlocked,real);
    if(suppressed)pad={}; // includes physical pad release after closing
    if(playerPages.flags&PlayerPages::augs)
        augDelivery.finish(pad,GetTickCount64(),playerPages.flags,suppressed);
    static PhysicalCrouch::Input crouch;
    if(playerPages.on(PlayerPages::Crouch)){
        const auto tick=GetTickCount64();
        const bool play=!suppressed&&!menuBlocked&&!inDialogue.load()&&!EngineCamera::CurrentScreenReasons()&&GameInForeground();
        auto sample=PhysicalCrouch::latest.load();
        if(!latest.gamepad.valid||tick<latest.tick||tick-latest.tick>=150)sample.sense=0;
        pad.wButtons=WORD(crouch.filter(sample,uint32_t(tick),play,
            pad.wButtons,XINPUT_GAMEPAD_LEFT_THUMB,XINPUT_GAMEPAD_LEFT_SHOULDER));
        PhysicalCrouch::owned.store(crouch.phase==PhysicalCrouch::Input::Idle?0u:1u+crouch.generation);
    }else crouch={};
    LogAugGrip(pad.wButtons,suppressed);
    if(latest.gamepad.valid&&(pad.wButtons&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)))menuABTick=latest.tick;
    EngineCamera::SetGameSprintHeld((pad.wButtons&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0);
    {
        const auto now=GetTickCount64(),at=menuReasonsAt.load();
        // December 7, Mark on computers: "The right stick moves the player's view around. That should be
        // controlled by the player's head." On the virtual screen of computers, keypads and hacking (screen
        // reasons exactly 1; the mod cannot tell those three apart) the stick scrolls and no longer looks.
        const unsigned reasons=menuReasons.load();
        const bool terminal=stickScrollTerminal&&reasons==1u;
        const SHORT beforeX=pad.sThumbRX,beforeY=pad.sThumbRY;
        int sent=0;
        const bool canScroll=stickScroll&&now>=at&&now-at<250&&(GameMenuPointer::Eligible(reasons)||terminal);
        const bool focused=(canScroll||DeviceTrace::live())&&GameInForeground();
        if(canScroll&&focused) {
            const int vertical=menuWaitForRelease&&vrScrollY==pad.sThumbRY?MenuHandoff::vertical(pad):0;
            if(int notch=scroller.Step(pad.sThumbRX,pad.sThumbRY,now)) {
                sent=notch;
                if(vertical)handoff.scroll=vertical;
                SendWheel(notch);if(menuPointerLog)InputLog("stickScroll wheel %s%s",notch>0?"up":"down",terminal?" (terminal)":"");
            }
            if(terminal)pad.sThumbRX=pad.sThumbRY=0;
        }else scroller={};
        if(DeviceTrace::live())DeviceTrace::axes(vrScrollX,vrScrollY,physical.sThumbRX,physical.sThumbRY,
            beforeX,beforeY,pad.sThumbRX,pad.sThumbRY,sent,reasons,unsigned(now-at),focused,canScroll&&focused&&terminal);
    }
    // Controller navigation hands a game menu back to the buttons (NativeMenuPointer::CursorState).
    if((pad.wButtons&~previous.wButtons)||std::abs(int(pad.sThumbLX))>16000||std::abs(int(pad.sThumbLY))>16000||
       std::abs(int(pad.sThumbRX))>16000||std::abs(int(pad.sThumbRY))>16000)NativeMenuPointer::padInputTick=GetTickCount64();
    // After merging physical and VR sticks. Never feed an artificial axis
    // back into locomotion, menu navigation, bindings or the next poll.
    if(HandWheel::active.load(std::memory_order_relaxed)){
        const bool allowed=!suppressed&&!menuBlocked&&(pad.wButtons&XINPUT_GAMEPAD_Y)&&
            EngineCamera::CurrentScreenReasons()==128u&&GameInForeground();
        HandWheel::Poll(latest,GetTickCount64(),allowed,(pad.wButtons&XINPUT_GAMEPAD_LEFT_THUMB)!=0,
            pad.sThumbLX,pad.sThumbLY);
    }
    if(std::memcmp(&pad,&previous,sizeof(pad))){previous=pad;++packet;++changes;}
    state->Gamepad=pad;state->dwPacketNumber=packet;
    if(pickupInputObservation.load()&&!GameInForeground())mappedSources=0;
    RecordPickupDelivery(index,state,ERROR_SUCCESS,mappedSources,(physical.wButtons&XINPUT_GAMEPAD_X)!=0);
    return ERROR_SUCCESS;
}
DWORD WINAPI SetHook(DWORD index,XINPUT_VIBRATION* vibration) {
    DWORD result=originalSet(index,vibration);
    if(index || !vibration || result==ERROR_SUCCESS)return result;
    std::lock_guard lock(guard);
    return connected && enabled && channel?ERROR_SUCCESS:result; // Native rumble has no haptic mapping yet.
}
void Install() {
    if(!enabled || installed || !channel || GetTickCount64()<retryTick)return;
    retryTick=GetTickCount64()+1000;
    auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    if(nt->FileHeader.TimeDateStamp!=0x52840914 || nt->OptionalHeader.SizeOfImage!=0x1c54000)return;
    auto va=[&](uintptr_t p){return base+p-0x400000;};
    // Supported game's PCXInputProducer resolves just GetState/SetState at
    // 0x4b3a20 and polls all four slots, including disconnected devices.
    auto module=*reinterpret_cast<HMODULE*>(va(0xe514d0));if(!module)return;
    auto get=reinterpret_cast<GetState>(GetProcAddress(module,"XInputGetState"));
    auto set=reinterpret_cast<SetState>(GetProcAddress(module,"XInputSetState"));
    if(!get || !set || *reinterpret_cast<GetState*>(va(0xe514c4))!=get || *reinterpret_cast<SetState*>(va(0xe514c8))!=set)return;
    originalGet=get;originalSet=set;
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(va(0xe514c4)),reinterpret_cast<void*>(&GetHook));
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(va(0xe514c8)),reinterpret_cast<void*>(&SetHook));
    installed=true;
    InputLog("Xbox input bridge installed: slot 0, motionControls=1");
}
}
void NoteDialogue(bool active){inDialogue=active;}
void EnableInteractionVisual(bool on){interactionVisualEnabled=on;interactionVisualPress=0;}
uint64_t RequestIndependentPageInput(){return independentInputEnabled.load()?independentInput.begin():0;}
bool ReleaseIndependentPageInput(uint64_t token){return independentInput.end(token);}
PageInputStatus IndependentPageInputStatus(uint64_t token){
    using S=SecretaryExperiment::InputControl::Status;
    switch(independentInput.status(token)){
        case S::Requested:return PageInputStatus::Requested;
        case S::Owned:return PageInputStatus::Owned;
        case S::Rejected:return PageInputStatus::Rejected;
        default:return PageInputStatus::Ended;
    }
}
bool IndependentPageCommandPending(uint64_t token){return independentInput.pending(token);}
std::atomic<uint64_t> independentCommandQueuedAt{};
uint64_t IndependentPageCommandQueuedAt(){return independentCommandQueuedAt.load();}
PageInputCommand TakeIndependentPageCommand(uint64_t token){
    const auto item=independentInput.take(token);
    independentCommandQueuedAt.store(item.queuedAt);
    using M=SecretaryExperiment::PageCommandMailbox;
    if(item.kind==M::Kind::Cancel)return PageInputCommand::Cancel;
    if(item.kind!=M::Kind::Command)return PageInputCommand::None;
    switch(item.command){
        case SecretaryExperiment::PageCommand::Previous:return PageInputCommand::Previous;
        case SecretaryExperiment::PageCommand::Next:return PageInputCommand::Next;
        case SecretaryExperiment::PageCommand::Close:return PageInputCommand::Close;
    }
    return PageInputCommand::None;
}
bool LastInteractWasLeft(){return lastInteractLeft.load();}
bool CarriedBoxGripEnabled(){return carriedBoxGrip.load();}
MovementAxes MovementStick(const Transport::Gamepad& pad){
    return swapSticks.load()?MovementAxes{pad.rightX,pad.rightY}:MovementAxes{pad.leftX,pad.leftY};
}
void EnablePickupInputObservation(bool on){pickupObservationRevision.fetch_add(1);pickupInputObservation.store(on);}
PickupInputDelivery LastPickupInputDelivery(){return pickupInputObservation.load()&&pickupDeliveryRevision==pickupObservationRevision.load()?pickupDelivery:PickupInputDelivery{};}
bool InteractionHeld(uint64_t now){auto tick=interactionPress.load(std::memory_order_relaxed);return tick&&now>=tick&&now-tick<250;}
bool InteractionVisualHeld(uint64_t now){auto tick=interactionVisualPress.load(std::memory_order_relaxed);return tick&&now>=tick&&now-tick<250;}
namespace {
bool gameMenuPointer=true; // [VR] GameMenuPointer: the controller pointer on the in-game menu (GameMenuPointer.h)
bool terminalPointer=true; // [VR] TerminalPointer: the pointer on terminals, keypads and hacking (screen reason 1)
DeveloperSettings::Writer& DeveloperWriter(){static auto* w=new DeveloperSettings::Writer;return *w;}
}
void SetChannel(Transport::Header* header) {
    std::lock_guard lock(guard);
    // Only a mapping change detaches this menu from its pending writer job.
    if(channel!=header){pendingSaveTicket=0;imageSequence=0;imagePending={};}
    NativeMenuPointer::Update({},false,GetTickCount64());
    DeviceSurface::engage({},false);
    KeypadTouch::gesture={};
    if(!configured) {
        GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,configPath,nullptr);
        independentInputEnabled=GetPrivateProfileIntW(L"VR",L"PocketSecretaryIndependentExperiment",0,configPath)!=0||
            GetPrivateProfileIntW(L"VR",L"PocketSecretaryInHand",1,configPath)!=0;
        imageNext=ImagePresets::Read(configPath);
        WristSettings::current=imageNext.wrist;
        playerPages=PlayerPages::Read(configPath);
        imageBrightness=ImageAdjust::Read(L"Brightness",configPath);imageContrast=ImageAdjust::Read(L"Contrast",configPath);
        developerEnabled=GetPrivateProfileIntW(L"VR",L"DeveloperMenu",0,configPath)!=0;
        developerConfigured=developerStartup=DeveloperSettings::Read(configPath);
        NativeMenuPointer::cursorMode=GetPrivateProfileIntW(L"VR",L"MenuPointerCursor",1,configPath)!=0;
        menuPointerProtectAB=GetPrivateProfileIntW(L"VR",L"MenuPointerProtectAB",1,configPath)!=0;
        gameMenuPointer=GetPrivateProfileIntW(L"VR",L"GameMenuPointer",1,configPath)!=0;
        terminalPointer=GetPrivateProfileIntW(L"VR",L"TerminalPointer",1,configPath)!=0;
        stickScroll=GetPrivateProfileIntW(L"VR",L"StickScroll",1,configPath)!=0;
        menuPointerLog=GetPrivateProfileIntW(L"VR",L"MenuPointerLog",0,configPath)!=0;
        stickScrollTerminal=GetPrivateProfileIntW(L"VR",L"StickScrollTerminal",1,configPath)!=0;
        NativeMenuPointer::deadZone=float(std::clamp(int(GetPrivateProfileIntW(L"VR",L"MenuPointerDeadZone",2,configPath)),0,20))/100.f;
        InputLog("menuPointer cursor=%d deadZone=%.0f%% gameMenu=%d terminal=%d stickScroll=%d terminal=%d",int(NativeMenuPointer::cursorMode),NativeMenuPointer::deadZone*100.f,int(gameMenuPointer),int(terminalPointer),int(stickScroll),int(stickScrollTerminal));
        enabled=DirectionConfig::MotionEnabled(configPath);configured=true;
        if(enabled){LoadButtons();LoadSnap();}
    }
    channel=header;latest={};connected=false;menuBlocked=false;menuGate={};menuABTick=0;handoff={};
    augDelivery={};augBlocked=nullptr;
}
static ShopPanel::Tap shopTap;
void MenuTick(unsigned screenReasons) {
    std::lock_guard lock(guard);
    if(screenReasons)augDelivery.block();
    if(!Transport::LockMenu(channel)){
        DeviceSurface::engage({},false);
        KeypadTouch::gesture={};
        shopTap={};
        NativeMenuPointer::Update({},false,GetTickCount64());return;
    }
    auto& m=channel->menu;auto now=GetTickCount64();
    // Bit 2 is ScreenMode::Menu (TitleMenu/PauseMenu), not the inventory bit 32.
    m.eligible=SettingsMenu::Eligible(screenReasons);m.gameTick=now;
    menuReasons=screenReasons;menuReasonsAt=now;
    if(DeviceTrace::live())DeviceTrace::pointer(m.pointerEligible,m.pointerActive,m.pointerDown,m.pointerX,m.pointerY,
        unsigned(now-m.hostTick),screenReasons);
    const auto previousDevice=DeviceScreen::route(m.pointerEligible);
    const auto ready=m.pointerEligible&DeviceScreen::TouchReady;
    const auto shop=terminalPointer&&NativeMenuPointer::cursorMode?ShopPanel::visit(screenReasons):0u;
    const auto device=terminalPointer&&screenReasons==1u?DeviceScreen::session.pointer():0u;
    DeviceSurface::Sample sample{};
    const auto surface=DeviceSurface::request(device,now,sample);
    // Use the same navigation and deliberate-motion decision as the native
    // cursor. A still hand over the board must not take RT back after a stick
    // move. Keep the choice through a held zoom while the cursor is inactive.
    static bool boardPad{};
    if(previousDevice!=(device|DeviceScreen::Surface)||!(surface&DeviceScreen::Board)||
       !DeviceScreen::contact(surface)||!NativeMenuPointer::cursorMode)boardPad=false;
    else if(NativeMenuPointer::padInputTick.load()!=NativeMenuPointer::padSeen||MenuABHeld(now))boardPad=true;
    else if(NativeMenuPointer::cursorState.engaged)boardPad=false;
    m.pointerEligible=(SettingsMenu::PointerEligible(screenReasons)&&(terminalPointer||!(screenReasons&1u))?GameMenuPointer::FlatScreen:0u)|
        (gameMenuPointer&&GameMenuPointer::Eligible(screenReasons)?GameMenuPointer::InGameMenu:0u)|device|surface|
        (boardPad?DeviceScreen::Pad:0u)|shop;
    if(DeviceScreen::route(m.pointerEligible)==previousDevice)m.pointerEligible|=ready;
    if(DeviceScreen::route(m.pointerEligible)!=previousDevice||(surface&&!DeviceScreen::contact(surface)))
        m.pointerActive=m.pointerDown=0;
    m.dialogue=EngineCamera::DialogueEnabled();m.dialogueAvailable=EngineCamera::DialogueAvailable();
    m.handHud=EngineCamera::HandHudConfigured()?2:1;m.activeHandHud=EngineCamera::HandHudActive()?2:1;
    m.menuPointer=gameMenuPointer==terminalPointer?(gameMenuPointer?2:1):3;
    m.menuScroll=stickScroll==stickScrollTerminal?(stickScroll?2:1):3;
    m.throwAim=EngineCamera::ThrowAimSetting();m.throwMarker=EngineCamera::ThrowMarkerSetting();
    m.renderPercent=imageNext.scale;
    m.wheel=imageNext.wheel;
    m.apartment=imageNext.apartment;
    m.wristLayout=imageNext.wrist=WristSettings::current.load();
    m.pages=playerPages;m.pageCold=PlayerPages::cold.load();
    m.augFeedback=augDelivery.feedback;
    m.brightness=ImageAdjust::Encode(imageBrightness);m.contrast=ImageAdjust::Encode(imageContrast);
    m.quickBar=EngineCamera::QuickBarSetting();m.crosshair=EngineCamera::CrosshairSetting();m.handPointers=EngineCamera::HandPointerSetting();m.coverFollow=EngineCamera::CoverFollowSetting();m.immersiveScope=EngineCamera::ImmersiveScopeSetting();m.scopeStyle=uint8_t(EngineCamera::ScopeStyleSetting());m.scopeSteady=uint8_t(EngineCamera::ScopeSteadySetting());m.scopeShadow=uint8_t(EngineCamera::ScopeShadowSetting());
    m.response=EngineCamera::MovementResponse();
    m.leftHanded=EngineCamera::LeftHanded()?2:1;m.swapSticks=swapSticks?2:1;
    m.interaction=EngineCamera::InteractionAim();
    m.worldScale=EngineCamera::ConfiguredWorldScale();m.activeWorldScale=EngineCamera::ActiveWorldScale();
    m.scopeZoom=EngineCamera::ScopeMagnification();m.hudSize=uint8_t(EngineCamera::HudSize());m.sprint=uint8_t(EngineCamera::SprintMode());
    m.handHit=uint8_t(EngineCamera::HandHitSetting());m.weaponHit=uint8_t(EngineCamera::WeaponHitSetting());m.hitSpeed=uint8_t(EngineCamera::HitSpeed());m.hitSound=uint8_t(EngineCamera::HitSoundSetting());m.objectSound=uint8_t(EngineCamera::ObjectSoundSetting());
    m.snapEnabled=snapEnabled;m.degrees=snapDegrees;m.movement=EngineCamera::MovementDirection();
    m.devEnabled=developerEnabled;m.devStartup=developerStartup;m.devConfigured=developerConfigured;
    auto& devWriter=DeveloperWriter();DeveloperSettings::Writer::Result devResult{};
    if(devWriter.Poll(devResult)){
        developerConfigured=devResult.configured;m.devConfigured=developerConfigured;
        if(devWriter.ApplyArrow(devResult))
            EngineCamera::SetBodyDirectionArrow((developerConfigured&DeveloperSettings::ArrowBit)!=0);
        if(devResult.ok){
            if(devWriter.changed)EngineCamera::ApplyDiagnostics(devWriter.changed,developerConfigured);
            if(devWriter.hit)EngineCamera::SetHitSound(devWriter.hit);
            if(devWriter.object)EngineCamera::SetObjectSound(devWriter.object);
            m.hitSound=uint8_t(EngineCamera::HitSoundSetting());m.objectSound=uint8_t(EngineCamera::ObjectSoundSetting());
            m.devSaved=devWriter.sequence;m.devResult=0;
        }else m.devResult=3;
    }
    if(developerEnabled){
        m.devActive=EngineCamera::ActiveDiagnostics()|(developerConfigured&DeveloperSettings::AugLogBit);
        m.devConfigured=(m.devConfigured&~WaterEffects::TrialBits)|(m.devActive&WaterEffects::TrialBits);
        m.devFull=LogState::full.load();m.devErrors=LogState::errors.load();
        m.devRecorded=LogState::recorded.load();m.devReady=1;
    }else m.devActive=unsigned(SessionTrace::crash.load())<<SessionTrace::Crash;
    if(m.devRequest!=m.devAcknowledged&&Transport::Fresh(m.hostTick,now)&&!devWriter.Busy()){
        m.devAcknowledged=m.devRequest;
        if(developerEnabled&&m.eligible&&m.blocked&&m.result!=1&&m.request==m.acknowledged&&
           DeveloperSettings::Valid(m.devMask,m.devValues,m.devHitSound,m.devObjectSound)&&
           (!m.devHitSound||m.hitSound)&&(!m.devObjectSound||m.objectSound)){
            m.devResult=1;
            try{devWriter.Queue(configPath,m.devRequest,m.devMask,m.devValues,m.devHitSound,m.devObjectSound);}
            catch(...){m.devResult=3;}
        }else m.devResult=2;
    }

    if(m.recenterRequest!=m.recenterAck&&Transport::Fresh(m.hostTick,now)){
        m.recenterAck=m.recenterRequest;
        if(m.eligible&&m.blocked)EngineCamera::Recenter();
    }
    for(size_t i=0;i<buttonCount;++i){m.bindings[i]=buttonTarget[i];m.holdMs[i]=uint32_t(buttonHoldMs[i]);m.tapTargets[i]=buttonTapTarget[i];}
    m.bindings[8]=leftTriggerTarget;m.bindings[9]=rightTriggerTarget;
    for(size_t i=0;i<buttonCount;++i)m.bindings[10+i]=buttonTapTarget[i];
    m.bindings[18]=stickUpTarget;m.bindings[19]=stickDownTarget;
    if(m.request!=m.acknowledged && Transport::Fresh(m.hostTick,now)) {
        m.acknowledged=m.request;
        bool holdsValid=!(m.holdMask>>8);for(size_t i=0;i<8;++i)if((m.holdMask&(1u<<i))&&m.requestedHoldMs[i]>5000)holdsValid=false;
        ImagePresets::Options imageChanges{m.requestedRenderPercent,{playerPages,m.requestedPages},m.requestedWheel,m.requestedWristLayout,m.requestedApartment};
        if(imageSequence)imageChanges.pages.includePrior(imagePending.pages);
        if(imageNext.Allows(imageChanges)&&m.eligible&&m.blocked&&!devWriter.Busy()&&holdsValid&&(!m.requestedObjectSound||(m.objectSound&&ObjectHitSound::ValidWire(m.requestedObjectSound)))&&(!m.requestedHitSound||(m.hitSound&&HandHitSound::ValidWire(m.requestedHitSound)))&&m.requestedHandHit<=2&&(!m.requestedHandHit||m.handHit)&&m.requestedWeaponHit<=3&&(!m.requestedWeaponHit||m.weaponHit)&&(!m.requestedHitSpeed||(m.hitSpeed&&m.requestedHitSpeed>=10&&m.requestedHitSpeed<=140))&&m.requestedSprint<=DirectionConfig::SprintWalking&&(!m.requestedSprint||m.sprint)&&(m.requestedHudSize==0||(m.requestedHudSize>=50&&m.requestedHudSize<=100))&&m.requestedLeftHanded<=2&&m.requestedSwapSticks<=2&&ImageAdjust::ValidWire(m.requestedBrightness)&&ImageAdjust::ValidWire(m.requestedContrast)&&m.requestedQuickBar<=2&&(!m.requestedQuickBar||m.quickBar)&&m.requestedCrosshair<=4&&m.requestedHandPointers<=4&&(!m.requestedHandPointers||m.handPointers)&&(m.requestedScopeZoom==0||(std::isfinite(m.requestedScopeZoom)&&m.requestedScopeZoom>=1&&m.requestedScopeZoom<=12))&&m.requestedDialogue<=1&&(!m.requestedDialogue||m.dialogueAvailable)&&m.requestedHandHud<=2&&m.requestedThrowAim<=4&&(!m.requestedThrowAim||m.throwAim)&&m.requestedMenuPointer<=2&&m.requestedMenuScroll<=2&&m.requestedThrowMarker<=2&&(!m.requestedThrowMarker||m.throwMarker)&&m.requestedCoverFollow<=2&&(!m.requestedCoverFollow||m.coverFollow)&&m.requestedImmersiveScope<=2&&(!m.requestedImmersiveScope||m.immersiveScope)&&m.requestedScopeStyle<=2&&(!m.requestedScopeStyle||m.scopeStyle)&&m.requestedScopeSteady<=81&&(!m.requestedScopeSteady||m.scopeSteady)&&m.requestedScopeShadow<=101&&(!m.requestedScopeShadow||m.scopeShadow)&&std::isfinite(m.requestedWorldScale)&&m.requestedWorldScale>=10&&m.requestedWorldScale<=1000&&m.resetBindings<=1&&DirectionConfig::Interaction::Allowed(m.interaction,m.requestedInteraction)&&m.requestedResponse<=2&&m.requestedSnap<=1&&m.requestedMovement<=3&&(m.requestedMovement!=0||m.movement==0)&&ButtonBindings::Valid(m.requestedBindings,m.bindingMask)&&SettingsMenu::ApplyAngle(m.requestedDegrees,snapDegrees,snapCounts)) {
            snapArmed=false;EngineCamera::CancelDirectSnap();
            EngineCamera::RefreshStoryProtection(configPath);
            EngineCamera::SetDialogueEnabled(m.requestedDialogue!=0);m.dialogue=m.requestedDialogue;
            if(m.requestedHandHud){EngineCamera::SetHandHudConfigured(m.requestedHandHud==2);m.handHud=m.requestedHandHud;}
            // Menu tabs (transport 24): each applies from the next frame. A throw
            // change drops any half-made hold so the next press starts clean.
            if(m.requestedThrowAim){EngineCamera::SetThrowAim(m.requestedThrowAim-1);m.throwAim=m.requestedThrowAim;}
            if(m.requestedMenuPointer){gameMenuPointer=terminalPointer=m.requestedMenuPointer==2;m.menuPointer=m.requestedMenuPointer;}
            if(m.requestedMenuScroll){stickScroll=stickScrollTerminal=m.requestedMenuScroll==2;scroller={};m.menuScroll=m.requestedMenuScroll;}
            if(m.requestedThrowMarker){EngineCamera::SetThrowMarker(m.requestedThrowMarker==2);m.throwMarker=m.requestedThrowMarker;}
            if(m.requestedThrowAim||m.requestedThrowMarker)ResetThrowHold();
            if(m.requestedCoverFollow){EngineCamera::SetCoverFollow(m.requestedCoverFollow==2);m.coverFollow=m.requestedCoverFollow;}
            if(m.requestedImmersiveScope){EngineCamera::SetImmersiveScope(m.requestedImmersiveScope==2);m.immersiveScope=m.requestedImmersiveScope;}
            if(m.requestedScopeStyle){EngineCamera::SetScopeStyle(m.requestedScopeStyle==2);m.scopeStyle=m.requestedScopeStyle;}
            if(m.requestedScopeSteady){EngineCamera::SetScopeSteady((m.requestedScopeSteady-1u)*5u);m.scopeSteady=m.requestedScopeSteady;}
            if(m.requestedScopeShadow){EngineCamera::SetScopeShadow(m.requestedScopeShadow-1u);m.scopeShadow=m.requestedScopeShadow;}
            if(m.requestedCrosshair){EngineCamera::SetCrosshair(m.requestedCrosshair);m.crosshair=m.requestedCrosshair;}
            if(m.requestedHandPointers){EngineCamera::SetHandPointers(m.requestedHandPointers);m.handPointers=m.requestedHandPointers;}
            if(m.requestedQuickBar){EngineCamera::SetQuickBar(m.requestedQuickBar==2);m.quickBar=m.requestedQuickBar;}
            if(m.requestedBrightness){imageBrightness=ImageAdjust::Decode(m.requestedBrightness);m.brightness=m.requestedBrightness;}
            if(m.requestedContrast){imageContrast=ImageAdjust::Decode(m.requestedContrast);m.contrast=m.requestedContrast;}
            EngineCamera::SetConfiguredWorldScale(m.requestedWorldScale);m.worldScale=m.requestedWorldScale;
            if(m.requestedScopeZoom!=0){EngineCamera::SetScopeMagnification(m.requestedScopeZoom);m.scopeZoom=m.requestedScopeZoom;}
            if(m.requestedHudSize){EngineCamera::SetHudSize(m.requestedHudSize);m.hudSize=m.requestedHudSize;}
            if(m.requestedHandHit){EngineCamera::SetHandHit(m.requestedHandHit);m.handHit=m.requestedHandHit;}
            if(m.requestedWeaponHit){EngineCamera::SetWeaponHit(m.requestedWeaponHit);m.weaponHit=m.requestedWeaponHit;}
            if(m.requestedHitSpeed){EngineCamera::SetHitSpeed(m.requestedHitSpeed);m.hitSpeed=m.requestedHitSpeed;}
            if(m.requestedHitSound){EngineCamera::SetHitSound(m.requestedHitSound);m.hitSound=m.requestedHitSound;}
            if(m.requestedObjectSound){EngineCamera::SetObjectSound(m.requestedObjectSound);m.objectSound=m.requestedObjectSound;}
            if(m.requestedSprint){EngineCamera::SetSprintMode(m.requestedSprint);m.sprint=m.requestedSprint;}
            EngineCamera::SetInteractionAim(m.requestedInteraction);m.interaction=m.requestedInteraction;
            if(m.resetBindings)for(auto& hold:buttonHoldMs)hold=0;
            // Hands tab (transport 30). A hold delay turned on picks up its saved tap action.
            for(size_t i=0;i<buttonCount;++i)if(m.holdMask&(1u<<i)) {
                const bool was=buttonHoldMs[i]>0;buttonHoldMs[i]=int(m.requestedHoldMs[i]);m.holdMs[i]=m.requestedHoldMs[i];
                if(!was&&buttonHoldMs[i]>0&&!(m.bindingMask&(1u<<(10+i)))){wchar_t key[48]{};swprintf_s(key,L"%lsTap",buttonSources[i].key);buttonTapTarget[i]=ParseTarget(key,0);m.bindings[10+i]=buttonTapTarget[i];}
                buttonWasDown[i]=false;buttonTapUntil[i]=buttonDownAt[i]=0;throwHold[i].Reset();
            }
            if(m.holdMask){remapActive=leftTriggerTarget!=TargetLT||rightTriggerTarget!=TargetRT;for(size_t i=0;i<buttonCount;++i)if(buttonTarget[i]!=buttonSources[i].bit||buttonHoldMs[i]>0)remapActive=true;}
            if(m.requestedSwapSticks){swapSticks=m.requestedSwapSticks==2;m.swapSticks=m.requestedSwapSticks;snapArmed=false;EngineCamera::CancelDirectSnap();}
            if(m.requestedLeftHanded) {
                EngineCamera::SetLeftHanded(m.requestedLeftHanded==2);m.leftHanded=m.requestedLeftHanded;
                // Any grip press in progress is held back until released.
                leftGrip.cancel();rightGrip.cancel();
            }
            EngineCamera::SetMovementResponse(m.requestedResponse);m.response=m.requestedResponse;
            snapEnabled=m.requestedSnap!=0;EngineCamera::SetDirectSnapEnabled(snapEnabled);m.snapEnabled=snapEnabled;
            EngineCamera::SetMovementDirection(m.requestedMovement);m.movement=m.requestedMovement;
            for(size_t i=0;i<ButtonBindings::Count;++i)if(m.bindingMask&(1u<<i))m.bindings[i]=m.requestedBindings[i];
            if(m.bindingMask){
                remapActive=false;
                for(size_t i=0;i<buttonCount;++i){
                    buttonTarget[i]=m.bindings[i];buttonTapTarget[i]=m.bindings[10+i];buttonWasDown[i]=false;buttonTapUntil[i]=buttonDownAt[i]=0;throwHold[i].Reset();
                    if(buttonTarget[i]!=buttonSources[i].bit||buttonHoldMs[i]>0)remapActive=true;
                }
                leftTriggerTarget=m.bindings[8];rightTriggerTarget=m.bindings[9];stickUpTarget=m.bindings[18];stickDownTarget=m.bindings[19];
                if(leftTriggerTarget!=TargetLT||rightTriggerTarget!=TargetRT)remapActive=true;
                quickSaveWanted=false;SyncQuickSave();
            }
            m.degrees=snapDegrees;m.result=1;
            if(!++nextSaveTicket)++nextSaveTicket; // zero is a calibration-only write
            pendingSaveTicket=nextSaveTicket;
            if(m.saved==m.request)m.saved=0;
            SettingsWriter().Queue(configPath,snapCounts,pendingSaveTicket,snapDegrees,int(snapEnabled),int(m.movement),m.bindings,m.bindingMask,int(m.response),int(m.interaction),m.resetBindings!=0,m.worldScale,int(m.dialogue),m.requestedScopeZoom!=0?m.scopeZoom:-1.f,m.requestedHandHud?int(m.requestedHandHud==2):-1,
                m.requestedThrowAim?int(m.requestedThrowAim)-1:-1,m.requestedThrowMarker?int(m.requestedThrowMarker==2):-1,
                m.requestedCoverFollow?int(m.requestedCoverFollow==2):-1,m.requestedImmersiveScope?int(m.requestedImmersiveScope==2):-1,m.requestedCrosshair?int(m.requestedCrosshair):-1,m.requestedQuickBar?int(m.requestedQuickBar==2):-1,m.requestedBrightness,m.requestedContrast,m.requestedHandPointers?int(m.requestedHandPointers):-1,
                m.requestedLeftHanded?int(m.requestedLeftHanded==2):-1,m.requestedSwapSticks?int(m.requestedSwapSticks==2):-1,
                [&]{std::array<uint32_t,8> h{};for(size_t i=0;i<8;++i)h[i]=m.requestedHoldMs[i];return h;}(),m.holdMask,m.requestedHudSize?int(m.requestedHudSize):-1,m.requestedSprint?int(m.requestedSprint):-1,
                m.requestedHandHit?int(m.requestedHandHit):-1,m.requestedWeaponHit?int(m.requestedWeaponHit):-1,m.requestedHitSpeed?int(m.requestedHitSpeed):-1,m.requestedHitSound?int(m.requestedHitSound):-1,m.requestedObjectSound?int(m.requestedObjectSound):-1,
                m.requestedScopeStyle?int(m.requestedScopeStyle==2):-1,m.requestedScopeSteady?int(m.requestedScopeSteady-1u)*5:-1,m.requestedScopeShadow?int(m.requestedScopeShadow)-1:-1,
                m.requestedMenuPointer?int(m.requestedMenuPointer==2):-1,m.requestedMenuScroll?int(m.requestedMenuScroll==2):-1,imageChanges);
            imagePending=imageChanges;imageSequence=m.acknowledged;
        } else m.result=2;
    }
    auto& writer=SettingsWriter();
    if(m.result==1&&pendingSaveTicket&&imageSequence==m.acknowledged&&writer.completed.load()==pendingSaveTicket){
        const auto completed=pendingSaveTicket;pendingSaveTicket=0;
        if(writer.failed.load()==completed)m.result=3;
        else {
            m.saved=m.acknowledged;m.result=0;
            if(imageSequence==m.saved) {
                LoadCarrySettings();
                if(imagePending.scale)m.renderPercent=imageNext.scale=imagePending.scale;
                imageNext.apartment.apply(imagePending.apartment);
                m.apartment=imageNext.apartment;
                imageNext.wheel.apply(imagePending.wheel);
                m.wheel=imageNext.wheel;
                if(imagePending.wrist){
                    m.wristLayout=imageNext.wrist=imagePending.wrist;
                    WristSettings::current=imageNext.wrist;
                }
                if(imagePending.pages.after.present()){
                    if((playerPages.flags^imagePending.pages.after.flags)&PlayerPages::gestureMask)augDelivery.interrupt();
                    m.pages=playerPages=imagePending.pages.after;
                    PlayerPages::pending.store(playerPages);
                }
                imageSequence=0;
            }
        }
    }
    const bool holdAB=MenuABHeld(now);
    const bool releasing=KeypadTouch::gesture.holding();
    const auto& cursor=NativeMenuPointer::cursorState;
    const bool touchReady=(m.pointerEligible&DeviceScreen::TouchReady)&&!m.blocked&&
        !m.pointerDown&&DeviceSurface::recent(m.hostTick,now)&&NativeMenuPointer::cursorMode;
    const auto touch=KeypadTouch::read(touchReady?device:0,now,(!cursor.down||releasing)&&!holdAB&&
        NativeMenuPointer::padInputTick.load()==NativeMenuPointer::padSeen);
    const auto touchTag=KeypadTouch::gesture.reserved()?device:0u;
    if(touchTag){
        // Tell the companion before unlocking. Keep sampling the right aim
        // privately, but never let it steer or click between fingertip taps.
        m.pointerEligible=DeviceScreen::reserveTouch(m.pointerEligible);
        m.pointerActive=m.pointerDown=0;
    }
    auto pointer=m;
    Transport::UnlockMenu(channel);
    const bool contact=pointer.pointerActive>1;
    const bool shopFinger=shopTap.step(pointer,shop,
        shop&&!holdAB&&!pointer.blocked&&GameInForeground()&&(!cursor.down||shopTap.release)&&
        NativeMenuPointer::padInputTick.load()==NativeMenuPointer::padSeen,now,ShopPanel::shortLift);
    if(contact&&!shopFinger)pointer.pointerActive=pointer.pointerDown=0;
    const bool finger=touch.hand>=0;
    if(finger){
        sample=touch.sample;
        pointer.pointerActive=1;pointer.pointerDown=touch.down;
    }else if(releasing&&cursor.down){
        // An interrupted tap still owes a button up. Never transfer its
        // button hold to a different key, ray or page.
        pointer.pointerActive=pointer.pointerDown=0;
    }
    if(surface){
        pointer.pointerX=sample.hit.x;pointer.pointerY=KeypadTouch::cursorY(sample);
        if(touch.clearHack){
            // Leave the card on withdrawal even while the ray is paused.
            pointer.pointerActive=1;pointer.pointerDown=0;
            pointer.pointerX=.5f;pointer.pointerY=.25f;
        }
        if(device!=DeviceScreen::session.pointer())pointer.pointerActive=pointer.pointerDown=0;
    }
    if(!pointer.pointerEligible)menuABTick=0;
    const bool wasDown=cursor.down;
    if(shop&&shop!=ShopPanel::visit(screenReasons))pointer.pointerActive=pointer.pointerDown=0;
    NativeMenuPointer::Update(pointer,pointer.pointerEligible!=0,now,holdAB,finger||shopFinger,touchTag);
    if(shopFinger&&pointer.pointerDown&&cursor.down&&!wasDown&&ShopPanel::haptics)
        KeypadTouch::pulses.fetch_or(1u<<shopTap.hand,std::memory_order_relaxed);
    if(finger&&touch.wheel&&cursor.engaged&&!cursor.down&&pointer.pointerActive&&
       device==DeviceScreen::session.pointer()&&GameInForeground())SendWheel(touch.wheel);
    if(finger&&!cursor.engaged)KeypadTouch::gesture={};
    if(finger&&touch.down&&cursor.down&&!wasDown&&(KeypadTouch::keypad(sample.source)?KeypadTouch::haptics:KeypadTouch::deviceHaptics))
        KeypadTouch::pulses.fetch_or(1u<<touch.hand,std::memory_order_relaxed);
    if(DeviceSurface::enabled)DeviceSurface::engage(sample,!touch.clearHack&&pointer.pointerActive&&
        (NativeMenuPointer::cursorMode?NativeMenuPointer::cursorState.engaged:NativeMenuPointer::state.positioned));
}
void OnPresent(bool capture) {
    std::lock_guard lock(guard);Install();
    // If the game stops polling the controller while F5 is held, release it here.
    if(quickSaveKey.down() && GetTickCount64()-quickSaveSyncAt>250){quickSaveWanted=false;SyncQuickSave();}
    if(capture) {
        InputLog("enabled=%d installed=%d connected=%d polls=%llu changes=%llu packet=%lu lastButtons=%04x sticks=%d,%d/%d,%d triggers=%u,%u",
            enabled,installed,connected,polls,changes,packet,previous.wButtons,previous.sThumbLX,previous.sThumbLY,
            previous.sThumbRX,previous.sThumbRY,previous.bLeftTrigger,previous.bRightTrigger);
    }
}
}
namespace GamepadBridge {
StickState LastStick() {
    StickState s{};
    std::unique_lock lock(guard,std::try_to_lock);
    if(!lock.owns_lock())return s;
    const auto now=GetTickCount64();
    s.valid=true;s.enabled=enabled;s.connected=connected;s.polls=polls;
    s.fresh=latest.tick&&now>=latest.tick&&now-latest.tick<250;s.headsetValid=latest.gamepad.valid!=0;
    s.menuBlocked=menuBlocked;s.calibrationBlocked=calibrationInputBlocked;s.swapped=swapSticks;
    s.sentX=previous.sThumbLX;s.sentY=previous.sThumbLY;s.headsetX=latest.gamepad.leftX;s.headsetY=latest.gamepad.leftY;
    return s;
}
}
