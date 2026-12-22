#pragma once
#include "SharedPair.h"
#include "LiveWorldScale.h"
#include "GamepadMapping.h"
#include "CoverCrosshair.h"
#include "HandPointer.h"
#include "ImageAdjust.h"
#include "ImagePresets.h"
#include "FrameCapture.h"
#include "DirectionConfig.h"
#include "HandHitSound.h"
#include "ObjectHitSound.h"
#include "DeveloperSettings.h"
#include <cmath>
#include <algorithm>
#include <string>

namespace SettingsMenu {
constexpr int Width=1600,Height=900;
struct Rect {int x,y,w,h; bool Has(float px,float py) const {return px>=x&&py>=y&&px<x+w&&py<y+h;}};
// Closed VR SETTINGS shortcut: top-right corner of the game screen, smaller than
// before (was {1080,420,410,70}, over the Save/Load details; Mark, Nov 15: the
// strip below the screen was "bad", "Try the top right corner").
// Panel 830 px tall (was 740 from y 90) so the main page rows can breathe; the
// bottom buttons moved down with it on every page (Mark, Nov 16: "a bit cramped").
inline constexpr Rect Entry{1250,30,320,56},Panel{180,40,1240,830};
inline constexpr Rect ListPanel=Panel;
inline constexpr Rect ListSave{940,790,420,60},ListDiscard{490,790,420,60},ListBack{220,790,240,60};
// Five player categories. Camera and grenade controls are child pages.
inline constexpr int Tabs=5,TabMovement=0,TabControls=1,TabHands=2,TabView=3,TabImage=4,TabCamera=5,TabGrenades=6,TabPointers=7,TabReading=8,TabRoom=9,TabGestures=10,TabWheel=11;
inline constexpr Rect Tab(int i){return {240+i*228,128,216,56};}
inline int TabAt(float x,float y){for(int i=0;i<Tabs;++i)if(Tab(i).Has(x,y))return i;return -1;}
inline constexpr int MainRowY(int i){return 216+i*66;}
inline constexpr Rect MainRow(int i){return {650,MainRowY(i),390,52};}
inline constexpr Rect MainMinus(int i){return {650,MainRowY(i),70,52};}
inline constexpr Rect MainPlus(int i){return {970,MainRowY(i),70,52};}
inline constexpr Rect PageLink=MainRow(6);
// Keep full-height targets with nine rows on View & HUD and Roomscale.
inline constexpr int ViewRowY(int i){return 216+i*58;}
inline constexpr Rect ViewRow(int i){return {650,ViewRowY(i),390,52};}
inline constexpr Rect ViewMinus(int i){return {650,ViewRowY(i),70,52};}
inline constexpr Rect ViewPlus(int i){return {970,ViewRowY(i),70,52};}
inline constexpr unsigned readingRows[]={PlayerPages::InHand,PlayerPages::Secretary,PlayerPages::Loot,PlayerPages::Gold,
    PlayerPages::Device,PlayerPages::News,PlayerPages::HideGun,PlayerPages::HideCrosshair};
inline constexpr int StatusY=740;
inline constexpr Rect CaptureSingle{550,68,210,42},CaptureBurst{780,68,210,42};
inline constexpr Rect DeveloperEntry{1240,68,130,42},Recenter{1010,68,210,42};
inline constexpr Rect DevPrevious{650,680,160,45},DevNext{880,680,160,45};
inline constexpr int DevRows=6;
// The menu's own scope zoom range. Below 3x the game's black scope surround no
// longer covers the view (Mark, Nov 16, Quest 3), so the menu stops at 3x; the
// INI still accepts 1-12, and a lower INI value is shown as it is.
inline constexpr float ZoomMin=3.f,ZoomMax=12.f,ZoomStep=.5f;
// Shared row geometry keeps pointer targets at least 52 pixels high.
inline constexpr Rect TurnMode=MainRow(0),Minus=MainMinus(1),Plus=MainPlus(1);
inline constexpr Rect Movement=MainRow(2),Sprint=MainRow(3),Response=MainRow(4),WorldScale=MainRow(5);
inline constexpr Rect LeftHandedRow=MainRow(0),SwapSticksRow=MainRow(1),Remap=MainRow(2),HoldDelaysRow=MainRow(3),Interaction=MainRow(4),Grenades=MainRow(5);
inline constexpr Rect HandPointerRow=MainRow(0),MenuPointerRow=MainRow(1),MenuScrollRow=MainRow(2);
inline constexpr Rect ThrowAimRow=MainRow(0),ThrowMarkerRow=MainRow(1);
inline constexpr Rect HandHud=ViewRow(0),HudSizeMinus=ViewMinus(1),HudSizePlus=ViewPlus(1),QuickBarRow=ViewRow(2),CrosshairRow=ViewRow(3),Pointers=ViewRow(4),Camera=ViewRow(5);
inline constexpr Rect WristRow=ViewRow(8);
static_assert(WristRow.y+WristRow.h<StatusY);
inline constexpr Rect ScopeRow=MainRow(0),ZoomMinus=MainMinus(1),ZoomPlus=MainPlus(1),SteadyMinus=MainMinus(2),SteadyPlus=MainPlus(2),ShadowMinus=MainMinus(3),ShadowPlus=MainPlus(3),CoverFollowRow=MainRow(4),Dialogue=MainRow(5);
// Lens steadying (percent, 0 = off; the INI takes any value 0-400) and lens shadow (percent).
inline constexpr uint32_t SteadyMax=400,SteadyStep=25,ShadowMax=100,ShadowStep=10;
inline constexpr Rect BrightnessMinus=MainMinus(0),BrightnessPlus=MainPlus(0),ContrastMinus=MainMinus(1),ContrastPlus=MainPlus(1),ImageReset=MainRow(2);
inline constexpr Rect RenderMinus=MainMinus(3),RenderPlus=MainPlus(3);
inline constexpr uint32_t HudSizeMin=50,HudSizeMax=100,HudSizeStep=5;
inline constexpr Rect HandHitRow=MainRow(0),WeaponHitRow=MainRow(1),HitSpeedMinus=MainMinus(2),HitSpeedPlus=MainPlus(2);
inline constexpr uint32_t HitSpeedMin=20,HitSpeedMax=140,HitSpeedStep=5;
inline const wchar_t* HitLabel(uint32_t v){return v==3?L"KILL ENEMIES":v==2?L"KNOCK OUT":L"OFF";}
// Hold delays page: one row per button, 0-1000 ms in 50 ms steps (the INI takes up to 5000).
inline constexpr int HoldRows=8,HoldStep=50,HoldMenuMax=1000;
inline constexpr Rect HoldMinus(int i){return {760,220+i*57,100,49};}
inline constexpr Rect HoldPlus(int i){return {1190,220+i*57,100,49};}
inline constexpr uint32_t TriggerLT=1u<<16,TriggerRT=1u<<17;
// Left-handed on: plain triggers become fire on the left; off: back. Others stay as set.
inline void MoveFire(ButtonBindings::Layout& b,bool leftHanded){
    if(leftHanded&&b[8]==TriggerLT&&b[9]==TriggerRT){b[8]=TriggerRT;b[9]=TriggerLT;}
    else if(!leftHanded&&b[8]==TriggerRT&&b[9]==TriggerLT){b[8]=TriggerLT;b[9]=TriggerRT;}
}
// Next grenade aim: transport values (Source + 1) 3 right, 4 left, 2 head, 1 game.
inline constexpr uint32_t NextThrowAim(uint32_t v){return v==3?4:v==4?2:v==2?1:3;}
inline constexpr Rect ResetBindings{1040,110,320,45};
inline constexpr Rect ScaleMinus{430,260,100,62},ScalePlus{1070,260,100,62},ScaleReset{1178,260,180,62};
inline constexpr Rect EyeMinus{424,464,92,62},EyePlus{1084,464,92,62},EyeReset{620,605,360,56};
inline constexpr Rect EyeDown5{282,464,122,62},EyeUp5{1196,464,122,62};
inline constexpr Rect PageUp{1320,220,60,60},PageDown{1320,620,60,60};
inline constexpr Rect Confirm=ListSave,Cancel=ListBack;
inline constexpr int Rows=8,Actions=18;
inline Rect Row(int index){return {760,220+index*57,530,49};}
inline std::wstring ControlName(size_t slot,const Transport::MenuState& game){
    if(slot>=18)return slot==18?L"Right stick up":L"Right stick down";
    if(slot>=10)return std::wstring(ButtonBindings::SourceLabel(slot-10))+L" (tap)";
    return std::wstring(ButtonBindings::SourceLabel(slot))+(slot<8&&game.holdMs[slot]?L" (hold)":L"");
}
inline std::wstring Assigned(uint32_t target,const ButtonBindings::Layout& layout,const Transport::MenuState& game){
    std::wstring text;
    for(size_t i=0;i<ButtonBindings::Count;++i)if(layout[i]==target){
        if(!text.empty())text+=L", ";text+=ControlName(i,game);
    }
    if(!text.empty())return text;
    if(target==XINPUT_GAMEPAD_BACK)return L"Left menu tap (fixed)";
    if(target==XINPUT_GAMEPAD_START)return L"Left menu hold (fixed)";
    if(target==XINPUT_GAMEPAD_DPAD_UP)return L"Right click + left stick up (fixed)";
    if(target==XINPUT_GAMEPAD_DPAD_DOWN)return L"Right click + left stick down (fixed)";
    if(target==XINPUT_GAMEPAD_DPAD_LEFT)return L"Right click + left stick left (fixed)";
    if(target==XINPUT_GAMEPAD_DPAD_RIGHT)return L"Right click + left stick right (fixed)";
    return L"Unassigned";
}
// Raw controller inputs, before gameplay mapping or menu suppression.
inline uint32_t Presses(const GamepadMapping::Input& in){
    uint32_t mask=0;const bool on[]={in.a,in.b,in.x,in.y,in.leftGrip>.5f,in.rightGrip>.5f,in.leftClick,in.rightClick,in.leftTrigger>.5f,in.rightTrigger>.5f};
    for(int i=0;i<10;++i)if(on[i])mask|=1u<<i;
    if(std::abs(in.rightX)<.3f){if(in.rightY>.6f)mask|=1u<<18;if(in.rightY<-.6f)mask|=1u<<19;}
    return mask;
}
inline constexpr Rect Back=ListBack,Save=ListSave,Discard=ListDiscard;
inline Transport::Vector Rotate(Transport::Quaternion q,Transport::Vector v) {
    Transport::Vector t{2*(q.y*v.z-q.z*v.y),2*(q.z*v.x-q.x*v.z),2*(q.x*v.y-q.y*v.x)};
    return {v.x+q.w*t.x+q.y*t.z-q.z*t.y,v.y+q.w*t.y+q.z*t.x-q.x*t.z,v.z+q.w*t.z+q.x*t.y-q.y*t.x};
}
// The panel's own plane: PanelLift metres in front of the game screen it covers,
// toward the viewer (the screen's local +Z, the side Hit accepts). With both on
// one plane SteamVR flickered the game menu through the panel (Mark, Nov 18);
// Virtual Desktop / VDXR did not. The pointer uses this same plane.
inline constexpr float PanelLift=.01f;
inline Transport::Pose PanelPose(Transport::Pose screen) {
    const auto n=Rotate(screen.orientation,{0,0,PanelLift});
    screen.position.x+=n.x;screen.position.y+=n.y;screen.position.z+=n.z;return screen;
}
// Aim, panel and its physical dimensions are in the same LOCAL space.
inline bool Hit(const Transport::Pose& aim,const Transport::Pose& panel,float& x,float& y,
                float widthMetres=3.2f,float heightMetres=1.8f) {
    auto q=panel.orientation;q.x=-q.x;q.y=-q.y;q.z=-q.z;
    auto origin=Rotate(q,{aim.position.x-panel.position.x,aim.position.y-panel.position.y,aim.position.z-panel.position.z});
    auto direction=Rotate(q,Rotate(aim.orientation,{0,0,-1}));
    if(!std::isfinite(direction.z)||direction.z>=-0.0001f || origin.z<=0)return false;
    float t=-origin.z/direction.z;
    x=(origin.x+t*direction.x)/widthMetres*Width+Width*.5f;
    y=Height*.5f-(origin.y+t*direction.y)/heightMetres*Height;
    return std::isfinite(x)&&std::isfinite(y)&&x>=0&&x<Width&&y>=0&&y<Height;
}
inline bool Neutral(const GamepadMapping::Input& i) {
    return !i.a&&!i.b&&!i.x&&!i.y&&!i.menu&&!i.leftClick&&!i.rightClick&&
        i.leftTrigger<.05f&&i.rightTrigger<.05f&&i.leftGrip<.1f&&i.rightGrip<.1f&&
        std::abs(i.leftX)<.2f&&std::abs(i.leftY)<.2f&&std::abs(i.rightX)<.2f&&std::abs(i.rightY)<.2f;
}
inline bool Eligible(unsigned reasons) {
    return (reasons&2u) && !(reasons&(1u|4u|8u|16u|64u|128u));
}
// December 7: also terminals, keypads and hacking (reason 1, CameraMode_Hacking on the virtual screen).
inline bool PointerEligible(unsigned reasons) {
    return (reasons&(1u|2u|8u)) && !(reasons&(4u|16u|64u|128u));
}
inline bool ApplyAngle(float value,float& degrees,double& counts) {
    if(!std::isfinite(value)||value<5||value>180||!std::isfinite(degrees)||degrees<=0||
       !std::isfinite(counts)||counts<=0)return false;
    if(value!=degrees)counts=std::clamp(counts*double(value)/degrees,1.,20000.);
    degrees=value;return true;
}
struct InputGate {
    Transport::MenuState latest{};
    bool physicalRelease{};
    bool Blocked(uint64_t now) const {return Transport::Fresh(latest.hostTick,now)&&latest.blocked;}
    bool Physical(bool blocked,const XINPUT_GAMEPAD& pad) {
        if(blocked)physicalRelease=true;
        bool neutral=!pad.wButtons&&pad.bLeftTrigger<13&&pad.bRightTrigger<13&&
            std::abs(int(pad.sThumbLX))<6554&&std::abs(int(pad.sThumbLY))<6554&&
            std::abs(int(pad.sThumbRX))<6554&&std::abs(int(pad.sThumbRY))<6554;
        if(neutral)physicalRelease=false;
        return blocked||physicalRelease;
    }
};
struct State {
    bool shortcutAvailable{true};
    bool nativePointer{},nativeDown{},nativeCapture{};
    bool waitForPointerRelease{};
    // Flat menus stop capturing as soon as they disappear. Keep just the
    // captured trigger out of gameplay until a real release, even across focus loss.
    void FilterTrigger(Transport::Gamepad& pad,const GamepadMapping::Input& in,bool enabled){
        if(!enabled||(in.active&&in.rightTrigger<.05f))waitForPointerRelease=false;
        else if(nativeCapture)waitForPointerRelease=true;
        if(waitForPointerRelease)pad.rightTrigger=0;
    }
    FrameCapture::AfterResume captureF8{};
    uint64_t recenterAt{};int recenterSeconds{};bool recenterPulse{};
    bool stickNavigation{};float stickAnchorX{},stickAnchorY{};
    bool open{},blocked{},releaseGate{},triggerDown{},armed{},visible{},pointer{},stickArmed{};
    float x{},y{};uint32_t request{};float requested{};
    float draft{},original{};bool saving{},committed{};
    bool draftSnap{},originalSnap{},requestedSnap{};
    uint32_t draftMovement{},originalMovement{},requestedMovement{};
    uint32_t draftResponse{},originalResponse{},requestedResponse{};
    bool resetConfirm{},draftReset{},requestedReset{};
    uint32_t draftInteraction{},originalInteraction{},requestedInteraction{};
    bool draftDialogue{},originalDialogue{},requestedDialogue{};
    bool draftHandHud{},originalHandHud{},handHudAvailable{};uint32_t requestedHandHud{}; // requested 0 = unchanged, 1 off, 2 on
    // Transport 24 rows. Grenade aim as sent (Source + 1, 0 = unavailable); the
    // others as on/off with availability. requested 0 = unchanged.
    int tab{};
    int helpRow{},devPage{};bool developer{},devSaving{},devExitConfirm{},exitConfirm{},devLeaveAfterSave{};
    uint32_t devDraft{},devOriginal{},devRequest{},devMask{},devValues{};
    bool DevDirty()const{return devDraft!=devOriginal;}
    ImagePresets::Options originalImage{},draftImage{},requestedImage{};
    bool WristChanged()const{return draftImage.wrist!=originalImage.wrist;}
    bool ShopChanged()const{return draftImage.shop!=originalImage.shop;}
    bool WheelChanged()const{return draftImage.wheel!=originalImage.wheel;}
    bool ImageChanged()const{return draftImage.scale!=originalImage.scale||draftImage.apartment!=originalImage.apartment;}
    PlayerPages::Values originalPages{},draftPages{},requestedPages{};
    bool ReadingChanged()const{
        return ((draftPages.flags^originalPages.flags)&PlayerPages::reading)||
            draftPages.device!=originalPages.device||draftPages.news!=originalPages.news;
    }
    bool RoomChanged()const{return ((draftPages.flags^originalPages.flags)&(PlayerPages::room|PlayerPages::bit(PlayerPages::Crouch)|PlayerPages::bit(PlayerPages::PathFollow)|PlayerPages::bit(PlayerPages::Stabilize)))!=0;}
    bool GesturesChanged()const{return ((draftPages.flags^originalPages.flags)&PlayerPages::gestureMask)!=0;}
    unsigned PageOption(int i)const{
        if(tab==TabReading)return readingRows[i];
        if(tab==TabRoom&&i==8)return PlayerPages::Stabilize;
        if(tab==TabRoom&&i==7)return PlayerPages::PathFollow;
        if(tab==TabRoom&&i==6)return PlayerPages::Crouch;
        return (tab==TabGestures?PlayerPages::AugRight:PlayerPages::Walking)+unsigned(i);
    }
    void ClickPage(){
        for(int i=0;i<HelpRows();++i){
            if(!(tab==TabRoom?ViewRow(i):MainRow(i)).Has(x,y))continue;
            const unsigned option=PageOption(i);
            if(!draftPages.enabled(option))return;
            if(PlayerPages::location(option)){
                const auto current=PlayerPages::assigned(draftPages.flags,option);
                const unsigned step=MainMinus(i).Has(x,y)?4:1;
                draftPages.assign(option,PlayerPages::Action((unsigned(current)+step)%5));
            }else if(option<PlayerPages::Device||option==PlayerPages::Crouch||option==PlayerPages::PathFollow||option==PlayerPages::Stabilize)draftPages.flags^=PlayerPages::bit(option);
            else if(MainMinus(i).Has(x,y)||MainPlus(i).Has(x,y)){
                const auto cm=uint8_t(std::clamp(int(draftPages.value(option))+(MainPlus(i).Has(x,y)?1:-1),20,150));
                if(option==PlayerPages::Device)draftPages.device=cm;else draftPages.news=cm;
            }
            return;
        }
    }
    int HelpRows()const{
        if(!developer&&tab==TabReading)return 8;
        if(!developer&&tab==TabGestures)return PlayerPages::Device-PlayerPages::AugRight;
        if(!developer&&tab==TabView)return 9;
        if(!developer&&tab==TabControls)return 8;
        if(!developer&&tab==TabWheel)return 2;
        if(!developer&&tab==TabRoom)return 9;
        if(!developer&&tab==TabMovement)return 8;
        if(developer)return std::min(DevRows,int(DeveloperSettings::Count)-devPage*DevRows);
        if(tab==TabImage&&originalImage.scale)return originalImage.apartment.hasRaysControl()?7:originalImage.apartment.available()?6:4;
        return tab==TabPointers?(draftImage.shop.available()?5:3):tab==TabCamera?6:tab==TabGrenades?2:(tab==TabHands||tab==TabImage)?3:6;
    }
    void DevLoad(const Transport::MenuState& game){devDraft=devOriginal=game.devConfigured;devExitConfirm=false;helpRow=0;}
    void DevSubmit(){devLeaveAfterSave=devExitConfirm;devMask=devDraft^devOriginal;devValues=devDraft;++devRequest;devSaving=true;}
    void DevPublish(Transport::MenuState& menu)const{
        menu.devRequest=devRequest;menu.devMask=devMask;menu.devValues=devValues;
        // Zero means keep. Clear both legacy fields even on a reused channel.
        menu.devHitSound=menu.devObjectSound=0;
    }

