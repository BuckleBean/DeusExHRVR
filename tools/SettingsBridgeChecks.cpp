#include "LiveWorldScale.h"
// Exercise the actual game-side consumer and final XInput merge, without a game.
#include <windows.h>
#include <atomic>
// Simulate a late write failure after other keys have reached the test INI.
static std::atomic<bool> failSwap{},pauseWrite{},writePaused{};
static BOOL WINAPI TestProfileWrite(LPCWSTR section,LPCWSTR key,LPCWSTR value,LPCWSTR file){
    if(pauseWrite&&key&&!wcscmp(key,L"SnapTurnMouseCounts")){
        writePaused=true;
        for(int i=0;i<500&&pauseWrite;++i)Sleep(10);
        writePaused=false;
    }
    if(failSwap&&key&&!wcscmp(key,L"SwapSticks"))return FALSE;
    return WritePrivateProfileStringW(section,key,value,file);
}
#define WritePrivateProfileStringW TestProfileWrite
// Controller checks must never inject desktop keyboard or mouse input.
UINT WINAPI TestSendInput(UINT count,LPINPUT,int){return count;}
#define SendInput TestSendInput
#include "../src/GamepadBridge.cpp"
#undef WritePrivateProfileStringW
#undef SendInput
#include <cassert>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>
namespace EngineCamera {
unsigned storyRefreshes{};
void RefreshStoryProtection(const wchar_t*){++storyRefreshes;}
bool IndependentPageCalibrationBusy(){return false;}
const char* AugGestureBlock(uint64_t){return "camera";}
bool nativeCover{};bool NativeCoverControls(){return nativeCover;}
bool dialogue{},available=true;
bool DialogueEnabled(){return dialogue;}
bool DialogueAvailable(){return available;}
void SetDialogueEnabled(bool value){dialogue=value&&available;}
bool handHud=true,handHudActive=true;
bool HandHudConfigured(){return handHud;}bool HandHudActive(){return handHudActive;}void SetHandHudConfigured(bool value){handHud=handHudActive=value;}
// Transport 24 menu tabs: 0 = unavailable (setters then ignored, as in EngineCamera).
unsigned throwAimSetting=3,throwMarkerSetting=2,coverFollowSetting=2,scopeSetting=1;
unsigned ThrowAimSetting(){return throwAimSetting;}void SetThrowAim(unsigned s){if(throwAimSetting&&s<=3)throwAimSetting=s+1;}
unsigned ThrowMarkerSetting(){return throwMarkerSetting;}void SetThrowMarker(bool v){if(throwMarkerSetting)throwMarkerSetting=v?2:1;}
unsigned crosshairSetting=3;unsigned CrosshairSetting(){return crosshairSetting;}void SetCrosshair(unsigned v){crosshairSetting=v;}
unsigned handPointerSetting=4;unsigned HandPointerSetting(){return handPointerSetting;}void SetHandPointers(unsigned v){handPointerSetting=v;}
unsigned CoverFollowSetting(){return coverFollowSetting;}void SetCoverFollow(bool v){if(coverFollowSetting)coverFollowSetting=v?2:1;}
unsigned ImmersiveScopeSetting(){return scopeSetting;}void SetImmersiveScope(bool v){if(scopeSetting)scopeSetting=v?2:1;}
// Transport 40: scope style (0 unavailable, 1 full view, 2 lens), steadying and shadow in percent.
unsigned styleSetting=2,steadyPercent=200,shadowPercent=0;bool lensAvailable=true;
unsigned ScopeStyleSetting(){return lensAvailable?styleSetting:0;}void SetScopeStyle(bool v){if(lensAvailable)styleSetting=v?2:1;}
unsigned ScopeSteadySetting(){return lensAvailable?steadyPercent/5+1:0;}void SetScopeSteady(unsigned v){if(lensAvailable&&v<=400)steadyPercent=v;}
unsigned ScopeShadowSetting(){return lensAvailable?shadowPercent+1:0;}void SetScopeShadow(unsigned v){if(lensAvailable&&v<=100)shadowPercent=v;}
LiveWorldScale scale;
float ConfiguredWorldScale(){return scale.Configured();}
float ActiveWorldScale(){return scale.Active();}
void SetConfiguredWorldScale(float value){scale.Request(value);}
float zoom=4;
float ScopeMagnification(){return zoom;}
bool SetScopeMagnification(float value){if(!(value>=1&&value<=12))return false;zoom=value;return true;}
unsigned hudSize=100;
unsigned HudSize(){return hudSize;}
bool SetHudSize(unsigned value){if(value<50||value>100)return false;hudSize=value;return true;}
unsigned sprintMode=5;
unsigned SprintMode(){return sprintMode;}
void SetSprintMode(unsigned value){sprintMode=value;}
unsigned handHit=1,weaponHit=1,hitSpeed=50;
unsigned HandHitSetting(){return handHit;}void SetHandHit(unsigned value){handHit=value;}
unsigned WeaponHitSetting(){return weaponHit;}void SetWeaponHit(unsigned value){weaponHit=value;}
unsigned HitSpeed(){return hitSpeed;}void SetHitSpeed(unsigned value){hitSpeed=value;}
unsigned hitSound=20;unsigned HitSoundSetting(){return hitSound;}void SetHitSound(unsigned value){hitSound=value;}
unsigned objectSound=10;unsigned ObjectSoundSetting(){return objectSound;}void SetObjectSound(unsigned value){objectSound=value;}
unsigned interaction{};
unsigned InteractionAim(){return interaction;}
void SetInteractionAim(unsigned value){interaction=value;}
unsigned response{};
unsigned MovementResponse(){return response;}
void SetMovementResponse(unsigned value){response=value;}
unsigned movement{};
unsigned MovementDirection(){return movement;}
void SetMovementDirection(unsigned value){movement=value;}
unsigned reasons=2;
bool throwMarker{},throwAiming{};uint64_t throwHeld{};
bool ThrowMarkerEnabled(){return throwMarker;}void SetThrowAiming(bool v){throwAiming=v;}void NoteThrowRelease(uint64_t ms){throwHeld=ms;}
bool detonate{};uint64_t detonateHeld{};
bool leftOwns{};bool LeftHandOwnsPrompt(){return leftOwns;}
bool leftCarry{},rightCarry{},handThrow=true;
CarryState CurrentCarry(){return {leftCarry||rightCarry,leftCarry,handThrow};}
bool leftNear{},leftOnWeapon{};bool LeftHandNearWeapon(){return leftNear;}void SetLeftHandOnWeapon(bool v){leftOnWeapon=v;}bool gameSprint{};void SetGameSprintHeld(bool v){gameSprint=v;}
bool TwoHandSprintBlocked(){return gameSprint;}
bool leftHanded{};bool LeftHanded(){return leftHanded;}void SetLeftHanded(bool v){leftHanded=v;}
bool DetonateReady(){return detonate;}void NoteDetonatePress(uint64_t ms){detonateHeld=ms;}
unsigned CurrentScreenReasons(){return reasons;}
bool SnapTurnView(float&){return reasons==0;}
bool directEnabled{},directPending{};
void SetDirectSnapEnabled(bool value){directEnabled=value;directPending=false;}
void CancelDirectSnap(){directPending=false;}
bool RequestDirectSnap(float){return true;}
int QuickBarAutoHide(bool){return 1;}
unsigned quickBarSetting=1;unsigned QuickBarSetting(){return quickBarSetting;}void SetBodyDirectionArrow(bool){}
unsigned liveLogs{};
void ApplyDiagnostics(unsigned mask,unsigned bits){liveLogs=(liveLogs&~mask)|(bits&mask);}
unsigned ActiveDiagnostics(){return liveLogs;}
void SetQuickBar(bool v){quickBarSetting=v?2:1;}
bool ImmersiveScopeButton(){return false;}
void ArmHandCalibration(){}
unsigned recenterCount{};void Recenter(){++recenterCount;}
}
XINPUT_GAMEPAD physical{};
DWORD WINAPI RealGet(DWORD,XINPUT_STATE* s){*s={};s->Gamepad=physical;return ERROR_SUCCESS;}
bool ReadVR(XINPUT_GAMEPAD& pad){XINPUT_GAMEPAD physicalSample{};return GamepadBridge::Read(pad,physicalSample,false);}
#include "KeypadTouchChecks.inl"
#include "SettingsRetryChecks.inl"
#include "SettingsRestartChecks.inl"
int wmain(int argc,wchar_t** argv) {
    if(argc==3&&!wcscmp(argv[2],L"retry"))return CheckSettingsRetry(argv[1])?0:1;
    if(argc==3&&!wcscmp(argv[2],L"restart"))return CheckSettingsRestart(argv[1])?0:1;
    CheckKeypadTouch();
    EngineCamera::scale.Request(300);EngineCamera::scale.BeginCamera();
    assert(argc==2);std::filesystem::path dir=argv[1];std::filesystem::create_directories(dir);
    auto path=std::filesystem::absolute(dir/L"bridge-test.ini");
    {std::ofstream f(path);f<<"[VR]\nSnapTurn=1\nSnapTurnDegrees=30\nSnapTurnMouseCounts=300\n[Buttons]\nLeftX=Start\n";}
    Transport::Header h{};h.menu.requestedWorldScale=300;GamepadBridge::SetChannel(&h);
    wcscpy_s(GamepadBridge::configPath,path.c_str());GamepadBridge::LoadSnap();
    // SetChannel ran before the fixture replaced the process INI path.
    GamepadBridge::imageNext.apartment=ApartmentSettings::Read(path.c_str());
    GamepadBridge::originalGet=RealGet;
    GamepadBridge::MenuTick(8);assert(!h.menu.eligible&&h.menu.pointerEligible);
    GamepadBridge::MenuTick(8|4);assert(!h.menu.eligible&&!h.menu.pointerEligible);
    GamepadBridge::MenuTick(2);assert(h.menu.eligible&&h.menu.snapEnabled&&h.menu.degrees==30);
    h.menu.hostTick=GetTickCount64();h.menu.blocked=1;h.menu.recenterRequest=1;
    GamepadBridge::MenuTick(2);assert(EngineCamera::recenterCount==1&&h.menu.recenterAck==1);
    GamepadBridge::MenuTick(2);assert(EngineCamera::recenterCount==1);
    h.menu.recenterRequest=2;GamepadBridge::MenuTick(0);assert(EngineCamera::recenterCount==1&&h.menu.recenterAck==2);
    h.menu.recenterRequest=3;h.menu.hostTick=1;GamepadBridge::MenuTick(2);assert(h.menu.recenterAck==2);
    h.menu.recenterRequest=2;
    auto request=[&](uint32_t id,float angle,unsigned reasons=2){
        h.menu.hostTick=GetTickCount64();h.menu.blocked=1;h.menu.request=id;h.menu.requestedDegrees=angle;h.menu.requestedSnap=1;GamepadBridge::MenuTick(reasons);
    };
    assert(WritePrivateProfileStringW(L"VR",L"CarryGripDrop",L"0",path.c_str()));
    assert(WritePrivateProfileStringW(L"VR",L"CarriedBoxGrip",L"0",path.c_str()));
    request(1,45);assert(h.menu.acknowledged==1&&h.menu.degrees==45&&GamepadBridge::snapCounts==450);
    request(1,90);assert(h.menu.degrees==45); // duplicate request cannot reapply
    for(int n=0;n<200&&h.menu.saved!=1;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==1&&h.menu.result==0);
    assert(!GamepadBridge::carryGripDrop&&!GamepadBridge::CarriedBoxGripEnabled());
    assert(WritePrivateProfileStringW(L"VR",L"CarriedBoxGrip",nullptr,path.c_str()));
    assert(WritePrivateProfileStringW(L"VR",L"CarryGripDrop",nullptr,path.c_str()));
    assert(GetPrivateProfileIntW(L"VR",L"SnapTurnDegrees",0,path.c_str())==45);
    request(2,181);assert(h.menu.result==2&&h.menu.degrees==45);
    request(3,60,0);assert(h.menu.result==2&&h.menu.degrees==45);
    h.menu.hostTick=1;h.menu.request=4;h.menu.requestedDegrees=60;
    GamepadBridge::MenuTick(2);assert(h.menu.acknowledged==3); // stale request
    // Mixed physical + virtual input is blocked, including when virtual input goes inactive.
    Transport::Tracking t{};t.tick=GetTickCount64();t.gamepad.valid=1;t.gamepad.buttons=XINPUT_GAMEPAD_A;
    Transport::WriteTracking(&h,t);h.menu.hostTick=t.tick;h.menu.blocked=1;
    physical.wButtons=XINPUT_GAMEPAD_A;XINPUT_STATE state{};
    assert(GamepadBridge::GetHook(0,&state)==ERROR_SUCCESS&&!state.Gamepad.wButtons);
    t.gamepad.valid=0;Transport::WriteTracking(&h,t);
    assert(GamepadBridge::GetHook(0,&state)==ERROR_SUCCESS&&!state.Gamepad.wButtons);
    h.menu.blocked=0;assert(GamepadBridge::GetHook(0,&state)==ERROR_SUCCESS&&!state.Gamepad.wButtons);
    physical={};GamepadBridge::GetHook(0,&state);
    physical.wButtons=XINPUT_GAMEPAD_A;GamepadBridge::GetHook(0,&state);assert(state.Gamepad.wButtons==XINPUT_GAMEPAD_A);
    physical.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER;GamepadBridge::GetHook(0,&state);assert(EngineCamera::gameSprint);
    physical={};GamepadBridge::GetHook(0,&state);assert(!EngineCamera::gameSprint);
    // A stale host must not hold game input forever.
    h.menu.blocked=1;h.menu.hostTick=1;physical={};GamepadBridge::GetHook(0,&state);assert(!GamepadBridge::menuBlocked);
    auto missing=std::filesystem::absolute(dir/L"missing-parent"/L"not-an-ini.ini");
    wcscpy_s(GamepadBridge::configPath,missing.c_str());request(5,60);
    for(int n=0;n<200&&h.menu.result!=3;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.acknowledged==5&&h.menu.result==3&&h.menu.saved!=5&&h.menu.degrees==60);
    wcscpy_s(GamepadBridge::configPath,path.c_str());
    auto oldCounts=GamepadBridge::snapCounts;auto oldAngle=GamepadBridge::snapDegrees;
    h.menu.hostTick=GetTickCount64();h.menu.request=6;h.menu.requestedSnap=0;h.menu.requestedDegrees=oldAngle;
    EngineCamera::directPending=GamepadBridge::snapArmed=true;
    GamepadBridge::MenuTick(2);
    assert(!h.menu.snapEnabled&&!GamepadBridge::snapEnabled&&GamepadBridge::snapCounts==oldCounts);
    assert(!EngineCamera::directPending&&!EngineCamera::directEnabled&&!GamepadBridge::snapArmed);
    for(int n=0;n<200&&h.menu.saved!=6;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==6&&GetPrivateProfileIntW(L"VR",L"SnapTurn",2,path.c_str())==0);
    assert(GamepadBridge::carryGripDrop&&GamepadBridge::CarriedBoxGripEnabled());
    GamepadBridge::LoadSnap();assert(!GamepadBridge::snapEnabled&&GamepadBridge::snapDegrees==oldAngle);
    request(7,oldAngle);assert(h.menu.snapEnabled&&GamepadBridge::snapCounts==oldCounts);
    for(int n=0;n<200&&h.menu.saved!=7;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==7&&GetPrivateProfileIntW(L"VR",L"SnapTurn",2,path.c_str())==1);
    GamepadBridge::LoadSnap();assert(GamepadBridge::snapEnabled&&GamepadBridge::snapDegrees==oldAngle);
    h.menu.request=8;h.menu.requestedSnap=2;h.menu.hostTick=GetTickCount64();GamepadBridge::MenuTick(2);
    assert(h.menu.result==2&&h.menu.snapEnabled&&GamepadBridge::snapCounts==oldCounts);
    h.menu.requestedSnap=1;
    for(unsigned mode : {1u,3u,2u}){
        auto id=10+mode;h.menu.hostTick=GetTickCount64();h.menu.request=id;h.menu.requestedMovement=mode;
        GamepadBridge::MenuTick(2);assert(h.menu.movement==mode&&EngineCamera::movement==mode);
        for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
        assert(h.menu.saved==id&&unsigned(DirectionConfig::Read(path.c_str(),L"MovementDirection"))==mode);
    }
    h.menu.request=20;h.menu.requestedMovement=4;h.menu.hostTick=GetTickCount64();GamepadBridge::MenuTick(2);
    assert(h.menu.result==2&&EngineCamera::movement==2);
    // Real config loader, live remapper and persistence: preserve tap/hold,
    // screen layout and right-stick directions while changing selected inputs.
    {
        using namespace GamepadBridge;
        constexpr WORD A=XINPUT_GAMEPAD_A,B=XINPUT_GAMEPAD_B,X=XINPUT_GAMEPAD_X,Y=XINPUT_GAMEPAD_Y;
        constexpr WORD grip=XINPUT_GAMEPAD_RIGHT_SHOULDER;
        auto screen=[&](WORD raw,bool frame=false){
            latest.reserved=Transport::PackGrips(.25f,.75f)|(frame?Transport::FrameFaceButtons:0u);
            XINPUT_GAMEPAD pad{};pad.wButtons=raw;pad.bRightTrigger=197;
            ApplyScreenButtons(pad);
            assert(pad.bRightTrigger==197);
            return pad.wButtons;
        };
        LoadButtons();
        assert(screen(A)==A&&screen(X)==X&&screen(Y)==B&&screen(B)==Y&&screen(grip)==X);
        assert(screen(Y,true)==Y&&screen(B,true)==B&&screen(grip,true)==X&&screen(Y)==B);
        assert(buttonTarget[1]==Y&&buttonTarget[3]==B&&buttonTarget[5]==grip);
        auto set=[&](const wchar_t* key,const wchar_t* value){
            assert(WritePrivateProfileStringW(L"ScreenButtons",key,value,path.c_str()));
        };
        set(L"RightB",L"Y");LoadButtons();
        assert(screen(Y)==Y&&screen(B)==B&&screen(grip)==X);
        set(L"RightB",nullptr);set(L"LeftY",L"B");LoadButtons();
        assert(screen(Y)==Y&&screen(B)==B);
        set(L"RightB",L"None");set(L"LeftY",L"A");set(L"RightGrip",L"RB");
        set(L"LeftTrigger",L"Y");LoadButtons();
        assert(!screen(Y)&&screen(B)==A&&screen(grip)==grip&&screen(B,true)==A&&!screen(Y,true));
        assert(screenLeftTrigger==Y);
        set(L"RightB",L"B");set(L"LeftY",L"Y");LoadButtons();
        assert(screen(Y,true)==B&&screen(B,true)==Y);
        assert(WritePrivateProfileStringW(L"ScreenButtons",nullptr,nullptr,path.c_str()));
        latest.reserved=0;
        puts("PASS default menu letters and grip, native Frame, gameplay isolation, partial and explicit overrides");
    }
    WritePrivateProfileStringW(L"Buttons",L"RightAHoldMs",L"300",path.c_str());
    WritePrivateProfileStringW(L"Buttons",L"RightATap",L"QuickSave",path.c_str());
    WritePrivateProfileStringW(L"Buttons",L"RightStickUp",L"A",path.c_str());
    WritePrivateProfileStringW(L"ScreenButtons",L"RightA",L"X",path.c_str());
    GamepadBridge::LoadButtons();GamepadBridge::MenuTick(2);
    assert(h.menu.bindings[2]==XINPUT_GAMEPAD_START&&h.menu.holdMs[0]==300&&h.menu.tapTargets[0]==(1u<<18));
    h.menu.requestedMovement=2;h.menu.requestedBindings=h.menu.bindings;
    h.menu.requestedBindings[2]=XINPUT_GAMEPAD_A;h.menu.requestedBindings[9]=GamepadBridge::TargetLT;
    h.menu.bindingMask=(1u<<2)|(1u<<9);h.menu.request=21;h.menu.hostTick=GetTickCount64();
    GamepadBridge::buttonWasDown[2]=true;GamepadBridge::buttonTapUntil[2]=GetTickCount64()+1000;
    GamepadBridge::MenuTick(2);
    assert(h.menu.result==1&&!GamepadBridge::buttonWasDown[2]&&!GamepadBridge::buttonTapUntil[2]);
    assert(GamepadBridge::buttonHoldMs[0]==300&&GamepadBridge::buttonTapTarget[0]==(1u<<18));
    EngineCamera::reasons=0;XINPUT_GAMEPAD mapped{};mapped.wButtons=XINPUT_GAMEPAD_X;mapped.bRightTrigger=200;
    GamepadBridge::ApplyButtons(mapped);assert(mapped.wButtons==XINPUT_GAMEPAD_A&&mapped.bLeftTrigger==200&&!mapped.bRightTrigger);
    EngineCamera::nativeCover=true;mapped={};mapped.wButtons=XINPUT_GAMEPAD_X;mapped.bRightTrigger=200;
    mapped.sThumbRX=12345;mapped.sThumbRY=-23456;
    GamepadBridge::ApplyButtons(mapped);
    assert(mapped.wButtons==XINPUT_GAMEPAD_A&&mapped.bLeftTrigger==200&&!mapped.bRightTrigger);
    assert(mapped.sThumbRX==12345&&mapped.sThumbRY==-23456);
    EngineCamera::nativeCover=false;
    EngineCamera::reasons=2;mapped={};mapped.wButtons=XINPUT_GAMEPAD_A;GamepadBridge::ApplyButtons(mapped);
    assert(mapped.wButtons==XINPUT_GAMEPAD_X); // independent screen mapping
    for(int n=0;n<200&&h.menu.saved!=21;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==21);GamepadBridge::LoadButtons();
    assert(GamepadBridge::buttonTarget[2]==XINPUT_GAMEPAD_A&&GamepadBridge::rightTriggerTarget==GamepadBridge::TargetLT);
    assert(GamepadBridge::buttonHoldMs[0]==300&&GamepadBridge::buttonTapTarget[0]==(1u<<18)&&GamepadBridge::stickUpTarget==XINPUT_GAMEPAD_A);
    assert(GamepadBridge::screenTarget[0]==XINPUT_GAMEPAD_X);
    // Trigger-to-button and unassigned targets use the existing threshold;
    // returning to default targets recomputes remap activation on reload.
    EngineCamera::reasons=0;
    GamepadBridge::rightTriggerTarget=XINPUT_GAMEPAD_A;
    mapped={};mapped.bRightTrigger=127;GamepadBridge::ApplyButtons(mapped);assert(!mapped.wButtons&&!mapped.bRightTrigger);
    mapped={};mapped.bRightTrigger=128;GamepadBridge::ApplyButtons(mapped);assert(mapped.wButtons==XINPUT_GAMEPAD_A);
    GamepadBridge::rightTriggerTarget=0;mapped={};mapped.bRightTrigger=255;GamepadBridge::ApplyButtons(mapped);assert(!mapped.wButtons&&!mapped.bRightTrigger);
    EngineCamera::reasons=2;GamepadBridge::LoadButtons();
    // Invalid binding requests must not partially change the angle or layout.
    h.menu.request=22;h.menu.hostTick=GetTickCount64();h.menu.requestedBindings[2]=0xffffffff;h.menu.requestedDegrees=90;
    GamepadBridge::MenuTick(2);assert(h.menu.result==2&&GamepadBridge::snapDegrees==oldAngle&&GamepadBridge::buttonTarget[2]==XINPUT_GAMEPAD_A);
    h.menu.request=23;h.menu.bindingMask=1u<<20;h.menu.hostTick=GetTickCount64();GamepadBridge::MenuTick(2);assert(h.menu.result==2);
    // Tap and right-stick mappings round-trip through the real consumer.
    h.menu.requestedDegrees=oldAngle;h.menu.requestedBindings=h.menu.bindings;
    h.menu.requestedBindings[10]=XINPUT_GAMEPAD_X;h.menu.requestedBindings[18]=XINPUT_GAMEPAD_B;
    h.menu.bindingMask=(1u<<10)|(1u<<18);h.menu.request=24;h.menu.hostTick=GetTickCount64();
    GamepadBridge::MenuTick(2);assert(GamepadBridge::buttonTapTarget[0]==XINPUT_GAMEPAD_X&&GamepadBridge::stickUpTarget==XINPUT_GAMEPAD_B);
    for(int n=0;n<200&&h.menu.saved!=24;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==24);GamepadBridge::LoadButtons();
    assert(GamepadBridge::buttonTapTarget[0]==XINPUT_GAMEPAD_X&&GamepadBridge::stickUpTarget==XINPUT_GAMEPAD_B&&GamepadBridge::buttonHoldMs[0]==300);
    h.menu.bindingMask=0;h.menu.request=25;h.menu.hostTick=GetTickCount64();h.menu.requestedResponse=1;
    GamepadBridge::MenuTick(2);assert(h.menu.response==1&&EngineCamera::response==1);
    for(int n=0;n<200&&h.menu.saved!=25;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==25&&GetPrivateProfileIntW(L"VR",L"MovementResponse",0,path.c_str())==1);
    h.menu.request=26;h.menu.hostTick=GetTickCount64();h.menu.requestedResponse=3;
    GamepadBridge::MenuTick(2);assert(h.menu.result==2&&EngineCamera::response==1);
    h.menu.request=27;h.menu.hostTick=GetTickCount64();h.menu.requestedResponse=1;
    h.menu.requestedInteraction=1;h.menu.resetBindings=1;
    h.menu.requestedBindings=ButtonBindings::Defaults;h.menu.bindingMask=(1u<<ButtonBindings::Count)-1;
    GamepadBridge::MenuTick(2);assert(EngineCamera::interaction==1&&GamepadBridge::buttonHoldMs[0]==0);
    for(int n=0;n<200&&h.menu.saved!=27;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==27);GamepadBridge::LoadButtons();
    assert(!GamepadBridge::remapActive&&!GamepadBridge::buttonHoldMs[0]&&!GamepadBridge::buttonTapTarget[0]&&!GamepadBridge::stickUpTarget);
    assert(GamepadBridge::screenTarget[0]==XINPUT_GAMEPAD_X);
    assert(DirectionConfig::Read(path.c_str(),L"InteractionAim")==DirectionConfig::Source::Headset);
    h.menu.request=28;h.menu.hostTick=GetTickCount64();h.menu.requestedInteraction=5;
    GamepadBridge::MenuTick(2);assert(h.menu.result==2&&EngineCamera::interaction==1);
    {
        namespace Method=DirectionConfig::Interaction;
        const auto keys=h.menu.bindings;
        h.menu.resetBindings=0;h.menu.bindingMask=0;
        unsigned seq=9200;
        for(unsigned method:{4u,2u,1u,4u,1u}){
            h.menu.requestedInteraction=method;
            request(++seq,45);
            for(int n=0;n<200&&h.menu.saved!=seq;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==seq&&h.menu.interaction==method&&EngineCamera::interaction==method);
            assert(Method::ReadMethod(path.c_str())==method&&keys==h.menu.bindings);
            assert(DirectionConfig::Read(path.c_str(),L"InteractionAim")==Method::Primary(method));
            if(method!=1)assert(GetPrivateProfileIntW(L"VR",L"LeftHandInteract",9,path.c_str())==unsigned(method==4));
        }
        assert(WritePrivateProfileStringW(L"VR",L"LeftHandInteract",nullptr,path.c_str()));
        assert(WritePrivateProfileStringW(L"VR",L"InteractionAim",L"RightController",path.c_str()));
        assert(Method::ReadMethod(path.c_str())==4&&Method::WriteMethod(path.c_str(),4));
        assert(GetPrivateProfileIntW(L"VR",L"LeftHandInteract",9,path.c_str())==9);
        for(unsigned custom:{0u,3u}){
            assert(WritePrivateProfileStringW(L"VR",L"InteractionAim",DirectionConfig::Value(custom),path.c_str()));
            assert(Method::ReadMethod(path.c_str())==custom&&Method::WriteMethod(path.c_str(),custom));
            assert(!Method::Allowed(4,custom)&&Method::Allowed(custom,4));
        }
        assert(Method::WriteMethod(path.c_str(),1));
        puts("PASS Interaction method live selection, persistence, aliases, custom INI and unchanged bindings");
    }
    h.menu.request=29;h.menu.hostTick=GetTickCount64();h.menu.requestedInteraction=1;h.menu.resetBindings=0;h.menu.bindingMask=0;h.menu.requestedWorldScale=272.727f;
    GamepadBridge::MenuTick(2);assert(h.menu.worldScale==272.727f&&h.menu.activeWorldScale==300);
    // Calibration writes must not drop the pending scale.
    SettingsWriter().Queue(path.c_str(),GamepadBridge::snapCounts);
    for(int n=0;n<200&&h.menu.saved!=29;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==29&&EngineCamera::ActiveWorldScale()==300);
    // Resume consumes the real pending-scale object; next menu tick reports it.
    EngineCamera::scale.BeginCamera();GamepadBridge::MenuTick(2);
    assert(h.menu.activeWorldScale==272.727f);
    wchar_t scaleText[40];GetPrivateProfileStringW(L"VR",L"WorldUnitsPerMetre",L"",scaleText,40,path.c_str());assert(std::abs(_wtof(scaleText)-272.727)<.001);
    for(float bad : {0.f,1001.f,std::numeric_limits<float>::quiet_NaN()}){
        ++h.menu.request;h.menu.hostTick=GetTickCount64();h.menu.requestedWorldScale=bad;
        GamepadBridge::MenuTick(2);assert(h.menu.result==2&&EngineCamera::ConfiguredWorldScale()==272.727f);
    }
    // Visual interaction observes remapped output, not raw X.
    EngineCamera::reasons=0;h.menu.blocked=0;GamepadBridge::menuGate={};
    GamepadBridge::EnableInteractionVisual(true);GamepadBridge::enabled=true;
    {
        EngineCamera::reasons=1;
        const auto savedA=GamepadBridge::screenTarget[0];
        const bool screenRemap=GamepadBridge::screenRemapActive;
        GamepadBridge::screenRemapActive=true;
        auto pollMenu=[&](WORD vr,WORD realButtons=0){
            t={};t.tick=GetTickCount64();t.gamepad.valid=1;t.gamepad.buttons=vr;
            Transport::WriteTracking(&h,t);physical.wButtons=realButtons;
            assert(GamepadBridge::GetHook(0,&state)==ERROR_SUCCESS);
            return state.Gamepad.wButtons;
        };
        GamepadBridge::screenTarget[0]=XINPUT_GAMEPAD_X;
        assert(pollMenu(XINPUT_GAMEPAD_A)==XINPUT_GAMEPAD_X&&!GamepadBridge::MenuABHeld(t.tick));
        assert(pollMenu(XINPUT_GAMEPAD_A,XINPUT_GAMEPAD_B)==(XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_B));
        assert(GamepadBridge::MenuABHeld(t.tick)&&!GamepadBridge::MenuABHeld(t.tick+250));
        GamepadBridge::screenTarget[0]=XINPUT_GAMEPAD_B;
        for(int press=0;press<2;++press){
            assert(!pollMenu(0)&&!GamepadBridge::MenuABHeld(t.tick));
            assert(pollMenu(XINPUT_GAMEPAD_A)==XINPUT_GAMEPAD_B&&GamepadBridge::MenuABHeld(t.tick));
        }
        GamepadBridge::menuPointerProtectAB=false;
        assert(pollMenu(XINPUT_GAMEPAD_A)==XINPUT_GAMEPAD_B&&!GamepadBridge::MenuABHeld(t.tick));
        GamepadBridge::menuPointerProtectAB=true;
        GamepadBridge::MenuTick(0);assert(!GamepadBridge::MenuABHeld(t.tick));
        pollMenu(0);EngineCamera::reasons=0;
        GamepadBridge::screenTarget[0]=savedA;GamepadBridge::screenRemapActive=screenRemap;
        puts("PASS mapped menu A/B protection, mixed input, expiry, rapid presses, off switch and exit");
    }
    {
        using namespace GamepadBridge;
        const auto saved0=screenTarget[0],saved1=screenTarget[1],saved5=screenTarget[5];
        const auto savedRT=screenRightTrigger;
        const bool wasRemapped=screenRemapActive;
        constexpr WORD A=XINPUT_GAMEPAD_A,B=XINPUT_GAMEPAD_B,X=XINPUT_GAMEPAD_X;
        constexpr WORD gripBit=XINPUT_GAMEPAD_RIGHT_SHOULDER;
        screenRemapActive=true;screenTarget[0]=A;screenTarget[1]=B;screenTarget[5]=X;
        screenRightTrigger=X;
        auto sample=[&](unsigned reason,WORD source,BYTE rt=0){
            EngineCamera::reasons=reason;
            XINPUT_GAMEPAD p{};p.wButtons=source;p.bRightTrigger=rt;ApplyButtons(p);
            return p.wButtons;
        };
        NoteDialogue(true);
        for(WORD button:{A,gripBit}){
            const WORD other=button==A?gripBit:A;
            sample(0,button);assert(!sample(1,button));
            assert(sample(1,button|other)==(button==A?X:A));
            assert(!sample(1,button));sample(1,0);
            assert(sample(1,button)==(button==A?A:X));sample(1,0);
        }
        sample(0,0,255);assert(!sample(1,0,255));sample(1,0);
        assert(sample(1,0,255)==X);sample(1,0);
        sample(0,0);assert(sample(1,A)==A);sample(1,0);
        NoteDialogue(false);
        sample(0,gripBit);assert(sample(1,gripBit)==X);sample(1,0);
        const auto savedB=buttonTarget[1];buttonTarget[1]=XINPUT_GAMEPAD_Y;
        for(unsigned r:{1u,2u,8u,32u}){
            assert(sample(r,XINPUT_GAMEPAD_Y)==B);
            assert(!sample(0,XINPUT_GAMEPAD_Y));sample(0,0);
            assert(sample(0,XINPUT_GAMEPAD_Y)==XINPUT_GAMEPAD_Y);sample(0,0);
        }
        // Quest right B arrives as raw Y. Menu B should work even while the
        // camera reports gameplay, and its release must not trigger holstering.
        struct Loot {
            unsigned wrapper=5,actor=7;
            bool global(unsigned key,unsigned& v)const{v=8;return key==0x1a07b1c;}
            bool field(unsigned base,unsigned offset,unsigned,unsigned& v)const{
                if(base==1||base==2){v=offset==8?wrapper:3;return offset==8||offset==16;}
                if(base==3&&offset==4){v=actor;return true;}
                if(base==8&&!offset){v=9;return true;}
                if(base==9&&offset==4){v=7;return true;}
                return false;
            }
        } loot;
        auto& search=SearchMenu::session;
        constexpr WORD rightB=XINPUT_GAMEPAD_Y;
        search.opened(loot,1,4);assert(!search.active());
        loot.actor=6;search.opened(loot,1,3);assert(!search.active());
        loot.actor=7;loot.wrapper=0;search.opened(loot,1,3);assert(!search.active());
        loot.wrapper=5;
        sample(0,gripBit);search.opened(loot,1,3);assert(search.active());
        assert(!sample(0,gripBit));assert(sample(0,gripBit|A)==A);sample(0,0);
        assert(sample(0,gripBit)==X);sample(0,0);
        // Check the final XInput merge, including an untouched physical pad.
        auto merged=[&](WORD vr,WORD real){
            t={};t.tick=GetTickCount64();t.gamepad.valid=1;t.gamepad.buttons=vr;
            Transport::WriteTracking(&h,t);physical.wButtons=real;
            assert(GamepadBridge::GetHook(0,&state)==ERROR_SUCCESS);
            return state.Gamepad.wButtons;
        };
        search.updated(loot,1);assert(merged(rightB,XINPUT_GAMEPAD_Y)==(B|XINPUT_GAMEPAD_Y));
        assert(merged(rightB,0)==B);
        loot.wrapper=0;search.updated(loot,1);assert(!search.active());
        assert(!merged(rightB,0));merged(0,0);
        assert(sample(0,rightB)==rightB);sample(0,0);
        loot.wrapper=5;sample(0,0,255);search.opened(loot,1,3);
        assert(!sample(0,0,255));sample(0,0);
        search.opened(loot,2,3);search.clear(1);assert(search.active());
        screenTarget[1]=X;assert(sample(0,rightB)==X);sample(0,0);
        screenTarget[1]=B;search.clear(2);assert(!search.active());sample(0,0);
        puts("PASS Search follows menu bindings on the world HUD, local owner, close, replacement and held inputs");
        XINPUT_GAMEPAD axis{};axis.sThumbRY=30000;handoff.scroll=1;
        handoff.stick(axis,true);assert(!axis.sThumbRY);
        axis.sThumbRY=-30000;handoff.stick(axis,true);assert(axis.sThumbRY==-30000&&!handoff.scroll);
        menuWaitForRelease=false;NoteDialogue(true);
        sample(0,gripBit);assert(sample(1,gripBit)==X);
        sample(1,XINPUT_GAMEPAD_Y);assert(sample(0,XINPUT_GAMEPAD_Y)==XINPUT_GAMEPAD_Y);
        sample(0,0);NoteDialogue(false);menuWaitForRelease=true;
        screenTarget[0]=saved0;screenTarget[1]=saved1;screenTarget[5]=saved5;screenRightTrigger=savedRT;
        screenRemapActive=wasRemapped;buttonTarget[1]=savedB;
        puts("PASS dialogue skips, alternate and fresh presses, menu Back, scroll reversal and off switch");
    }
    GamepadBridge::remapActive=true;GamepadBridge::snapEnabled=false;
    for(size_t i=0;i<GamepadBridge::buttonCount;i++){
        GamepadBridge::buttonTarget[i]=0;GamepadBridge::buttonTapTarget[i]=0;
        GamepadBridge::buttonHoldMs[i]=0;GamepadBridge::buttonWasDown[i]=false;
    }
    GamepadBridge::buttonTarget[0]=XINPUT_GAMEPAD_X;
    t={};t.tick=GetTickCount64();t.gamepad.valid=1;t.gamepad.buttons=XINPUT_GAMEPAD_A;
    Transport::WriteTracking(&h,t);XINPUT_GAMEPAD visualPad{};ReadVR(visualPad);
    assert(visualPad.wButtons==XINPUT_GAMEPAD_X&&GamepadBridge::InteractionVisualHeld(GetTickCount64()));
    t.tick=GetTickCount64();t.gamepad.buttons=XINPUT_GAMEPAD_X;Transport::WriteTracking(&h,t);
    visualPad={};ReadVR(visualPad);assert(!GamepadBridge::InteractionVisualHeld(GetTickCount64()));
    GamepadBridge::rightTriggerTarget=XINPUT_GAMEPAD_X;t.gamepad.buttons=0;t.gamepad.rightTrigger=255;
    Transport::WriteTracking(&h,t);visualPad={};ReadVR(visualPad);assert(GamepadBridge::InteractionVisualHeld(GetTickCount64()));
    t.tick=1;Transport::WriteTracking(&h,t);visualPad={};ReadVR(visualPad);assert(!GamepadBridge::InteractionVisualHeld(GetTickCount64()));
    // Left grip uses ordinary prompt ownership first, then optional ladder readiness.
    {
        const WORD LB=XINPUT_GAMEPAD_LEFT_SHOULDER,X=XINPUT_GAMEPAD_X,Y=XINPUT_GAMEPAD_Y;
        const auto savedTrigger=GamepadBridge::rightTriggerTarget;GamepadBridge::rightTriggerTarget=0;
        GamepadBridge::buttonTarget[0]=0;GamepadBridge::buttonTarget[4]=Y;EngineCamera::reasons=0;
        auto grip=[&](bool down){XINPUT_GAMEPAD p{};if(down)p.wButtons=LB;GamepadBridge::ApplyButtons(p);return p.wButtons;};
        {
            const auto priorMethod=EngineCamera::interaction;
            auto& gate=LadderGrip::gate;
            EngineCamera::leftOwns=false;
            gate.sense(100,42,true);gate.observe(101,42,true);
            assert(!gate.available(102));gate.enabled=true;
            assert(gate.available(150)&&!gate.available(151)&&!gate.available(99));
            gate.observe(103,42,false);assert(!gate.available(104));
            gate.observe(104,43,true);assert(!gate.available(105));
            gate.observe(105,42,true);gate.sense(106,42,false);assert(!gate.available(106));
            gate.sense(107,42,true);assert(!gate.available(107));
            gate.observe(108,42,true);gate.sense(109,43,true);assert(!gate.available(109));
            auto ready=[&](){auto tick=GetTickCount64();gate.sense(tick,42,true);gate.observe(tick,42,true);};
            ready();assert(grip(true)==Y);assert(!grip(false));
            GamepadBridge::buttonTarget[4]=LB;
            for(unsigned method:{1u,2u,3u,0u}){
                EngineCamera::interaction=method;
                ready();assert(grip(true)==LB&&GamepadBridge::leftGrip.role!=GamepadBridge::GripState::Ladder);assert(!grip(false));
            }
            EngineCamera::interaction=4;
            for(bool remappedGrip:{false,true}){
                GamepadBridge::remapActive=remappedGrip;
                gate.reset();assert(grip(true)==LB);
                ready();assert(grip(true)==LB);assert(!grip(false));
                // Native approval alone suffices, even without any hand-to-ladder geometry.
                ready();assert(grip(true)==X&&GamepadBridge::leftGrip.role==GamepadBridge::GripState::Ladder);
                gate.reset();assert(grip(true)==X);assert(!grip(false));
                ready();gate.observe(GetTickCount64(),42,false);
                assert(grip(true)==LB);assert(!grip(false));
                ready();assert(grip(true)==X);assert(!grip(false));
            }
            puts("PASS contextual ladder grip: stock and remapped sprint, no extra reach test, refusal, held sprint");
            GamepadBridge::buttonTarget[4]=0;
            gate.reset();assert(!grip(true));ready();assert(!grip(true));assert(!grip(false));
            ready();assert(grip(true)==X&&GamepadBridge::leftGrip.role==GamepadBridge::GripState::Ladder);
            gate.reset();assert(grip(true)==X);assert(!grip(false));
            EngineCamera::leftCarry=true;ready();assert(grip(true)==X&&GamepadBridge::leftGrip.role==GamepadBridge::GripState::Drop);assert(!grip(false));EngineCamera::leftCarry=false;
            EngineCamera::rightCarry=true;ready();assert(!grip(true));assert(!grip(false));EngineCamera::rightCarry=false;
            EngineCamera::leftOwns=true;ready();assert(grip(true)==X&&GamepadBridge::leftGrip.role==GamepadBridge::GripState::Prompt);
            assert(!grip(false));EngineCamera::leftOwns=false;
            gate.enabled=false;gate.reset();GamepadBridge::buttonTarget[4]=Y;EngineCamera::interaction=priorMethod;
            puts("PASS left grip ladder: fresh local approval, no competing target, preserve bindings and latch until release");
        }
        EngineCamera::leftOwns=false;assert(grip(true)==Y);assert(grip(false)==0);          // no left prompt: the wheel
        EngineCamera::leftOwns=true;assert(grip(true)==X);                                  // left prompt: Interact
        EngineCamera::leftOwns=false;assert(grip(true)==X);assert(grip(false)==0);          // kept until release, no stray wheel tap
        assert(grip(true)==Y);EngineCamera::leftOwns=true;assert(grip(true)==Y);assert(grip(false)==0); // a wheel press stays the wheel
        assert(grip(true)==X);EngineCamera::reasons=1;assert(!(grip(true)&(LB|Y)));         // Interact opened a screen
        EngineCamera::leftOwns=false;EngineCamera::reasons=0;assert(grip(true)==0);         // still held: not a new wheel press
        assert(grip(false)==0);assert(grip(true)==Y);assert(grip(false)==0);                // next press is normal
        // Two-handed weapons: near the weapon the grip holds it and never opens the wheel.
        EngineCamera::leftNear=true;assert(grip(true)==0&&EngineCamera::leftOnWeapon);
        EngineCamera::leftNear=false;assert(grip(true)==0&&EngineCamera::leftOnWeapon);
        assert(grip(false)==0&&!EngineCamera::leftOnWeapon);
        EngineCamera::leftNear=true;EngineCamera::leftOwns=true;assert(grip(true)==X&&!EngineCamera::leftOnWeapon); // a prompt comes first
        EngineCamera::leftNear=false;EngineCamera::leftOwns=false;assert(grip(false)==0);
        EngineCamera::leftNear=true;assert(grip(true)==0&&EngineCamera::leftOnWeapon);
        EngineCamera::reasons=1;grip(true);assert(!EngineCamera::leftOnWeapon);              // a screen lets go
        EngineCamera::leftNear=false;EngineCamera::reasons=0;assert(grip(true)==0);assert(grip(false)==0);
        assert(grip(true)==Y);assert(grip(false)==0);                                        // next press is the wheel again
        GamepadBridge::remapActive=false;EngineCamera::leftOwns=true;assert(grip(true)==X);assert(grip(false)==0); // default layout
        EngineCamera::leftOwns=false;assert(grip(true)==LB);assert(grip(false)==0);
        GamepadBridge::remapActive=true;
        // Left-handed mode: the right grip holds the weapon, the left grip keeps Interact only.
        {
            const WORD RB=XINPUT_GAMEPAD_RIGHT_SHOULDER,B=XINPUT_GAMEPAD_B;
            GamepadBridge::buttonTarget[5]=B;EngineCamera::leftHanded=true;
            auto rgrip=[&](bool down){XINPUT_GAMEPAD p{};if(down)p.wButtons=RB;GamepadBridge::ApplyButtons(p);return p.wButtons;};
            EngineCamera::leftNear=true;assert(grip(true)==Y&&!EngineCamera::leftOnWeapon);assert(grip(false)==0); // left grip: no weapon hold
            EngineCamera::leftOwns=true;assert(grip(true)==X);assert(grip(false)==0);EngineCamera::leftOwns=false; // still Interact
            assert(rgrip(true)==0&&EngineCamera::leftOnWeapon);                                  // right grip near: holds it
            EngineCamera::leftNear=false;assert(rgrip(true)==0&&EngineCamera::leftOnWeapon);     // kept until release
            assert(rgrip(false)==0&&!EngineCamera::leftOnWeapon);
            assert(rgrip(true)==B);assert(rgrip(false)==0);                                      // not near: its own button
            EngineCamera::leftOwns=true;assert(rgrip(true)==B);assert(rgrip(false)==0);EngineCamera::leftOwns=false; // never Interact
            EngineCamera::leftNear=true;assert(rgrip(true)==0&&EngineCamera::leftOnWeapon);
            EngineCamera::gameSprint=true;assert(rgrip(true)==0&&!EngineCamera::leftOnWeapon);  // sprint lets go
            EngineCamera::gameSprint=false;assert(rgrip(true)==0);assert(rgrip(false)==0);       // swallowed until release
            assert(rgrip(true)==0&&EngineCamera::leftOnWeapon);
            EngineCamera::reasons=1;rgrip(true);assert(!EngineCamera::leftOnWeapon);              // a screen lets go
            EngineCamera::reasons=0;EngineCamera::leftNear=false;assert(rgrip(true)==0);assert(rgrip(false)==0);
            GamepadBridge::remapActive=false;EngineCamera::leftNear=true;
            assert(rgrip(true)==0&&EngineCamera::leftOnWeapon);assert(rgrip(false)==0&&!EngineCamera::leftOnWeapon); // default layout
            EngineCamera::leftNear=false;assert(rgrip(true)==RB);assert(rgrip(false)==0);
            GamepadBridge::remapActive=true;EngineCamera::leftHanded=false;GamepadBridge::buttonTarget[5]=0;
        }
        // A left-hand Interact counts as held but must not curl the right hand's fingers.
        EngineCamera::leftOwns=true;t={};t.tick=GetTickCount64();t.gamepad.valid=1;t.gamepad.buttons=LB;Transport::WriteTracking(&h,t);
        visualPad={};ReadVR(visualPad);
        assert(!EngineCamera::gameSprint); // the physical left grip is LB in the raw pad, but is not sprint
        assert(visualPad.wButtons==X&&GamepadBridge::InteractionHeld(GetTickCount64())&&!GamepadBridge::InteractionVisualHeld(GetTickCount64()));
        assert(GamepadBridge::LastInteractWasLeft());
        EngineCamera::leftOwns=false;t.tick=GetTickCount64();t.gamepad.buttons=0;Transport::WriteTracking(&h,t);
        visualPad={};ReadVR(visualPad);assert(!GamepadBridge::InteractionHeld(GetTickCount64()));
        // Carrying with the left hand: the left trigger throws, the right does the left's job.
        const auto savedLeftTrigger=GamepadBridge::leftTriggerTarget;
        GamepadBridge::leftTriggerTarget=GamepadBridge::TargetLT;GamepadBridge::rightTriggerTarget=GamepadBridge::TargetRT;
        auto trig=[&](BYTE l,BYTE r){XINPUT_GAMEPAD p{};p.bLeftTrigger=l;p.bRightTrigger=r;GamepadBridge::ApplyButtons(p);return std::pair<int,int>(p.bLeftTrigger,p.bRightTrigger);};
        assert((trig(200,0)==std::pair<int,int>(200,0)));assert((trig(0,200)==std::pair<int,int>(0,200)));   // normal
        EngineCamera::leftCarry=true;assert((trig(0,200)==std::pair<int,int>(0,0)));                          // already squeezed: nothing
        assert((trig(0,0)==std::pair<int,int>(0,0)));assert((trig(200,0)==std::pair<int,int>(0,200)));        // left trigger throws
        assert((trig(0,0)==std::pair<int,int>(0,0)));assert((trig(0,200)==std::pair<int,int>(200,0)));        // right does the left's job
        assert((trig(0,0)==std::pair<int,int>(0,0)));assert((trig(200,0)==std::pair<int,int>(0,200)));
        EngineCamera::leftCarry=false;assert((trig(200,0)==std::pair<int,int>(0,0)));                         // carry ended mid-squeeze: no cover
        assert((trig(0,0)==std::pair<int,int>(0,0)));
        EngineCamera::rightCarry=true;assert((trig(0,200)==std::pair<int,int>(0,200)));                       // default layout, right carry: no swap
        EngineCamera::rightCarry=false;assert((trig(0,0)==std::pair<int,int>(0,0)));
        {   // Left-handed layout (LeftTrigger=RT, RightTrigger=LT): each hand's own trigger throws.
            GamepadBridge::leftTriggerTarget=GamepadBridge::TargetRT;GamepadBridge::rightTriggerTarget=GamepadBridge::TargetLT;
            auto fire=[&](BYTE l,BYTE r){XINPUT_GAMEPAD p{};p.bLeftTrigger=l;p.bRightTrigger=r;GamepadBridge::ApplyButtons(p);return int(p.bRightTrigger);};
            assert(fire(0,0)==0);
            EngineCamera::leftCarry=true;assert(fire(200,0)==200);assert(fire(0,0)==0);assert(fire(0,200)==0);    // left carry: left trigger throws
            EngineCamera::leftCarry=false;assert(fire(0,0)==0);
            EngineCamera::rightCarry=true;assert(fire(0,200)==0);assert(fire(0,0)==0);assert(fire(0,200)==200);  // right carry: right trigger throws
            assert(fire(0,0)==0);EngineCamera::rightCarry=false;assert(fire(0,0)==0);
            GamepadBridge::leftTriggerTarget=GamepadBridge::TargetLT;GamepadBridge::rightTriggerTarget=GamepadBridge::TargetRT;
        }
        assert((trig(0,0)==std::pair<int,int>(0,0)));assert((trig(200,0)==std::pair<int,int>(200,0)));assert((trig(0,0)==std::pair<int,int>(0,0)));
        GamepadBridge::remapActive=false;EngineCamera::leftCarry=true;trig(0,0);assert((trig(200,0)==std::pair<int,int>(0,200)));   // default layout
        trig(0,0);EngineCamera::leftCarry=false;trig(0,0);GamepadBridge::remapActive=true;
        {
            using namespace GamepadBridge;
            constexpr WORD RB=XINPUT_GAMEPAD_RIGHT_SHOULDER,B=XINPUT_GAMEPAD_B;
            auto poll=[&](WORD buttons,bool valid=true){
                t={};t.tick=GetTickCount64();t.gamepad.valid=valid;t.gamepad.buttons=buttons;
                Transport::WriteTracking(&h,t);
                assert(GetHook(0,&state)==ERROR_SUCCESS);
                return state.Gamepad.wButtons;
            };
            // The native grab event latches LastInteractWasLeft, then target
            // selection can expire before the next grip press. Use Mark's layout.
            buttonTarget[4]=0;buttonTarget[5]=X;
            for(bool left:{true,false}){
                const WORD owner=left?LB:RB;
                EngineCamera::leftOwns=left;
                assert(poll(owner)==X&&LastInteractWasLeft()==left);
                EngineCamera::leftCarry=LastInteractWasLeft();
                EngineCamera::rightCarry=!LastInteractWasLeft();
                EngineCamera::leftOwns=false; // no selection within the last 250 ms
                const DWORD pickupPacket=state.dwPacketNumber;
                for(int n=0;n<8;++n)assert(poll(owner)==X&&state.dwPacketNumber==pickupPacket);
                assert(!poll(0)&&!InteractionHeld(GetTickCount64()));
                assert(poll(owner)==X&&LastInteractWasLeft()==left);
                assert(pickupMappedSources==(left?1u:2u));
                assert(InteractionVisualHeld(GetTickCount64())!=left);
                assert(poll(owner)==X&&!poll(0));
                if(left)assert(poll(RB)==X&&!LastInteractWasLeft()&&!poll(0)); // fallback
                assert(poll(owner)==X&&!poll(owner,false)&&!poll(owner)&&!poll(0));
                assert(poll(owner)==X);
                EngineCamera::leftCarry=EngineCamera::rightCarry=false;
                assert(poll(owner)==X&&!poll(0)); // keep a single ordinary X until release
                assert(poll(owner)==(left?0:X)&&!poll(0));
            }
            puts("PASS carry drop: pickup held, prompt expired, first fresh grip, right fallback, hand identity, interrupted input, release after carry");
            // RightGrip=X starts as a plain binding. An interruption or a menu
            // selection on this same grip must not produce a second gameplay X.
            const auto oldScreenGrip=screenTarget[5];
            const bool oldScreenLayout=screenRemapActive;
            screenTarget[5]=X;screenRemapActive=true;
            for(bool menu:{false,true}){
                assert(poll(RB)==X);
                EngineCamera::rightCarry=true;
                if(menu){EngineCamera::reasons=2;assert(!poll(RB));EngineCamera::reasons=0;}
                else assert(!poll(RB,false));
                assert(!poll(RB)&&!poll(0));
                EngineCamera::reasons=2;assert(poll(RB)==X&&poll(RB)==X);
                EngineCamera::reasons=0;assert(!poll(RB)&&!poll(0));
                assert(poll(RB)==X);
                EngineCamera::reasons=128;assert(!poll(RB));
                EngineCamera::reasons=0;assert(!poll(RB)&&!poll(0));
                EngineCamera::rightCarry=false;
            }
            screenTarget[5]=oldScreenGrip;screenRemapActive=oldScreenLayout;
            puts("PASS carry drop: mapped X pickup and menu selection cannot replay on resume, wheel cancels a held drop");
            for(bool customGrip:{false,true})for(bool left:{true,false}){
                remapActive=customGrip;
                buttonTarget[4]=buttonTarget[5]=Y;
                const WORD owner=left?LB:RB,other=left?RB:LB,normal=customGrip?Y:owner;
                assert(poll(owner)==normal);
                EngineCamera::leftCarry=left;EngineCamera::rightCarry=!left;
                EngineCamera::handThrow=false;
                assert(poll(owner)==normal&&!poll(0)); // already squeezed at grab start
                assert(poll(other)==(customGrip?Y:other)&&!poll(0));
                assert((trig(200,0)==std::pair<int,int>(200,0)));
                carryGripDrop=false;assert(poll(owner)==normal&&!poll(0));carryGripDrop=true;
                EngineCamera::leftHanded=!left;EngineCamera::leftNear=true;
                assert(poll(owner)==X&&!EngineCamera::leftOnWeapon); // beats stale weapon proximity
                EngineCamera::leftHanded=EngineCamera::leftNear=false;
                EngineCamera::reasons=2;assert(!poll(owner));
                EngineCamera::reasons=0;assert(!poll(owner)&&!poll(0));
                EngineCamera::reasons=128;assert(poll(owner)==normal);
                EngineCamera::reasons=0;assert(poll(owner)==normal&&!poll(0));
                assert(poll(owner)==X&&!poll(0));
                EngineCamera::leftCarry=EngineCamera::rightCarry=false;
                EngineCamera::handThrow=true;
                assert(poll(owner)==normal&&!poll(0));
            }
            puts("PASS carry drop: both stock and custom grips, hand throws off, override off, menu, wheel, weapon priority and ordinary bindings restored");
            for(bool left:{true,false}){
                const unsigned i=left?4:5;
                const WORD owner=left?LB:RB;
                buttonHoldMs[i]=500;buttonTapTarget[i]=B;
                EngineCamera::leftCarry=left;EngineCamera::rightCarry=!left;
                assert(poll(owner)==X);
                EngineCamera::leftCarry=EngineCamera::rightCarry=false;
                assert(!poll(0)&&!buttonTapUntil[i]&&!buttonWasDown[i]);
                assert(!poll(owner)&&poll(0)==B); // ordinary tap restored
                buttonTapUntil[i]=buttonTapTarget[i]=0;buttonHoldMs[i]=0;
            }
            buttonTarget[5]=0;
            puts("PASS carry drop: no stray hold or delayed tap on release from either grip");
        }
        GamepadBridge::leftTriggerTarget=savedLeftTrigger;
        GamepadBridge::buttonTarget[4]=0;GamepadBridge::buttonTarget[0]=X;GamepadBridge::rightTriggerTarget=savedTrigger;
    }
    GamepadBridge::EnableInteractionVisual(false);
    h.menu.requestedDegrees=30;h.menu.requestedSnap=1;h.menu.requestedMovement=1;
    h.menu.requestedInteraction=1;h.menu.requestedResponse=0;h.menu.requestedWorldScale=300;
    h.menu.resetBindings=0;h.menu.bindingMask=0;h.menu.requestedDialogue=1;
    request(100,30);assert(EngineCamera::dialogue&&h.menu.dialogue==1);
    for(int n=0;n<200&&h.menu.saved!=100;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==100&&GetPrivateProfileIntW(L"VR",L"FixedDialogueCamera",0,path.c_str())==1);
    EngineCamera::available=false;request(101,30);assert(h.menu.result==2);
    h.menu.requestedDialogue=0;request(102,30);assert(!EngineCamera::dialogue);
    for(int n=0;n<200&&h.menu.saved!=102;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==102&&GetPrivateProfileIntW(L"VR",L"FixedDialogueCamera",1,path.c_str())==0);
    h.menu.requestedDialogue=2;request(103,30);assert(h.menu.result==2);
    h.menu.requestedDialogue=0;h.menu.requestedResponse=2;EngineCamera::available=true;
    request(104,30);assert(h.menu.response==2&&EngineCamera::response==2);
    for(int n=0;n<200&&h.menu.saved!=104;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==104&&GetPrivateProfileIntW(L"VR",L"MovementResponse",3,path.c_str())==2);
    h.menu.requestedResponse=0;request(105,30);assert(EngineCamera::response==0);
    for(int n=0;n<200&&h.menu.saved!=105;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==105&&GetPrivateProfileIntW(L"VR",L"MovementResponse",3,path.c_str())==0);
    // HUD: reported as saved/active; a request saves HandHud and switches it live.
    GamepadBridge::MenuTick(2);assert(h.menu.handHud==2&&h.menu.activeHandHud==2);
    assert(GetPrivateProfileIntW(L"VR",L"HandHud",7,path.c_str())==7); // nothing written without a request
    h.menu.requestedHandHud=1;request(106,30);assert(!EngineCamera::handHud&&h.menu.handHud==1);
    GamepadBridge::MenuTick(2);assert(h.menu.activeHandHud==1);
    for(int n=0;n<200&&h.menu.saved!=106;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==106&&h.menu.result==0&&GetPrivateProfileIntW(L"VR",L"HandHud",7,path.c_str())==0);
    h.menu.requestedHandHud=0;request(107,30);assert(!EngineCamera::handHud&&h.menu.handHud==1); // 0 keeps it
    for(int n=0;n<200&&h.menu.saved!=107;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(GetPrivateProfileIntW(L"VR",L"HandHud",7,path.c_str())==0);
    h.menu.requestedHandHud=3;request(108,30);assert(h.menu.result==2&&!EngineCamera::handHud);  // refused
    h.menu.requestedHandHud=2;request(109,30);assert(EngineCamera::handHud&&h.menu.handHud==2);
    for(int n=0;n<200&&h.menu.saved!=109;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    assert(h.menu.saved==109&&GetPrivateProfileIntW(L"VR",L"HandHud",7,path.c_str())==1);
    h.menu.requestedHandHud=0;
    // Scope zoom: applied at once, saved as ScopeMagnification, 0 keeps it, out of range refused.
    GamepadBridge::MenuTick(2);assert(h.menu.scopeZoom==4);
    h.menu.requestedScopeZoom=3;request(106,30);assert(EngineCamera::zoom==3&&h.menu.scopeZoom==3);
    for(int n=0;n<200&&h.menu.saved!=106;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    {wchar_t z[40]{};GetPrivateProfileStringW(L"VR",L"ScopeMagnification",L"",z,40,path.c_str());assert(h.menu.saved==106&&_wtof(z)==3);}
    h.menu.requestedScopeZoom=0;request(107,30);assert(h.menu.result!=2&&EngineCamera::zoom==3);
    for(int n=0;n<200&&h.menu.saved!=107;++n){Sleep(10);GamepadBridge::MenuTick(2);}
    {wchar_t z[40]{};GetPrivateProfileStringW(L"VR",L"ScopeMagnification",L"",z,40,path.c_str());assert(h.menu.saved==107&&_wtof(z)==3);}
    for(float bad:{.5f,12.5f,std::numeric_limits<float>::quiet_NaN()}){h.menu.requestedScopeZoom=bad;request(108,30);assert(h.menu.result==2&&EngineCamera::zoom==3);}
    h.menu.requestedScopeZoom=0;
    // Menu tabs (transport 24): reported, applied at once and saved; 0 keeps each;
    // out-of-range and unavailable requests are refused whole.
    {
        auto text=[&](const wchar_t* key){static wchar_t v[40];GetPrivateProfileStringW(L"VR",key,L"",v,40,path.c_str());return std::wstring(v);};
        auto wait=[&](uint32_t id){for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}assert(h.menu.saved==id&&h.menu.result==0);};
        GamepadBridge::MenuTick(2);
        assert(h.menu.throwAim==3&&h.menu.throwMarker==2&&h.menu.coverFollow==2&&h.menu.immersiveScope==1);
        assert(text(L"ThrowAim").empty()&&text(L"ThrowMarker").empty()&&text(L"CoverCameraFollow").empty()&&text(L"ImmersiveScope").empty()); // nothing written unasked
        EngineCamera::throwAiming=true;
        h.menu.requestedThrowAim=1;h.menu.requestedThrowMarker=1;h.menu.requestedCoverFollow=1;h.menu.requestedImmersiveScope=2;request(110,30);
        assert(h.menu.result!=2&&EngineCamera::throwAimSetting==1&&EngineCamera::throwMarkerSetting==1&&EngineCamera::coverFollowSetting==1&&EngineCamera::scopeSetting==2);
        assert(h.menu.throwAim==1&&h.menu.throwMarker==1&&h.menu.coverFollow==1&&h.menu.immersiveScope==2);
        assert(!EngineCamera::throwAiming); // a half-made throw hold is dropped
        wait(110);
        assert(text(L"ThrowAim")==L"Mouse"&&text(L"ThrowMarker")==L"0"&&text(L"CoverCameraFollow")==L"0"&&text(L"ImmersiveScope")==L"1");
        h.menu.requestedThrowAim=h.menu.requestedThrowMarker=h.menu.requestedCoverFollow=h.menu.requestedImmersiveScope=0;request(111,30);
        assert(EngineCamera::throwAimSetting==1&&EngineCamera::throwMarkerSetting==1&&EngineCamera::coverFollowSetting==1&&EngineCamera::scopeSetting==2);
        wait(111);assert(text(L"ThrowAim")==L"Mouse"&&text(L"ImmersiveScope")==L"1");
        h.menu.requestedThrowAim=4;h.menu.requestedThrowMarker=2;request(112,30);assert(EngineCamera::throwAimSetting==4&&EngineCamera::throwMarkerSetting==2);
        wait(112);assert(text(L"ThrowAim")==L"LeftController"&&text(L"ThrowMarker")==L"1");
        h.menu.requestedThrowAim=3;h.menu.requestedThrowMarker=0;h.menu.requestedCoverFollow=2;h.menu.requestedImmersiveScope=1;request(113,30);
        wait(113);assert(text(L"ThrowAim")==L"Controller"&&text(L"CoverCameraFollow")==L"1"&&text(L"ImmersiveScope")==L"0");
        h.menu.requestedThrowAim=h.menu.requestedCoverFollow=h.menu.requestedImmersiveScope=0;
        h.menu.requestedThrowAim=5;request(114,30);assert(h.menu.result==2&&EngineCamera::throwAimSetting==3);h.menu.requestedThrowAim=0; // still the right hand set by 113
        h.menu.requestedThrowMarker=3;request(115,30);assert(h.menu.result==2);h.menu.requestedThrowMarker=0;
        h.menu.requestedCoverFollow=3;request(116,30);assert(h.menu.result==2);h.menu.requestedCoverFollow=0;
        h.menu.requestedImmersiveScope=3;request(117,30);assert(h.menu.result==2);h.menu.requestedImmersiveScope=0;
        EngineCamera::coverFollowSetting=0;GamepadBridge::MenuTick(2);assert(h.menu.coverFollow==0);
        h.menu.requestedCoverFollow=2;request(118,30);assert(h.menu.result==2&&EngineCamera::coverFollowSetting==0); // unavailable: refused
        h.menu.requestedCoverFollow=0;EngineCamera::coverFollowSetting=2;
        // Scope style, lens steadying and lens shadow (transport 40): reported, applied, saved; bad values refused.
        GamepadBridge::MenuTick(2);assert(h.menu.scopeStyle==2&&h.menu.scopeSteady==41&&h.menu.scopeShadow==1);
        assert(text(L"ScopeStyle").empty()&&text(L"ScopeLensSteadyStrength").empty()&&text(L"ScopeLensShadow").empty());
        h.menu.requestedScopeStyle=1;h.menu.requestedScopeSteady=26;h.menu.requestedScopeShadow=51;request(120,30);
        assert(h.menu.result!=2&&EngineCamera::styleSetting==1&&EngineCamera::steadyPercent==125&&EngineCamera::shadowPercent==50);
        wait(120);assert(text(L"ScopeStyle")==L"FullView"&&text(L"ScopeLensSteadyStrength")==L"125"&&text(L"ScopeLensShadow")==L"50");
        h.menu.requestedScopeStyle=2;h.menu.requestedScopeSteady=1;h.menu.requestedScopeShadow=0;request(121,30);
        wait(121);assert(EngineCamera::styleSetting==2&&EngineCamera::steadyPercent==0&&text(L"ScopeStyle")==L"Lens"&&text(L"ScopeLensSteadyStrength")==L"0"&&text(L"ScopeLensShadow")==L"50");
        h.menu.requestedScopeStyle=h.menu.requestedScopeSteady=0;
        h.menu.requestedScopeStyle=3;request(122,30);assert(h.menu.result==2);h.menu.requestedScopeStyle=0;
        h.menu.requestedScopeSteady=82;request(123,30);assert(h.menu.result==2);h.menu.requestedScopeSteady=0;
        h.menu.requestedScopeShadow=102;request(124,30);assert(h.menu.result==2);h.menu.requestedScopeShadow=0;
        EngineCamera::lensAvailable=false;GamepadBridge::MenuTick(2);assert(h.menu.scopeStyle==0&&h.menu.scopeSteady==0&&h.menu.scopeShadow==0);
        h.menu.requestedScopeStyle=1;request(125,30);assert(h.menu.result==2&&EngineCamera::styleSetting==2); // unavailable: refused
        h.menu.requestedScopeStyle=0;EngineCamera::lensAvailable=true;
        // Combined pointer/scroll options: real consumer, async writer, existing INI keys.
        GamepadBridge::MenuTick(2);assert(h.menu.menuPointer==2&&h.menu.menuScroll==2);
        h.menu.requestedMenuPointer=h.menu.requestedMenuScroll=1;GamepadBridge::scroller.held=true;request(126,30);wait(126);
        assert(!GamepadBridge::gameMenuPointer&&!GamepadBridge::terminalPointer&&!GamepadBridge::stickScroll&&!GamepadBridge::stickScrollTerminal&&!GamepadBridge::scroller.held);
        for(auto key:{L"GameMenuPointer",L"TerminalPointer",L"StickScroll",L"StickScrollTerminal"})assert(text(key)==L"0");
        h.menu.requestedMenuPointer=h.menu.requestedMenuScroll=2;request(127,30);wait(127);
        assert(GamepadBridge::gameMenuPointer&&GamepadBridge::terminalPointer&&GamepadBridge::stickScroll&&GamepadBridge::stickScrollTerminal);
        for(auto key:{L"GameMenuPointer",L"TerminalPointer",L"StickScroll",L"StickScrollTerminal"})assert(text(key)==L"1");
        GamepadBridge::gameMenuPointer=false;GamepadBridge::stickScrollTerminal=false;
        WritePrivateProfileStringW(L"VR",L"GameMenuPointer",L"0",path.c_str());WritePrivateProfileStringW(L"VR",L"StickScrollTerminal",L"0",path.c_str());
        h.menu.requestedMenuPointer=h.menu.requestedMenuScroll=0;request(128,30);wait(128);
        assert(h.menu.menuPointer==3&&h.menu.menuScroll==3&&text(L"GameMenuPointer")==L"0"&&text(L"TerminalPointer")==L"1"&&text(L"StickScroll")==L"1"&&text(L"StickScrollTerminal")==L"0");
        for(unsigned bad:{3u,255u}){
            h.menu.requestedMenuPointer=uint8_t(bad);request(129,30);assert(h.menu.result==2&&!GamepadBridge::gameMenuPointer&&GamepadBridge::terminalPointer);h.menu.requestedMenuPointer=0;
            h.menu.requestedMenuScroll=uint8_t(bad);request(126,30);assert(h.menu.result==2&&GamepadBridge::stickScroll&&!GamepadBridge::stickScrollTerminal);h.menu.requestedMenuScroll=0;
        }
        h.menu.requestedMenuPointer=1;h.menu.requestedMenuScroll=2;request(127,30);wait(127);
        assert(text(L"GameMenuPointer")==L"0"&&text(L"TerminalPointer")==L"0"&&text(L"StickScroll")==L"1"&&text(L"StickScrollTerminal")==L"1");
        h.menu.requestedMenuPointer=h.menu.requestedMenuScroll=0;
        printf("PASS combined menu options: live switches, scroll reset, async four-key saving, custom preservation and invalid requests\n");
        // Crosshair (transport 26): reported, applied at once, saved; 0 keeps; bad values refused.
        GamepadBridge::MenuTick(2);assert(h.menu.crosshair==3);
        h.menu.requestedCrosshair=4;request(130,30);assert(h.menu.result!=2&&EngineCamera::crosshairSetting==4&&h.menu.crosshair==4);
        for(int n=0;n<200&&h.menu.saved!=130;++n){Sleep(10);GamepadBridge::MenuTick(2);}
        {wchar_t c[40]{};GetPrivateProfileStringW(L"VR",L"Crosshair",L"",c,40,path.c_str());assert(h.menu.saved==130&&!wcscmp(c,L"Both"));}
        h.menu.requestedCrosshair=0;request(131,30);assert(h.menu.result!=2&&EngineCamera::crosshairSetting==4);
        for(int n=0;n<200&&h.menu.saved!=131;++n){Sleep(10);GamepadBridge::MenuTick(2);}
        h.menu.requestedCrosshair=5;request(132,30);assert(h.menu.result==2&&EngineCamera::crosshairSetting==4);
        h.menu.requestedCrosshair=0;EngineCamera::crosshairSetting=3;
        // Hand pointers (transport 29): saved when chosen, bad values refused.
        GamepadBridge::MenuTick(2);assert(h.menu.handPointers==4);
        h.menu.requestedHandPointers=1;request(128,30);assert(h.menu.result!=2&&EngineCamera::handPointerSetting==1&&h.menu.handPointers==1);
        for(int n=0;n<200&&h.menu.saved!=128;++n){Sleep(10);GamepadBridge::MenuTick(2);}
        {wchar_t saved[16]{};GetPrivateProfileStringW(L"VR",L"HandPointers",L"",saved,16,path.c_str());assert(h.menu.saved==128&&!_wcsicmp(saved,L"Off"));}
        h.menu.requestedHandPointers=9;request(129,30);assert(h.menu.result==2&&EngineCamera::handPointerSetting==1);
        h.menu.requestedHandPointers=0;EngineCamera::handPointerSetting=4;
        // Quickbar (transport 27): nothing written until chosen; saved when chosen; bad values refused.
        GamepadBridge::MenuTick(2);assert(h.menu.quickBar==1&&GetPrivateProfileIntW(L"VR",L"QuickBarAutoHide",7,path.c_str())==7);
        h.menu.requestedQuickBar=2;request(133,30);assert(h.menu.result!=2&&EngineCamera::quickBarSetting==2&&h.menu.quickBar==2);
        for(int n=0;n<200&&h.menu.saved!=133;++n){Sleep(10);GamepadBridge::MenuTick(2);}
        assert(h.menu.saved==133&&GetPrivateProfileIntW(L"VR",L"QuickBarAutoHide",7,path.c_str())==1);
        h.menu.requestedQuickBar=3;request(134,30);assert(h.menu.result==2&&EngineCamera::quickBarSetting==2);
        EngineCamera::quickBarSetting=0;GamepadBridge::MenuTick(2);h.menu.requestedQuickBar=1;request(135,30);assert(h.menu.result==2&&EngineCamera::quickBarSetting==0);
        h.menu.requestedQuickBar=0;EngineCamera::quickBarSetting=1;
        // Brightness and contrast (transport 28): negative values survive the file; bad values refused.
        {
            GamepadBridge::MenuTick(2);assert(h.menu.brightness==ImageAdjust::Encode(0)&&h.menu.contrast==ImageAdjust::Encode(0));
            h.menu.requestedBrightness=ImageAdjust::Encode(15);h.menu.requestedContrast=ImageAdjust::Encode(-10);request(136,30);
            assert(h.menu.result!=2&&h.menu.brightness==ImageAdjust::Encode(15)&&h.menu.contrast==ImageAdjust::Encode(-10));
            for(int n=0;n<200&&h.menu.saved!=136;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==136&&ImageAdjust::Read(L"Brightness",path.c_str())==15&&ImageAdjust::Read(L"Contrast",path.c_str())==-10);
            h.menu.requestedBrightness=108;h.menu.requestedContrast=0;request(137,30);assert(h.menu.result==2&&h.menu.brightness==ImageAdjust::Encode(15));
            h.menu.requestedBrightness=h.menu.requestedContrast=0;
        }
        // HUD size (transport 31): reported, nothing written until chosen, applied and saved, bad values refused.
        {
            GamepadBridge::MenuTick(2);assert(h.menu.hudSize==100&&GetPrivateProfileIntW(L"VR",L"HudSize",7,path.c_str())==7);
            h.menu.requestedHudSize=85;request(138,30);assert(h.menu.result!=2&&EngineCamera::hudSize==85&&h.menu.hudSize==85);
            for(int n=0;n<200&&h.menu.saved!=138;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==138&&GetPrivateProfileIntW(L"VR",L"HudSize",7,path.c_str())==85);
            h.menu.requestedHudSize=45;request(139,30);assert(h.menu.result==2&&EngineCamera::hudSize==85);
            h.menu.requestedHudSize=105;request(140,30);assert(h.menu.result==2&&EngineCamera::hudSize==85);
            h.menu.requestedHudSize=0;
            assert(h.menu.renderPercent==100);
            const auto defaults=h.menu.pages;
            assert(defaults.valid()&&defaults.flags==(PlayerPages::reading|PlayerPages::room|PlayerPages::gestures|PlayerPages::bit(PlayerPages::PathFollow)|PlayerPages::bit(PlayerPages::Stabilize))&&defaults.device==30&&defaults.news==42);
            for(unsigned swap:{2u,1u}){
                h.menu.requestedSwapSticks=swap;
                const unsigned id=8997-swap;
                request(id,30);
                for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                assert(h.menu.saved==id&&h.menu.swapSticks==swap);
                for(int v:{-32768,-6000,-5999,0,5999,6000,32767}){
                    Transport::Gamepad pad{};
                    pad.leftX=short(v);pad.rightY=short(v);
                    auto axes=GamepadBridge::MovementStick(pad);
                    assert(axes.x==(swap==1?v:0)&&axes.y==(swap==2?v:0));
                    assert(axes.neutral()==(std::abs(v)<6000));
                    if(swap==1)pad.leftX=0;else pad.rightY=0;
                    assert(GamepadBridge::MovementStick(pad).neutral());
                }
            }
            h.menu.requestedSwapSticks=0;
            printf("PASS roomscale follows live movement stick, both layouts, turn-only and dead zone edges\n");
            h.menu.requestedPages=defaults;h.menu.requestedPages.news=151;
            request(8997,30);assert(h.menu.result==2&&!PlayerPages::pending.load().present());
            h.menu.requestedPages=defaults;h.menu.requestedPages.flags=PlayerPages::bit(PlayerPages::Device);
            request(8998,30);assert(h.menu.result==2&&!PlayerPages::pending.load().present());
            h.menu.requestedPages=defaults;h.menu.requestedPages.flags=0;h.menu.requestedPages.device=32;
            request(8999,30);
            for(int n=0;n<200&&h.menu.saved!=8999;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==8999&&h.menu.pages==h.menu.requestedPages&&PlayerPages::Read(path.c_str())==h.menu.pages);
            assert(PlayerPages::pending.exchange({})==h.menu.pages);
            assert(GetPrivateProfileIntW(L"VR",L"ReaderNewsWidthCm",999,path.c_str())==999);
            h.menu.requestedPages={};
            printf("PASS player pages reject bad requests and publish only verified settings\n");
            assert(h.menu.pages.value(PlayerPages::Avatar)==0);
            for(unsigned value:{1u,2u,0u}){
                unsigned serial=18999+value;
                h.menu.requestedPages=h.menu.pages;
                h.menu.requestedPages.flags=(h.menu.pages.flags&~PlayerPages::avatarMask)|(value<<27);
                request(serial,30);
                for(int n=0;n<200&&h.menu.saved!=serial;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                assert(h.menu.saved==serial&&PlayerPages::Read(path.c_str())==h.menu.requestedPages);
                assert(h.menu.pages.value(PlayerPages::Avatar)==value&&PlayerPages::pending.exchange({})==h.menu.pages);
                assert(GetPrivateProfileIntW(L"VR",L"BodyView",999,path.c_str())==value);
            }
            h.menu.requestedPages=h.menu.pages;h.menu.requestedPages.flags|=PlayerPages::avatarMask;
            request(19002,30);assert(h.menu.result==2&&!PlayerPages::pending.load().present());
            printf("PASS body appearance save, resume, off and invalid mode rejection\n");
            for(unsigned value:{1u,0u}){
                const unsigned id=19004-value;
                h.menu.requestedPages=h.menu.pages;
                h.menu.requestedPages.flags^=PlayerPages::bit(PlayerPages::Crouch);
                request(id,30);
                for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                assert(h.menu.saved==id&&PlayerPages::Read(path.c_str())==h.menu.requestedPages);
                assert(h.menu.pages.value(PlayerPages::Crouch)==value&&PlayerPages::pending.exchange({})==h.menu.pages);
                assert(GetPrivateProfileIntW(L"VR",L"PhysicalCrouch",999,path.c_str())==value);
            }
            puts("PASS PhysicalCrouch persists on and off, live page delivery");
            const auto beforeTracking=h.menu.pages;
            assert(!beforeTracking.on(PlayerPages::Independent));
            for(unsigned value:{1u,0u}){
                const unsigned id=19006-value;
                h.menu.requestedPages=h.menu.pages;
                h.menu.requestedPages.flags^=PlayerPages::bit(PlayerPages::Independent);
                request(id,30);
                for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                assert(h.menu.saved==id&&PlayerPages::Read(path.c_str())==h.menu.requestedPages);
                assert(h.menu.pages.value(PlayerPages::Independent)==value&&PlayerPages::pending.exchange({})==h.menu.pages);
                assert(GetPrivateProfileIntW(L"VR",L"IndependentTracking",999,path.c_str())==value);
            }
            assert(h.menu.pages==beforeTracking);
            puts("PASS IndependentTracking off by default, live on/off and preserved movement settings");
            assert(!h.menu.pages.on(PlayerPages::Stabilize));
            for(unsigned value:{1u,0u}){
                const unsigned id=19008-value;
                h.menu.requestedPages=h.menu.pages;
                h.menu.requestedPages.flags^=PlayerPages::bit(PlayerPages::Stabilize);
                request(id,30);
                for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                assert(h.menu.saved==id&&PlayerPages::Read(path.c_str())==h.menu.requestedPages);
                assert(h.menu.pages.value(PlayerPages::Stabilize)==value&&PlayerPages::pending.exchange({})==h.menu.pages);
                assert(GetPrivateProfileIntW(L"VR",L"WalkStabilize",999,path.c_str())==value);
            }
            assert(h.menu.pages==beforeTracking);
            puts("PASS walking stabilization defaults on, respects explicit off and saves independently on and off");
            assert(!h.menu.pages.eyeCm);
            for(unsigned cm:{139u,201u,10u,55u,0u}){
                const auto prior=h.menu.pages;
                h.menu.requestedPages=prior;h.menu.requestedPages.eyeCm=uint8_t(cm);
                const unsigned id=20100+cm;
                request(id,30);
                if(cm==139||cm==201){assert(h.menu.result==2&&h.menu.pages==prior);continue;}
                for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                assert(h.menu.saved==id&&PlayerPages::Read(path.c_str())==h.menu.requestedPages);
                wchar_t stored[20]{};
                GetPrivateProfileStringW(L"VR",L"PlayerHeightOffsetCm",L"missing",stored,20,path.c_str());
                assert(std::wstring(stored)==(cm==10?L"-10":cm==55?L"5":L"0"));
                assert(h.menu.pages.eyeCm==cm&&PlayerPages::pending.exchange({})==h.menu.pages);
                assert(h.menu.pages.news==42&&h.menu.pages.device==32);
            }
            puts("PASS standing eye height saved, reset, invalid requests refused, reader widths intact");
            const auto beforeGestures=h.menu.pages;
            assert(!(beforeGestures.flags&PlayerPages::gestures));
            h.menu.requestedPages=beforeGestures;
            h.menu.requestedPages.flags|=PlayerPages::gestures;
            h.menu.requestedPages.assign(PlayerPages::AugLeft,PlayerPages::Action::Typhoon);
            request(9000,30);
            for(int n=0;n<200&&h.menu.saved!=9000;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==9000&&GamepadBridge::playerPages==h.menu.requestedPages);
            assert(PlayerPages::Read(path.c_str())==h.menu.requestedPages);
            for(auto key:{L"AugGestureSilent",L"AugGestureTyphoon",L"AugGestureVibration"})
                assert(GetPrivateProfileIntW(L"VR",key,0,path.c_str())==1);
            h.menu.requestedPages=beforeGestures;request(9001,30);
            for(int n=0;n<200&&h.menu.saved!=9001;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==9001&&GamepadBridge::playerPages==beforeGestures);
            assert(PlayerPages::Read(path.c_str())==beforeGestures);
            for(auto key:{L"AugGestureSilent",L"AugGestureTyphoon",L"AugGestureVibration"})
                assert(GetPrivateProfileIntW(L"VR",key,1,path.c_str())==0);
            h.menu.requestedPages={};PlayerPages::pending.store({});
            printf("PASS Aug gestures: default assignments, verified live remap and return to off\n");
            {
                const auto originalPages=h.menu.pages;
                assert(h.menu.wristLayout==WristSettings::Auto);
                assert(WritePrivateProfileStringW(L"VR",L"HandHudWristBand",L"0",path.c_str()));
                assert(WristSettings::Read(path.c_str())==WristSettings::Ends);
                h.menu.requestedWristLayout=255;request(19080,30);
                assert(h.menu.result==2&&WristSettings::current==WristSettings::Auto);
                unsigned saveId=19081;
                for(auto next:{WristSettings::Stacked,WristSettings::SideBySide,WristSettings::Auto}){
                    h.menu.requestedWristLayout=next;request(saveId,30);
                    for(int n=0;n<200&&h.menu.saved!=saveId;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                    assert(h.menu.saved==saveId&&h.menu.wristLayout==next&&WristSettings::current==next);
                    assert(ImagePresets::Read(path.c_str()).wrist==next&&h.menu.pages==originalPages);
                    ++saveId;
                }
                h.menu.requestedWristLayout=0;
                puts("PASS wrist layout save and reload, legacy override and invalid request");
                const auto scaleBefore=h.menu.renderPercent;
                assert(h.menu.apartment.percent==100&&h.menu.apartment.samples==4&&h.menu.apartment.rays==2);
                h.menu.requestedApartment={0,0,3};request(19089,30);assert(h.menu.result==2);
                h.menu.requestedApartment={52,2};request(19090,30);assert(h.menu.result==2);
                h.menu.requestedApartment={100,3};request(19091,30);assert(h.menu.result==2);
                auto saveRoom=[&](unsigned id,ApartmentSettings::Values edit,ApartmentSettings::Values expected){
                    h.menu.requestedApartment=edit;request(id,30);
                    for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                    assert(h.menu.saved==id&&h.menu.apartment==expected&&ApartmentSettings::Read(path.c_str())==expected);
                    assert(h.menu.renderPercent==scaleBefore&&h.menu.pages==originalPages);
                };
                saveRoom(19092,{0,2},{100,2,2});
                assert(GetPrivateProfileIntW(L"VR",ApartmentSettings::raysKey,999,path.c_str())==999);
                saveRoom(19096,{0,0,1},{100,2,1});
                assert(GetPrivateProfileIntW(L"VR",ApartmentSettings::raysKey,999,path.c_str())==0);
                assert(GetPrivateProfileIntW(L"VR",ApartmentSettings::msaaKey,999,path.c_str())==2);
                assert(GetPrivateProfileIntW(L"VR",ApartmentSettings::resolutionKey,999,path.c_str())==999);
                saveRoom(19093,{85,0},{85,2,1});
                saveRoom(19094,{50,1},{50,1,1});
                assert(GetPrivateProfileIntW(L"VR",ApartmentSettings::msaaKey,999,path.c_str())==0);
                saveRoom(19095,{100,4,2},{100,4,2});
                assert(GetPrivateProfileIntW(L"VR",ApartmentSettings::raysKey,999,path.c_str())==1);
                puts("PASS apartment rays default, invalid, independent, persisted and combined saves");
                h.menu.requestedApartment={};
                puts("PASS apartment settings validated, saved independently and reloaded without changing game scale");
                auto saveShop=[&](unsigned id,ShopSettings::Values edit,ShopSettings::Values expected){
                    h.menu.requestedShop=edit;request(id,30);
                    for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                    assert(h.menu.saved==id&&h.menu.shop==expected&&ShopSettings::Read(path.c_str())==expected);
                    assert(h.menu.pages==originalPages&&h.menu.wheel.inches==18);
                };
                assert(h.menu.shop.inches==19&&h.menu.shop.scroll==2);
                for(unsigned distance:{13u,31u,255u}){
                    h.menu.requestedShop={uint8_t(distance),0};request(19500+distance,30);
                    assert(h.menu.result==2&&h.menu.shop.inches==19);
                }
                h.menu.requestedShop={19,3};request(19800,30);assert(h.menu.result==2);
                saveShop(19801,{17,0},{17,2});
                assert(GetPrivateProfileIntW(L"VR",ShopSettings::scrollKey,999,path.c_str())==999);
                saveShop(19802,{0,1},{17,1});saveShop(19803,{30,0},{30,1});
                saveShop(19804,{14,2},{14,2});saveShop(19805,{19,0},{19,2});
                h.menu.requestedShop={};
                for(auto value:{L"13",L"31",L"-1",L"65556",L"bad"}){
                    assert(WritePrivateProfileStringW(L"VR",ShopSettings::distanceKey,value,path.c_str()));
                    assert(ShopSettings::Read(path.c_str()).inches==19);
                }
                assert(WritePrivateProfileStringW(L"VR",L"DeviceShopTouch",L"0",path.c_str()));
                assert(!ShopSettings::Read(path.c_str()).available());
                ImagePresets::Options disabledEdit{};disabledEdit.shop={20,2};
                assert(!ImagePresets::Save(path.c_str(),disabledEdit));
                for(auto key:{L"DeviceShopTouch",ShopSettings::distanceKey,ShopSettings::scrollKey})
                    assert(WritePrivateProfileStringW(L"VR",key,nullptr,path.c_str()));
                puts("PASS shop default 19 inches, limits, invalid requests, independent saves, opt-out and reload");
                auto saveWheel=[&](unsigned id,WheelSettings::Values edit){
                    h.menu.requestedWheel=edit;request(id,30);
                    for(int n=0;n<200&&h.menu.saved!=id;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                    assert(h.menu.saved==id&&h.menu.wheel==WheelSettings::Read(path.c_str()));
                    assert(h.menu.pages==originalPages&&!PlayerPages::pending.load().present());
                };
                assert(h.menu.wheel.mode==2&&h.menu.wheel.inches==18);
                h.menu.requestedWheel={3,0};request(19100,30);assert(h.menu.result==2);
                for(unsigned size:{12u,17u,32u,255u}){
                    h.menu.requestedWheel={0,uint8_t(size)};
                    request(19101+size,30);assert(h.menu.result==2&&h.menu.wheel.inches==18);
                }
                saveWheel(19400,{0,24});
                assert(h.menu.wheel.mode==2&&h.menu.wheel.inches==24);
                assert(GetPrivateProfileIntW(L"VR",L"HandWheel",999,path.c_str())==999);
                saveWheel(19401,{1,0});assert(h.menu.wheel.mode==1&&h.menu.wheel.inches==24);
                saveWheel(19402,{2,30});assert(h.menu.wheel.mode==2&&h.menu.wheel.inches==30);
                h.menu.requestedWheel={};
                assert(WritePrivateProfileStringW(L"VR",WheelSettings::sizeKey,L"65560",path.c_str()));
                assert(WheelSettings::Read(path.c_str()).inches==18);
                assert(WritePrivateProfileStringW(L"VR",L"WheelHands",L"0",path.c_str()));
                assert(!WheelSettings::Read(path.c_str()).available());
                assert(!ImagePresets::Save(path.c_str(),{0,{},{2,24}}));
                for(auto key:{L"WheelHands",L"HandWheel",WheelSettings::sizeKey})
                    assert(WritePrivateProfileStringW(L"VR",key,nullptr,path.c_str()));
                puts("PASS weapon wheel defaults, bounds, saved size, toggle, original controls and master override");
            }
            assert(WritePrivateProfileStringW(L"VR",L"ExperimentalImageControls",L"0",path.c_str()));
            GamepadBridge::imageNext=ImagePresets::Read(path.c_str());
            assert(GamepadBridge::imageNext.scale==100);
            h.menu.requestedRenderPercent=150;request(9003,30);assert(h.menu.result==2);
            h.menu.requestedRenderPercent=110;request(9004,30);assert(h.menu.result!=2);
            for(int n=0;n<200&&h.menu.saved!=9004;++n){Sleep(10);GamepadBridge::MenuTick(2);}
            assert(h.menu.saved==9004&&h.menu.renderPercent==110);
            wchar_t multiplier[32]{};
            GetPrivateProfileStringW(L"VR",L"ExperimentalRenderScale",L"",multiplier,32,path.c_str());
            assert(RenderScale::Parse(multiplier)==1.1f);
            assert(WritePrivateProfileStringW(L"VR",L"ExperimentalRenderScale",L"1.33",path.c_str()));
            assert(!ImagePresets::Save(path.c_str(),{100}));
            assert(ImagePresets::Read(path.c_str()).scale==ImagePresets::Custom);
            for(auto key:{L"ExperimentalImageControls",L"ExperimentalRenderScale"})
                assert(WritePrivateProfileStringW(L"VR",key,nullptr,path.c_str()));
            h.menu.requestedRenderPercent=0;
            GamepadBridge::imageNext={};
            printf("PASS experimental resolution visible by default, validated, saved, custom multiplier preserved\n");
            // Sprint direction (transport 32).
            wchar_t sprint[32]{};
            GetPrivateProfileStringW(L"VR",L"SprintDirection",L"none",sprint,32,path.c_str());assert(h.menu.sprint==5&&!wcscmp(sprint,L"none"));
            const wchar_t* names[]{L"Mouse",L"Headset",L"Controller",L"LeftController",L"Walking"};
            for(unsigned mode=1;mode<=5;++mode){
                h.menu.requestedSprint=uint8_t(mode);request(140+mode,30);assert(h.menu.result!=2&&EngineCamera::sprintMode==mode&&h.menu.sprint==mode);
                for(int n=0;n<200&&h.menu.saved!=140+mode;++n){Sleep(10);GamepadBridge::MenuTick(2);}
                GetPrivateProfileStringW(L"VR",L"SprintDirection",L"",sprint,32,path.c_str());
                assert(h.menu.saved==140+mode&&!wcscmp(sprint,names[mode-1])&&DirectionConfig::ReadSprint(path.c_str())==mode);
            }
            h.menu.requestedSprint=6;request(146,30);assert(h.menu.result==2&&EngineCamera::sprintMode==5);
            EngineCamera::sprintMode=0;GamepadBridge::MenuTick(2);h.menu.requestedSprint=2;request(147,30);assert(h.menu.result==2&&EngineCamera::sprintMode==0);
            EngineCamera::sprintMode=5;h.menu.requestedSprint=0;GamepadBridge::MenuTick(2);
            // Hits (transport 33).
            auto ini=[&](const wchar_t* key){wchar_t v[32]{};GetPrivateProfileStringW(L"VR",key,L"none",v,32,path.c_str());return std::wstring(v);};
            auto saved=[&](unsigned n){for(int i=0;i<200&&h.menu.saved!=n;++i){Sleep(10);GamepadBridge::MenuTick(2);}return h.menu.saved==n;};
            assert(h.menu.handHit==1&&h.menu.weaponHit==1&&h.menu.hitSpeed==50&&ini(L"HandPunch")==L"none"&&ini(L"WeaponHit")==L"none"&&ini(L"WeaponHitLethal")==L"none"&&ini(L"HandPunchSpeed")==L"none");
            const auto refreshes=EngineCamera::storyRefreshes;
            h.menu.requestedHandHit=2;request(148,30);assert(EngineCamera::handHit==2&&EngineCamera::weaponHit==1&&EngineCamera::hitSpeed==50);
            assert(EngineCamera::storyRefreshes==refreshes+1);
            assert(saved(148)&&ini(L"HandPunch")==L"1"&&ini(L"WeaponHit")==L"none"&&ini(L"HandPunchSpeed")==L"none");
            h.menu.requestedHandHit=0;h.menu.requestedWeaponHit=3;request(149,30);assert(saved(149)&&EngineCamera::weaponHit==3&&ini(L"WeaponHit")==L"1"&&ini(L"WeaponHitLethal")==L"1");
            h.menu.requestedWeaponHit=2;request(150,30);assert(saved(150)&&EngineCamera::weaponHit==2&&ini(L"WeaponHit")==L"1"&&ini(L"WeaponHitLethal")==L"0");
            h.menu.requestedWeaponHit=1;request(151,30);assert(saved(151)&&EngineCamera::weaponHit==1&&ini(L"WeaponHit")==L"0"&&ini(L"WeaponHitLethal")==L"0");
            h.menu.requestedWeaponHit=0;h.menu.requestedHitSpeed=65;request(152,30);assert(saved(152)&&EngineCamera::hitSpeed==65&&ini(L"HandPunchSpeed")==L"6.5"&&EngineCamera::handHit==2);
            h.menu.requestedHitSpeed=0;h.menu.requestedHandHit=1;request(153,30);assert(saved(153)&&EngineCamera::handHit==1&&ini(L"HandPunch")==L"0");
            h.menu.requestedHandHit=3;request(154,30);assert(h.menu.result==2);
            h.menu.requestedHandHit=0;h.menu.requestedWeaponHit=4;request(155,30);assert(h.menu.result==2);
            h.menu.requestedWeaponHit=0;h.menu.requestedHitSpeed=9;request(156,30);assert(h.menu.result==2);
            h.menu.requestedHitSpeed=141;request(157,30);assert(h.menu.result==2&&EngineCamera::hitSpeed==65);
            EngineCamera::handHit=EngineCamera::weaponHit=EngineCamera::hitSpeed=0;GamepadBridge::MenuTick(2);
            h.menu.requestedHitSpeed=0;h.menu.requestedHandHit=2;request(158,30);assert(h.menu.result==2&&!EngineCamera::handHit);
            h.menu.requestedHandHit=0;EngineCamera::handHit=EngineCamera::weaponHit=1;EngineCamera::hitSpeed=50;GamepadBridge::MenuTick(2);
            // Hand-hit sound (transport 35).
            assert(h.menu.hitSound==20&&ini(L"HandHitSound")==L"none"&&ini(L"HandHitSoundVolume")==L"none");
            h.menu.requestedHitSound=45;request(159,30);assert(saved(159)&&EngineCamera::hitSound==45&&ini(L"HandHitSound")==L"1"&&ini(L"HandHitSoundVolume")==L"450");
            h.menu.requestedHitSound=1;request(160,30);assert(saved(160)&&EngineCamera::hitSound==1&&ini(L"HandHitSound")==L"0"&&ini(L"HandHitSoundVolume")==L"450");
            h.menu.requestedHitSound=200;request(164,30);assert(saved(164)&&ini(L"HandHitSoundVolume")==L"2000");
            h.menu.requestedHitSound=1;request(165,30);assert(saved(165));
            h.menu.requestedHitSound=201;request(161,30);assert(h.menu.result==2&&EngineCamera::hitSound==1);
            h.menu.requestedHitSound=4;request(162,30);assert(h.menu.result==2);
            EngineCamera::hitSound=0;GamepadBridge::MenuTick(2);h.menu.requestedHitSound=20;request(163,30);assert(h.menu.result==2&&!EngineCamera::hitSound);
            h.menu.requestedHitSound=0;EngineCamera::hitSound=20;GamepadBridge::MenuTick(2);
            // Object hit sound (transport 36).
            assert(h.menu.objectSound==10&&ini(L"ObjectHitSound")==L"none"&&ini(L"ObjectHitSoundStrength")==L"none");
            h.menu.requestedObjectSound=35;request(166,30);assert(saved(166)&&EngineCamera::objectSound==35&&ini(L"ObjectHitSound")==L"1"&&ini(L"ObjectHitSoundStrength")==L"350");
            h.menu.requestedObjectSound=1;request(167,30);assert(saved(167)&&EngineCamera::objectSound==1&&ini(L"ObjectHitSound")==L"0"&&ini(L"ObjectHitSoundStrength")==L"350");
            h.menu.requestedObjectSound=101;request(168,30);assert(h.menu.result==2&&EngineCamera::objectSound==1);
            EngineCamera::objectSound=0;GamepadBridge::MenuTick(2);h.menu.requestedObjectSound=10;request(169,30);assert(h.menu.result==2&&!EngineCamera::objectSound);
            h.menu.requestedObjectSound=0;EngineCamera::objectSound=10;GamepadBridge::MenuTick(2);
            printf("PASS %zu-bit object sound: off and 350%% applied and saved as ObjectHitSound/ObjectHitSoundStrength, others and unavailable refused\n",sizeof(void*)*8);
            printf("PASS %zu-bit hit sound: off and 450%% applied and saved as HandHitSound/HandHitSoundVolume, others and unavailable refused\n",sizeof(void*)*8);
            printf("PASS %zu-bit hits: hand, weapon and swing speed applied and saved one at a time, others and unavailable refused\n",sizeof(void*)*8);
            printf("PASS %zu-bit sprint direction: five choices applied and saved, others and unavailable refused\n",sizeof(void*)*8);
            printf("PASS %zu-bit HUD size: reported, applied and saved as HudSize=85, below 50 or above 100 refused\n",sizeof(void*)*8);
        }
        EngineCamera::throwAimSetting=3;EngineCamera::throwMarkerSetting=2;EngineCamera::scopeSetting=1;
        request(119,30);wait(119);
        printf("PASS %zu-bit menu tabs: grenade aim, landing ring, cover camera and immersive scope reported, switched at once, saved (ThrowAim Mouse/LeftController/Controller), 0 keeps, bad or unavailable refused\n",sizeof(void*)*8);
    }
    // Grenade landing marker through the real remapper, with each layout.
    {
        EngineCamera::reasons=0;EngineCamera::throwMarker=true;
        auto poll=[&](bool down){XINPUT_GAMEPAD p{};if(down)p.wButtons=XINPUT_GAMEPAD_A;GamepadBridge::ApplyButtons(p);return (p.wButtons&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0;};
        auto layout=[&](const wchar_t* a,const wchar_t* tap){
            WritePrivateProfileStringW(L"Buttons",L"RightA",a,path.c_str());
            WritePrivateProfileStringW(L"Buttons",L"RightAHoldMs",L"300",path.c_str());
            WritePrivateProfileStringW(L"Buttons",L"RightATap",tap,path.c_str());
            GamepadBridge::LoadButtons();assert(GamepadBridge::remapActive);};
        // Mark's layout since Nov 15: RightA=RB, RightAHoldMs=300, RightATap=None.
        layout(L"RB",L"None");
        assert(!poll(true));Sleep(50);assert(!poll(true));
        assert(!poll(false)&&!EngineCamera::throwAiming);Sleep(30);assert(!poll(false)); // a tap throws nothing
        assert(!poll(true));Sleep(350);assert(!poll(true)&&EngineCamera::throwAiming);  // a hold shows the ring, no throw yet
        assert(poll(false)&&!EngineCamera::throwAiming&&EngineCamera::throwHeld>=300);   // release throws
        Sleep(150);assert(!poll(false));                                                  // once
        // A thrown remote device waits for "hold RB": a press that starts then is RB at once, held, no delay.
        EngineCamera::detonate=true;
        assert(poll(true)&&!EngineCamera::throwAiming);Sleep(350);assert(poll(true)&&!EngineCamera::throwAiming); // RB from the first poll, no ring
        EngineCamera::detonate=false;assert(poll(true));                                 // detonated while held: still RB
        assert(!poll(false)&&EngineCamera::detonateHeld>=300);Sleep(150);assert(!poll(false)); // release: no throw
        EngineCamera::detonate=true;assert(poll(true));Sleep(30);assert(!poll(false));Sleep(150);assert(!poll(false)); // a short press: RB only while held
        EngineCamera::detonate=false;                                                     // device gone: throws again
        assert(!poll(true));Sleep(350);assert(!poll(true)&&EngineCamera::throwAiming);assert(poll(false));Sleep(150);assert(!poll(false));
        // Nov 14 layout: RightA=None, RightATap=RB: a tap throws on release, a hold aims.
        layout(L"None",L"RB");
        assert(!poll(true));Sleep(50);assert(poll(false));Sleep(150);assert(!poll(false));
        assert(!poll(true));Sleep(350);assert(!poll(true)&&EngineCamera::throwAiming);assert(poll(false));Sleep(150);poll(false);
        EngineCamera::detonate=true;assert(poll(true));Sleep(350);assert(poll(true));assert(!poll(false));Sleep(150);assert(!poll(false)); // detonate holds RB here too
        EngineCamera::detonate=false;
        // Marker off: the layout behaves as before the marker (RB while held past 300 ms).
        EngineCamera::throwMarker=false;layout(L"RB",L"None");
        assert(!poll(true));Sleep(350);assert(poll(true));assert(!poll(false));
        EngineCamera::reasons=2;
        printf("PASS %zu-bit grenade hold through the real remapper: RightA=RB hold 300 (tap throws nothing; hold shows the ring, throws on release; while a remote device waits, RB from the first moment until release, also with RightATap=RB), RightATap=RB (tap throws), marker off unchanged\n",sizeof(void*)*8);
    }
    #include "DeveloperBridgeChecks.inl"
    GamepadBridge::SetChannel(nullptr);
    if(!CheckSettingsRetry(dir)||!CheckSettingsRestart(dir))return 1;
    printf("PASS %zu-bit actual bridge: request/ack/save/error, duplicate/stale/refused edits, calibration scaling, virtual/physical input and focus recovery\n",sizeof(void*)*8);
}
