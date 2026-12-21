// Runs the actual GetHook/Read/mapping path with private transport data and
// mocked engine/Win32 input effects. No game process or physical input injection.
#include <windows.h>
#include <Xinput.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
unsigned checks{},keyDowns{},keyUps{},wheelEvents{},calibrations{},snapRequests{},throws{},sprints{};
bool foreground=true,sendSucceeds=true,calibrationBusy{},scopePulse{},physicalConnected=true;
XINPUT_GAMEPAD physicalPad{};
UINT WINAPI FakeSendInput(UINT n,LPINPUT input,int){
    for(UINT i=0;i<n;++i){
        if(input[i].type==INPUT_KEYBOARD){if(input[i].ki.dwFlags&KEYEVENTF_KEYUP)++keyUps;else ++keyDowns;}
        if(input[i].type==INPUT_MOUSE)++wheelEvents;
    }
    return sendSucceeds?n:0;
}
HWND WINAPI FakeForeground(){return reinterpret_cast<HWND>(1);}
DWORD WINAPI FakeWindowProcess(HWND,LPDWORD process){*process=foreground?GetCurrentProcessId():0;return 1;}
#define SendInput FakeSendInput
#define GetForegroundWindow FakeForeground
#define GetWindowThreadProcessId FakeWindowProcess
#include "../src/GamepadBridge.cpp"
#undef SendInput
#undef GetForegroundWindow
#undef GetWindowThreadProcessId
namespace EngineCamera {
bool SnapTurnView(float& yaw){yaw=0;return true;}
bool NativeCoverControls(){return false;}
void CancelDirectSnap(){}
bool RequestDirectSnap(float){++snapRequests;return true;}
bool ImmersiveScopeButton(){return scopePulse;}
bool IndependentPageCalibrationBusy(){return calibrationBusy;}
bool augGameplay=true;
const char* AugGestureBlock(uint64_t){return augGameplay&&!calibrationBusy&&!scopePulse?nullptr:"camera";}
void ArmHandCalibration(){++calibrations;}
bool ThrowMarkerEnabled(){return true;}
void SetThrowAiming(bool on){if(on)++throws;}
void NoteThrowRelease(uint64_t){++throws;}
void NoteDetonatePress(uint64_t){++throws;}
bool DetonateReady(){return false;}
bool LeftHandOwnsPrompt(){return false;}
bool LeftHandCarrying(){return false;}
bool RightHandCarrying(){return false;}
bool LeftHandNearWeapon(){return false;}
void SetLeftHandOnWeapon(bool){}
bool LeftHanded(){return false;}
bool TwoHandSprintBlocked(){return false;}
void SetGameSprintHeld(bool on){if(on)++sprints;}
unsigned CurrentScreenReasons(){return 0;}
// Menu settings dependencies: inert in this private controller harness.
bool DialogueEnabled(void){return {};}
bool DialogueAvailable(void){return {};}
void SetDialogueEnabled(bool){}
bool HandHudConfigured(void){return {};}
bool HandHudActive(void){return {};}
void SetHandHudConfigured(bool){}
void SetDirectSnapEnabled(bool){}
unsigned int QuickBarSetting(void){return {};}
void SetBodyDirectionArrow(bool){}
unsigned liveLogs{};
void ApplyDiagnostics(unsigned mask,unsigned bits){liveLogs=(liveLogs&~mask)|(bits&mask);}
unsigned ActiveDiagnostics(){return liveLogs;}
void SetQuickBar(bool){}
void SetLeftHanded(bool){}
void Recenter(void){}
unsigned int MovementDirection(void){return {};}
unsigned int MovementResponse(void){return {};}
unsigned int InteractionAim(void){return {};}
float ConfiguredWorldScale(void){return {};}
float ActiveWorldScale(void){return {};}
void SetConfiguredWorldScale(float){}
float ScopeMagnification(void){return {};}
bool SetScopeMagnification(float){return {};}
unsigned int HudSize(void){return {};}
bool SetHudSize(unsigned int){return {};}
unsigned int SprintMode(void){return {};}
void SetSprintMode(unsigned int){}
unsigned int HandHitSetting(void){return {};}
void SetHandHit(unsigned int){}
void RefreshStoryProtection(const wchar_t*){}
unsigned int WeaponHitSetting(void){return {};}
void SetWeaponHit(unsigned int){}
unsigned int HitSpeed(void){return {};}
void SetHitSpeed(unsigned int){}
unsigned int HitSoundSetting(void){return {};}
void SetHitSound(unsigned int){}
unsigned int ObjectSoundSetting(void){return {};}
void SetObjectSound(unsigned int){}
unsigned int ThrowAimSetting(void){return {};}
void SetThrowAim(unsigned int){}
unsigned int ThrowMarkerSetting(void){return {};}
void SetThrowMarker(bool){}
unsigned int CoverFollowSetting(void){return {};}
void SetCoverFollow(bool){}
unsigned int CrosshairSetting(void){return {};}
void SetCrosshair(unsigned int){}
unsigned int HandPointerSetting(void){return {};}
void SetHandPointers(unsigned int){}
unsigned int ImmersiveScopeSetting(void){return {};}
void SetImmersiveScope(bool){}
unsigned int ScopeStyleSetting(void){return {};}
void SetScopeStyle(bool){}
unsigned int ScopeSteadySetting(void){return {};}
void SetScopeSteady(unsigned int){}
unsigned int ScopeShadowSetting(void){return {};}
void SetScopeShadow(unsigned int){}
void SetInteractionAim(unsigned int){}
void SetMovementResponse(unsigned int){}
void SetMovementDirection(unsigned int){}
}
void Check(bool ok,const char* what){++checks;if(!ok){std::printf("FAIL %s\n",what);std::exit(1);}}
DWORD WINAPI FakeGet(DWORD,XINPUT_STATE* state){
    if(!physicalConnected)return ERROR_DEVICE_NOT_CONNECTED;
    state->Gamepad=physicalPad;state->dwPacketNumber=1;return ERROR_SUCCESS;
}
Transport::Header transport{};
Transport::Tracking tracking{};
void Feed(XINPUT_GAMEPAD vr,unsigned calibrationButtons=0,bool fresh=true){
    tracking.tick=fresh?GetTickCount64():0;tracking.gamepad.valid=fresh?1:0;
    std::memcpy(&tracking.gamepad.buttons,&vr,sizeof(vr));tracking.controllerButtons=calibrationButtons;
    Transport::WriteTracking(&transport,tracking);
}
XINPUT_GAMEPAD Poll(){
    XINPUT_STATE state{};Check(GamepadBridge::GetHook(0,&state)==ERROR_SUCCESS,"actual bridge returns virtual pad state");return state.Gamepad;
}
bool Neutral(const XINPUT_GAMEPAD& pad){const XINPUT_GAMEPAD zero{};return std::memcmp(&pad,&zero,sizeof(pad))==0;}
#include "AugGestureChecks.h"
int wmain(int argc,wchar_t** argv){
    Check(argc==2&&SetCurrentDirectoryW(argv[1]),"use isolated test log directory");
    using namespace GamepadBridge;
    originalGet=&FakeGet;channel=&transport;enabled=configured=connected=true;
    independentInputEnabled=false;
    Check(RequestIndependentPageInput()==0,"default-off API refuses input ownership");
    XINPUT_GAMEPAD vr{};vr.wButtons=XINPUT_GAMEPAD_A;Feed(vr);
    Check((Poll().wButtons&XINPUT_GAMEPAD_A)!=0,"ordinary input remains unchanged with experiment off");
    Check(!LastPickupInputDelivery().sequence,"pickup delivery observation is default off");
    EnablePickupInputObservation(true);remapActive=true;
    buttonTarget[0]=buttonTarget[2]=XINPUT_GAMEPAD_X;
    Feed(vr);XINPUT_STATE delivered{};GetHook(0,&delivered);
    auto delivery=LastPickupInputDelivery();
    Check(delivery.success&&delivery.output==reinterpret_cast<uintptr_t>(&delivered)&&delivery.sources==2&&!delivery.physicalInteract,
          "final delivery records right remapped source and exact output buffer");
    auto sequence=delivery.sequence;
    vr.wButtons=XINPUT_GAMEPAD_X;Feed(vr);Poll();delivery=LastPickupInputDelivery();
    Check(delivery.sequence>sequence&&delivery.sources==1,"left mapped source has distinct delivered poll identity");
    vr.wButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_X;Feed(vr);Poll();
    Check(LastPickupInputDelivery().sources==3,"simultaneous hands stay ambiguous");
    physicalPad.wButtons=XINPUT_GAMEPAD_X;vr.wButtons=XINPUT_GAMEPAD_A;Feed(vr);Poll();
    Check(LastPickupInputDelivery().physicalInteract&&LastPickupInputDelivery().sources==2,"physical contribution survives merge as separate evidence");
    physicalPad={};foreground=false;Feed(vr);Poll();
    Check(!LastPickupInputDelivery().sources,"focus loss withholds pickup hand association without changing original pad behavior");
    foreground=true;EnablePickupInputObservation(false);
    Check(!LastPickupInputDelivery().sequence,"disabled delivery observation exposes no old sample");
    EnablePickupInputObservation(true);
    Check(!LastPickupInputDelivery().sequence,"re-enabling observation requires a new poll");
    EnablePickupInputObservation(false);remapActive=false;buttonTarget[0]=buttonTarget[2]=0;
    Feed({});Poll();vr={};vr.wButtons=XINPUT_GAMEPAD_A;
    // Map a page button to both destructive side effects: page ownership must
    // bypass this actual mapper, not merely erase its eventual pad output.
    remapActive=true;buttonTarget[0]=TargetQuickSave|TargetHandCalibrate;
    buttonTapUntil[0]=GetTickCount64()+1000;plainPress[0]=buttonWasDown[0]=true;
    snapEnabled=snapArmed=true;independentInputEnabled=true;
    quickSaveKey.sync(true,[](bool){return true;});sendSucceeds=false;
    vr.bRightTrigger=255;vr.sThumbRX=32767;physicalPad.wButtons=XINPUT_GAMEPAD_B;
    physicalPad.bRightTrigger=255;Feed(vr);
    const auto token=RequestIndependentPageInput();Check(token!=0,"page input request allocated");
    Check(Neutral(Poll())&&IndependentPageInputStatus(token)==PageInputStatus::Requested,
          "failed key-up blocks acknowledgment and both controller outputs");
    Check(quickSaveKey.down()&&keyDowns==0&&keyUps>0,"failed F5 release is retained and never becomes a new press");
    sendSucceeds=true;Feed(vr);
    Check(Neutral(Poll())&&IndependentPageInputStatus(token)==PageInputStatus::Owned&&!quickSaveKey.down(),
          "confirmed release acknowledges ownership through actual bridge");
    Check(buttonTapUntil[0]==0&&!buttonWasDown[0]&&!plainPress[0]&&!snapArmed,
          "pending tap/detonation/snap state actually cleared");
    Check(calibrations==0&&snapRequests==0&&throws==0&&keyDowns==0&&wheelEvents==0,
          "page routing suppresses gameplay side effects before mapping");
    Check(TakeIndependentPageCommand(token)==PageInputCommand::None,"opening and held buttons generate no page command");
    Feed({});physicalPad={};Poll();
    vr={};vr.wButtons=XINPUT_GAMEPAD_A;Feed(vr);Poll();
    Check(TakeIndependentPageCommand(token)==PageInputCommand::None&&keyDowns==0&&calibrations==0,
          "A is not a page-turn command and cannot trigger mapped gameplay");
    vr={};vr.bRightTrigger=255;Feed(vr);Poll();
    Check(IndependentPageCommandPending(token)&&IndependentPageCommandPending(token),"pending queries do not consume a trigger command");
    Check(TakeIndependentPageCommand(token)==PageInputCommand::Next,"right trigger turns next page");
    Check(!IndependentPageCommandPending(token)&&IndependentPageCommandQueuedAt()!=0,"command consumption preserves enqueue timestamp and clears pending state");
    Poll();Check(TakeIndependentPageCommand(token)==PageInputCommand::None,"held page button does not repeat");
    Feed({});Poll();vr={};vr.bLeftTrigger=255;Feed(vr);Poll();
    Check(TakeIndependentPageCommand(token)==PageInputCommand::Previous,"left trigger turns previous page");
    Feed({});Poll();vr={};vr.bLeftTrigger=vr.bRightTrigger=255;Feed(vr);Poll();
    Check(TakeIndependentPageCommand(token)==PageInputCommand::None,"simultaneous triggers do not choose an arbitrary direction");
    vr={};
    Feed({});Poll();vr.wButtons=XINPUT_GAMEPAD_Y;Feed(vr);Poll();
    Check(TakeIndependentPageCommand(token)==PageInputCommand::Close,"VR right upper button uses its raw Y bit to close");
    scopePulse=true;physicalPad.wButtons=XINPUT_GAMEPAD_B;physicalPad.bRightTrigger=255;Feed(vr,3);Poll();
    Check(ReleaseIndependentPageInput(token),"matching request releases page input");
    Check(Neutral(Poll())&&!calibrationInputBlocked,"held close/trigger/calibration gesture cannot escape after close");
    Check(calibrations==0&&keyDowns==0&&throws==0&&snapRequests==0&&wheelEvents==0,
          "closing generates no mapped gameplay action");
    Feed({},0,false);physicalConnected=false;Poll();
    physicalConnected=true;Feed(vr,3);Check(Neutral(Poll()),"disconnected input is not treated as release");
    Feed({});physicalPad={};Poll();scopePulse=false;Poll();
    remapActive=false;snapEnabled=false;
    vr={};vr.bRightTrigger=255;Feed(vr);
    Check(Poll().bRightTrigger==255,"fresh trigger after real release resumes ordinary gameplay");
    // Existing user calibration is a refusal, not something the page cancels.
    Feed({});Poll();calibrationBusy=true;
    const auto rejected=RequestIndependentPageInput();Poll();
    Check(IndependentPageInputStatus(rejected)==PageInputStatus::Rejected&&calibrations==0,
          "active calibration rejects page request");
    calibrationBusy=false;
    AugGestureChecks::RunAll();
    AugGestureChecks::Bridge();
    std::printf("PASS %u actual gamepad bridge checks\n",checks);return 0;
}