    uint32_t draftThrowAim{},originalThrowAim{},requestedThrowAim{};
    uint32_t draftMenuPointer{},originalMenuPointer{},requestedMenuPointer{};
    uint32_t draftMenuScroll{},originalMenuScroll{},requestedMenuScroll{};
    static const wchar_t* MenuOptionLabel(uint32_t v){return v==3?L"CUSTOM":v==2?L"ON":v==1?L"OFF":L"UNAVAILABLE";}
    bool draftThrowMarker{},originalThrowMarker{},throwMarkerAvailable{};uint32_t requestedThrowMarker{};
    bool draftCoverFollow{},originalCoverFollow{},coverFollowAvailable{};uint32_t requestedCoverFollow{};
    bool draftScope{},originalScope{},scopeAvailable{};uint32_t requestedImmersiveScope{};
    // Transport 40: scope style (lens or full view), lens steadying and shadow, in percent.
    bool draftLens{},originalLens{},lensAvailable{};uint32_t requestedScopeStyle{};
    uint32_t draftSteady{},originalSteady{},requestedSteady{};bool steadyAvailable{}; // requested: wire, 0 = keep
    uint32_t draftShadow{},originalShadow{},requestedShadow{};bool shadowAvailable{};
    bool LensDrafted()const{return draftScope&&draftLens&&lensAvailable;}
    void NextScopeStyle(){ // OFF -> FULL VIEW -> LENS -> OFF
        if(!draftScope){draftScope=true;draftLens=false;}
        else if(!draftLens&&lensAvailable)draftLens=true;
        else {draftScope=false;draftLens=originalLens;}
    }
    uint32_t draftCrosshair{},originalCrosshair{},requestedCrosshair{}; // CoverCrosshair mode, 0 = unavailable
    uint32_t draftHandPointers{},originalHandPointers{},requestedHandPointers{}; // HandPointer mode, 0 = unavailable
    uint32_t draftQuickBar{},originalQuickBar{},requestedQuickBar{}; // 1 always shown, 2 auto-hide, 0 = unavailable
    bool imageAvailable{};int draftBrightness{},originalBrightness{},draftContrast{},originalContrast{};
    uint32_t requestedBrightness{},requestedContrast{}; // ImageAdjust wire values, 0 = unchanged
    uint32_t draftHudSize{},originalHudSize{},requestedHudSize{}; // percent; 0 = unavailable / unchanged
    // Transport 33, as in MenuState; 0 = unavailable / unchanged.
    uint32_t draftHandHit{},originalHandHit{},requestedHandHit{};
    uint32_t draftWeaponHit{},originalWeaponHit{},requestedWeaponHit{};
    uint32_t draftHitSpeed{},originalHitSpeed{},requestedHitSpeed{};
    uint32_t draftHitSound{},originalHitSound{},requestedHitSound{};
    uint32_t draftObjectSound{},originalObjectSound{},requestedObjectSound{};
    bool HitsOn() const {return draftHandHit==2||draftWeaponHit>1;}
    uint32_t draftSprint{},originalSprint{},requestedSprint{}; // DirectionConfig::SprintValue; 0 = unavailable / unchanged
    // Transport 30, Hands tab.
    bool leftHandedAvailable{},draftLeftHanded{},originalLeftHanded{};uint32_t requestedLeftHanded{};
    bool swapSticksAvailable{},draftSwapSticks{},originalSwapSticks{};uint32_t requestedSwapSticks{};
    bool holdPage{};std::array<uint32_t,8> draftHold{},originalHold{},requestedHold{};uint32_t requestedHoldMask{};
    std::array<uint32_t,8> HoldBase() const {return draftReset?std::array<uint32_t,8>{}:originalHold;}
    void ResetTabDrafts(){draftPages=originalPages;draftImage=originalImage;draftMenuPointer=originalMenuPointer;draftMenuScroll=originalMenuScroll;draftLeftHanded=originalLeftHanded;draftSwapSticks=originalSwapSticks;draftHold=originalHold;holdPage=false;draftThrowAim=originalThrowAim;draftThrowMarker=originalThrowMarker;draftCoverFollow=originalCoverFollow;draftScope=originalScope;draftLens=originalLens;draftSteady=originalSteady;draftShadow=originalShadow;draftCrosshair=originalCrosshair;draftHandPointers=originalHandPointers;draftQuickBar=originalQuickBar;draftBrightness=originalBrightness;draftContrast=originalContrast;draftHudSize=originalHudSize;draftSprint=originalSprint;draftHandHit=originalHandHit;draftWeaponHit=originalWeaponHit;draftHitSpeed=originalHitSpeed;draftHitSound=originalHitSound;draftObjectSound=originalObjectSound;}
    bool TabDirty() const {return WristChanged()||ShopChanged()||WheelChanged()||draftPages!=originalPages||ImageChanged()||draftMenuPointer!=originalMenuPointer||draftMenuScroll!=originalMenuScroll||draftLeftHanded!=originalLeftHanded||draftSwapSticks!=originalSwapSticks||draftHold!=HoldBase()||draftThrowAim!=originalThrowAim||draftThrowMarker!=originalThrowMarker||draftCoverFollow!=originalCoverFollow||draftScope!=originalScope||draftLens!=originalLens||draftSteady!=originalSteady||draftShadow!=originalShadow||draftCrosshair!=originalCrosshair||draftHandPointers!=originalHandPointers||draftQuickBar!=originalQuickBar||draftBrightness!=originalBrightness||draftContrast!=originalContrast||draftHudSize!=originalHudSize||draftSprint!=originalSprint||draftHandHit!=originalHandHit||draftWeaponHit!=originalWeaponHit||draftHitSpeed!=originalHitSpeed;}
    void LoadTabDrafts(const Transport::MenuState& game){
        draftMenuPointer=originalMenuPointer=game.menuPointer;draftMenuScroll=originalMenuScroll=game.menuScroll;
        leftHandedAvailable=game.leftHanded==1||game.leftHanded==2;draftLeftHanded=originalLeftHanded=game.leftHanded==2;
        swapSticksAvailable=game.swapSticks==1||game.swapSticks==2;draftSwapSticks=originalSwapSticks=game.swapSticks==2;
        for(size_t i=0;i<8;++i)draftHold[i]=originalHold[i]=game.holdMs[i];holdPage=false;
        draftThrowAim=originalThrowAim=game.throwAim<=4?game.throwAim:0;
        throwMarkerAvailable=game.throwMarker==1||game.throwMarker==2;draftThrowMarker=originalThrowMarker=game.throwMarker==2;
        coverFollowAvailable=game.coverFollow==1||game.coverFollow==2;draftCoverFollow=originalCoverFollow=game.coverFollow==2;
        scopeAvailable=game.immersiveScope==1||game.immersiveScope==2;draftScope=originalScope=game.immersiveScope==2;
        lensAvailable=game.scopeStyle==1||game.scopeStyle==2;draftLens=originalLens=game.scopeStyle==2;
        steadyAvailable=game.scopeSteady>=1&&game.scopeSteady<=81;draftSteady=originalSteady=steadyAvailable?(game.scopeSteady-1u)*5u:0u;
        shadowAvailable=game.scopeShadow>=1&&game.scopeShadow<=101;draftShadow=originalShadow=shadowAvailable?game.scopeShadow-1u:0u;
        draftCrosshair=originalCrosshair=game.crosshair<=4?game.crosshair:0;
        draftQuickBar=originalQuickBar=game.quickBar<=2?game.quickBar:0;
        draftHandPointers=originalHandPointers=game.handPointers<=4?game.handPointers:0;
        imageAvailable=game.brightness&&game.contrast&&ImageAdjust::ValidWire(game.brightness)&&ImageAdjust::ValidWire(game.contrast);
        draftBrightness=originalBrightness=imageAvailable?ImageAdjust::Decode(game.brightness):0;
        draftContrast=originalContrast=imageAvailable?ImageAdjust::Decode(game.contrast):0;
        draftImage=originalImage={game.renderPercent,{},game.wheel,game.wristLayout,game.apartment,game.shop};
        draftPages=originalPages=game.pages;
        draftHudSize=originalHudSize=game.hudSize>=HudSizeMin&&game.hudSize<=HudSizeMax?game.hudSize:0;
        draftHandHit=originalHandHit=game.handHit<=2?game.handHit:0;
        draftWeaponHit=originalWeaponHit=game.weaponHit<=3?game.weaponHit:0;
        draftHitSpeed=originalHitSpeed=game.hitSpeed>=10&&game.hitSpeed<=140?game.hitSpeed:0;
        draftHitSound=originalHitSound=HandHitSound::ValidWire(game.hitSound)?game.hitSound:0;
        draftObjectSound=originalObjectSound=ObjectHitSound::ValidWire(game.objectSound)?game.objectSound:0;
        draftSprint=originalSprint=game.sprint<=DirectionConfig::SprintWalking?game.sprint:0;
    }
    float draftZoom{},originalZoom{},requestedZoom{}; // requestedZoom 0 = unchanged
    bool scalePage{};float draftScale{LiveWorldScale::Default},originalScale{LiveWorldScale::Default},requestedScale{LiveWorldScale::Default};
    bool remapping{};size_t selected{};int page{};
    bool listening{},captureReady{},confirming{},captureRelease{},scrollArmed{};
    int candidate{-1},pressedSlot{-1};uint64_t pressAt{};
    Rect Area() const {return open?(remapping||holdPage?ListPanel:Panel):Entry;}
    void Submit(){
        // A failed attempt may already have applied live or written some keys.
        // Retry the union of this panel's edits, including changes now undone.
        // Never resend untouched custom values or a previous panel's edits.
        auto send=[this](bool changed,auto previous){return changed||(committed&&previous!=0);};
        requestedPages=send(draftPages!=originalPages,requestedPages.present())?draftPages:PlayerPages::Values{};
        const auto prior=requestedImage;
        requestedImage=draftImage;
        if(!send(WristChanged(),prior.wrist))requestedImage.wrist=0;
        if(!send(draftImage.scale!=originalImage.scale,prior.scale))requestedImage.scale=0;
        if(!send(draftImage.apartment.percent!=originalImage.apartment.percent,prior.apartment.percent))requestedImage.apartment.percent=0;
        if(!send(draftImage.apartment.samples!=originalImage.apartment.samples,prior.apartment.samples))requestedImage.apartment.samples=0;
        if(!send(draftImage.apartment.rays!=originalImage.apartment.rays,prior.apartment.rays))requestedImage.apartment.rays=0;
        if(!send(draftImage.shop.inches!=originalImage.shop.inches,prior.shop.inches))requestedImage.shop.inches=0;
        if(!send(draftImage.shop.scroll!=originalImage.shop.scroll,prior.shop.scroll))requestedImage.shop.scroll=0;
        if(!send(draftImage.wheel.mode!=originalImage.wheel.mode,prior.wheel.mode))requestedImage.wheel.mode=0;
        if(!send(draftImage.wheel.inches!=originalImage.wheel.inches,prior.wheel.inches))requestedImage.wheel.inches=0;
        requestedObjectSound=0;requestedHitSound=0;
        requestedMenuPointer=originalMenuPointer&&send(draftMenuPointer!=originalMenuPointer,requestedMenuPointer)?draftMenuPointer:0u;
        requestedMenuScroll=originalMenuScroll&&send(draftMenuScroll!=originalMenuScroll,requestedMenuScroll)?draftMenuScroll:0u;
        requestedHandHit=originalHandHit&&send(draftHandHit!=originalHandHit,requestedHandHit)?draftHandHit:0u;
        requestedWeaponHit=originalWeaponHit&&send(draftWeaponHit!=originalWeaponHit,requestedWeaponHit)?draftWeaponHit:0u;
        requestedHitSpeed=originalHitSpeed&&send(draftHitSpeed!=originalHitSpeed,requestedHitSpeed)?draftHitSpeed:0u;
        requestedSprint=originalSprint&&send(draftSprint!=originalSprint,requestedSprint)?draftSprint:0u;
        requestedHudSize=originalHudSize&&send(draftHudSize!=originalHudSize,requestedHudSize)?draftHudSize:0u;
        requestedLeftHanded=leftHandedAvailable&&send(draftLeftHanded!=originalLeftHanded,requestedLeftHanded)?(draftLeftHanded?2u:1u):0u;
        requestedSwapSticks=swapSticksAvailable&&send(draftSwapSticks!=originalSwapSticks,requestedSwapSticks)?(draftSwapSticks?2u:1u):0u;
        requestedBrightness=imageAvailable&&send(draftBrightness!=originalBrightness,requestedBrightness)?ImageAdjust::Encode(draftBrightness):0u;
        requestedContrast=imageAvailable&&send(draftContrast!=originalContrast,requestedContrast)?ImageAdjust::Encode(draftContrast):0u;
        requestedQuickBar=originalQuickBar&&send(draftQuickBar!=originalQuickBar,requestedQuickBar)?draftQuickBar:0u;
        requestedCrosshair=originalCrosshair&&send(draftCrosshair!=originalCrosshair,requestedCrosshair)?draftCrosshair:0u;
        requestedHandPointers=originalHandPointers&&send(draftHandPointers!=originalHandPointers,requestedHandPointers)?draftHandPointers:0u;
        requestedThrowAim=originalThrowAim&&send(draftThrowAim!=originalThrowAim,requestedThrowAim)?draftThrowAim:0u;
        requestedThrowMarker=throwMarkerAvailable&&send(draftThrowMarker!=originalThrowMarker,requestedThrowMarker)?(draftThrowMarker?2u:1u):0u;
        requestedCoverFollow=coverFollowAvailable&&send(draftCoverFollow!=originalCoverFollow,requestedCoverFollow)?(draftCoverFollow?2u:1u):0u;
        requestedImmersiveScope=scopeAvailable&&send(draftScope!=originalScope,requestedImmersiveScope)?(draftScope?2u:1u):0u;
        requestedScopeStyle=lensAvailable&&send(draftLens!=originalLens,requestedScopeStyle)?(draftLens?2u:1u):0u;
        requestedSteady=steadyAvailable&&send(draftSteady!=originalSteady,requestedSteady)?draftSteady/5u+1u:0u;
        requestedShadow=shadowAvailable&&send(draftShadow!=originalShadow,requestedShadow)?draftShadow+1u:0u;
        requestedHandHud=handHudAvailable&&send(draftHandHud!=originalHandHud,requestedHandHud)?(draftHandHud?2u:1u):0u;
        requestedZoom=send(draftZoom!=originalZoom,requestedZoom)?draftZoom:0.f;
        const auto base=HoldBase();
        if(!committed)requestedHoldMask=0;
        for(size_t i=0;i<8;++i)if(draftHold[i]!=base[i])requestedHoldMask|=1u<<i;
        requestedHold=draftHold;
        requestedDialogue=draftDialogue;
        requestedScale=draftScale;
        requestedInteraction=draftInteraction;
        requestedReset=draftReset;
        requestedResponse=draftResponse;
        requested=draft;
        requestedSnap=draftSnap;
        requestedMovement=draftMovement;
        requestedBindings=draftBindings;
        if(draftReset)requestedBindingMask=(1u<<ButtonBindings::Count)-1;
        requestedBindingMask|=ButtonBindings::Changes(draftBindings,originalBindings);
        ++request;
        saving=true;
        committed=true;
    }
    void Assign(){
        const auto target=ButtonBindings::Targets[selected].value;
        for(auto& value:draftBindings)if(value==target)value=0;
        draftBindings[size_t(candidate)]=target;confirming=false;candidate=-1;
    }
    ButtonBindings::Layout draftBindings{},originalBindings{},requestedBindings{};
    uint32_t requestedBindingMask{};
    // After a failed save the main tabs already have Close on the left.
    // Child tabs use that button to return to their parent instead.
    bool ShowPlayerDiscard() const {return !committed||saving||tab>=Tabs;}
    bool Dirty() const {return TabDirty()||draftHandHud!=originalHandHud||draftZoom!=originalZoom||draftDialogue!=originalDialogue||draftScale!=originalScale|| draftReset||draftInteraction!=originalInteraction|| draftResponse!=originalResponse||draft!=original||draftSnap!=originalSnap||draftMovement!=originalMovement||draftBindings!=originalBindings||committed;}
    void ResetDraft(){const bool wasHold=holdPage;ResetTabDrafts();holdPage=wasHold;draftHandHud=originalHandHud;draftZoom=originalZoom;draftDialogue=originalDialogue;draftScale=originalScale;draftReset=false;draftInteraction=originalInteraction;draftResponse=originalResponse;draft=original;draftSnap=originalSnap;draftMovement=originalMovement;draftBindings=originalBindings;requestedBindingMask=0;committed=false;}
    int Changes()const{
        int n=0;auto add=[&](bool v){n+=int(v);};
        add(draftImage.apartment.percent!=originalImage.apartment.percent);
        add(draftImage.apartment.samples!=originalImage.apartment.samples);
        add(draftImage.apartment.rays!=originalImage.apartment.rays);
        add(draftImage.shop.inches!=originalImage.shop.inches);add(draftImage.shop.scroll!=originalImage.shop.scroll);
        add(WristChanged());add(draftImage.wheel.mode!=originalImage.wheel.mode);add(draftImage.wheel.inches!=originalImage.wheel.inches);
        for(unsigned i=0;i<PlayerPages::Count;++i)add(draftPages.value(i)!=originalPages.value(i));
        add(draftLeftHanded!=originalLeftHanded);add(draftSwapSticks!=originalSwapSticks);add(draftHold!=originalHold);add(draftBindings!=originalBindings||draftReset);
        add(draftMenuPointer!=originalMenuPointer);add(draftMenuScroll!=originalMenuScroll);add(draftThrowAim!=originalThrowAim);add(draftThrowMarker!=originalThrowMarker);add(draftCoverFollow!=originalCoverFollow);add(draftScope!=originalScope);add(draftLens!=originalLens);add(draftSteady!=originalSteady);add(draftShadow!=originalShadow);add(draftCrosshair!=originalCrosshair);add(draftHandPointers!=originalHandPointers);add(draftQuickBar!=originalQuickBar);add(draftBrightness!=originalBrightness);add(draftContrast!=originalContrast);add(draftImage.scale!=originalImage.scale);add(draftHudSize!=originalHudSize);add(draftSprint!=originalSprint);add(draftHandHit!=originalHandHit);add(draftWeaponHit!=originalWeaponHit);add(draftHitSpeed!=originalHitSpeed);add(draftHandHud!=originalHandHud);add(draftZoom!=originalZoom);add(draftDialogue!=originalDialogue);add(draftScale!=originalScale);add(draftInteraction!=originalInteraction);add(draftResponse!=originalResponse);add(draft!=original);add(draftSnap!=originalSnap);add(draftMovement!=originalMovement);return n;
    }
    void Update(bool eligible,bool focused,bool ray,float px,float py,const GamepadMapping::Input& in,const Transport::MenuState& game,uint64_t now=GetTickCount64(),bool pointerOnly=false) {
        if(pointerOnly&&shortcutAvailable){
            open=developer=remapping=listening=confirming=captureRelease=false;
            nativeCapture=releaseGate=armed=false;recenterAt=0;
        }
        shortcutAvailable=!pointerOnly;
        recenterPulse=false;
        if(devSaving&&game.devAcknowledged==devRequest){
            if(game.devSaved==devRequest&&game.devResult==0){devSaving=false;DevLoad(game);if(devLeaveAfterSave)developer=false;devLeaveAfterSave=false;}
            else if(game.devResult==2||game.devResult==3){
                devSaving=false;
                // Reveal the status on the editor without losing the draft.
                if(devExitConfirm){devExitConfirm=false;devLeaveAfterSave=false;armed=false;}
            }
        }
        if(!eligible||!focused){developer=false;devExitConfirm=exitConfirm=false;}

        visible=eligible&&focused;pointer=visible&&ray;x=px;y=py;
        if(!visible||!in.active||!open)recenterAt=0;
        const bool wasOpen=open;
        if(open&&pointer&&!remapping&&!holdPage&&!scalePage&&!exitConfirm&&!devExitConfirm)
            for(int i=0;i<HelpRows();++i)if(Rect{220,!developer&&(tab==TabView||tab==TabRoom)?ViewRowY(i):MainRowY(i),820,52}.Has(x,y))helpRow=i;

        // Stick navigation owns focus until deliberate aim movement or a trigger.
        if(!open&&(std::abs(in.leftX)>.2f||std::abs(in.leftY)>.2f)){
            stickNavigation=true;stickAnchorX=x;stickAnchorY=y;
        }else if(stickNavigation&&pointer&&
            (std::hypot(x-stickAnchorX,y-stickAnchorY)>35.f||in.rightTrigger>.05f))stickNavigation=false;
        if(stickNavigation&&!open)pointer=false;
        if(saving&&game.acknowledged==request){
            if(game.saved==request&&game.result==0){saving=false;open=false;armed=false;}
            else if(game.result==2||game.result==3){
                saving=false;
                if(exitConfirm){exitConfirm=false;armed=false;}
            }
        }
        if(!visible){ResetTabDrafts();draftHandHud=originalHandHud;draftZoom=originalZoom;draftDialogue=originalDialogue;scalePage=false;draftScale=originalScale;open=false;remapping=false;listening=confirming=captureReady=resetConfirm=false;candidate=pressedSlot=-1;draftInteraction=originalInteraction;draftReset=false;draftResponse=originalResponse;draft=original;draftSnap=originalSnap;draftMovement=originalMovement;draftBindings=originalBindings;armed=false;nativeCapture=false;}
        if(visible&&in.rightTrigger<.05f)armed=true;
        bool hit=shortcutAvailable&&pointer&&Area().Has(x,y);
        // Capture from first trigger movement, before the game's low threshold.
        if(visible&&hit&&in.rightTrigger>.05f)releaseGate=true;
        // Lock a press to the native menu or the VR panel until trigger release.
        if(in.rightTrigger<.05f)nativeCapture=false;
        nativePointer=pointer;
        bool nativeHit=pointer&&!open&&(!shortcutAvailable||!Entry.Has(x,y))&&!releaseGate;
        if(nativeHit&&armed&&in.rightTrigger>.05f)nativeCapture=true;
        nativeDown=nativeHit&&nativeCapture&&in.rightTrigger>.5f;
        const bool down=in.rightTrigger>.5f;
        // A capture consumes the whole press/release, including the pointer trigger.
        // Wait for neutral after opening so the click that chose the row cannot bind itself.
        bool capturing=listening||captureRelease;
        if(captureRelease&&Neutral(in))captureRelease=false;
        if(listening&&!in.active){listening=false;captureReady=false;pressedSlot=-1;captureRelease=true;}
        if(listening&&visible){
            if(in.menu||(captureReady&&pointer&&Cancel.Has(x,y)&&down&&!triggerDown)){
                listening=false;captureRelease=true;
            }else if(!captureReady){if(Neutral(in))captureReady=true;}
            else {
                const auto presses=Presses(in);
                if(presses&&(presses&(presses-1))){pressedSlot=-1;captureReady=false;}
                else if(pressedSlot<0&&presses){
                    for(int i=0;i<20;++i)if(presses&(1u<<i)){pressedSlot=i;pressAt=now;break;}
                }else if(pressedSlot>=0&&presses&&presses!=(1u<<pressedSlot)){
                    pressedSlot=-1;captureReady=false;
                }else if(pressedSlot>=0&&!presses){
                    candidate=pressedSlot;
                    if(candidate<8&&draftHold[size_t(candidate)]&&now-pressAt<draftHold[size_t(candidate)])candidate+=10;
                    pressedSlot=-1;listening=false;confirming=true;captureRelease=true;
                }
            }
        }
        const bool counting=recenterAt!=0;
        if(counting){
            if(in.menu||(armed&&down&&!triggerDown&&hit&&Back.Has(x,y)))recenterAt=0;
            else if(now>=recenterAt){recenterAt=0;recenterPulse=true;armed=false;releaseGate=true;}
            recenterSeconds=recenterAt?int((recenterAt-now+999)/1000):0;
        }
        if(!counting&&visible&&armed&&down&&!triggerDown&&hit&&!nativeCapture&&!capturing) {
            if(!open){exitConfirm=false;developer=false;helpRow=0;LoadTabDrafts(game);handHudAvailable=game.handHud!=0;draftHandHud=originalHandHud=game.handHud==2;draftZoom=originalZoom=game.scopeZoom;draftDialogue=originalDialogue=game.dialogue!=0;scalePage=false;draftScale=originalScale=game.worldScale;open=true;remapping=false;listening=confirming=captureRelease=resetConfirm=draftReset=false;draftInteraction=originalInteraction=game.interaction;page=0;selected=0;requestedBindingMask=0;releaseGate=true;draftResponse=originalResponse=game.response;draft=original=game.degrees;draftSnap=originalSnap=game.snapEnabled!=0;draftMovement=originalMovement=game.movement;draftBindings=originalBindings=game.bindings;committed=false;}
            else if(developer){
                if(!devSaving){
                    if(devExitConfirm){
                        if(Save.Has(x,y)&&DevDirty())DevSubmit();
                        else if(Discard.Has(x,y)){DevLoad(game);developer=false;devExitConfirm=false;}
                        else if(Back.Has(x,y))devExitConfirm=false;
                    }else if(Back.Has(x,y)){if(DevDirty())devExitConfirm=true;else developer=false;}
                    else if(Discard.Has(x,y))DevLoad(game);
                    else if(Save.Has(x,y)&&DevDirty())DevSubmit();
                    else if(DevPrevious.Has(x,y)){devPage=std::max(0,devPage-1);helpRow=0;}
                    else if(DevNext.Has(x,y)){devPage=std::min(int((DeveloperSettings::Count-1)/DevRows),devPage+1);helpRow=0;}
                    else for(int i=0;i<DevRows;++i){int index=devPage*DevRows+i;if(index<int(DeveloperSettings::Count)&&MainRow(i).Has(x,y))devDraft^=1u<<DeveloperSettings::MenuIndex(index);}
                }
            }
            else if(exitConfirm&&!saving){
                if(Save.Has(x,y))Submit();
                else if(Discard.Has(x,y)){ResetDraft();open=false;exitConfirm=false;armed=false;}
                else if(Back.Has(x,y))exitConfirm=false;
            }
            else if(scalePage&&!saving){
                if(Back.Has(x,y))scalePage=false;
                else if(Save.Has(x,y)&&Dirty())Submit();
                else if(Discard.Has(x,y)){if(committed){open=false;armed=false;}else ResetDraft();}
                else if(draftPages.valid()&&EyeReset.Has(x,y))draftPages.eyeCm=0;
                else if(draftPages.valid()&&(EyeMinus.Has(x,y)||EyePlus.Has(x,y)||EyeDown5.Has(x,y)||EyeUp5.Has(x,y))){
                    int step=EyeDown5.Has(x,y)?-5:EyeUp5.Has(x,y)?5:EyeMinus.Has(x,y)?-1:1;
                    draftPages.eyeCm=uint8_t(StandingEye::adjust(draftPages.eyeCm,draftScale,step));
                }
                else if(ScaleReset.Has(x,y))draftScale=LiveWorldScale::Default;
                else if(ScaleMinus.Has(x,y))draftScale=std::clamp(draftScale-1.f,10.f,1000.f);
                else if(ScalePlus.Has(x,y))draftScale=std::clamp(draftScale+1.f,10.f,1000.f);
            }
            else if(holdPage&&!saving){
                if(ListBack.Has(x,y))holdPage=false;
                else if(ListSave.Has(x,y)&&Dirty())Submit();
                else if(ListDiscard.Has(x,y)){if(committed){open=false;armed=false;}else ResetDraft();}
                else for(int i=0;i<HoldRows;++i){
                    auto& v=draftHold[size_t(i)];
                    if(HoldMinus(i).Has(x,y)){v=v>uint32_t(HoldMenuMax)?uint32_t(HoldMenuMax):v>=uint32_t(HoldStep)?v-HoldStep:0;break;}
                    if(HoldPlus(i).Has(x,y)){v=std::min<uint32_t>(uint32_t(HoldMenuMax),std::max(v,v+HoldStep));break;}
                }
            }
            else if(remapping&&!saving){
                if(resetConfirm){
                    if(Confirm.Has(x,y)){draftBindings=ButtonBindings::Defaults;draftHold={};draftReset=true;resetConfirm=false;}
                    else if(Cancel.Has(x,y))resetConfirm=false;
                }else if(ResetBindings.Has(x,y))resetConfirm=true;
                else if(confirming){
                    if(Confirm.Has(x,y))Assign();
                    else if(Cancel.Has(x,y)){confirming=false;candidate=-1;}
                }else if(ListSave.Has(x,y)&&Dirty())Submit();
                else if(ListDiscard.Has(x,y)){if(committed){open=false;armed=false;}else ResetDraft();}
                else if(ListBack.Has(x,y))remapping=false;
                else if(PageUp.Has(x,y))page=std::max(0,page-1);
                else if(PageDown.Has(x,y))page=std::min(Actions-Rows,page+1);
                else for(int row=0;row<Rows;++row)if(Row(row).Has(x,y)){
                    selected=size_t(page+row);listening=true;captureReady=false;pressedSlot=-1;break;
                }
            }
            else if(!saving&&Back.Has(x,y)){
                if(tab==TabCamera||tab==TabPointers||tab==TabReading){tab=TabView;helpRow=0;}
                else if(tab==TabRoom){tab=TabMovement;helpRow=0;}
                else if(tab==TabGrenades||tab==TabGestures||tab==TabWheel){tab=TabControls;helpRow=0;}
                else if(Dirty()&&!committed)exitConfirm=true;
                else {open=false;armed=false;}
            }
            else if(!saving&&ShowPlayerDiscard()&&Discard.Has(x,y)){if(committed){open=false;armed=false;}else ResetDraft();}
            else if(!saving&&game.devEnabled&&DeveloperEntry.Has(x,y)){developer=true;devPage=0;DevLoad(game);}
            else if(!saving&&tab==TabControls&&draftImage.wheel.available()&&MainRow(7).Has(x,y)){tab=TabWheel;helpRow=0;}
            else if(!saving&&tab==TabWheel&&draftImage.wheel.available()&&MainRow(0).Has(x,y)){
                auto& mode=draftImage.wheel.mode;
                mode=mode==WheelSettings::Values::on?WheelSettings::Values::off:WheelSettings::Values::on;
            }
            else if(!saving&&tab==TabWheel&&draftImage.wheel.mode==WheelSettings::Values::on&&(MainMinus(1).Has(x,y)||MainPlus(1).Has(x,y))){
                auto& inches=draftImage.wheel.inches;
                int delta=MainPlus(1).Has(x,y)?WheelSettings::step:-WheelSettings::step;
                inches=uint8_t(std::clamp(inches+delta,WheelSettings::minInches,WheelSettings::maxInches));
            }
            else if(!saving&&tab==TabControls&&Grenades.Has(x,y)){tab=TabGrenades;helpRow=0;}
            else if(!saving&&tab==TabView&&draftPages.valid()&&ViewRow(7).Has(x,y)){
                const unsigned next=(draftPages.value(PlayerPages::Avatar)+(ViewMinus(7).Has(x,y)?2:1))%3;
                draftPages.flags=(draftPages.flags&~PlayerPages::avatarMask)|(next<<27);
            }
            else if(!saving&&tab==TabView&&draftHandHud&&WristSettings::Available(draftImage.wrist)&&WristRow.Has(x,y)){
                auto& layout=draftImage.wrist;
                const bool back=ViewMinus(8).Has(x,y);
                if(layout==WristSettings::Ends)layout=WristSettings::Auto;
                else layout=uint8_t(WristSettings::Auto+(layout-WristSettings::Auto+(back?2:1))%3);
            }
            else if(!saving&&tab==TabView&&Pointers.Has(x,y)){tab=TabPointers;helpRow=0;}
            else if(!saving&&tab==TabView&&Camera.Has(x,y)){tab=TabCamera;helpRow=0;}
            else if(!saving&&Dirty()&&Save.Has(x,y))Submit();
            else if(!saving&&TabAt(x,y)>=0){tab=TabAt(x,y);helpRow=0;}
            else if(!saving&&draftPages.valid()&&(tab==TabMovement||tab==TabView||tab==TabControls)&&(tab==TabView?ViewRow(6):PageLink).Has(x,y)){
                tab=tab==TabMovement?TabRoom:tab==TabControls?TabGestures:TabReading;helpRow=0;
            }
            else if(!saving&&(tab==TabRoom||tab==TabReading||tab==TabGestures)&&!Recenter.Has(x,y))ClickPage();
            else if(!saving&&tab<Tabs&&CaptureSingle.Has(x,y))captureF8.Toggle(now,FrameCapture::Sequence::Single);
            else if(!saving&&tab<Tabs&&CaptureBurst.Has(x,y))captureF8.Toggle(now,FrameCapture::Sequence::Burst);
            else if(!saving&&Recenter.Has(x,y)){recenterAt=now+3000;recenterSeconds=3;}
            // Movement tab.
            else if(!saving&&tab==TabMovement&&MainRow(7).Has(x,y)&&draftPages.valid())
                draftPages.flags^=PlayerPages::bit(PlayerPages::Independent);
            else if(!saving&&tab==TabMovement&&WorldScale.Has(x,y))scalePage=true;
            else if(!saving&&tab==TabMovement&&Response.Has(x,y)){draftResponse=(draftResponse+1)%3;}
            else if(!saving&&tab==TabMovement&&Movement.Has(x,y)){draftMovement=draftMovement==1?3:draftMovement==3?2:1;}
            else if(!saving&&tab==TabMovement&&originalSprint&&Sprint.Has(x,y)){draftSprint=DirectionConfig::NextSprint(draftSprint);}
            else if(!saving&&tab==TabMovement&&TurnMode.Has(x,y)){draftSnap=!draftSnap;}
            else if(!saving&&tab==TabMovement&&draftSnap&&(Minus.Has(x,y)||Plus.Has(x,y))){
                draft=std::clamp(draft+(Minus.Has(x,y)?-15.f:15.f),5.f,180.f);
            }
            // Controls tab.
            else if(!saving&&tab==TabControls&&Interaction.Has(x,y)){draftInteraction=DirectionConfig::Interaction::Next(draftInteraction);}
            else if(!saving&&tab==TabGrenades&&originalThrowAim&&ThrowAimRow.Has(x,y)){draftThrowAim=NextThrowAim(draftThrowAim);}
            else if(!saving&&tab==TabGrenades&&throwMarkerAvailable&&draftThrowAim!=1&&ThrowMarkerRow.Has(x,y)){draftThrowMarker=!draftThrowMarker;}
            else if(!saving&&tab==TabView&&originalQuickBar&&QuickBarRow.Has(x,y)){draftQuickBar=draftQuickBar==2?1:2;}
            else if(!saving&&tab==TabPointers&&draftImage.shop.available()&&(MainMinus(3).Has(x,y)||MainPlus(3).Has(x,y))){
                auto& inches=draftImage.shop.inches;
                const int delta=MainPlus(3).Has(x,y)?1:-1;
                inches=uint8_t(std::clamp(inches+delta,ShopSettings::minInches,ShopSettings::maxInches));
            }
            else if(!saving&&tab==TabPointers&&draftImage.shop.available()&&MainRow(4).Has(x,y)){
                auto& scroll=draftImage.shop.scroll;
                scroll=scroll==ShopSettings::Values::on?ShopSettings::Values::off:ShopSettings::Values::on;
            }
            else if(!saving&&tab==TabPointers&&originalMenuPointer&&MenuPointerRow.Has(x,y)){draftMenuPointer=draftMenuPointer==1?2:1;}
            else if(!saving&&tab==TabPointers&&originalMenuScroll&&MenuScrollRow.Has(x,y)){draftMenuScroll=draftMenuScroll==1?2:1;}
            else if(!saving&&tab==TabPointers&&originalHandPointers&&HandPointerRow.Has(x,y)){draftHandPointers=HandPointer::Next(draftHandPointers);}
            else if(!saving&&tab==TabControls&&Remap.Has(x,y)){remapping=true;}
            // Hands tab.
            else if(!saving&&tab==TabControls&&leftHandedAvailable&&LeftHandedRow.Has(x,y)){draftLeftHanded=!draftLeftHanded;MoveFire(draftBindings,draftLeftHanded);}
            else if(!saving&&tab==TabControls&&swapSticksAvailable&&SwapSticksRow.Has(x,y)){draftSwapSticks=!draftSwapSticks;}
            else if(!saving&&tab==TabControls&&HoldDelaysRow.Has(x,y)){holdPage=true;}
            else if(!saving&&tab==TabHands&&originalHandHit&&HandHitRow.Has(x,y)){draftHandHit=draftHandHit==2?1:2;}
            else if(!saving&&tab==TabHands&&originalWeaponHit&&WeaponHitRow.Has(x,y)){draftWeaponHit=draftWeaponHit%3+1;}
            else if(!saving&&tab==TabHands&&originalHitSpeed&&HitsOn()&&(HitSpeedMinus.Has(x,y)||HitSpeedPlus.Has(x,y))){
                // Minus never raises a value already below the menu's range (from the INI).
                if(HitSpeedPlus.Has(x,y))draftHitSpeed=std::min(std::max(draftHitSpeed+HitSpeedStep,HitSpeedMin),HitSpeedMax);
                else if(draftHitSpeed>HitSpeedMin)draftHitSpeed=std::max(draftHitSpeed-HitSpeedStep,HitSpeedMin);
            }
            // Image tab.
            else if(!saving&&tab==TabImage&&imageAvailable&&(BrightnessMinus.Has(x,y)||BrightnessPlus.Has(x,y))){
                draftBrightness=ImageAdjust::Clean(draftBrightness+(BrightnessPlus.Has(x,y)?ImageAdjust::Step:-ImageAdjust::Step));
            }
            else if(!saving&&tab==TabImage&&imageAvailable&&(ContrastMinus.Has(x,y)||ContrastPlus.Has(x,y))){
                draftContrast=ImageAdjust::Clean(draftContrast+(ContrastPlus.Has(x,y)?ImageAdjust::Step:-ImageAdjust::Step));
            }
            else if(!saving&&tab==TabImage&&originalImage.scale&&originalImage.scale!=ImagePresets::Custom&&(RenderMinus.Has(x,y)||RenderPlus.Has(x,y))){
                draftImage.scale=uint8_t(std::clamp(int(draftImage.scale)+(RenderPlus.Has(x,y)?5:-5),100,125));
            }
            else if(!saving&&tab==TabImage&&originalImage.scale&&originalImage.apartment.available()&&
                    (MainMinus(4).Has(x,y)||MainPlus(4).Has(x,y))){
                auto& p=draftImage.apartment.percent;
                const int delta=MainPlus(4).Has(x,y)?ApartmentSettings::step:-ApartmentSettings::step;
                p=uint8_t(std::clamp(p+delta,ApartmentSettings::minimum,ApartmentSettings::maximum));
            }
            else if(!saving&&tab==TabImage&&originalImage.scale&&originalImage.apartment.available()&&MainRow(5).Has(x,y)){
                const auto n=draftImage.apartment.samples;
                draftImage.apartment.samples=MainMinus(5).Has(x,y)?(n==1?4:n==2?1:2):(n==1?2:n==2?4:1);
            }
            else if(!saving&&tab==TabImage&&originalImage.scale&&originalImage.apartment.hasRaysControl()&&MainRow(6).Has(x,y)){
                draftImage.apartment.rays=draftImage.apartment.rays==ApartmentSettings::raysOn?
                    ApartmentSettings::raysOff:ApartmentSettings::raysOn;
            }
            else if(!saving&&tab==TabImage&&imageAvailable&&ImageReset.Has(x,y)){draftBrightness=draftContrast=0;}
            else if(!saving&&tab==TabView&&originalHudSize&&(HudSizeMinus.Has(x,y)||HudSizePlus.Has(x,y))){
                if(HudSizePlus.Has(x,y))draftHudSize=std::min(draftHudSize+HudSizeStep,HudSizeMax);
                else draftHudSize=std::max(draftHudSize-HudSizeStep,HudSizeMin);
            }
            // View tab.
            else if(!saving&&tab==TabView&&handHudAvailable&&HandHud.Has(x,y)){draftHandHud=!draftHandHud;}
            else if(!saving&&tab==TabCamera&&scopeAvailable&&ScopeRow.Has(x,y)){NextScopeStyle();}
            else if(!saving&&tab==TabCamera&&LensDrafted()&&steadyAvailable&&(SteadyMinus.Has(x,y)||SteadyPlus.Has(x,y))){
                if(SteadyPlus.Has(x,y))draftSteady=std::min((draftSteady/SteadyStep+1)*SteadyStep,SteadyMax);
                else draftSteady=draftSteady%SteadyStep?draftSteady/SteadyStep*SteadyStep:(draftSteady>=SteadyStep?draftSteady-SteadyStep:0u);
            }
            else if(!saving&&tab==TabCamera&&LensDrafted()&&shadowAvailable&&(ShadowMinus.Has(x,y)||ShadowPlus.Has(x,y))){
                if(ShadowPlus.Has(x,y))draftShadow=std::min((draftShadow/ShadowStep+1)*ShadowStep,ShadowMax);
                else draftShadow=draftShadow%ShadowStep?draftShadow/ShadowStep*ShadowStep:(draftShadow>=ShadowStep?draftShadow-ShadowStep:0u);
            }
            else if(!saving&&tab==TabCamera&&draftScope&&game.scopeZoom>=1&&(ZoomMinus.Has(x,y)||ZoomPlus.Has(x,y))){
                // Minus never raises a value already below the menu floor (from the INI).
                if(ZoomPlus.Has(x,y))draftZoom=std::min(std::max(draftZoom+ZoomStep,ZoomMin),ZoomMax);
                else if(draftZoom>ZoomMin)draftZoom=std::max(draftZoom-ZoomStep,ZoomMin);
            }
            else if(!saving&&tab==TabCamera&&coverFollowAvailable&&CoverFollowRow.Has(x,y)){draftCoverFollow=!draftCoverFollow;}
            else if(!saving&&tab==TabCamera&&game.dialogueAvailable&&Dialogue.Has(x,y)){draftDialogue=!draftDialogue;}
            else if(!saving&&tab==TabView&&originalCrosshair&&CrosshairRow.Has(x,y)){draftCrosshair=CoverCrosshair::Next(draftCrosshair);}
        }
        // One step per stick deflection; no frame-rate-dependent repeats.
        if(std::abs(in.leftY)<.2f)scrollArmed=true;
        if(remapping&&!listening&&!confirming&&!resetConfirm&&!saving&&scrollArmed&&std::abs(in.leftY)>.6f){
            page=std::clamp(page+(in.leftY<0?1:-1),0,Actions-Rows);scrollArmed=false;
        }
        if(std::abs(in.rightX)<.2f)stickArmed=true;
        if(open&&pointer&&tab==TabMovement&&MainRow(1).Has(x,y)&&stickArmed&&std::abs(in.rightX)>.6f&&
           std::abs(in.rightX)>std::abs(in.rightY)&&in.rightTrigger<.05f&&
           !saving&&!developer&&!exitConfirm&&!holdPage&&!remapping&&!scalePage&&!counting&&draftSnap) {
            draft=std::clamp(draft+(in.rightX>0?15.f:-15.f),5.f,180.f);
            stickArmed=false;
        }
        triggerDown=down;
        if(wasOpen&&!open)releaseGate=true;
        blocked=open||releaseGate||nativeCapture;
        if(!open&&!nativeCapture&&in.active&&Neutral(in)){releaseGate=false;blocked=false;}
    }
};
}
