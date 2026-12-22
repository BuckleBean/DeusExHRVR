#pragma once
#include <windows.h>
#include <cstdint>
#include <cwchar>
#include <cstddef>
#include "ButtonBindings.h"
#include "PlayerPages.h"
#include "WheelSettings.h"
#include "ShopSettings.h"
#include "ApartmentSettings.h"
namespace Transport {
inline constexpr uint32_t Magic=0x52485844, Version=54;
// Same monotonic clock in the game and companion. Only accepted gestures publish a pulse.
struct AugFeedback {uint64_t right,left;};
// Tracking quality for optional grip diagnostics. Validity remains in GripPose.
inline constexpr uint32_t RightTracked=2,LeftTracked=4,HeadTracked=8;
// Tracking::reserved bit 4. The native Frame profile already sends Xbox face labels.
inline constexpr uint32_t FrameFaceButtons=1u<<4;
struct alignas(8) MenuState {
    uint64_t gameTick,hostTick;
    uint32_t eligible,blocked,snapEnabled,request;
    uint32_t acknowledged,saved,result,requestedSnap;
    float degrees,requestedDegrees;
    float pointerX,pointerY;
    uint32_t pointerActive,pointerDown;
    uint32_t movement,requestedMovement;
    ButtonBindings::Layout bindings,requestedBindings;
    uint32_t bindingMask;
    uint32_t holdMs[8],tapTargets[8];
    uint32_t recenterRequest,recenterAck;
    uint32_t response,requestedResponse;
    // Interaction method: 1 head, 2 right, 4 both. Preserve 0 mouse and 3 left-only from INI.
    uint32_t interaction,requestedInteraction,resetBindings,crosshair; // crosshair: CoverCrosshair mode (transport 26)
    // scopeZoom: the game's live ScopeMagnification (0 from a DLL that predates it).
    // requestedScopeZoom: 1-12 (the menu offers 3-12), or 0 = keep (what a companion that predates it sends).
    // Both reuse former reserved slots, so the layout and Version are unchanged.
    float worldScale,requestedWorldScale,activeWorldScale,scopeZoom;
    uint32_t dialogue,requestedDialogue,dialogueAvailable;float requestedScopeZoom;
    // Hand HUD (transport 23): handHud = the saved HandHud setting, 1 off / 2 on;
    // activeHandHud = the HUD running now, 1 game HUD / 2 hand HUD (switched live
    // when saved; differs only if the hand HUD could not start); requestedHandHud 0 = keep.
    uint32_t handHud,activeHandHud,requestedHandHud,requestedCrosshair; // from offset 372 (former tail padding)
    // Transport 24, menu tabs (Mark, Nov 17): four more settings, each applied
    // when saved. Game side: 0 = unavailable. Requests: 0 = keep.
    // throwAim = DirectionConfig::Source + 1 (1 game's own, 2 head, 3 right hand,
    // 4 left hand); the others 1 off / 2 on.
    uint32_t throwAim,requestedThrowAim,throwMarker,requestedThrowMarker;
    uint32_t coverFollow,requestedCoverFollow,immersiveScope,requestedImmersiveScope;
    // Transport 27: quickbar. 0 unavailable, 1 always shown, 2 auto-hide; request 0 = keep.
    uint32_t quickBar,requestedQuickBar;
    // Transport 28: image. ImageAdjust wire values; 0 = unavailable or keep.
    uint32_t brightness,contrast,requestedBrightness,requestedContrast;
    // Transport 29: HandPointer mode. 0 unavailable or keep.
    uint32_t handPointers,requestedHandPointers;
    // Transport 30: Hands tab. leftHanded / swapSticks: 0 unavailable, 1 off, 2 on;
    // requests 0 = keep. requestedHoldMs[i] (0-5000 ms) applies where holdMask bit i is set.
    uint32_t leftHanded,requestedLeftHanded,swapSticks,requestedSwapSticks;
    uint32_t requestedHoldMs[8],holdMask;
    // Transport 31: HUD size in percent (HudSize). hudSize: 0 unavailable, else 50-100;
    // requestedHudSize: 0 = keep. Split from the last reserved word; a byte each since transport 32.
    uint8_t hudSize,requestedHudSize;
    // Transport 32: sprint direction (DirectionConfig::SprintValue). 0 unavailable or keep.
    uint8_t sprint,requestedSprint;
    // Transport 33: hits. 0 unavailable, or in a request keep. handHit: 1 off, 2 on. weaponHit:
    // 1 off, 2 knock out, 3 kill enemies. hitSpeed: tenths of a metre per second, 10-140.
    uint8_t handHit,requestedHandHit,weaponHit,requestedWeaponHit,hitSpeed,requestedHitSpeed;
    // Transport 35: hand-hit sound (HandHitSound::Wire): 1 off, 5-200 volume in tens of percent.
    uint8_t hitSound,requestedHitSound;
    // Transport 36: object hit sound (ObjectHitSound::Wire): 1 off, 2-100 strength in tens of percent.
    uint8_t objectSound,requestedObjectSound;
    // Transport 40: scope style. 0 unavailable (ScopeLens=0) or keep, 1 full view, 2 lens.
    uint8_t scopeStyle,requestedScopeStyle;
    // Independent developer mailbox: diagnostics apply after verified saves.
    uint32_t devEnabled,devStartup,devConfigured,devRequest,devAcknowledged,devSaved,devResult;
    uint32_t devMask,devValues,devHitSound,devObjectSound;
    // Cursor override epoch and a game frame confirmed without the native cursor.
    uint32_t cursorRequest,cursorAck;
    // Former padding before cursorFrame. Zero means unavailable / keep.
    ApartmentSettings::Values apartment,requestedApartment;
    uint64_t cursorFrame;
    uint32_t pointerEligible; // Transport 39: native pointing also works on GameOver.
    // Transport 40, in former tail padding (size unchanged): lens steadying strength as
    // percent/5 + 1 (1 = off, 81 = 400%) and lens shadow as percent + 1 (1-101).
    // 0 unavailable, or in a request keep.
    uint8_t scopeSteady,requestedScopeSteady,scopeShadow,requestedScopeShadow;
    // Transport 41: combined menu/terminal options. Live: 0 unavailable, 1 off,
    // 2 on, 3 custom (INI keys differ). Requests: 0 keep, 1 both off, 2 both on.
    uint8_t menuPointer,requestedMenuPointer,menuScroll,requestedMenuScroll;
    // Transport 42. INI-backed drafts, see ImagePresets.h.
    uint8_t renderPercent,requestedRenderPercent;
    // Former image padding. Zero means unavailable / keep.
    uint8_t wristLayout,requestedWristLayout;
    // Transport 43. Actual recorder state, independent of drafts and saved defaults.
    uint32_t devActive,devFull,devErrors,devRecorded,devHostAck,devReady;
    PlayerPages::Values pages,requestedPages;
    uint32_t pageCold;
    // Reuse the four padding bytes before augFeedback. Zero means unavailable / keep.
    WheelSettings::Values wheel,requestedWheel;
    AugFeedback augFeedback;
    ShopSettings::Values shop,requestedShop;
};
static_assert(offsetof(MenuState,shop)==664 && offsetof(MenuState,requestedShop)==666);
static_assert(offsetof(MenuState,apartment)==572 && offsetof(MenuState,requestedApartment)==574 && offsetof(MenuState,cursorFrame)==576);
static_assert(offsetof(MenuState,wristLayout)==598 && offsetof(MenuState,requestedWristLayout)==599);
static_assert(offsetof(MenuState,wheel)==644 && offsetof(MenuState,requestedWheel)==646);
static_assert(sizeof(MenuState)==672 && offsetof(MenuState,augFeedback)==648 && offsetof(MenuState,pages)==624 && offsetof(MenuState,renderPercent)==596 && offsetof(MenuState,scopeStyle)==518 && offsetof(MenuState,scopeSteady)==588 && offsetof(MenuState,handHit)==508 && offsetof(MenuState,hitSound)==514 && offsetof(MenuState,objectSound)==516 && offsetof(MenuState,throwAim)==388 && offsetof(MenuState,leftHanded)==452 && offsetof(MenuState,hudSize)==504 && offsetof(MenuState,sprint)==506);
struct Quaternion {float x,y,z,w;};
struct Vector {float x,y,z;};
struct Pose {Quaternion orientation;Vector position;};
struct Eye {Pose pose;float left,right,up,down;};
struct Controller {Pose aim;uint32_t valid;};
struct GripPose {Pose pose;uint32_t valid;};
static_assert(sizeof(Pose)==28 && sizeof(Controller)==32 && sizeof(GripPose)==32);
struct Gamepad {
    uint32_t valid;
    uint16_t buttons;uint8_t leftTrigger,rightTrigger;
    int16_t leftX,leftY,rightX,rightY;
};
static_assert(sizeof(Gamepad)==16);
struct alignas(8) Tracking {
    uint64_t id,tick;
    Pose head;
    Eye eyes[2];
    uint32_t valid;
    Controller rightController;
    Gamepad gamepad;
    uint32_t controllerButtons; // Raw stick clicks: bit 0 left, bit 1 right (focused input only).
    uint32_t reserved; // Transport 22: bit 0 = companion cover-crosshair texture ready.
                       // Transport 25: bits 8-15 left grip, 16-23 right grip (0-255).
    Controller leftController; // Left aim pose, independent of grip/weapon alignment.
    GripPose leftGrip,rightGrip; // Unmodified OpenXR grip poses, same space/time as aim.
    uint64_t displayTime; // Transport 34: the time these poses are for, in nanoseconds (XrTime).
};
// marker*: the grenade landing marker for this frame (transport 21), in the
// same OpenXR space as tracking. markerState bit 0 = show it; bit 1 =
// markerNormal holds the facing of the surface it lies on (unit, OpenXR).
// coverState bit 0 shows the crosshair. Two previously unused bits tag
// the actual submitted pair for optional wheel counts. Layout unchanged.
inline constexpr uint32_t WheelFrameLog=1u<<1, WheelFrameOpen=1u<<2;
// Tag the completed picture independently of the input mailbox. An unrelated
// menu interrupts a quick return to title, even if it lasts only one frame.
// Previously unused bits, unchanged layout. Device IDs start at bit 8.
inline constexpr uint32_t TitleScreen=1u<<3, GameOverScreen=1u<<4, OtherScreen=1u<<5;
inline constexpr uint32_t ApartmentPicture(bool liveTitle,unsigned reasons,unsigned mode,unsigned mask,bool overlay){
    if(!overlay&&!mode&&!mask){
        if(liveTitle&&reasons==2)return TitleScreen;
        if(!liveTitle&&reasons==8)return GameOverScreen;
    }
    return reasons||overlay||liveTitle?OtherScreen:0u;
}
struct RenderInfo {Tracking tracking;uint32_t mode,eyeMask;float markerPosition[3];uint32_t markerState;float markerNormal[3];uint32_t markerReserved/*fade darkness, 0 none to 255 black*/;float coverPosition[3];uint32_t coverState;
    // Transport 29: where each hand's interaction line lands, [0] right, [1] left, in tracking space. State bit 0 right, bit 1 left.
    // hitHaptics: controller pulses from hits (HitHaptics.h); was an unused reserved word, so layout and Version are unchanged.
    // handPointerState bits 0-1 are hand flags. Optional body arrow uses bits 8-24 (RoomOrientation.h).
    float handPointer[2][3];uint32_t handPointerState,hitHaptics;};
static_assert(sizeof(Tracking)==296 && sizeof(RenderInfo)==384);
static_assert(offsetof(Tracking,rightController)==136 && offsetof(Tracking,gamepad)==168);
static_assert(offsetof(Tracking,leftController)==192 && offsetof(Tracking,leftGrip)==224 && offsetof(Tracking,rightGrip)==256 && offsetof(Tracking,displayTime)==288);
// A camera receipt is independent of the producer's frame event. The optional
// preview never replaces the normal tracking mailbox or a rendered pair.
struct alignas(8) Preview {
    volatile LONG64 consumed;
    volatile LONG lock;
    LONG generation;
    Tracking pose;
};
static_assert(sizeof(Preview)==312 && offsetof(Preview,pose)==16);
// Identical ABI in the x86 game and x64 companion. GPU keyed mutex protects
// texture contents + frameId; generation publishes a new texture description.
struct alignas(8) Header {
    uint32_t magic,version,pid,interfaceTicket; // previously reserved. Same layout, zero unless opted in.
    volatile LONG generation;
    uint32_t width,height,format;
    uint64_t sharedHandle;
    LUID adapter;
    uint64_t frameId;
    uint32_t swapEyes,captureMode; // FrameCapture::Mode, formerly reserved2
    volatile LONG trackingLock;
    volatile LONG menuCaptureTick; // F8 after resume, low tick bits or zero. Interlocked across processes.
    Tracking tracking;
    RenderInfo rendered;
    volatile LONG menuLock;
    // Former padding, protected by the pair's existing keyed mutex. Title-only
    // low QPC word immediately before producer acquire, zero if timing is off.
    uint32_t titleOffer;
    MenuState menu;
    Preview preview;
};
static_assert(offsetof(Header,preview)==1432 && sizeof(Header)==1744);
static_assert(offsetof(Header,tracking)==72 && offsetof(Header,rendered)==368);
inline bool Compatible(const Header* h,DWORD pid) {
    return h && h->magic==Magic && h->version==Version && h->pid==pid;
}
inline bool LockMenu(Header* h) {return h && !InterlockedCompareExchange(&h->menuLock,1,0);}
inline void UnlockMenu(Header* h) {InterlockedExchange(&h->menuLock,0);}
inline bool ReadMenu(Header* h,MenuState& value) {
    if(!LockMenu(h))return false;
    value=h->menu;UnlockMenu(h);return true;
}
inline bool Fresh(uint64_t tick,uint64_t now) {return tick && now>=tick && now-tick<500;}
// Contention is not cancellation. Retain a request only while its original
// host timestamp is fresh; a successfully read cancellation takes effect now.
struct MenuReader {
    MenuState latest{};
    bool Read(Header* h,MenuState& result,uint64_t now) {
        if(!h){latest={};return false;}
        MenuState incoming{};
        if(ReadMenu(h,incoming))latest=incoming;
        if(!Fresh(latest.hostTick,now))return false;
        result=latest;return true;
    }
};
inline bool ReadTracking(Header* h,Tracking& result) {
    if(!h || InterlockedCompareExchange(&h->trackingLock,1,0))return false;
    result=h->tracking;InterlockedExchange(&h->trackingLock,0);return true;
}
inline bool WriteTracking(Header* h,const Tracking& value) {
    if(!h || InterlockedCompareExchange(&h->trackingLock,1,0))return false;
    h->tracking=value;InterlockedExchange(&h->trackingLock,0);return true;
}
// A contended nonblocking mailbox read is not loss of tracking. Preserve the
// last sample briefly, but honour newly received invalid data and sample age.
struct TrackingReader {
    Tracking latest{};
    uint64_t reused{},rejected{};
    bool Read(Header* h,Tracking& result,uint64_t now) {
        if(!h){latest={};++rejected;return false;}
        Tracking incoming{};
        if(ReadTracking(h,incoming))latest=incoming;
        else ++reused;
        if(!latest.valid || !latest.tick || now<latest.tick || now-latest.tick>=250){++rejected;return false;}
        result=latest;return true;
    }
};
inline uint32_t PackGrips(float left,float right) {
    auto byte=[](float v){return uint32_t((v>=0?(v<=1?v:1.f):0.f)*255.f+.5f);}; // NaN packs as 0
    return (byte(left)<<8)|(byte(right)<<16);
}
inline float LeftGrip(uint32_t reserved){return float((reserved>>8)&255u)/255.f;}
inline float RightGrip(uint32_t reserved){return float((reserved>>16)&255u)/255.f;}
inline void Name(wchar_t (&name)[96],DWORD pid) {swprintf_s(name,L"Local\\DeusExHRVR-%lu",pid);}
inline void FrameEventName(wchar_t (&name)[96],DWORD pid) {swprintf_s(name,L"Local\\DeusExHRVR-frame-%lu",pid);}
}
