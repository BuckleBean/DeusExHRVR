#include "ModelWristHud.h"
#include "NativeCover.h"
#include "CoverCrosshair.h"
#include "HandPointer.h"
#include "HandPush.h"
#include "HandPushNative.h"
#include "HandPunch.h"
#include "HandHitSound.h"
#include "HandHitSoundNative.h"
#include "SoundTrace.h"
#include "ObjectHitSound.h"
#include "HitHaptics.h"
#include <cstdarg>
#include "CeilingGuard.h"
#include "AugView.h"
#include "PhysicalCrouch.h"
#include "TwoHandAttach.h"
#include "NativeSprint.h"
#include "SprintDirection.h"
#include "TwoHandSteer.h"
#include "TakedownView.h"
#include "TakedownRide.h"
#include "QuickBarRule.h"
#include "QuickBarPersistence.h"
#include "FailureLog.h"
#include "InteractionFailureLog.h"
#include "ForgivingAim.h"
#include "CounterAim.h"
#include "InteractionSurfaceTrace.h"
#include "LadderTrace.h"
#include "RoomscaleTrace.h"
#include "HeadCenteredTurning.h"
#include "PhysicalFollow.h"
#include "RoomOrientation.h"
#include "LadderGrip.h"
#include "CoverFollow.h"
#include "WorldScaleConfig.h"
#include "HudIsolationCheck.h"
#include "HandBand.h"
#include "MenuBorder.h"
#include "DeviceScreen.h"
#include "DeviceTraceNative.h"
#include "DeviceStatus.h"
#if defined(_M_IX86)
#include "DevicePass.h"
#include "InterfaceRecorder.h"
#include "ShopDraw.h"
#include "DeviceBoardDepth.h"
#endif
#include "EngineCamera.h"
#include "DialogueCamera.h"
#include "CameraMath.h"
#include "HandWheelMovie.h"
#include "InteractionDiagnostics.h"
#include "NativeHeading.h"
#include "DirectSnap.h"
#include "CameraPosition.h"
#include "DirectionConfig.h"
#include "ThrowAim.h"
#include "CarriedThrowAim.h"
#include "CarriedHand.h"
#include "CarryAttachment.h"
#include "CarriedBoxGrip.h"
#include "CarryAttachmentNative.h"
#include "InteractionTiming.h"
#include "ProjectileAim.h"
#include "NativeBounds.h"
#include "SceneCache.h"
#include "EngineShaderTrace.h"
#include "EffectShader.h"
#include "ShaderSwap.h"
#include "LumaPasses.h"
#include "LumaSettingsCB.h"
#include "DisplaySettings.h"
#include "ScreenMode.h"
#include "ScopeLensProbe.h"
#include "ScopeLens.h"
#include "ScopeLaserBeam.h"
#include "PocketSecretary/BoundaryRuntime.h"
#include "PocketSecretary/FunctionalRuntime.h"
#include "ReaderSession.h"
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <intrin.h>
#include "ImmersiveScope.h"
#include "ScopeState.h"
#include "NativeMenuPointer.h"
#include "TerminalKeyboardPointer.h"
#include "TerminalKeyboardPointerState.h"
#include "MenuTurnGuard.h"
#include "WeaponCalibration.h"
#include "HandMeshDiagnostic.h"
#include "HandDrawDiagnostic.h"
#include "HandOnlyGeometry.h"
#include "ModelHandAlignment.h"
#include "NativeHandWeapon.h"
#include "FullBodyTrace.h"
#include "BodyRender.h"
#include "InteractionCurl.h"
#include "KeypadTouch.h"
#include "GamepadBridge.h"
#include "MuzzleQueryDiagnostic.h"
#include "HandWeaponMotionDiagnostic.h"
#include "LogState.h"
#include "FrameTiming.h"
#include "SlowFrameGpu.h"
#include "ScenePrepHooks.h"
#include "LoopTimingHooks.h"
#include "EyeStageHooks.h"
#include "SlowFrameDetail.h"
#include "RenderPrep.h"
#include "IndependentTracking.h"
#include "SaveNotices.h"
#include "WaterEffects.h"
#include "PlayerPages.h"
#include "ScopeLensDraw.h"
#if defined(_M_IX86)
#include "InstanceBuffer.h"
#endif

// Supported executable only. All preferred addresses are rebased for ASLR.
// F6 toggles tracking. Camera poses are attached to the scene and then to the
// completed native pair, never replaced with the companion's newer predicted pose.
namespace EngineCamera {
namespace {
uintptr_t base{};
std::atomic<int> budget{};
std::atomic<uint64_t> frameId{};
std::mutex output;
std::mutex stateMutex;
Transport::Header* channel{};
Transport::TrackingReader trackingReader;
bool requested=true,referenceValid{},recenterRequested{},f6Down{},f9Down{},f7Down{},effectsFix=true,f4Down{},eyeViewFix=true,f3Down{},instanceFix=true;
bool interactionScreen{},scopeScreen{};
// [VR] LeftHanded=1 (default 0): left-handed mirror mode. The gun is in the left hand, so
// gun aim, cover aim, throws and readiness checks use the left controller (GunController).
bool leftHanded{};
inline const Transport::Controller& GunController(const Transport::Tracking& t){return leftHanded?t.leftController:t.rightController;}
inline DirectionConfig::Source GunSource(){return leftHanded?DirectionConfig::Source::LeftController:DirectionConfig::Source::Controller;}
// ImmersiveScope: atomic since the VR settings menu switches it (transport 24).
std::atomic<bool> immersiveScope{},immersiveScopeReady{};bool immersiveScopeActive{};
std::atomic<float> scopeMagnification{4.f}; // also set from the VR settings menu
// [VR] HudSize, percent (50-100, default 100 = the full 3.2 m x 1.8 m HUD plane): shrinks the
// HUD that stays on the screen (prompts, objectives, messages; the whole HUD with HUD = DEFAULT)
// toward the middle of the view. Wrist pieces are placed separately and are not affected. Kept
// at full size while immersively scoped (the scope surround must cover the view) and in the
// in-game menu and wheel. Also set from VR Settings > Image > HUD size (transport 31).
std::atomic<unsigned> hudSizePercent{100};
// [VR] ReaderInHand (default 1; 0 = in front of you as before; December 8, Mark: "It would be cool to
// move that to the hand so the player can read"): while the e-reader or news reader is open, the
// HUD plane (the reader and anything else the game draws on it then) is a sheet resting on the palm
// of the hand that pressed interact to open it (GamepadBridge::LastInteractWasLeft, as carrying
// uses; Mark: "It definitely needs to be hand-dependent"), fixed to that hand's grip so it turns
// with it (CameraMath::HandSheetClipTransform; Mark: "I want to be able to twist and turn it").
// Wrist pieces stay on the wrists. Without a tracked hand (or too near the face) the normal plane
// is used. [VR] ReaderInHandCm (20-150, default 60): the sheet's width; its height is 9/16 of it.
// [VR] ReaderHidesGun (default 1; Mark: "should you hide the gun when picked up by the right
// hand?"): while the sheet is on the gun hand, the held weapon is not drawn (WeaponDrawHook skips
// the player's weapon draw). 0 = the gun stays drawn.
std::atomic<bool> readerInHand{true};std::atomic<unsigned> readerInHandCm{60};std::atomic<bool> readerLeftHand{};
std::atomic<bool> readerHidesGun{true};std::atomic<uint64_t> readerGunHidden{}; // skipped draws, on the reader's close line
// [VR] ReaderFist (default 1; 0 = fingers as before): the hand holding the sheet closes into the mod's
// closed-grip pose (InteractionCurl, as squeezing grip does) while the reader is open, where that pose
// applies: the support hand, and the gun hand when it holds no drawn weapon. A gun hand holding a
// (hidden) weapon keeps the game's own grip for that weapon.
std::atomic<bool> readerFist{true};
// [VR] ReaderPinch (default 1; 0 = the closed fist as before; needs ReaderFist=1): plan A's pinch
// (Mark, December 9: "proceed"). The reading hand holds the page's corner between thumb (in front) and
// index finger (behind), the other fingers closed (InteractionCurl::Build pinch=true), and the corner
// moves from the fist's thumb tip to the point between the two tips (readerPinchHold).
std::atomic<bool> readerPinch{true};
// Slide the held corner past the pinch point along both edges. Moving in the
// plane keeps the page between the thumb and index finger at any grip angle.
constexpr int defaultPinchOverlapMm=20;
std::atomic<int> readerPinchOverlapMm{defaultPinchOverlapMm};
// [VR] ReaderControlsOnBorder (default 1; 0 = the prompts where the game puts them): plan A's controls
// strip (Mark, December 9: "proceed. Though scroll no longer does anything"). The newspaper's prompts
// (legendManager_mc, authored mid-page at x 960, y 634) go just below the paper on the side away from the
// holding hand, and its Scroll prompt (template0_mc: setLegend(ALIGNMENT_LEFT, STICK_LEFT, Scroll,
// BUTTON_B, Exit), actions 0x00cf96) is hidden with Exit moved to its place. The e-book's Close prompt
// (close_btn_mc at 540.25, 637.95 in IReader_mc, under the body's lower-right corner) goes under the
// body's bottom edge, 12 px in from the side away from the holding hand, like the newspaper's Exit.
std::atomic<bool> readerControlsOnBorder{true};
// Design A (December 8, Mark: "Go with plan A, no newspaper scrolling"; design.md and findings.md in
// build-current/readables-in-hand). Each part has its own switch in [VR]:
// ReaderOnly (default 1; 0 = everything on the HUD plane goes to the hand, as before): only the
// reader goes to the hand; the rest of the HUD stays in front of you. As the scope markings do
// (step 4 above), the reader's movie is moved far down (_root._y + readerPark, through its own
// controller's movie wrapper, controller+0x20, after its base update 0x7C06C0, which both readers
// run: verified in the executable December 8), its draws are recognised by their Y row, and they
// are drawn with a World translation that undoes the move. The move per unit is taken as 20, as
// measured for the reticle movie (scope markings log: "move per unit: x 0.0000 y 20.0000 depth
// 0.00000"), and checked on the reader's own draws: if they do not land on the stage, or none is
// seen within 1.5 s, the movie is put back and the whole HUD goes to the hand as before.
// ReaderPage (default 1; 0 = the whole screen held up in the fist, as the previous build): the
// reader's own page, held by its lower corner (CameraMath::HandPageClipTransform), the newspaper
// ReaderNewsWidthCm wide (20-150, default 42), the e-reader ReaderDeviceWidthCm (20-150, default 30).
// ReaderNoScroll (default 1; 0 = it scrolls as in the game): the newspaper does not scroll while it
// is in the hand (its scroll limits, m_topLimit_num / m_bottomLimit_num of the MainNewsReader
// script, are held out of reach); the whole article is on the page instead.
// ReaderLog (default 0, as every diagnostic log since bb385ea; 1 = on): DeusExHRVR-reader.log, at most
// 400 lines a session.
// ReaderNoIntro (default 1; 0 = the game's opening animation shows): the newspaper's animations finish
// at once, so it appears settled without a wait. Its intro grows newspaperContainer_mc from 80% to 100%
// over 1 s and, outside stereo 3D, tilts it up to 30 degrees and straightens it by 1.2 s (doIntro,
// enewspaper_a-14162 actions 0x00dcae); in the hand it grew toward the thumb and stuttered (Mark,
// December 8: "It's a cool flourish, but may be more trouble than it's worth"). 99ef20b set the scale
// back each frame (parts still grew); 21114d3 hid it for 1.2 s (Mark: "The delay is terrible").
// The movie's tween library is caurina ASTweener (AS2 1.31.71; no TweenEngine is defined in the game's
// binaries or movies): a new tween ends at _currentTime + (delay + time) * 1000 / _timeScale (actions
// 0x011a6a), so a large _timeScale set before doIntro makes every newspaper tween finish at its first
// update. Set every frame while the newspaper is open.
// December 8, Mark on 7faaf74: the text and button prompts still slid in. Log: at the mod's first frame
// the container was already at 80% (doIntro had run; its tween already made), so the time scale came
// too late. Tweens already in ASTweener._tweenList get timeStart and timeComplete 0, which ends each at
// its next update (updateTweenByIndex sets the complete value once the time is past timeComplete).
// Entries are tried as "_tweenList.N" and "_tweenList[N]"; the log says which resolved.
constexpr double readerTweenTimeScale=1000;
std::atomic<bool> readerOnly{true},readerPage{true},readerNoScroll{true},readerLog{false},readerNoIntro{true};
std::atomic<unsigned> readerNewsCm{42},readerDeviceCm{30};
std::atomic<void*> readerController{};std::atomic<int> readerKind{}; // 1 e-reader, 2 newspaper
std::atomic<uint64_t> readerOpenTick{};
// Both the game's readers and the independent pocket secretary use this
// boundary. Publish only the opening number, never the game-thread owner.
void BeginReaderDepth(uint64_t generation,int kind){
    ReaderSession::depthTag=0;
    wchar_t path[MAX_PATH]{};
    const auto size=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,path,nullptr);
    if(!size||size>=MAX_PATH)return;
    readerPinchOverlapMm=int(GetPrivateProfileIntW(L"VR",L"ReaderPinchOverlapMm",defaultPinchOverlapMm,path));
    const auto option=kind==2?L"ReaderNewsDepth":L"ReaderDeviceDepth";
    if(GetPrivateProfileIntW(L"VR",option,1,path))
        ReaderSession::depthTag=(uint32_t(generation)<<1)|1u;
}
ReaderSession::Owner readerSession; // game-thread identity; never published as a render pointer
// The page in UI clip units (left, bottom, right, top); game thread writes, render thread reads.
std::atomic<float> readerRect[4]{};
std::atomic<bool> readerParked{},readerGaveUp{},readerBadShift{};
std::atomic<uint64_t> readerUnparkTick{};
std::atomic<unsigned> readerSeen{},readerOnStage{},readerOffStage{},readerNotIdentity{};
// Where the reader's on-stage draws were placed (their x and y rows, stage pixels), for the log only.
std::atomic<float> readerDrawMin[2]{1e9f,1e9f},readerDrawMax[2]{-1e9f,-1e9f};
// The page rectangle in stage pixels. December 8 (d516078 test): the e-reader's live position
// equalled the authored one, yet the page sat far from the hand, so the assumed pixel-to-screen
// mapping (1280 x 720 stage = -1..1) is no longer trusted: the page's screen rectangle is taken
// from the game's own View and projection for the reader's draw (stage twips, 20 per pixel, as
// the draws' World leaves them), and the assumed one is kept only if that is unusable.
std::atomic<float> readerRectPx[4]{};std::atomic<uint64_t> readerMapLogged{};
// The page's corner at the closed fist's thumb tip (grip X, Y, Z metres, right hand; see HandPageClipTransform).
constexpr CameraMath::Vector readerHold{-.075f,-.05f,-.028f};constexpr float readerHoldInset=.005f;
// Between the pinch's thumb and index fingertips on the 223-bone model, grip frame, metres
// (build-current/readables-in-hand/pinch/fit.json contact_cm -8.41, -4.90, -3.79).
constexpr CameraMath::Vector readerPinchHold{-.0841f,-.049f,-.0379f};
constexpr double readerPark=6000;           // movie units moved down
constexpr float readerUnitsPerMove=20;      // Y row units per movie unit (the reticle's measured value)
constexpr float readerRecogniseY=60000;     // half the expected move
thread_local bool uiReaderDraw{};
// The reader drawing's depth row (primitiveState+0x20: depth = d0*x + d1*y + d2*z + d3 in its own units),
// read before the draw. The wrist display takes a drawing's position the same way (HudIsolationCheck::
// DrawOrigin: x row, y row, data[3]).
thread_local float uiReaderDepth[4]{};
ImmersiveScope::Gesture scopeGesture;
// Plan step 5: the one per-frame scope result (ScopeState.h). immersiveScopeActive, scopeScreen,
// handsAsideForScope and scopeBeamArmed are derived from it in one place (UpdateHook).
// [VR] ScopeTrackingGrace (ms, 0-1000, default 250; 0 = as before) sets its tracking-loss rule.
ScopeState::Controller scopeControl;ScopeState::Result scopeFrame;
// [VR] ScopeLensHideCrosshair (default 1; December 7, Mark: "The mod's crosshair doesn't line up with
// the scope crosshair. The scope's is the accurate one."): the mod's first-person crosshair marks the
// gun's unsteadied line, the lens and the shots the steadied one, so it is hidden while the lens
// shows, as in the full-view scope. 0 = shown as before. stateMutex held.
bool scopeLensHideCrosshair{true};
// [VR] MenuFacingLog (default 1; 0 = off; December 7, Mark: "Exiting menus sometimes (if not always)
// changes the direction the player is facing", already so before December 7). Writes
// DeusExHRVR-menu-facing.log: around each menu, wheel or screen change, and after each pause of the
// camera update (the game stops it while its menu is open), the last frame before and the next 12
// frames after, each with the game camera's heading, the VR body heading the view is built on, the
// final view's heading, the headset's own yaw and the game's aiming yaw (degrees). At most 800 lines.
bool menuFacingLog{true};
// [VR] MenuTurnGuard (default 1) and MenuTurnGuardMs (0-1000, default 300): see MenuTurnGuard.h.
bool menuTurnGuardOn{true};unsigned menuTurnGuardMs{300};MenuTurnGuard::Guard menuTurnGuard; // stateMutex
inline bool CrosshairPausedForLens(){return scopeLensHideCrosshair&&scopeFrame.mode==ScopeState::Lens;}
std::atomic<uint64_t> scopePulseUntil{};
uint64_t scopeToggleAfter{};
bool autoScopeOwned{};
WeaponCalibration::Session calibration;
WeaponCalibration::Store calibrationStore;
bool lockVerticalCamera{};
// From upstream PR #8 by Carnuntum (fixed dialogue camera): a conversation cuts
// the gameplay camera between shots of the NPC and Jensen. With
// FixedDialogueCamera=1 the VR base stays at the last gameplay pose (Jensen's
// eyes) while a conversation controls the camera, until the game camera has come
// back afterwards; the headset still turns and moves the view, and Jensen's own
// model is hidden.
//
// The shots run in PlayerCamera's CameraBone sub-mode, which other scripted
// shots share, so the conversation itself is hooked instead of the camera.
// Every conversation type (ConversationGraph, Tier2, Briefing) picks its camera
// shots through ConversationGraphNode_CameraTrack's execute (0x6c7d70), which
// calls 0x6bddb0 (thiscall track, flag; track 0xffff clears it) on a
// participant. A participant's +8 is its conversation; participants leave
// through 0x6bed40 and 0x6bf3e0, which both skip unless +0x50 (entered) is set.
std::atomic<bool> fixedDialogueCamera{},dialogueHooksReady{};
DialogueCamera::State dialogueState;
std::atomic<void*> conversationCamera{}; // conversation that last picked a camera track

bool dialogueCamera{},holdingPlayerBase{};
// Published after the held camera is validated; never suppress a cinematic
// fallback just because the menu option is selected. The native camera update
// can run DOF before this publication, so entry can retain one native DOF frame.
std::atomic<bool> dialogueDofHeld{};
std::atomic<uint64_t> dialogueDofSkipped{},dialogueDofPassed{};
using AnimationDof=void(__thiscall*)(void*,uintptr_t);
AnimationDof originalAnimationDof{};
void __fastcall AnimationDofHook(void* self,void*,uintptr_t argument) {
    // One opaque stack argument, forwarded bit-for-bit (native returns ret 4).
    // This operation only submits animation DOF and its parameters. The game
    // clears the effect list each render; no global graphics option is changed.
    if(fixedDialogueCamera.load() && dialogueDofHeld.load()) {
        if(dialogueDofSkipped.fetch_add(1)==0) {
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                fprintf(f,"dialogue DOF: first native operation suppressed frame=%llu\n",frameId.load());fclose(f);
            }
        }
        return;
    }
    ++dialogueDofPassed;
    originalAnimationDof(self,argument);
}
void PublishDialogueDof(bool held) {
    if(dialogueDofHeld.exchange(held)!=held) {
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
            fprintf(f,"dialogue DOF: held=%d frame=%llu suppressed=%llu passed=%llu\n",
                int(held),frameId.load(),dialogueDofSkipped.load(),dialogueDofPassed.load());fclose(f);
        }
    }
}
void NoteConversation(const char* event,void* conversation) {
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"conversation %s %p\n",event,conversation);fclose(f);}
}
using ConversationTrack=void(__thiscall*)(void*,uint32_t,uint32_t);
using ConversationExit=void(__thiscall*)(void*);
ConversationTrack originalConversationTrack{};
ConversationExit originalConversationExit[2]{};
void __fastcall ConversationTrackHook(void* self,void*,uint32_t track,uint32_t flag) {
    originalConversationTrack(self,track,flag);
    auto conversation=*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8);
    if((track&0xffff)!=0xffff) {
        if(conversationCamera.exchange(conversation)!=conversation)NoteConversation("camera",conversation);
    } else {
        void* expected=conversation;
        if(conversationCamera.compare_exchange_strong(expected,nullptr))NoteConversation("cameraCleared",conversation);
    }
}
void ConversationLeave(void* self) {
    auto p=static_cast<unsigned char*>(self);
    if(!p || !p[0x50])return;
    void* expected=*reinterpret_cast<void**>(p+8);
    if(expected && conversationCamera.compare_exchange_strong(expected,nullptr))NoteConversation("exit",expected);
}
void __fastcall ConversationExitHook0(void* self,void*){ConversationLeave(self);originalConversationExit[0](self);}
void __fastcall ConversationExitHook1(void* self,void*){ConversationLeave(self);originalConversationExit[1](self);}
bool experimentalMotionControls{};
// fubar's per-weapon grip calibration (both thumbstick clicks, hold, release to
// save). Default on. At 0 the saved offset is still applied; only the capture
// is skipped, so play can no longer overwrite DeusExHRVR-weapons.ini.
bool weaponCalibrationEnabled=true;
bool motionControls=true;
bool controllerHideArms=true;
// ControllerHands: show the player's hands at the motion controller instead of
// hiding the whole actor mesh. The bone numbers were measured, not guessed - a
// logging build sampled the render palette head-relative over eight snapshots,
// and bones 157/158 sit +-30 cm apart and 61 cm below the eyes with the weapon
// away, then 4.3 cm apart and 23 cm ahead with it drawn. Default 0, so with this
// off not one line of behaviour changes.
bool controllerHands{};
int controllerHandBone=158;   // the hand moved onto the controller
int controllerHandBone2=999;  // optional second hand, left where the animation put it
// Which half of the effect runs. The first build did both at once and showed
// nothing, which three different faults would all produce, so they are separable
// now: 0 = move the hand and collapse the rest (the feature), 1 = collapse only,
// leaving the hand where the animation put it (does keeping this bone leave any
// geometry on screen?), 2 = move only, collapsing nothing (does this bone drag
// any vertices with it?), 3 = translate EVERY bone by the same delta, collapsing
// nothing, which asks the blunt question the first three modes could not: does
// this palette drive the arms on screen at all?
int controllerHandsMode{};
std::atomic<bool> controllerHandsModelAlignment{};
std::atomic<bool> controllerHandsLeft{true};
// Reinstated 2026-10-17. 0 in the INI restores the animated wrist, no rebuild.
std::atomic<bool> controllerHandsNeutralWrist{true};
std::atomic<uint64_t> neutralWristFailed{};
std::atomic<bool> controllerHandsForceFallback{}; // live test override, expires after 90 seconds
std::atomic<uint64_t> modelHandApplied{},modelHandNoGrip{},modelHandBadModel{},modelHandBadTransform{};
std::atomic<uint64_t> nativePairUsed{},nativePairFailed{},nativePairCompared{},nativePairMismatch{};
std::atomic<bool> nativePairFault{};
std::atomic<uint64_t> nativePairOwnerFailed{},nativePairModelFailed{},nativePairBoneFailed{},nativePairMuzzleFailed{};
std::atomic<float> nativePairMaxDifference{};

// Modes 4 and 5 keep bones by PROXIMITY to the hand instead of by index, because
// index 158 sits exactly at the hand yet skins nothing, so the real hand bone's
// number is unknown while its POSITION is not. Radius in centimetres.
float controllerHandsRadius=15.f;
// Mode 6 bisection bounds. The game is Z-up, so band 1 rises and band 2 falls by
// ControllerHandsRadiusCm; band 3 is untouched. Three outcomes per launch.
int controllerHandsSplitA=74,controllerHandsSplitB=148;
// Mode 7 keeps [KeepFrom, KeepTo) and collapses the rest. Bisection found the
// band; this asks whether that band is worth anything without isolating one bone.
int controllerHandsKeepFrom=74,controllerHandsKeepTo=82;
// Meters below the grip that discarded vertices are sent. 0 keeps them on the
// grip, which is also where the kept hand is - suspected cause of the ghosting.
float controllerHandsCollapseDrop{};
// Hand probe. Runs inside AttachmentHook using the pointers the GAME just
// passed, so nothing is stored and nothing can dangle across a level load -
// which is what crashed the first attempt on the loading screen.
std::atomic<uint32_t> handProbeSamples{};
std::atomic<uint64_t> handProbeNextTick{};
int controllerHandsProbeFrom=100,controllerHandsProbeTo=160;
// Default OFF, and it used to fire on controllerHands alone. It crashed the
// game twice on 2026-10-07, and the output it did produce settles that the
// route is dead as written: all 60 indices returned ONE identical point,
// equal to bone 0's palette translation from the previous day's capture -
// the actor's root. The getter searches a counted list, so palette numbers
// simply are not names it knows. Kept for reference, not armed.
bool controllerHandsProbe{};
// ---- Modes 12-14: placement from a calibrated bind pose ----
// The blocker this removes: handDelta is inverse(nativeMuzzle) x pose.muzzle,
// which pins the WEAPON's muzzle onto the controller's. Armed, the gun is in
// the hand, so the hand lands at the hand. HOLSTERED THE GUN IS ON THE BODY,
// so the same transform drags the holster to the controller and the shoulder
// arrives there - which is exactly what Mark saw on 2026-10-07.
//
// Driving the hand needs the HAND's own world transform, and the palette does
// not hold it: an entry is inverse(bindPose) x boneWorld, so its translation
// is where the model ORIGIN maps to, not where the bone is. That is what made
// bones 157/158 track the hands beautifully while skinning nothing.
//
// But boneWorld = bindPose x paletteEntry, and bindPose is a CONSTANT of the
// model. So one instant where the hand's true world transform is known solves
// for it, and Mark supplies that instant by holding his controller on the
// visible hand. Afterwards the hand's world transform follows from the palette
// alone, every frame, with nothing asked of the game - no attachment getter,
// so none of the crash risk that route carried.
//
// Everything unknown folds into that constant: the bind pose, the bone's axis
// convention, and ControllerMuzzle's forward push. None has to be solved.
//
// VERIFIED BEFORE BUILDING, from the eight snapshots still in
// DeusExHRVR-camera.log: bone 0's palette translation sits 565-568 units below
// the camera in seven of them, against a standing eye height of 565-567
// measured independently in September. That is the signature of the root's
// bind pose sitting at the model origin, i.e. of the palette holding
// inverse(bindPose) x boneWorld.
bool handCalibrated{};
uint32_t handBindCount{};
CameraMath::Matrix handBind[512]{};
// The gun's place in the hand, taken from the game's own animation rather than
// from anyone aiming at anything: offset = nativeMuzzle x inverse(wristWorld).
// Constant while the gun is gripped, which is ALSO how we know it is gripped -
// a holstered gun rides the body, so this value moves when the hand moves.
bool controllerHandsWeapon{};
// Horizontal distance from the player entity origin, in inches, beyond which
// the whole hands feature goes dormant: cover, ladders and the Icarus landing
// move the camera off the body, and a hand driven to the controller while the
// body stays behind stretches everything between them.
float controllerHandsMaxOffsetIn=12.f;
// The game's own player camera modes, read from its RTTI. Each is a subobject
// at a fixed offset inside PlayerCamera (constructor 0x6AB000); the enum order
// is PlayerCamera::GetModeByIndex's jump table at 0x6AA110. The mod already
// depends on two of these numbers - Hacking's +0x430 and its vtable 0xAA774C -
// which is the cross-check that this layout is right.
struct CameraModeInfo {const char* name;uint32_t offset;uint32_t vtable;};
const CameraModeInfo cameraModes[9]={
    {"Combat",    0x0c0,0xaa7918},   // 0  first person
    {"Cover",     0x144,0xaa79ac},   // 1  THIRD PERSON
    {"Ladder",    0x3a8,0xaa7ac8},   // 2  THIRD PERSON
    {"Dialog",    0x230,0xaa7a20},   // 3  conversation framing
    {"CameraBone",0x330,0xaa78c4},   // 4  camera on an animation bone
    {"Hacking",   0x430,0xaa774c},   // 5  the hacking screen
    {"LyingDown", 0x580,0xaa7844},   // 6  on the ground
    {"IronSight", 0x640,0xaa7a74},   // 7  first person, aiming
    {"Orbit",     0x67c,0xaa7b3c},   // 8  orbiting the body
};
// Which modes the hands step aside for. Bit N = mode N above. Default = Cover,
// Ladder, CameraBone, LyingDown, Orbit = 2+4+16+64+256 = 342. Combat and
// IronSight are first person; Dialog and Hacking already have their own
// handling and are deliberately left alone.
uint32_t controllerHandsSuspendModes=342;
// The cameras CameraManager owns, from its constructor at 0x6A0E89; the class
// names come from the vtable each subobject's constructor writes, through the
// game's RTTI. The player's camera is +0x6F0, which the mod has always used.
struct CameraSlotInfo {const char* name;uint32_t offset;};
const CameraSlotInfo cameraSlots[9]={
    {"ObjectDebug",   0x060},
    {"ICamera_150",   0x150},
    {"ICamera_220",   0x220},
    {"Cinematic",     0x340},
    {"ICamera_490",   0x490},
    {"Free",          0x550},
    {"ICamera_630",   0x630},
    {"Player",        0x6f0},
    {"OrbitDebug",   0x11a0},
};
std::atomic<bool> activeCameraIsPlayer{true};
const void* activeCameraLast=nullptr;
// -1 = not identified. Written on the update thread, read on the render thread.
std::atomic<int> cameraModeIndex{-1};
int cameraModeLast=-2;
uint32_t cameraModeUnknownLogged{};
std::atomic<bool> handsSuspendedByMode{false};
// True while the immersive scope is active with ControllerHands on. The scope
// then aims from the weapon's own grip/calibrated muzzle, as in cover, not the
// native hand pair (LOBO report, Nov 15). The hands are still drawn: hiding the
// player actor here (Nov 16 build AF8A7C17) was followed by a render crash.
std::atomic<bool> handsAsideForScope{false};
// Set ONLY on positive evidence that the camera is away from the body. Every
// failure path leaves it false, so the hands keep working.
std::atomic<bool> handsFarFromBody{false};
bool handsFarLast=false;
std::atomic<bool> handDriveAllowed{true};
bool handDriveAllowedLast=true;
// Bone whose own world position the collapse apex sits on, so the hidden
// sleeve caps the cut instead of spiking away from it. -1 = measure from the
// grip, the old behaviour.
int controllerHandsCollapseBone=-1;
// One solved grip per weapon, keyed by the asset ID at weapon+0x58 - the same
// key fubar's calibration store uses. Each weapon's animation holds its own
// grip, so a single shared value is wrong: that was the first version's bug.
// `anchor` is what this weapon measured when it was FIRST stored or loaded.
// Refinement is bounded against it rather than against `offset`, so corrections
// cannot accumulate: every step is measured from the same fixed point.
struct HandGrip {uint32_t key;CameraMath::Matrix offset;CameraMath::Matrix anchor;};
HandGrip handGrips[64]{};
uint32_t handGripCount{};
uint32_t handWeaponKey=0xffffffffu;
uint32_t handGripSolvingKey=0xffffffffu;
// Set when the equipped weapon changes: a switch is the moment to re-measure,
// because the gun has just been drawn and the hand is moving as it comes up.
// The existing value stays in use until the new one validates.
uint32_t handGripSeenKey=0xffffffffu;
bool handGripRemeasure{};
// The observer. Records what the inputs were doing across the window of
// agreeing samples that produced a solve, so a bad one can be explained instead
// of guessed at.
bool handGripWindowOpen{};
uint64_t handGripWindowStart{};
float handGripWristStart[3]{};
float handGripMuzzleStart[3]{};
uint32_t handGripWindowFlags{};   // 1 mode-suspend, 2 distance, 4 non-player camera
int handGripWindowMode=-1;
uint32_t handGripAgreed{};        // observations that matched the stored grip
uint32_t handGripLogged{};        // disagreements written, capped
// The player's own origin, published for the render thread. Walking moves the
// wrist in world space without moving it in the body's frame, and that
// difference is what separates a gun in the hand from one on the body.
std::atomic<float> handBodyOrigin[3]{};
std::atomic<bool> handBodyOriginValid{false};
float handGripBodyStart[3]{};
// Draws where no weapon was in hand. The existing noWeapon counter only moves in
// the identify path, which mode 15 never takes.
std::atomic<uint64_t> handUnarmedDraws{};
// Times the drive was refused because the transform would have torn geometry.
std::atomic<uint64_t> handDriveRejected{};
// The hand pose: the most curled unarmed hand the game has shown, kept so it can
// be put back on when interact is pressed. Band-sized, never more than 32 bones.
// OFF by default from 2026-10-14. Both of its tests - "are the hands empty" and
// "which pose is most curled" - were built on quantities that turned out not to
// mean what I assumed, and it replaced the hand band on most frames. It stays
// off until it has tests that do not depend on them.
bool controllerHandsPose=false;
bool controllerHandsInteractCurl=false;
// [VR] ControllerHandsUnarmed (default 1): draw the hands from the controllers when Jensen
// has no weapon at all (the return to Sarif Industries, "6 months later", before Pritchard).
// Jensen's body is found through the player entity instead of the weapon's owner. 0 restores
// the earlier behaviour: no weapon, no hands (the game's own arms at his sides).
bool controllerHandsUnarmed=true;
std::atomic<uint64_t> handsUnarmedFrames{};
// [VR] CeilingGuard=0 turns it off; CeilingGuardCm is the gap kept below a ceiling;
// CeilingGuardLookAhead=0 stops it checking just ahead of the player.
std::atomic<bool> ceilingGuardOn{true},ceilingLookAhead{true},ceilingCrouched{};float ceilingMarginMetres=.20f;
std::atomic<float> ceilingRoom{CeilingGuard::NoCeiling};
std::atomic<uint32_t> crosshairMode{CoverCrosshair::Third}; // [VR] Crosshair=Off|FirstPerson|ThirdPerson|Both
std::atomic<uint32_t> handPointerMode{HandPointer::Off}; // [VR] HandPointers=Off|Right|Left|Both
bool handGripClose=true; // [VR] HandGripClose=0 returns to the gentle right-hand Interact curl
uint32_t controllerHandsPoseMask=0x4000;     // XINPUT_GAMEPAD_X    = interact
uint32_t controllerHandsSprintMask=0x0100;   // XINPUT_GAMEPAD_LB   = sprint
CameraMath::Matrix handPoseBase[32]{},handPoseBest[32]{};
uint32_t handPoseCount{};
float handPoseBestScore{};
bool handPoseHaveBase{},handPoseHaveBest{};
std::atomic<bool> handPoseInteract{false};
// Sprinting, from the measured eye height rather than from a guess about which
// button it is. Standing 565-567 units, sprinting 541 (2026-09-17 trace).
std::atomic<bool> handPoseSprinting{false};
CameraMath::Matrix handPoseSprint[32]{};
bool handPoseHaveSprint{};
uint32_t handPoseLogged{},handPoseSprintLogged{};
CameraMath::Matrix handGripPrev{};
bool handGripHavePrev{};
CameraMath::Matrix handGripAccum{};
uint32_t handGripSamples{};
float handGripRef[3]{};
HandGrip* FindHandGripRecord(uint32_t key) {
    for(uint32_t i=0;i<handGripCount;i++)
        if(handGrips[i].key==key)return &handGrips[i];
    return nullptr;
}
const CameraMath::Matrix* FindHandGrip(uint32_t key) {
    for(uint32_t i=0;i<handGripCount;i++)
        if(handGrips[i].key==key)return &handGrips[i].offset;
    return nullptr;
}
// Solved for EVERY bone at one instant, not just the chosen one, so stepping
// the drive bone later costs no re-alignment - otherwise each step of the
// search would cost Mark another calibration.
int controllerHandsDriveBone=152;
// Calibration fires on a STEADY HOLD, never on a clock. A countdown coupled
// the capture to the moment a message of mine arrived, which left Mark standing
// in the headset waiting on my typing - his words: "I can't work like this."
// A hold has no such coupling: arm it, he gets into position whenever he likes,
// and it captures itself. It also measures exactly what makes a calibration
// good, so the quality check and the trigger are the same thing.
std::atomic<int> handCalibrateArmed{};
// Arming gesture state. armTick lets the capture path require that the steady
// window STARTED after arming, so a hand that happened to be still beforehand
// cannot fire the capture instantly - and it avoids writing handSteadyValid
// from the camera thread, which the render thread owns.
std::atomic<uint64_t> handCalibrateArmTick{};
uint64_t handArmGestureSince{};
// Why the target was or was not usable. A silent fallback would hide the very
// weapon dependence this change removed, so it is counted and reported.
std::atomic<uint64_t> handRawUsed{},handRawRejected{},handFallbackUsed{},handArmGestures{};
std::atomic<uint32_t> handRawFault{};   // 1 not finite, 2 bad w, 3 not orthonormal
float handRawW15{},handRawRow0{};
int controllerHandsArmGestureMs=1500;
float controllerHandsArmGestureCm=20.f;
float controllerHandsSteadyCm=2.f;
int controllerHandsSteadyMs=1500;
float handSteadyRef[3]{};
uint64_t handSteadySince{};
bool handSteadyValid{};
float handSteadyWorst{};
float handCalibrateQuality=-1.f;
int controllerHandsCalibrateDelayMs{};  // retired; kept so the INI key is harmless
// Mode 14 gate counters. Writing nothing when it fails is the one outcome that
// cannot be acted on, which is what the first attempt did.
std::atomic<uint64_t> handIdEnters{},handIdNoWeapon{},handIdBelowGate{};
std::atomic<uint32_t> handIdSampleCount{};
std::atomic<uint64_t> handIdProgressTick{};
float handIdMaxDeg{};
// Declared here so the watcher below can call it; defined once the draw
// counters it reports exist.
void WriteHandsStatus();
// Centimetres in the controller's own axes, applied after calibration.
// By-eye alignment is only so good; this is Dishonored VR's TrimX/Y/Z.
float handTrim[3]{};
// Rotation trim, degrees about the controller's own axes. Position was the only
// thing ever checked or correctable, and an angle error throws the hand much
// further off than an inch of position does.
float handTrimRot[3]{};
// Running sum of the solved bind pose across the hold, so jitter averages out
// instead of being rejected by a tight tolerance.
CameraMath::Matrix handBindAccum[512]{};
uint32_t handBindSamples{};
// Mode 14 identifies the hand bone with no calibration and no guessing. While
// armed the hand grips the gun, so the hand bone's world transform is rigidly
// related to the weapon's. Between two frames that makes the bone's palette
// change CONJUGATE to the weapon's, and conjugate rigid transforms share a
// rotation angle - a scalar that needs neither the bind pose nor the unknown
// constant offset. The hand bone is the one whose angle matches the gun's.
CameraMath::Matrix handIdPrevSkin[512]{};
CameraMath::Matrix handIdPrevMuzzle{};
bool handIdHavePrev{};
double handIdSum[512]{};
double handIdWorst[512]{};
// Each bone's OWN mean rotation per accepted sample. A slot that never moves
// matches the gun trivially whenever the gun's angle is small, so without this
// the ranking can be topped by dead slots - the same trap that made bones
// 157/158 look like hands.
double handIdOwn[512]{};
float controllerHandsIdGateDeg=.5f;
// Mesh-piece hiding. Bit N set drops piece N of the actor's own draw. This is
// the one hiding mechanism that moves nothing: a piece that is never submitted
// cannot drag a shared vertex, which is the failure every collapse variant has.
uint32_t controllerHandsSkipPrimMask{};
// Fraction to shrink a discarded bone to, instead of zeroing it. 0 = zero it,
// i.e. exactly today's behaviour. Zeroing destroys the surface normal of every
// vertex that shares weight across the wrist; scaling keeps the normal's
// direction and only shortens it, which is the one thing no collapse variant
// has tried.
float controllerHandsCollapseScale{};
// Mode 15's weld range: these bones are given the kept wrist bone's final
// matrix, so the forearm rides the hand rigidly and no vertex is dragged.
// Where the collapsed geometry's apex goes, as an offset from the grip in the
// controller's own axes, in INCHES. Back is along the muzzle's second row,
// which points from the muzzle back toward the hand and on toward the elbow -
// the direction from the palm to the wrist.
float controllerHandsCollapseBackIn{};
float controllerHandsCollapseSideIn{};
float controllerHandsCollapseUpIn{};
// The left arm, hidden outright. 0/0 = off. Bones in this range, plus any slot
// holding a transform identical to one of them, are all sent to a single point,
// so every triangle they carry has zero area.
int controllerHandsHideFrom{};
int controllerHandsHideTo{};
std::atomic<uint32_t> handHiddenSlots{};
int controllerHandsWeldFrom=112;
int controllerHandsWeldTo=130;
std::atomic<uint32_t> handPrimPieces{};
// Which pixel shader draws the arm, and whether anything else uses it. The
// answer decides whether a per-draw shader swap - already shipping machinery
// here, for the Luma port - can hide the forearm without touching any other
// character in the game.
std::atomic<uint32_t> handShaderCalls{};
uintptr_t handShaders[16]{};
uint32_t handShaderCount{};
uintptr_t otherShaders[512]{};
uint32_t otherShaderCount{};
int handShaderLogged{};
int handPrimLogged{};
struct HandPrim {uint32_t index;uintptr_t primitive,material;uint32_t flags;};
HandPrim handPrimTrace[64]{};
uint32_t handPrimTraceCount{};
uint32_t handIdSamples{};
bool handIdReported{};
namespace WristLayout {
enum class Fit { Original, ShirtBand, CoatBand, HandBand };
void Read(const wchar_t* path){
    WristSettings::current=WristSettings::Read(path);
}
uint8_t Selected(){
    // Keep one layout through both eyes when a save finishes mid-frame.
    static thread_local uint64_t last=~uint64_t{};
    static thread_local uint8_t layout=WristSettings::Auto;
    const auto id=frameId.load(std::memory_order_relaxed);
    if(last!=id){layout=WristSettings::current.load(std::memory_order_relaxed);last=id;}
    return layout;
}
Fit Current(uint8_t layout,uint64_t tracking,const CameraMath::Matrix& view,float scale,bool right,ModelWristHud::Cuff& cuff){
#if defined(_M_IX86)
    if(layout!=WristSettings::Ends){
        const auto* pair=BodyView::BandHud::draws.current(frameId.load(),tracking,BodyView::mode.load());
        if(pair&&BodyView::BandHud::project(pair->band[right?0:1],BodyView::skinFrame(view),scale,cuff))
            return pair->bones==162?Fit::ShirtBand:Fit::CoatBand;
    }
#endif
    return WristSettings::Wrap(layout)?Fit::HandBand:Fit::Original;
}
// Cumulative prepared pieces, counted once per eye per frame. The existing
// hand log worker samples these counters without render-thread file I/O.
struct Counts {std::atomic<unsigned> placed[6]{},skipped{};};
Counts counts[4];
void Note(Fit fit,ModelWristHud::Piece piece,unsigned eye,bool placed){
    if(eye>1)return;
    static thread_local uint64_t previous{};
    static thread_local unsigned seen{};
    const auto frame=frameId.load(std::memory_order_relaxed);
    if(previous!=frame){seen=0;previous=frame;}
    const unsigned bit=1u<<(unsigned(piece)+6*eye+(placed?0:12));
    if(seen&bit)return;
    seen|=bit;
    auto& c=counts[unsigned(fit)];
    (placed?c.placed[unsigned(piece)]:c.skipped).fetch_add(1,std::memory_order_relaxed);
}
void Report(FILE* f){
    constexpr const char* names[]{"original","shirtBand","coatBand","handBand"};
    for(unsigned i=0;i<4;i++){
        const auto& c=counts[i];const auto& p=c.placed;
        fprintf(f,"wristHUD fit=%s layout=%d healthEnergy=%u ammo=%u item=%u radar=%u aug=%u track=%u noFrame=%u\n",
            names[i],int(WristSettings::current.load())-1,p[0].load(),p[1].load(),p[2].load(),p[3].load(),p[4].load(),p[5].load(),c.skipped.load());
    }
}
}
// Live re-read of the ControllerHands keys. Exiting the game stalls and costs a
// Virtual Desktop audio round trip, so a relaunch per bisection round is far more
// expensive than it looks; this makes a round a glance instead.
// It runs on a DETACHED WORKER, never the render thread: GetPrivateProfileInt
// opens the file, and the comment in OnPresent forbids scheduled file IO there -
// that is what made BobTrace hitch. Only these diagnostic keys are refreshed,
// so nothing with side effects (hooks, stance hold, the sleep patch) is touched.
std::wstring handsConfigPath;
__declspec(noinline) void RefreshForcedHandFallback(const wchar_t* path) {
    static bool previousFallbackRequest=false;
    static uint64_t fallbackTestUntil=0;
    const bool forceRequested=GetPrivateProfileIntW(L"VR",L"ControllerHandsForceFallback",0,path)!=0;
    const auto testNow=GetTickCount64();
    if(forceRequested && !previousFallbackRequest)fallbackTestUntil=testNow+90000;
    if(!forceRequested)fallbackTestUntil=0;
    previousFallbackRequest=forceRequested;
    const bool forceActive=forceRequested && testNow<fallbackTestUntil;
    if(controllerHandsForceFallback.exchange(forceActive)!=forceActive) {
        FILE* testLog{};
        if(!fopen_s(&testLog,"DeusExHRVR-hand-only.log","a") && testLog) {
            fprintf(testLog,"fallbackTest active=%d requested=%d tick=%llu expiry=%llu\n",
                int(forceActive),int(forceRequested),testNow,fallbackTestUntil);
            fclose(testLog);
        }
    }
}
void StartHandsConfigWatcher() {
    if(!DiagnosticOptions::hands && !HandWeaponMotionDiagnostic::enabled && !DiagnosticOptions::liveHandConfig && !FullBodyTrace::enabled)return;
    static std::once_flag once;
    std::call_once(once,[]{
        std::thread([]{
            for(;;) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                if(handsConfigPath.empty())continue;
                FullBodyTrace::flush();
                if(DiagnosticOptions::hands){
                HandMeshDiagnostic::Flush();
                HandDrawDiagnostic::Flush();
                HandOnlyGeometry::Flush();
                MuzzleQueryDiagnostic::Flush();
                {
                    static unsigned tick{};
                    if(++tick==1 || tick%5==0){
                        FILE* nf{};
                        if(!fopen_s(&nf,"DeusExHRVR-native-pair.log","a") && nf){
                            fprintf(nf,"nativePair version=1 used=%llu failed=%llu compared=%llu mismatch=%llu disabled=%d ownerFail=%llu modelFail=%llu boneFail=%llu muzzleFail=%llu maxPaletteDifference=%.6f savedOffsets=0 refinement=0\n",
                                nativePairUsed.load(),nativePairFailed.load(),nativePairCompared.load(),nativePairMismatch.load(),int(nativePairFault.load()),
                                nativePairOwnerFailed.load(),nativePairModelFailed.load(),nativePairBoneFailed.load(),nativePairMuzzleFailed.load(),double(nativePairMaxDifference.load()));
                            fclose(nf);
                        }
                        FILE* f{};
                        if(!fopen_s(&f,"DeusExHRVR-model-hand.log","a") && f){
                            fprintf(f,"modelHand version=1 enabled=%d applied=%llu noGrip=%llu badModel=%llu badTransform=%llu neutralWrist=%d neutralWristFailed=%llu fallback=native\n",
                                int(controllerHandsModelAlignment.load()),modelHandApplied.load(),modelHandNoGrip.load(),modelHandBadModel.load(),modelHandBadTransform.load(),
                                int(controllerHandsNeutralWrist.load()),neutralWristFailed.load());
                            WristLayout::Report(f);
                            fclose(f);
                        }
                    }
                }
                WriteHandsStatus();
                }
                if(HandWeaponMotionDiagnostic::enabled)HandWeaponMotionDiagnostic::Flush();
                if(!DiagnosticOptions::liveHandConfig)continue;
                auto path=handsConfigPath.c_str();
                RefreshForcedHandFallback(path);
                controllerHandsModelAlignment=GetPrivateProfileIntW(L"VR",L"ControllerHandsModelAlignment",0,path)!=0;
                controllerHandsMode=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsMode",0,path));
                controllerHandsSplitA=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSplitA",74,path));
                controllerHandsSplitB=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSplitB",148,path));
                controllerHandsKeepFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsKeepFrom",74,path));
                controllerHandsKeepTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsKeepTo",82,path));
                {
                    int drop=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsCollapseDropM",0,path));
                    if(drop>=0&&drop<=10000)controllerHandsCollapseDrop=float(drop);
                }
                {
                    bool want=GetPrivateProfileIntW(L"VR",L"ControllerHandsWeapon",0,path)!=0;
                    // Turning it off and on again re-measures, so a bad solve
                    // costs an INI edit rather than a relaunch.
                    if(!want&&controllerHandsWeapon) {
                        // Off then on re-measures every weapon from scratch.
                        handGripCount=0;handGripHavePrev=false;
                        handGripSolvingKey=0xffffffffu;
                        handGripSamples=0;handGripAccum=CameraMath::Matrix{};
                    }
                    controllerHandsWeapon=want;
                }
                controllerHandsCollapseBone=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsCollapseBone",-1,path));
                {
                    int mo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsMaxOffsetIn",12,path));
                    if(mo>0&&mo<=400)controllerHandsMaxOffsetIn=float(mo);
                    int sm=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSuspendModes",342,path));
                    if(sm>=0&&sm<512)controllerHandsSuspendModes=uint32_t(sm);
                    controllerHandsPose=GetPrivateProfileIntW(L"VR",L"ControllerHandsPose",0,path)!=0;
                    int pm=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsPoseButton",0x4000,path));
                    if(pm>0&&pm<=0xffff)controllerHandsPoseMask=uint32_t(pm);
                    int sb=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSprintButton",0x0100,path));
                    if(sb>0&&sb<=0xffff)controllerHandsSprintMask=uint32_t(sb);
                }
                controllerHandsProbe=GetPrivateProfileIntW(L"VR",L"ControllerHandsProbe",0,path)!=0;
                controllerHandsProbeFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsProbeFrom",100,path));
                controllerHandsProbeTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsProbeTo",160,path));
                controllerHandBone=int(GetPrivateProfileIntW(L"VR",L"ControllerHandBone",158,path));
                controllerHandBone2=int(GetPrivateProfileIntW(L"VR",L"ControllerHandBone2",999,path));
                float r=float(GetPrivateProfileIntW(L"VR",L"ControllerHandsRadiusCm",15,path));
                if(r>0&&r<=500)controllerHandsRadius=r;
                controllerHandsDriveBone=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsDriveBone",152,path));
                {
                    // Edge-triggered, so the mod never writes the INI back the
                    // way snap turn's calibration does - and so a value left
                    // over from a previous session cannot fire a calibration
                    // against whatever pose happens to be live at launch.
                    controllerHandsSteadyMs=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSteadyMs",800,path));
                    controllerHandsSkipPrimMask=uint32_t(GetPrivateProfileIntW(L"VR",L"ControllerHandsSkipPrimMask",0,path));
                    {
                        wchar_t text[32]{};
                        struct {const wchar_t* key;float* out;} trims[]{
                            {L"ControllerHandsCollapseBackIn",&controllerHandsCollapseBackIn},
                            {L"ControllerHandsCollapseSideIn",&controllerHandsCollapseSideIn},
                            {L"ControllerHandsCollapseUpIn",&controllerHandsCollapseUpIn}};
                        for(auto& t:trims) {
                            GetPrivateProfileStringW(L"VR",t.key,L"0",text,32,path);
                            float v=float(_wtof(text));
                            if(std::isfinite(v)&&v>=-24.f&&v<=24.f)*t.out=v;
                        }
                    }
                    controllerHandsHideFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsHideFrom",0,path));
                    controllerHandsHideTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsHideTo",0,path));
                    controllerHandsWeldFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsWeldFrom",112,path));
                    controllerHandsWeldTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsWeldTo",130,path));
                    {
                        wchar_t text[32]{};
                        GetPrivateProfileStringW(L"VR",L"ControllerHandsCollapseScale",L"0",text,32,path);
                        float v=float(_wtof(text));
                        if(std::isfinite(v)&&v>=0.f&&v<=1.f)controllerHandsCollapseScale=v;
                    }
                    controllerHandsArmGestureMs=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsArmGestureMs",1500,path));
                    {
                        wchar_t text[32]{};
                        GetPrivateProfileStringW(L"VR",L"ControllerHandsIdGateDeg",L"0.5",text,32,path);
                        float v=float(_wtof(text));
                        if(std::isfinite(v)&&v>0.f&&v<90.f)controllerHandsIdGateDeg=v;
                    }
                    {
                        wchar_t text[32]{};
                        GetPrivateProfileStringW(L"VR",L"ControllerHandsArmGestureCm",L"20",text,32,path);
                        float v=float(_wtof(text));
                        if(std::isfinite(v)&&v>0.f&&v<200.f)controllerHandsArmGestureCm=v;
                    }
                    {
                        wchar_t text[32]{};
                        GetPrivateProfileStringW(L"VR",L"ControllerHandsSteadyCm",L"5",text,32,path);
                        float v=float(_wtof(text));
                        if(std::isfinite(v)&&v>0.f&&v<100.f)controllerHandsSteadyCm=v;
                    }
                    int req=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsCalibrate",0,path));
                    static int lastReq=-1;
                    if(lastReq<0)lastReq=req;
                    else if(req!=lastReq) {
                        // Changing the value re-arms. Arming is free and
                        // disarms itself on capture, so an early capture costs
                        // a repeat rather than a relaunch.
                        lastReq=req;
                        if(req){handCalibrateArmed.store(1);handSteadyValid=false;}
                    }
                }
                {
                    // Read as text, because GetPrivateProfileInt cannot return
                    // a negative, and trim has to go both ways.
                    const wchar_t* trimKeys[3]={L"ControllerHandsTrimXCm",L"ControllerHandsTrimYCm",L"ControllerHandsTrimZCm"};
                    for(int j=0;j<3;j++) {
                        wchar_t text[32]{};
                        GetPrivateProfileStringW(L"VR",trimKeys[j],L"0",text,32,path);
                        float t=float(_wtof(text));
                        if(std::isfinite(t)&&t>-200.f&&t<200.f)handTrim[j]=t;
                    }
                    const wchar_t* rotKeys[3]={L"ControllerHandsTrimPitchDeg",L"ControllerHandsTrimYawDeg",L"ControllerHandsTrimRollDeg"};
                    for(int j=0;j<3;j++) {
                        wchar_t text[32]{};
                        GetPrivateProfileStringW(L"VR",rotKeys[j],L"0",text,32,path);
                        float t=float(_wtof(text));
                        if(std::isfinite(t)&&t>-180.f&&t<=180.f)handTrimRot[j]=t;
                    }
                }
            }
        }).detach();
    });
}
// Out-of-range values mean "no bone", which is what the 999 default relies on.
thread_local bool handDrawing{};
thread_local uint32_t handPrimIndex{};
// Controller grip position in world units. Written by ActorDrawHook and read by
// SkeletonHook on the same thread inside a single draw, so no lock is needed.
thread_local float handTarget[3]{};
// The weapon transform, recomputed per actor draw. Same quantity WeaponDrawHook
// feeds the gun, so anything it is applied to lands on the controller the way
// the gun already does.
thread_local CameraMath::Matrix handDelta{};
thread_local bool handDeltaValid{};
// The CONTROLLER pose, which is valid with the weapon holstered, kept separate
// from the WEAPON pose, which is not. That separation is the whole fix.
thread_local CameraMath::Matrix handMuzzle{};
thread_local bool handMuzzleValid{};
thread_local CameraMath::Matrix handNativeMuzzle{};
thread_local bool handNativeMuzzleValid{};
CameraMath::Matrix SkinAffine(const CameraMath::Matrix& skin) {
    // Same treatment MoveSkinMatrix applies: the engine stores skinning
    // translation with w=0 while the shader uses it as a position, so the
    // fourth column is not part of the transform.
    auto a=skin;a.m[3]=a.m[7]=a.m[11]=0;a.m[15]=1;return a;
}
CameraMath::Matrix AffineInverse(const CameraMath::Matrix& a,bool* ok) {
    // InverseRigid assumes an orthonormal 3x3. A palette entry carries
    // inverse(bindPose), which is only rigid if the model has no bind scaling -
    // unverified here, and a silent error if wrong. A general inverse costs a
    // few flops and removes the assumption.
    const float* m=a.m;
    float c00=m[5]*m[10]-m[6]*m[9];
    float c01=m[6]*m[8]-m[4]*m[10];
    float c02=m[4]*m[9]-m[5]*m[8];
    float det=m[0]*c00+m[1]*c01+m[2]*c02;
    CameraMath::Matrix r{};
    if(!(std::fabs(det)>1e-20f)) {
        if(ok)*ok=false;
        r.m[0]=r.m[5]=r.m[10]=r.m[15]=1;return r;
    }
    if(ok)*ok=true;
    float iv=1.f/det;
    r.m[0]=c00*iv;                  r.m[1]=(m[2]*m[9]-m[1]*m[10])*iv; r.m[2]=(m[1]*m[6]-m[2]*m[5])*iv;
    r.m[4]=c01*iv;                  r.m[5]=(m[0]*m[10]-m[2]*m[8])*iv; r.m[6]=(m[2]*m[4]-m[0]*m[6])*iv;
    r.m[8]=c02*iv;                  r.m[9]=(m[1]*m[8]-m[0]*m[9])*iv;  r.m[10]=(m[0]*m[5]-m[1]*m[4])*iv;
    for(int j=0;j<3;j++)r.m[12+j]=-(m[12]*r.m[j]+m[13]*r.m[4+j]+m[14]*r.m[8+j]);
    r.m[15]=1;
    return r;
}
void Orthonormalize(CameraMath::Matrix& m) {
    // Averaging rotation matrices element-wise leaves something slightly
    // non-rigid. Gram-Schmidt puts it back, which matters because AffineInverse
    // and the skinning both assume a proper transform.
    auto norm=[&](int r) {
        float l=std::sqrt(m.m[r*4]*m.m[r*4]+m.m[r*4+1]*m.m[r*4+1]+m.m[r*4+2]*m.m[r*4+2]);
        if(l>1e-6f)for(int j=0;j<3;j++)m.m[r*4+j]/=l;
    };
    auto dot=[&](int a,int b){float d=0;for(int j=0;j<3;j++)d+=m.m[a*4+j]*m.m[b*4+j];return d;};
    norm(0);
    float d01=dot(0,1);
    for(int j=0;j<3;j++)m.m[4+j]-=d01*m.m[j];
    norm(1);
    // Third row is the cross product of the first two, so handedness is kept.
    m.m[8]=m.m[1]*m.m[6]-m.m[2]*m.m[5];
    m.m[9]=m.m[2]*m.m[4]-m.m[0]*m.m[6];
    m.m[10]=m.m[0]*m.m[5]-m.m[1]*m.m[4];
    norm(2);
    m.m[3]=m.m[7]=m.m[11]=0;m.m[15]=1;
}
float RotationAngle(const CameraMath::Matrix& a) {
    float c=(a.m[0]+a.m[5]+a.m[10]-1.f)*.5f;
    if(c>1.f)c=1.f;
    if(c<-1.f)c=-1.f;
    return std::acos(c);
}
void SaveHandCalibration() {
    if(!handBindCount)return;
    // KEEP THE OLD ONE FIRST. Calibrating is a single button tap away, it
    // overwrites the file that everything else is built on, and on 2026-10-14
    // Mark triggered it twice by accident - losing a calibration that had stood
    // since 10/11, with no backup anywhere. Timestamped rather than a single
    // "previous", because the accident fired twice: one slot would have been
    // overwritten by the second one and lost the good file just the same.
    {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char backup[128];
        sprintf_s(backup,"DeusExHRVR-hands-%04u%02u%02u-%02u%02u%02u.cal",
            st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond);
        // Fails harmlessly when there is nothing to back up yet.
        CopyFileA("DeusExHRVR-hands.cal",backup,TRUE);
    }
    // A ONE-SHOT write, which is not what made BobTrace hitch: that was a
    // write every frame. Checked rather than inherited, per the F8 lesson.
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-hands.cal","w") || !f)return;
    fprintf(f,"# DeusExHRVR hand calibration - do not hand-edit.\n");
    fprintf(f,"# bindPose per bone, solved from one instant when the controller\n");
    fprintf(f,"# was held on the visible hand. Delete this file to recalibrate.\n");
    fprintf(f,"bones %u\n",handBindCount);
    for(uint32_t i=0;i<handBindCount;i++) {
        fprintf(f,"b %u",i);
        for(int k=0;k<16;k++)fprintf(f," %.9g",handBind[i].m[k]);
        fprintf(f,"\n");
    }
    fclose(f);
}
// The solved grips, persisted. Same shape as the hand calibration above and for
// the same reason: it is a measurement, not a setting, and re-deriving a
// measurement every launch is how a rare bad sample gets to win. 128 pistol
// solves across six sessions produced 2.85 in 122 times and 31.74 in 3 times;
// the right answer was never in doubt, it was just not written down.
void SaveHandGrips() {
    if(!handGripCount)return;
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-grips.cal","w") || !f)return;
    fprintf(f,"# DeusExHRVR per-weapon grips - do not hand-edit.\n");
    fprintf(f,"# offset = nativeMuzzle x inverse(wristWorld), solved from the\n");
    fprintf(f,"# game's own animation. One line per weapon asset id.\n");
    fprintf(f,"# DELETE THIS FILE to re-measure every weapon.\n");
    for(uint32_t i=0;i<handGripCount;i++) {
        fprintf(f,"g %08x",handGrips[i].key);
        for(int k=0;k<16;k++)fprintf(f," %.9g",handGrips[i].offset.m[k]);
        fprintf(f,"\n");
    }
    fclose(f);
}
void LoadHandGrips() {
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-grips.cal","r") || !f)return;
    char line[1024];
    while(fgets(line,sizeof(line),f)) {
        if(line[0]!='g' || line[1]!=' ')continue;
        unsigned key=0;CameraMath::Matrix v{};
        int got=sscanf_s(line,"g %x %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f",&key,
            &v.m[0],&v.m[1],&v.m[2],&v.m[3],&v.m[4],&v.m[5],&v.m[6],&v.m[7],
            &v.m[8],&v.m[9],&v.m[10],&v.m[11],&v.m[12],&v.m[13],&v.m[14],&v.m[15]);
        if(got!=17 || key>=0x18000 || handGripCount>=64)continue;
        if(FindHandGrip(key))continue;
        handGrips[handGripCount].key=key;
        handGrips[handGripCount].offset=v;
        handGrips[handGripCount].anchor=v;
        ++handGripCount;
    }
    fclose(f);
    FILE* log{};
    if(!fopen_s(&log,"DeusExHRVR-camera.log","a") && log) {
        fprintf(log,"handGrips loaded weapons=%u\n",handGripCount);
        // WORLD UNITS, not inches. Printing these as inches without dividing by
        // worldScale made ten healthy grips read as 1859 and 9555 inches and sent
        // me hunting a corruption that did not exist - the sixth time in this
        // project that a quantity was printed in the wrong units and believed.
        for(uint32_t i=0;i<handGripCount;i++)
            fprintf(log,"handGrips stored key=%08x units=%.2f\n",handGrips[i].key,
                double(sqrt(handGrips[i].offset.m[12]*handGrips[i].offset.m[12]+
                            handGrips[i].offset.m[13]*handGrips[i].offset.m[13]+
                            handGrips[i].offset.m[14]*handGrips[i].offset.m[14])));
        fclose(log);
    }
}
void LogPoseShape(FILE* f,const char* tag,const CameraMath::Matrix* pose,uint32_t count,int lo);
void SaveHandPose() {
    if(!handPoseHaveBest || !handPoseCount)return;
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-handpose.cal","w") || !f)return;
    fprintf(f,"# DeusExHRVR captured hand pose - do not hand-edit.\n");
    fprintf(f,"# The most curled unarmed hand the GAME animated, kept so it can\n");
    fprintf(f,"# be shown again when interact is pressed. Delete to re-capture.\n");
    fprintf(f,"count %u\nscore %.9g\nsprint %d\n",
        handPoseCount,double(handPoseBestScore),int(handPoseHaveSprint));
    for(uint32_t i=0;i<handPoseCount;i++) {
        fprintf(f,"base %u",i);
        for(int k=0;k<16;k++)fprintf(f," %.9g",handPoseBase[i].m[k]);
        fprintf(f,"\nbest %u",i);
        for(int k=0;k<16;k++)fprintf(f," %.9g",handPoseBest[i].m[k]);
        if(handPoseHaveSprint) {
            fprintf(f,"\nsprn %u",i);
            for(int k=0;k<16;k++)fprintf(f," %.9g",handPoseSprint[i].m[k]);
        }
        fprintf(f,"\n");
    }
    fclose(f);
}
void LoadHandPose() {
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-handpose.cal","r") || !f)return;
    char line[1024];
    uint32_t count=0;
    while(fgets(line,sizeof(line),f)) {
        unsigned i=0;CameraMath::Matrix v{};float sc=0.f;
        if(sscanf_s(line,"count %u",&i)==1 && i<=32){count=i;continue;}
        if(sscanf_s(line,"score %f",&sc)==1){handPoseBestScore=sc;continue;}
        int sp=0;
        if(sscanf_s(line,"sprint %d",&sp)==1){handPoseHaveSprint=sp!=0;continue;}
        bool isBase=line[0]=='b'&&line[1]=='a';
        bool isBest=line[0]=='b'&&line[1]=='e';
        bool isSprn=line[0]=='s'&&line[1]=='p'&&line[2]=='r'&&line[3]=='n';
        if(!isBase && !isBest && !isSprn)continue;
        int got=sscanf_s(line+5,"%u %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f",&i,
            &v.m[0],&v.m[1],&v.m[2],&v.m[3],&v.m[4],&v.m[5],&v.m[6],&v.m[7],
            &v.m[8],&v.m[9],&v.m[10],&v.m[11],&v.m[12],&v.m[13],&v.m[14],&v.m[15]);
        if(got!=17 || i>=32)continue;
        if(isBase)handPoseBase[i]=v;
        else if(isSprn)handPoseSprint[i]=v;
        else handPoseBest[i]=v;
    }
    fclose(f);
    if(count){handPoseCount=count;handPoseHaveBase=true;handPoseHaveBest=true;}
    FILE* log{};
    if(!fopen_s(&log,"DeusExHRVR-camera.log","a") && log) {
        fprintf(log,"handPose loaded bones=%u score=%.4f\n",handPoseCount,double(handPoseBestScore));
        // Re-describe what is already on disk with the CORRECTED measure, so the
        // poses captured on 2026-10-14 answer "is there any finger movement in
        // this" without Mark playing again. The old numbers were whole-hand
        // orientation; these are articulation relative to the wrist.
        if(handPoseCount) {
            int lo=controllerHandsKeepFrom;
            if(lo<0)lo=0;
            if(handPoseHaveSprint)LogPoseShape(log,"loaded-sprint",handPoseSprint,handPoseCount,lo);
            if(handPoseHaveBest)LogPoseShape(log,"loaded-best",handPoseBest,handPoseCount,lo);
        }
        fclose(log);
    }
}
// A bone's rotation RELATIVE TO THE WRIST: R(bone) * transpose(R(wrist)).
//
// Comparing palette entries directly was wrong, and the 2026-10-14 log shows it
// plainly - all 23 bones reported the identical angle (70.3, 51.1, 175.9...),
// which is the whole hand turning as one lump, not fingers moving. A palette
// entry carries the bone's world orientation, so comparing entries across time
// measures mainly where the hand is POINTING.
//
// This cancels that. Writing P=inv(bind)*world, the product P_i * inv(P_wrist)
// equals inv(bind_i) * [W_i * inv(W_wrist)] * bind_wrist: the finger's pose
// relative to the wrist, wrapped in constants. Comparing it against the same
// quantity at rest conjugates the difference by a constant rotation, and
// conjugation preserves the ANGLE - so the number below is exactly how far that
// joint has moved relative to the wrist, with no bind poses needed.
void RelativeRotation(const CameraMath::Matrix& bone,const CameraMath::Matrix& wrist,float out[9]) {
    for(int r=0;r<3;r++)for(int c=0;c<3;c++) {
        float v=0.f;
        for(int k=0;k<3;k++)v+=bone.m[r*4+k]*wrist.m[c*4+k];  // R_bone * R_wrist^T
        out[r*3+c]=v;
    }
}
float RelativeAngleDeg(const CameraMath::Matrix* pose,const CameraMath::Matrix* base,
                       uint32_t i,uint32_t wristIdx) {
    float a[9],b[9];
    RelativeRotation(pose[i],pose[wristIdx],a);
    RelativeRotation(base[i],base[wristIdx],b);
    float tr=0.f;
    for(int k=0;k<9;k++)tr+=a[k]*b[k];     // trace(A*B^T)=1+2cos(theta)
    float c=(tr-1.f)*.5f;
    if(c>1.f)c=1.f;
    if(c<-1.f)c=-1.f;
    return float(std::acos(c)*180.0/3.14159265358979);
}
// Per-bone articulation of a captured pose against the resting hand, in degrees.
// Written for EVERY candidate, so poses can be compared from the log instead of
// Mark looking at his hand and reporting back. 133-152 is five fingers at four
// joints: a curl turns a finger's later joints more than its base.
void LogPoseShape(FILE* f,const char* tag,const CameraMath::Matrix* pose,uint32_t count,int lo) {
    int drive=controllerHandsDriveBone;
    uint32_t wristIdx=(drive>=lo && drive<lo+int(count))?uint32_t(drive-lo):0u;
    fprintf(f,"handPose shape %s wrist=%d",tag,lo+int(wristIdx));
    for(uint32_t i=0;i<count;i++)
        fprintf(f," %d:%.1f",lo+int(i),
            double(RelativeAngleDeg(pose,handPoseBase,i,wristIdx)));
    fprintf(f,"\n");
}
// Runs on the palette the GAME filled, before the mod changes anything.
void HandPoseStep(CameraMath::Matrix* m,uint32_t n) {
    if(!controllerHandsPose)return;
    int lo=controllerHandsKeepFrom,hi=controllerHandsKeepTo;
    if(lo<0)lo=0;
    if(hi>int(n))hi=int(n);
    if(hi<=lo || hi-lo>32)return;
    uint32_t count=uint32_t(hi-lo);
    // HANDS EMPTY. The obvious test - "is there a valid weapon muzzle" - is
    // WRONG: Mark played a whole session unarmed on 2026-10-14 and the game
    // handed the mod a valid muzzle for all 3838 frames, which is why this
    // never ran once. The muzzle exists whether or not the gun is in his hand.
    //
    // What distinguishes them is DISTANCE. That same session measured the
    // weapon 31.7 inches from the wrist while his hands were empty; held, the
    // stored grip for it is 2.85. So: solve the live muzzle-to-wrist distance
    // and compare it with the one stored for this weapon. Far from it means the
    // gun is not in the hand. With no stored grip there is nothing to compare
    // against, so assume armed and do nothing - this can only ever fail to run,
    // never run when it should not.
    bool unarmed=!handNativeMuzzleValid;
    if(!unarmed) {
        int drive=controllerHandsDriveBone;
        if(drive>=0 && uint32_t(drive)<n && uint32_t(drive)<handBindCount) {
            auto world=CameraMath::Multiply(handBind[drive],SkinAffine(m[drive]));
            bool ok=false;
            auto inv=AffineInverse(world,&ok);
            if(ok) {
                auto cand=CameraMath::Multiply(handNativeMuzzle,inv);
                if(auto g=FindHandGrip(handWeaponKey)) {
                    float live=0.f,held=0.f;
                    for(int j=0;j<3;j++) {
                        live+=cand.m[12+j]*cand.m[12+j];
                        held+=g->m[12+j]*g->m[12+j];
                    }
                    // A RATIO, so no unit conversion is needed here - worldScale
                    // is not in scope this early in the file, and a ratio is the
                    // better test anyway: it scales with the weapon. Observed
                    // 2026-10-14: 2.85 inches held, 31.7 not held, a factor of
                    // eleven. Twice the stored distance is the threshold, which
                    // no animation jitter reaches and every observed miss clears.
                    unarmed=live>held*4.f;   // squared lengths, so 4 = 2x
                }
            }
        }
    }
    // REPLAY. Only unarmed, only while interact is held, only with something
    // captured - any of those false and the live hand is untouched.
    if(unarmed && handPoseCount==count && handPoseInteract.load() &&
       (handPoseHaveSprint || handPoseHaveBest)) {
        // THE SPRINT POSE WINS. It is the one Mark has actually seen curl the
        // fingers; the most-different pose is only a fallback for the case
        // where sprinting never happened, and "most different" can be a splay
        // rather than a curl.
        const CameraMath::Matrix* src=handPoseHaveSprint?handPoseSprint:handPoseBest;
        for(uint32_t i=0;i<count;i++)m[lo+i]=src[i];
        return;   // never capture a frame we just overwrote
    }
    if(!unarmed)return;
    // Sprinting: keep this hand regardless of how different it is, because it is
    // the pose that was asked for.
    if(handPoseSprinting.load() && handPoseHaveBase && handPoseCount==count) {
        for(uint32_t i=0;i<count;i++)handPoseSprint[i]=m[lo+i];
        if(!handPoseHaveSprint) {
            handPoseHaveSprint=true;
            SaveHandPose();
            FILE* f{};
            if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                fprintf(f,"handPose sprint captured bones=%u frame=%llu\n",count,frameId.load());
                // PER-BONE ROTATION against the resting hand, in degrees, so the
                // SHAPE of the pose can be read out of the log instead of Mark
                // having to look at his hand and report back. 133-152 is five
                // fingers at four joints, so the bone index is printed with each
                // angle: a curl turns the later joint of a finger more than its
                // base, a splay turns them all at the base.
                LogPoseShape(f,"sprint",handPoseSprint,count,lo);
                fclose(f);
            }
        }
        else if(handPoseSprintLogged<4) {
            ++handPoseSprintLogged;
            SaveHandPose();
        }
    }
    if(!handPoseHaveBase || handPoseCount!=count) {
        for(uint32_t i=0;i<count;i++)handPoseBase[i]=m[lo+i];
        handPoseCount=count;handPoseHaveBase=true;
        handPoseHaveBest=false;handPoseBestScore=0.f;
        return;
    }
    // ARTICULATION, not orientation. Scoring palette entries directly made every
    // bone report the identical angle, because that measures the whole hand
    // turning. Each bone is now taken relative to the wrist, which cancels the
    // hand's own orientation and leaves only the joints moving. The wrist
    // contributes nothing by construction, which is right - it is the reference.
    int scoreDrive=controllerHandsDriveBone;
    uint32_t wristIdx=(scoreDrive>=lo && scoreDrive<lo+int(count))
                      ?uint32_t(scoreDrive-lo):0u;
    float score=0.f;
    for(uint32_t i=0;i<count;i++) {
        if(i==wristIdx)continue;
        float d=RelativeAngleDeg(m+lo,handPoseBase,i,wristIdx);
        score+=d*d;
    }
    if(score>handPoseBestScore*1.15f+1e-4f) {
        for(uint32_t i=0;i<count;i++)handPoseBest[i]=m[lo+i];
        handPoseBestScore=score;handPoseHaveBest=true;
        SaveHandPose();
        if(handPoseLogged<16) {
            ++handPoseLogged;
            FILE* f{};
            if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                fprintf(f,"handPose captured score=%.4f bones=%u frame=%llu\n",
                    double(score),count,frameId.load());
                // Every candidate described, not only sprint: the question is
                // whether anything the game does closes the hand better, and
                // this answers it from ordinary play instead of by guessing.
                LogPoseShape(f,"candidate",handPoseBest,count,lo);
                fclose(f);
            }
        }
    }
}
void LoadHandCalibration() {
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-hands.cal","r") || !f)return;
    char line[1024];
    uint32_t loaded=0;
    while(fgets(line,sizeof(line),f)) {
        if(line[0]!='b' || line[1]!=' ')continue;
        unsigned i=0;CameraMath::Matrix v{};
        int got=sscanf_s(line,"b %u %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f",&i,
            &v.m[0],&v.m[1],&v.m[2],&v.m[3],&v.m[4],&v.m[5],&v.m[6],&v.m[7],
            &v.m[8],&v.m[9],&v.m[10],&v.m[11],&v.m[12],&v.m[13],&v.m[14],&v.m[15]);
        if(got==17 && i<512) {
            handBind[i]=v;
            if(i+1>loaded)loaded=i+1;
        }
    }
    fclose(f);
    if(loaded){handBindCount=loaded;handCalibrated=true;}
    FILE* log{};
    if(!fopen_s(&log,"DeusExHRVR-camera.log","a") && log) {
        fprintf(log,"handCalibration loaded bones=%u calibrated=%d\n",loaded,int(handCalibrated));
        fclose(log);
    }
}
void LogHandCalibration(const CameraMath::Matrix* m,uint32_t n) {
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-camera.log","a") || !f)return;
    fprintf(f,"handCalibrate bones=%u drive=%d muzzle=(%.1f,%.1f,%.1f)\n",
        n,controllerHandsDriveBone,handMuzzle.m[12],handMuzzle.m[13],handMuzzle.m[14]);
    // How far the controller wandered during the accepted hold, in world units
    // (3 units is 1 cm at 300 per metre). A big number means redo the hold, NOT
    // that the drive bone is wrong - telling those two apart afterwards is the
    // whole reason this is recorded.
    fprintf(f,"handCalibrate holdUnits=%.1f tolCm=%g holdMs=%d averagedFrames=%u\n",
        handCalibrateQuality,controllerHandsSteadyCm,controllerHandsSteadyMs,handBindSamples);
    // Row norms say whether a palette entry is rigid. AffineInverse copes
    // either way, but anything that reasons about these as rotations - mode
    // 14's angle test above all - needs them at 1.
    const int probe[4]={0,112,132,152};
    for(int k=0;k<4;k++) {
        int i=probe[k];
        if(uint32_t(i)>=n)continue;
        auto a=SkinAffine(m[i]);
        fprintf(f,"handCalibrate rowNorms b=%d %.4f %.4f %.4f\n",i,
            std::sqrt(a.m[0]*a.m[0]+a.m[1]*a.m[1]+a.m[2]*a.m[2]),
            std::sqrt(a.m[4]*a.m[4]+a.m[5]*a.m[5]+a.m[6]*a.m[6]),
            std::sqrt(a.m[8]*a.m[8]+a.m[9]*a.m[9]+a.m[10]*a.m[10]));
    }
    fclose(f);
}
void ReportHandIdentification(uint32_t n) {
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-camera.log","a") || !f)return;
    fprintf(f,"handIdentify samples=%u bones=%u gateDeg=%g maxGunDeg=%.2f\n",
        handIdSamples,n,controllerHandsIdGateDeg,handIdMaxDeg);
    fprintf(f,"handIdentify READ: smallest meanDeg = tracks the gun most rigidly,"
              " but IGNORE any row whose ownDeg is near zero - a bone that never"
              " moves matches trivially.\n");
    for(uint32_t i=0;i<n;i++) {
        if(!handIdSamples)break;
        fprintf(f,"handIdentify b=%u meanDeg=%.4f worstDeg=%.4f ownDeg=%.4f\n",
            i,handIdSum[i]/handIdSamples,handIdWorst[i],handIdOwn[i]/handIdSamples);
    }
    fclose(f);
}
void IdentifyHandBone(const CameraMath::Matrix* m,uint32_t n) {
    handIdEnters.fetch_add(1);
    if(handIdReported)return;
    // Write whatever has accumulated once progress stalls. A run that stops
    // short of the target used to write nothing, and nothing is the one result
    // that cannot be acted on.
    if(handIdSamples) {
        auto last=handIdProgressTick.load();
        if(last && GetTickCount64()-last>8000) {
            handIdReported=true;ReportHandIdentification(n);return;
        }
    }
    if(!handNativeMuzzleValid){handIdNoWeapon.fetch_add(1);return;}
    if(!handIdHavePrev) {
        for(uint32_t i=0;i<n;i++)handIdPrevSkin[i]=SkinAffine(m[i]);
        handIdPrevMuzzle=handNativeMuzzle;handIdHavePrev=true;return;
    }
    bool ok=false;
    auto muzzleStep=CameraMath::Multiply(AffineInverse(handIdPrevMuzzle,&ok),handNativeMuzzle);
    if(!ok)return;
    float am=RotationAngle(muzzleStep);
    if(am*57.2957795f>handIdMaxDeg)handIdMaxDeg=am*57.2957795f;
    float gate=controllerHandsIdGateDeg>0?controllerHandsIdGateDeg*.01745329252f:.00872664626f;
    // Wait for the gun to have actually turned. With no motion every bone
    // matches trivially at zero, which would rank them all equal. The anchor is
    // deliberately NOT advanced on a reject, so the angle accumulates until the
    // gun really has moved, however slowly.
    if(!(am>gate)){handIdBelowGate.fetch_add(1);return;}
    for(uint32_t i=0;i<n;i++) {
        bool bok=false;
        auto step=CameraMath::Multiply(AffineInverse(handIdPrevSkin[i],&bok),SkinAffine(m[i]));
        // The bind pose cancels in S(1)^-1 S(2), so this IS the bone's own
        // world-space relative motion, with nothing assumed about the model.
        double own=bok?RotationAngle(step)*57.2957795:0.0;
        double d=bok?std::fabs(own-am*57.2957795):180.0;
        handIdSum[i]+=d;
        handIdOwn[i]+=own;
        if(d>handIdWorst[i])handIdWorst[i]=d;
        handIdPrevSkin[i]=SkinAffine(m[i]);
    }
    handIdPrevMuzzle=handNativeMuzzle;
    ++handIdSamples;
    handIdSampleCount.store(handIdSamples);
    handIdProgressTick.store(GetTickCount64());
    if(handIdSamples>=40){handIdReported=true;ReportHandIdentification(n);}
}
std::atomic<uint64_t> handDraws{},handSkeletons{},handSkeletonMiss{};
std::atomic<uint32_t> handBoneCount{};
void WriteHandsStatus() {
    if(!DiagnosticOptions::hands)return;
    if(!controllerHands)return;
    // Change-only, so a quiet session does not bury the log.
    static int lastMode=-1,lastDrive=-1,lastCal=-1,lastArmed=-1;
    static uint32_t lastSamples=0xffffffffu;
    static uint64_t lastNoWeapon=0xffffffffull,lastDraws=0xffffffffull;
    static float lastTrim[3]={1e9f,1e9f,1e9f};
    uint32_t samples=handIdSampleCount.load();
    uint64_t noWeapon=handIdNoWeapon.load(),draws=handDraws.load();
    static uint64_t lastRaw=0xffffffffull,lastGest=0xffffffffull;
    bool changed=lastRaw!=handRawUsed.load() || lastGest!=handArmGestures.load()
        || lastMode!=controllerHandsMode || lastDrive!=controllerHandsDriveBone
        || lastCal!=int(handCalibrated) || lastArmed!=handCalibrateArmed.load()
        || lastSamples!=samples || lastNoWeapon!=noWeapon || lastDraws!=draws
        || lastTrim[0]!=handTrim[0] || lastTrim[1]!=handTrim[1] || lastTrim[2]!=handTrim[2];
    if(!changed)return;
    lastRaw=handRawUsed.load();lastGest=handArmGestures.load();
    lastMode=controllerHandsMode;lastDrive=controllerHandsDriveBone;
    lastCal=int(handCalibrated);lastArmed=handCalibrateArmed.load();
    lastSamples=samples;lastNoWeapon=noWeapon;lastDraws=draws;
    for(int j=0;j<3;j++)lastTrim[j]=handTrim[j];
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-camera.log","a") || !f)return;
    fprintf(f,"handsStatus mode=%d drive=%d calibrated=%d armed=%d bindBones=%u hold=%.1f trim=%g/%g/%g"
              " draws=%llu skeletons=%llu miss=%llu bones=%u"
              " idSamples=%u enters=%llu noWeapon=%llu unarmedDraws=%llu driveRejected=%llu belowGate=%llu maxDeg=%.2f"
              " rawUsed=%llu rawRejected=%llu rawFault=%u rawW15=%.4f rawRow0Len2=%.4f"
              " fallback=%llu gestures=%llu rot=%g/%g/%g avgFrames=%u pieces=%u skipMask=%u scale=%g shaderCalls=%u distinctShaders=%u weld=%d/%d apex=%g/%g/%gin hide=%d-%d/%u\n",
        controllerHandsMode,controllerHandsDriveBone,int(handCalibrated),handCalibrateArmed.load(),
        handBindCount,handCalibrateQuality,handTrim[0],handTrim[1],handTrim[2],
        draws,handSkeletons.load(),handSkeletonMiss.load(),handBoneCount.load(),
        samples,handIdEnters.load(),noWeapon,handUnarmedDraws.load(),
        handDriveRejected.load(),handIdBelowGate.load(),handIdMaxDeg,
        handRawUsed.load(),handRawRejected.load(),handRawFault.load(),handRawW15,handRawRow0,
        handFallbackUsed.load(),handArmGestures.load(),
        handTrimRot[0],handTrimRot[1],handTrimRot[2],handBindSamples,
        handPrimPieces.load(),controllerHandsSkipPrimMask,controllerHandsCollapseScale,
        handShaderCalls.load(),handShaderCount,
        controllerHandsWeldFrom,controllerHandsWeldTo,
        controllerHandsCollapseBackIn,controllerHandsCollapseSideIn,
        controllerHandsCollapseUpIn,
        controllerHandsHideFrom,controllerHandsHideTo,handHiddenSlots.load());
    fclose(f);
}
std::atomic<unsigned> interactionMethod{};
inline DirectionConfig::Source InteractionSource(){return DirectionConfig::Interaction::Primary(interactionMethod.load());}
inline bool BothHandsInteract(){return interactionMethod.load()==DirectionConfig::Interaction::Both;}
std::atomic<DirectionConfig::Source> movementDirection{DirectionConfig::Source::Mouse};
// SprintDirection: which way sprinting goes. Not set in the INI, or Walking, = as MovementDirection.
// Also set from VR Settings > Movement (transport 32).
std::atomic<unsigned> sprintMode{DirectionConfig::SprintWalking};
std::atomic<bool> sprintDirectionLog{};bool sprintDirectionReady{};
DirectionConfig::Source SprintSource(){const auto mode=sprintMode.load();return mode==DirectionConfig::SprintWalking?movementDirection.load():DirectionConfig::Source(mode-1);}
std::atomic<bool> nativeSprintActive{};
std::atomic<uint64_t> nativeSprintActiveTick{};
thread_local bool senseQueries{};
// Set on the game thread only while SecondaryWeapon's throw (0x75D560) runs;
// see ThrowAim.h for why the PlayerCamera matrix is what aims the grenade.
thread_local bool throwQueries{};
thread_local ThrowAim::Sample throwSample{};
std::atomic<DirectionConfig::Source> throwAim{DirectionConfig::Source::Controller};
std::atomic<unsigned> throwCount{};
// December 7 (Mark: "I prefer to leave the ones off that don't need to be on"): the per-throw and per-shot
// logs are off unless asked for. [VR] ThrowLog=1 / ProjectileLog=1 turn them on.
std::atomic<bool> throwLog{},projectileLog{};
// Landing marker (ThrowMarker, default on). throwPreview makes PlayerWorldHook
// answer exactly as during a throw, for a prediction made outside one.
thread_local bool throwPreview{};
// throwAimReady / throwMarkerReady: the hook and the launch setup it needs were
// accepted at startup (availability). ThrowAim and the marker are switched live
// from the VR settings menu (transport 24).
std::atomic<bool> throwAiming{},throwMarkerWanted{true},throwMarkerReady{},throwAimReady{};
// The marker shows only when it is available and wanted and the throw follows a
// hand or the head: with ThrowAim=Mouse the throw is the game's own.
bool MarkerOn(){return throwMarkerReady.load()&&throwMarkerWanted.load()&&throwAim.load()!=DirectionConfig::Source::Mouse;}
std::atomic<bool> handHudSetting{true}; // HandHud in [VR]; see Install
std::atomic<uint64_t> throwHeldMs{};
struct ThrowMarkerState {bool valid{},normalValid{};float point[3]{},normal[3]{};uint64_t tick{};};
std::mutex throwMarkerMutex;
ThrowMarkerState throwMarker;
std::atomic<unsigned> markerNotes{};
// Player projectiles (ProjectileAim.h, default on). While 0x763D90 builds the
// launch frame of a player shot, projectileShot records it and, when the
// barrel aim applies, projectileCamera is the camera PlayerWorldHook returns.
std::atomic<bool> projectileAim{true};
thread_local const float* projectileCamera{};
thread_local ProjectileAim::Shot* projectileShot{};
std::atomic<unsigned> projectileCount{};
thread_local void* gunFiring{};   // the PrimaryWeapon whose fire (0x752D10) is running
std::atomic<uint64_t> interactionQueries{},movementAxes{};
std::atomic<void*> walkAction{},strafeAction{};
std::atomic<unsigned> movementResponse{};
float lastMoveInput[2]{},lastMoveOutput[2]{},lastMoveHeading{};
float controllerMuzzleForward=.25f;
uint64_t removedFlareSprites{};
bool skyFix=true,f11Down{},f12Down{};
uint64_t skyCorrections{};
ScreenMode screenMode;
unsigned screenReasons{};
bool titleMenuActive{};
void RefreshScreenMode() {
    if(!base){screenReasons=0;titleMenuActive=false;return;}
    unsigned reasons=(interactionScreen?1u:0u)|(ScreenMode::Menu(base,titleMenuActive)?2u:0u)|(screenMode.Video()?4u:0u)|
        (ScreenMode::GameOver(base)?8u:0u)|(scopeScreen?16u:0u);
    if(reasons!=screenReasons) {
        screenReasons=reasons;
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
            fprintf(f,"automaticScreen reasons=%u requested=%d frame=%llu\n",reasons,requested,frameId.load());fclose(f);
        }
    }
}
Transport::Pose reference{},recenterPose{};
uint64_t referenceTick{};
std::atomic<bool> headCenteredTurning{},physicalRotation{},physicalWalking{};
unsigned standingEyeCm{};
bool walkStabilize{},walkSlideCredit{},snapPositionFollow{},walkRecovery{},walkPathFollow{};
bool independentTracking{};
IndependentTracking::Camera independentCamera;
std::atomic<bool> snapRealign{},alignThirdPerson{};
bool dialogueContinuity{};
std::atomic<bool> bodyDirectionArrow{};
RoomOrientation::Entry roomEntry;
RoomOrientation::Conversation shopView;
PhysicalFollow::State followBody; // stateMutex
HeadCenteredTurning::Pivot turnPivot;
bool levelRecenter=true;
bool yawOnlyCamera=false; // Local patch: drop game camera pitch/roll (head-bob tilt) from the VR base
CameraMath::Matrix RenderBase(const CameraMath::Matrix& game);
// Local patch: keep only heading (yaw) from the recenter pose so head pitch/roll
// at load or F9 does not tilt the world. Position (incl. height) is kept.
// Heading only: the same facing direction with pitch and roll removed.
Transport::Quaternion LevelHeading(Transport::Quaternion q) {
    auto f=CameraMath::Rotate(q,{0,0,-1});
    float yaw;
    if(std::hypot(f.x,f.z)<.001f){auto r=CameraMath::Rotate(q,{1,0,0});yaw=std::atan2(-r.z,r.x);}
    else yaw=std::atan2(-f.x,-f.z);
    return {0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)};
}
Transport::Pose LevelReference(Transport::Pose p) {
    if(!levelRecenter)return p;
    p.orientation=LevelHeading(p.orientation);
    return p;
}
// Local patch (level in-game menu): LevelMenu=1 levels the head pose the view is
// frozen at while the in-game menu (map/objectives/inventory) is open.
bool levelMenu=true;
LiveWorldScale liveWorldScale;
thread_local float handDrawScale=LiveWorldScale::Default;
// Local patch: optional per-frame camera trace for head-bob analysis.
// Buffered in memory (4 MB stdio buffer) so it rarely touches the disk.
std::mutex bobMutex;
std::atomic<bool> bobTrace{};FILE* bobFile{};uint32_t bobLines{};
// Extra interaction probes are off unless requested at startup.
std::atomic<bool> interactionDiagLog{};
bool devObservers{},ladderObserver{},takedownObserver{};
bool sleepFix=false; // [VR] SleepFix applied (see Install)
void BobTrace(double ms,const CameraMath::Matrix& g,const float out[3],const Transport::Tracking& t) {
    std::lock_guard lock(bobMutex);
    if(!bobTrace||bobLines>=36000)return;
    if(!bobFile) {
        if(fopen_s(&bobFile,"DeusExHRVR-bob.csv",bobLines?"a":"w") || !bobFile){LogState::error(15);bobTrace=false;bobFile=nullptr;return;}
        setvbuf(bobFile,nullptr,_IOFBF,4<<20);
        if(!bobLines)fprintf(bobFile,"ms,x,y,z,fx,fy,fz,outX,outY,outZ,lx,ly,headX,headY,headZ,headQx,headQy,headQz,headQw\n");
    }
    fprintf(bobFile,"%.3f,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%d,%d,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f,%.5f\n",
        ms,g.m[12],g.m[13],g.m[14],g.m[8],g.m[9],g.m[10],out[0],out[1],out[2],
        int(t.gamepad.leftX),int(t.gamepad.leftY),t.head.position.x,t.head.position.y,t.head.position.z,
        t.head.orientation.x,t.head.orientation.y,t.head.orientation.z,t.head.orientation.w);
    LogState::note(15,++bobLines>=36000);
    if(bobLines>=36000){fclose(bobFile);bobFile=nullptr;}
}
// Local patch: time-average filter, used by YawSwing below for the walk
// animation's heading swing (heading is fed in as component 0).
// A(t) = time-average of the input over the last W ms. For steady motion,
// A(now) + (A(now)-A(now-W))/2 equals the current value exactly, while a
// periodic swing whose period divides W averages out. When the difference from
// the raw input exceeds the limit the model has broken down (start, stop, a
// turn): the correction is dropped and averaging restarts, rather than being
// clipped to the limit and held there by history that no longer applies.
struct BobSample {double t;float p[3];};
struct BobFilter {
    int windowMs[2]{700,333};      // [horizontal, vertical]
    float limit[2]{6.f,5.f};       // max deviation from raw camera, game units
    bool enabled{};
    float rate[2]{60.f,300.f};     // [horizontal, vertical] max change of the correction per second
    float dev[3]{};double lastT{};double verticalFrom{-1e18},horizontalFrom{-1e18};
    std::array<BobSample,1024> ring{};size_t head{},size{};
    void Reset(){size=0;dev[0]=dev[1]=dev[2]=0;}
    const BobSample& At(size_t back) const {return ring[(head+ring.size()-1-back)%ring.size()];}
    // Mean of component c over [t0,t1], linearly interpolating between samples.
    bool Average(double t0,double t1,int c,double& out) const {
        if(size<2 || At(0).t<t1-0.5 )return false;
        double sum=0,covered=0;
        for(size_t i=0;i+1<size;i++) {
            const auto& n=At(i);const auto& o=At(i+1); // newer, older
            if(n.t<=t0)break;
            double a=std::max(o.t,t0),b=std::min(n.t,t1);
            if(b<=a)continue;
            double span=n.t-o.t;
            auto val=[&](double t){return span>0?o.p[c]+(n.p[c]-o.p[c])*(t-o.t)/span:double(n.p[c]);};
            sum+=(val(a)+val(b))*.5*(b-a);covered+=b-a;
        }
        if(covered<(t1-t0)-1.)return false; // not enough history yet
        out=sum/covered;return true;
    }
    void Apply(float p[3],double now) {
        if(!enabled)return;
        if(size) {
            const auto& last=At(0);
            float jump=std::abs(p[0]-last.p[0])+std::abs(p[1]-last.p[1])+std::abs(p[2]-last.p[2]);
            if(jump>600 || now<last.t || now-last.t>500)Reset(); // load, teleport, pause
        }
        ring[head]={now,{p[0],p[1],p[2]}};head=(head+1)%ring.size();size=std::min(size+1,ring.size());
        float out[3]{p[0],p[1],p[2]};
        for(int c=0;c<3;c++) {
            int axis=c<2?0:1;double W=windowMs[axis];
            if(W<=0)continue;
            double a1,a0;
            if(c==2 && now-2*W<verticalFrom)continue;
            if(c<2 && now-2*W<horizontalFrom)continue;
            if(!Average(now-W,now,c,a1) || !Average(now-2*W,now-W,c,a0))continue;
            out[c]=float(a1+(a1-a0)/2);
        }
        // A deviation bigger than the limit means the average no longer
        // describes the input: drop the correction and restart averaging.
        float dx=out[0]-p[0],dy=out[1]-p[1],h=std::hypot(dx,dy);
        if(h>limit[0]){horizontalFrom=now;dx=dy=0;}
        float dz=out[2]-p[2];
        if(std::abs(dz)>limit[1]) {
            // Bigger than any bounce: a real height change (crouch, jump, landing).
            // Follow it now and restart vertical averaging from here.
            verticalFrom=now;dz=0;
        }
        // Rate-limit the correction so start/stop/crouch never pop in one frame.
        double dt=size>1?std::clamp((now-lastT)/1000.,0.,0.1):0.;lastT=now;
        float target[3]{dx,dy,dz};
        for(int c=0;c<3;c++){float step=float(rate[c<2?0:1]*dt);dev[c]+=std::clamp(target[c]-dev[c],-step,step);}
        p[0]+=dev[0];p[1]+=dev[1];p[2]+=dev[2];
    }
};
// Local patch: hold the eye height instead of following the game camera's
// vertical motion.
//
// Measured against the player entity's own origin (9000 frames of walking,
// crouch-walking and sprinting): the camera's X/Y equal the entity's to 0.2
// units, so this game has no lateral bob. Its height above the entity is a
// *stance* height, not a smooth signal - the game raises it ~15 units while
// crouch-walking and lowers it ~25 while sprinting, then steps back when you
// stop, which reads as a bounce. An averaging filter can smooth such a step but
// can never cancel a sustained offset.
//
// So hold the height and follow only real stance changes. Crouched and standing
// differ by ~300 units, while gait offsets are 15-25 and walking bob is about 2,
// so a trigger of 60 separates them cleanly. A real change is followed at the
// game's own speed: its crouch and stand move the camera at about 1000 units/s
// (measured over the middle 80% of the transition on the supported build).
struct StanceHold {
    bool enabled{};
    float trigger=60.f;
    static constexpr float rate=1000.f;
    float held{};bool have{},following{};
    double lastT{};
    struct Sample {double t;float v;};
    std::array<Sample,128> ring{};size_t head{},size{};
    void Reset(){have=false;following=false;size=0;}
    // True once the camera has been within band for at least 100 ms.
    bool Settled(double now,float band) const {
        if(size<4)return false;
        float lo=1e30f,hi=-1e30f;double oldest=now;
        for(size_t i=0;i<size;i++) {
            const auto& s=ring[(head+ring.size()-1-i)%ring.size()];
            if(now-s.t>120)break;
            lo=std::min(lo,s.v);hi=std::max(hi,s.v);oldest=s.t;
        }
        return now-oldest>=100 && hi-lo<band;
    }
    float Apply(float eye,double now) {
        if(!std::isfinite(eye))return eye;
        if(!have || now<lastT || now-lastT>500) { // first frame, load, teleport, pause
            held=eye;have=true;following=false;lastT=now;
            head=0;size=1;ring[0]={now,eye};
            return held;
        }
        double dt=std::clamp((now-lastT)/1000.,0.,0.1);lastT=now;
        ring[head]={now,eye};head=(head+1)%ring.size();size=std::min(size+1,ring.size());
        if(!following && std::abs(eye-held)>trigger)following=true;
        if(following) {
            float step=float(rate*dt);
            held+=std::clamp(eye-held,-step,step);
            if(std::abs(eye-held)<5.f && Settled(now,5.f)){held=eye;following=false;}
        }
        return held;
    }
} stanceHold;
// Hold the camera's horizontal position on the player's own path.
//
// Measured while running (two 46 s runs at 5.2 m/s): the game sways the camera
// sideways relative to the player entity at the stride (667 ms) and step
// (333 ms) rates, about 1 cm peak to peak, while the entity itself travels
// straight. Standing, the camera sits exactly on the entity origin; running
// leans it about 3 cm forward. So place the camera at the entity origin plus
// its offset averaged over one stride: that offset barely changes while
// moving, so the average removes the sway without lag. Running and sprinting
// offsets stay under 7 cm; anything past the limit (camera cuts, cover,
// takedowns) passes through, and the correction eases out rather than popping.
struct SwayHold {
    int windowMs{};                      // [VR] SideSwayHoldMs; 0 = off
    static constexpr float limit=45.f;   // game units (15 cm)
    static constexpr float rate=150.f;   // how fast the correction eases out, units/s
    // Never more than 4 cm from the game's camera, so deliberate camera moves
    // (cover, pull-backs) can't lag behind. Running corrections stay under it:
    // 99th percentile 3.4 cm; the cap binds on 0.2% of running frames.
    static constexpr float cap=12.f;
    struct Sample {double t;float x,y;};
    std::array<Sample,512> ring{};size_t head{},size{};
    double sumX{},sumY{},lastT{};float cx{},cy{},lastX{},lastY{};bool have{};
    void Clear(){size=0;sumX=sumY=0;}
    void Reset(){Clear();cx=cy=0;have=false;}
    const Sample& Oldest() const {return ring[(head+ring.size()-size)%ring.size()];}
    void Apply(float& camX,float& camY,float entX,float entY,double now) {
        float dx=camX-entX,dy=camY-entY;
        bool jump=!have || now<lastT || now-lastT>500 || std::hypot(dx-lastX,dy-lastY)>300; // load, teleport, pause
        double dt=have?std::clamp((now-lastT)/1000.,0.,0.1):0.;
        if(jump)Clear();
        float tx=0,ty=0;
        bool inside=std::hypot(dx,dy)<=limit;
        if(inside) {
            if(size==ring.size()){sumX-=Oldest().x;sumY-=Oldest().y;size--;}
            ring[head]={now,dx,dy};head=(head+1)%ring.size();size++;sumX+=dx;sumY+=dy;
            while(size>1 && now-Oldest().t>windowMs){sumX-=Oldest().x;sumY-=Oldest().y;size--;}
            tx=float(sumX/double(size))-dx;ty=float(sumY/double(size))-dy;
        } else Clear();
        // Follow the target while holding; ease toward it when it would jump.
        float step=float(rate*dt),ex=tx-cx,ey=ty-cy,d=std::hypot(ex,ey);
        if(inside && d<=step*4){cx=tx;cy=ty;}
        else if(d>step && d>0){cx+=ex/d*step;cy+=ey/d*step;}
        else {cx=tx;cy=ty;}
        if(float m=std::hypot(cx,cy);m>cap){cx*=cap/m;cy*=cap/m;}
        camX+=cx;camY+=cy;
        lastT=now;lastX=dx;lastY=dy;have=true;
    }
} swayHold;
// Heading (yaw) swing filter: two cascaded stages; snap turns and other jumps
// (> 3 deg in one frame) are tracked as an offset so they pass through instantly.
struct YawSwing {
    BobFilter a,b;double offset{},last{},unwrapped{};bool have{};
    YawSwing(){a.windowMs[1]=b.windowMs[1]=0;a.limit[0]=b.limit[0]=1.5f;a.rate[0]=b.rate[0]=10.f;}
    void Reset(){a.Reset();b.Reset();have=false;offset=last=unwrapped=0;}
    double Apply(double yaw,double ms) {
        if(!a.enabled && !b.enabled)return yaw;
        if(have){double d=std::remainder(yaw-last,360.);unwrapped+=d;if(std::abs(d)>3)offset+=d;}
        else {unwrapped=offset=yaw;}
        last=yaw;have=true;
        double in=unwrapped-offset; // swing and slow turning only
        if(std::abs(in)>720){offset=unwrapped;in=0;a.Reset();b.Reset();}
        float p[3]{float(in),0,0};
        a.Apply(p,ms);b.Apply(p,ms);
        return p[0]+offset;
    }
} yawSwing;
double PreciseMs() {
    static LARGE_INTEGER frequency{};
    if(!frequency.QuadPart)QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now{};QueryPerformanceCounter(&now);
    return double(now.QuadPart)*1000./double(frequency.QuadPart);
}
CameraMath::Matrix RenderBase(const CameraMath::Matrix& game) {
    // HorizontalDirection keeps only heading and position in PlayerCamera's
    // right/down/forward Z-up basis; the headset supplies all pitch and roll.
    if(yawOnlyCamera)return CameraMath::HorizontalDirection(game,game);
    return lockVerticalCamera?CameraMath::WithoutLookPitch(game):game;
}
struct Snapshot {
    float heightOffset{};
    float bodyHeightOffset{};
    uint64_t timingSequence{};
    uint64_t slowSequence{};
    float scale=LiveWorldScale::Default;
    CameraMath::Matrix originalWorld,world,view,manager;
    CameraMath::Matrix controllerBase; // Same post-comfort-filter base used for headset and weapon targets.
#if defined(_M_IX86)
    BodyView::V bodyPlayer{};
    double bodySeconds{};
#endif
    Transport::Tracking tracking{};
    Transport::Tracking presentationTracking{};
    // Only the menu and its pointer use the opening head. The world and both eyes stay live.
    Transport::Pose menuAnchor{};
    bool menuAnchored{};
    uint32_t deviceTag{};
    uint32_t readerTag{};
    uint64_t deviceFrame{};
    bool boardDepth{},panelDepth{};
    unsigned deviceScene{};
    bool handsBusy{},handsQueued{}; // builder flags for this scene, under stateMutex
    bool handsRequested{};
    unsigned handSource{}; // DeviceStatus::Source, retained for the render worker
    bool hideDeviceBorder{};
    bool immersiveScoped{};
    uintptr_t managerAddress{};
    void* playerInstance{};
    uint32_t inputIndex=~0u;
    bool active{};
    bool nativeHeading{};
    uint32_t facingArrow{};
    bool coverTargetValid{};float coverTarget[3]{};
    bool handPointerValid[2]{};float handPointer[2][3]{}; // [0] right, [1] left
    CameraMath::Matrix tiltedWorld; // world before LevelFrozenView, still accepted by CreateHook
    bool leveled{};
    // Lens scope probe mode 2 (ScopeLens.h): the gun's scope as a third eye, for the
    // probe's extra replay only. Valid while a scoped gun is held outside the scope.
    Transport::Eye scopeEye{};bool scopeValid{};
    uintptr_t scopeBeamOwner{}; // identity only, never dereferenced
    // Step 2c: the held gun's eyepiece (radius 0 = not known) and the angle the scope
    // picture covers (ScopeLens::CoverDegrees; scopeLensDegrees without an eyepiece).
    ScopeLens::Window scopeWindow{};float scopeDegrees{};
    // Step 4: how far from the scope's axis the lens rim reaches in the scope's own picture
    // (tangent, after magnification) with the eye on the axis: the markings' size.
    float scopeMarkTan{};
};
Snapshot current;
#if defined(_M_IX86)
namespace DeviceHands {
// The renderer owns the palette until its builder frame has been consumed.
// The queue alone retains the GPU resources for deferred draws.
struct PoseKey {
    uint64_t frame{},tracking{};
    unsigned tag{},mode{};
    float scale{};
    void *owner{},*actor{},*instance{},*nativeSkin{},*extra{},*table{};
    uint32_t model{},bones{};
    unsigned groups{},materials[25]{};
    bool operator==(const PoseKey&)const=default;
};
struct Prepared {
    PoseKey key{};
    unsigned char* data{};
    std::weak_ptr<BodyView::Packet> body;
    bool playerQueued{};
};
}
#endif
// During an interaction current.active stays false. The last first-person
// base remains in current, separate from the game's moving device camera.
struct DeviceRender {
#if defined(_M_IX86)
    DeviceHands::Prepared pose;
#endif
    CameraMath::Matrix native{};
    void* weaponInstance{};
    bool hideBorder{};
    bool hands{};
    bool selective{true};
    bool boardDepth{},panelDepth{};
    bool hideOutgoing{};
    void* shopConversation{};
    bool centerShop{};
    uint64_t shopStart{};
    unsigned shopDistance{ShopSettings::defaultInches};
    unsigned sceneCount{};
    unsigned pairs{},incomplete{};
};
DeviceRender deviceRender; // stateMutex
// A shop may open its movie a few updates after the device camera starts.
// Keep only the identity of a conversation already held at the player's eyes.
void* tradeOrigin{};
bool tradeAttempted{};
std::atomic<unsigned> shopRecenterRequest{};
std::atomic<bool> deviceHooksReady{};
// Local patch (level in-game menu): the game stops updating its camera while the
// GameMenu screen is open, so the VR view freezes at the last head pose. These are
// the inputs of the last tracked update, used to rebuild that pose level.
std::atomic<bool> gameMenuOpen{};
// The movie closes before the first resumed player update. Keep the render
// override for that last paused scene, independently of input and blur.
std::atomic<bool> menuLivePending{};
std::atomic<void*> menuOwner{};
std::atomic<bool> menuNoBlur{};
std::atomic<unsigned> menuBlurSkipped{},menuLiveFrames{},pauseGeneration{};
std::atomic<bool> hideMenuBorder{};
std::atomic<unsigned> menuBorderDraws[2]{};
MenuBorder::ColorMask menuBorderMask;
CameraMath::Matrix lastRenderBase,lastManagerRaw,lastOldView;
uint32_t menuUpdates{};
// Frames presented since the last tracked camera update. The game also stops its
// camera on loading/briefing screens; after frozenLevelFrames the view is leveled
// there too. The in-game menu, whose opening is hooked, is leveled at once.
bool updatedSincePresent{};uint32_t presentsWithoutUpdate{};
constexpr uint32_t frozenLevelFrames=10;
// Local patch (reader buttons): the e-reader and news reader are Scaleform screens
// shown over live gameplay. While one is open, [ScreenButtons] applies; the camera
// and snap turn are unchanged.
std::atomic<bool> readerOpen{};
// Local patch (weapon wheel): the wheel pauses the game with the camera stopped.
// While it is open the frozen view is left alone and the gameplay button layout is
// kept, so the button being held to show the wheel keeps working.
std::atomic<bool> wheelOpen{};
// QuickSelector closes before the next camera update. Keep its visual override
// separate from wheelOpen (input), through submission of the last paused scene.
std::atomic<bool> wheelHandsPending{};
std::atomic<bool> wheelHeadPending{};
std::atomic<bool> wheelSceneSync{true};
std::atomic<unsigned> wheelHandPoses{},wheelGunHidden{},wheelSamples{};
std::atomic<unsigned> wheelSceneFrames{},wheelMixedPoses{},wheelMissingEye{};
thread_local bool wheelHandDrawing{};
struct WheelSample {
    unsigned generation{};
    Transport::TrackingReader reader;
    Transport::Tracking grips{};
    Snapshot camera{};
    CameraMath::Matrix priorWorld{};
    bool havePrior{};
    uint64_t frame=UINT64_MAX;
    double seconds{};
};
WheelSample wheelSample; // stateMutex, never published as a camera or weapon pose
// controllerRaw is the muzzle BEFORE fubar's per-weapon grip offset is applied.
// muzzle carries that offset, which is right for the gun and wrong for the
// hand: the offset is a property of the weapon, not of where Mark's hand is.
struct WeaponPose {void* weapon{};void* instance{};CameraMath::Matrix muzzle;uint64_t tick{};bool active{};void* owner{};CameraMath::Matrix controllerRaw;bool nativeRequested{},nativeValid{},nativeCover{};CameraMath::Matrix gripTarget{},mirrorTarget{},nativeSkin{},delta{};uint64_t equippedTick{};uint32_t buttons{};Transport::Gamepad diagnosticPad{};float scale=LiveWorldScale::Default;void* holder{};};
WeaponPose weaponPose;
// The pose the hands use when no weapon pose exists this frame (ControllerHandsUnarmed).
// Read only by the hand drawing (ActorDrawHook, TryModelHand); the gun, its shots and
// its aim never see it. weapon and instance are null; owner is the player entity.
WeaponPose unarmedHandPose;
void* diagnosticWeapon{};void* diagnosticInstance{};uint64_t diagnosticEquippedTick{};
std::atomic<uint64_t> controllerDraws{},controllerMuzzles{};
std::atomic<uint64_t> controllerAimQueries{},controllerHiddenArms{},coverPointingQueries{};
std::atomic<uint64_t> controllerAttachments{},controllerBounds{};
thread_local bool nativeWeaponQuery{};
struct AttachmentTrace {uintptr_t caller{};int bone{};bool owner{};uint64_t queries{},corrected{};};
std::array<AttachmentTrace,96> attachmentTrace{};
std::mutex attachmentTraceMutex;
thread_local bool controllerDrawing{};
thread_local CameraMath::Matrix controllerDelta;
thread_local WeaponPose motionDrawPose;
SceneCache<Snapshot> scenes;
Transport::RenderInfo pairInfo{};
bool menuPairAnchored{}; // diagnostic alongside pairInfo, cleared on Present
uint64_t taggedScenes{},stereoCalls{};
uint64_t hudDraws{},hudMatrices{};
thread_local bool insideUpdate{};
thread_local Snapshot drawing;
thread_local unsigned drawnEyes{};
thread_local Snapshot lastWorld;
thread_local Snapshot uiSnapshot;
thread_local bool uiDeviceBoard{};
thread_local bool uiDeviceNotice{};
thread_local bool uiDeviceCode{};
thread_local bool uiDrawing{};
// Hand HUD (HandHud setting; was the quiet marker). 0 = the draw in progress
// is ordinary HUD; 1 health, 2 energy, 3 ammo = a parked element that
// HudIsolationCheck recognised and translated back to its home position.
thread_local int uiHandTag{};
// The owned draw's own origin (X, Y, depth translation) when it could be read
// before the draw; used to lay each piece on the wrist at its own height.
thread_local float uiHandOrigin[3]{};
thread_local bool uiHandOriginValid{};
// The owned draw's home shift in layout X (parked elements) and its region's
// layout-X-to-depth ratio, for the band's flat layout (November 13).
thread_local float uiHandShift{}, uiHandRatio{};
// Each band's size on the normal HUD per layout unit, smoothed over its
// pieces so all pieces of a band share one scale. Render thread only.
float bandPerUnit[6][2]{};bool bandPerUnitSet[6]{};
namespace HandHud {
// Where each group's middle sits in the UI clip rectangle. Taken from the
// positions of its draws in the November 12 desktop preview log; the VR layout
// is assumed to match and has not been measured.
constexpr float leftCentreX=-.936f,leftCentreY=.930f;   // health and energy, one block
constexpr float rightCentreX=.930f,rightCentreY=-.892f; // ammo
// Size relative to the HUD plane (1 = the plane's 3.2 m x 1.8 m at 2 m), and
// where the block sits relative to the grip, in head space (right, up,
// forward, metres). First guesses, to be adjusted from what Mark sees.
constexpr float scale=.30f;
// Radar centre estimated from the normal HUD layout; size/placement need VR review.
constexpr float radarCentreX=-.86f,radarCentreY=-.80f,radarScale=.24f;
constexpr Transport::Vector radarOffset{0,.19f,0};
constexpr Transport::Vector leftOffset{0,.065f,0},rightOffset{.045f,.04f,0};
// Wrist layout. Radius: forearm axis to the display surface. Along: from the
// grip (palm centre) toward the elbow. First estimates for Mark to judge.
constexpr float wristRadius=.04f;
constexpr float wristScale=.36f,wristAlong=.08f;
constexpr float radarWristScale=.30f,radarWristAlong=.14f;
}
bool effectsCapture{};
EngineShaderTrace shaderTrace;
struct EffectTrace {
    uintptr_t primitive{},material{};
    uint32_t flags{},eye{},active{},stereo{},overrideStereo{};
    float params[8]{};
    CameraMath::Matrix projection,view,world;
};
std::array<EffectTrace,2048> effectTrace{};
size_t effectCount{};
void SaveEffects(uint64_t frame) {
    std::error_code ec;std::filesystem::create_directory("DeusExHRVR-captures",ec);if(ec)return;
    char name[180];sprintf_s(name,"DeusExHRVR-captures/effects-%lu-%llu.csv",GetCurrentProcessId(),frame);
    std::ofstream out(name);out<<"primitive,material,flags,eye,active,stereo,overrideStereo";
    for(int i=0;i<8;i++)out<<",param"<<i;
    for(const char* name:{"projection","view","world"})for(int i=0;i<16;i++)out<<','<<name<<i;out<<'\n';
    for(size_t i=0;i<effectCount;i++) {
        const auto& t=effectTrace[i];out<<t.primitive<<','<<t.material<<','<<t.flags<<','<<t.eye<<','<<t.active<<','<<t.stereo<<','<<t.overrideStereo;
        for(float v:t.params)out<<','<<v;
        for(const auto* m:{&t.projection,&t.view,&t.world})for(float v:m->m)out<<','<<v;out<<'\n';
    }
}
struct SceneTrace {
    uint64_t frame{},tick{},pose{};
    uintptr_t scene{};
    uint32_t event{},reason{},cached{};
    float fov{},nearZ{},farZ{};
    CameraMath::Matrix viewport,original,tracked;
};
std::array<SceneTrace,32768> sceneTrace{};
size_t traceNext{},traceCount{};
void Trace(SceneTrace t){sceneTrace[traceNext]=t;traceNext=(traceNext+1)%sceneTrace.size();traceCount=std::min(traceCount+1,sceneTrace.size());}
void SaveTrace(uint64_t frame) {
    std::error_code ec;std::filesystem::create_directory("DeusExHRVR-captures",ec);if(ec)return;
    char name[180];sprintf_s(name,"DeusExHRVR-captures/camera-history-%lu-%llu.csv",GetCurrentProcessId(),frame);
    std::ofstream out(name);out<<"frame,tick,pose,scene,event,reason,cached,fov,near,far";
    for(const char* name:{"viewport","original","tracked"})for(int i=0;i<16;i++)out<<','<<name<<i;out<<'\n';
    for(size_t i=0;i<traceCount;i++) {
        const auto& t=sceneTrace[(traceNext+sceneTrace.size()-traceCount+i)%sceneTrace.size()];
        out<<t.frame<<','<<t.tick<<','<<t.pose<<','<<t.scene<<','<<t.event<<','<<t.reason<<','<<t.cached<<','<<t.fov<<','<<t.nearZ<<','<<t.farZ;
        for(const auto* m:{&t.viewport,&t.original,&t.tracked})for(float v:m->m)out<<','<<v;out<<'\n';
    }
}
using Update = void(__thiscall*)(void*);
using CreateScene = void*(__thiscall*)(void*,void*,void*,void*,void*,void*,uint32_t);
using Getter = void*(__thiscall*)(void*);
using Draw = void(__thiscall*)(void*,uint32_t,void*);
using Stereo = void(__cdecl*)(float*,bool,float,float);
using Primitive = void(__thiscall*)(void*,void*,bool,uint32_t);
Update originalUpdate{};
CreateScene originalCreate{};
Getter originalWorld{},originalView{},originalManager{};
Draw originalDraw{};Stereo originalStereo{};
Primitive originalPrimitive{};Update originalMatrices{};
Update originalUniforms{};
Update originalRenderState{};
// Lens scope probe (ScopeLensProbe.h; [VR] ScopeLensProbe=1, default 0, DEV only).
// 0x521a90 replays one recorded scene; the eye loop calls it for the left eye
// (returning to 0x53a4ad) and again for the right. Hooked only when the probe is on.
using Replay = void(__thiscall*)(void*,void*,uint32_t);
Replay originalReplay{};
bool scopeLensProbe{},scopeLensProbeLog{},scopeLensProbeImages{};
int scopeLensProbeMode{}; // 1 while the immersive scope is up, 2 the gun's view while a scoped gun is held unscoped
constexpr float scopeLensDegrees=20; // mode 2: assumed angle the lens covers from the eye
thread_local bool scopeLensPass{}; // inside the probe's extra replay: not an eye
thread_local bool scopeLensGun{};  // and drawn from the gun's scope (mode 2)
// Lens scope step 2b ([VR] ScopeLens=1, default 0; ScopeLensDraw.h). While a scoped gun is
// raised to the eye (the immersive scope's gesture), the game's scope is not entered:
// the extra replay draws the gun's view and it is shown as a round lens in both eyes.
bool scopeLensOn{};
// Scope style (December 7, plan step 6): with ScopeLens=1 (the lens available), [VR]
// ScopeStyle=Lens (default) or FullView picks the lens or the full-view immersive scope; also
// VR Settings > View & HUD > Camera & scope > Scope (transport 40). ScopeLens=0 stays the
// off switch: no lens hooks, full view only.
std::atomic<bool> scopeLensStyle{true};
inline bool LensStyle(){return scopeLensOn&&scopeLensStyle.load();}
std::atomic<bool> scopeBeamArmed{};
bool scopeLensHideLaserBeam{true}; // UpdateHook, sampled on entering either VR scope style
ScopeLaserBeam::Tracker scopeBeamTracker;
// Step 2c ([VR] ScopeLensEyepiece=1, default 1): for a gun whose eyepiece was measured
// (ScopeLens::FindEyepiece), the lens is the eyepiece's glass, enlarged up to
// ScopeLensEnlarge times (default 2.5; 1 = true size) as it comes close to the eye.
// Log: DeusExHRVR-scope-lens.log ([VR] ScopeLensLog=1, default 1; 0 = off).
bool scopeLensEyepiece{true},scopeLensLog{true};
float scopeLensEnlarge{2.5f};
// Placement data ([VR] ScopeLensPlacement=1, default 1; 0 = the muzzle-marker offsets of
// the eyepiece table): while the held scoped gun is drawn, SkeletonHook reads where the
// drawn gun's own skin matrix puts the eyepiece glass, relative to the muzzle the gun was
// drawn from. The camera thread then uses that offset instead of the table's.
bool scopeLensPlacement{true};
// parts/each/size: for the log only, the same glass point placed by each of the drawn gun's
// first 8 parts (bones), and each part matrix's first row length (1 = drawn at true size).
// Steadying ([VR] ScopeLensSteady=1, default 1; 0 = off): the lens picture's direction is
// filtered against hand shake (ScopeLens::Steady). Camera update thread only.
std::atomic<bool> scopeLensSteady{true};bool scopeLensSteadyIni{true};
ScopeLens::Steady scopeSteady;
// December 7 (Mark: "aim stabilization could use a user setting. I find it a little shaky
// still"): [VR] ScopeLensSteadyStrength, percent 0-400, default 200. 100 is the steadying
// accepted on December 6 (1.5 Hz when still); 200 halves that (twice as steady, a little more
// lag on slow movement); fast swings still follow (the speed term is unchanged). 0 = off.
// [VR] ScopeLensSteadyShots=1 (default; 0 = off): with ScopeLensNoSpread, shots fired while the
// lens shows follow the steadied picture (the crosshair), not the gun's unsteadied line.
std::atomic<float> scopeLensSteadyStrength{2};bool scopeLensSteadyShots{true}; // also set from the VR settings menu
// The scope's rotation (PlayerCamera rows) unsteadied and steadied at the last camera update:
// a shot's direction is carried from the first to the second. Under shotAimMutex.
float shotSteadyRaw[9]{},shotSteadyHeld[9]{};uint64_t shotSteadyTick{};
struct ScopeGlassCapture {void* instance{};uint32_t key{};float offset[3]{};uint64_t tick{};bool valid{};uint32_t parts{};float each[8][3]{};float size[8]{};};
std::mutex scopeGlassMutex;ScopeGlassCapture scopeGlass;
std::atomic<uint32_t> scopeLensDrawn{}; // lens frames drawn at Present, for the log
// Rocket launcher lens (December 7; Mark: the floating lens was better, and the launcher has no
// eyepiece). [VR] ScopeLensScreen=1 (default): its lens floats on the scope's axis like the round
// one, but is a rectangle the shape of the game's targeting frame, ScopeLensScreenDegrees wide
// (default 30, 10-60), with the frame fitted to its edges. 0 = the round floating lens.
bool scopeLensScreen{true};float scopeLensScreenDegrees{30};
// The game's type-10 targeting frame: 0.349 of the HUD's half width across and 0.306 of its half
// height up (lens picture, December 6 ~10:08 PM run), on a 16:9 HUD. rocketFrameRatio: its
// height over its width.
constexpr float rocketFrameX=.349f,rocketFrameY=.306f,rocketFrameRatio=rocketFrameY/(rocketFrameX*16.f/9.f);
// Shots fired while the lens shows go straight along the scope's line ([VR] ScopeLensNoSpread=1,
// default; 0 keeps the game's random spread). The lens never enters the game's own scope, so the
// game keeps its unscoped spread (up to 11.6 degrees in the December 7 shot log; Mark: "Yes,
// remove it").
bool scopeLensNoSpread{true};
// Scope shadow ([VR] ScopeLensShadow, percent 0-100, default 0; December 7, Mark: "Let's do the
// scope shadow setting"): 100 = an eye off the scope's line sees the dark housing as in a real
// scope (the lens as accepted before); 0 = the lens always shows the picture as if the eye were on
// the scope's line (ScopeLens::Map). Only the eyepiece lens; the floating ones have no shadow.
std::atomic<float> scopeLensShadow{0}; // also set from the VR settings menu
// Lens log extras for the later steps (ScopeLensLog), December 6: each eye's distance from the
// eyepiece and how far it is off the scope's line (step 3: which eye is behind the lens, how
// closely; dominant eye), the game's near clipping plane (the scope clipping at the face), the
// time between frames and the lens's extra view's own CPU time (the lens resolution setting).
std::atomic<float> scopeSceneNear{NAN};
std::atomic<uint64_t> scopeFrameTicks{},scopeFrames{},scopeReplayTicks{},scopeReplays{};
float scopeEyeOff[2]{NAN,NAN},scopeEyeDist[2]{NAN,NAN}; // game thread, set before LogScopeLens
double ScopeTicksToMs(uint64_t ticks,uint64_t count) {
    static LARGE_INTEGER f{};if(!f.QuadPart)QueryPerformanceFrequency(&f);
    return count&&f.QuadPart?double(ticks)*1000.0/double(f.QuadPart)/double(count):NAN;
}
struct LensFrame {Transport::Eye eyes[2]{},scope{};ScopeLens::Window window{};float degrees{};bool ready{};};
LensFrame lensPending; // render thread: the eyes of the scene the extra replay drew
std::mutex lensMutex;LensFrame lensFrame; // kept picture's eyes, until the next Present
ScopeLensDraw lensDraw;
// Step 2c log (camera update thread only): a line when the lens appears or goes, and every
// half second while it shows; at most 400 lines a launch.
void LogScopeLens(bool shown,uint32_t key,const ScopeLens::Eyepiece* e,float distance,Transport::Vector rel,float enlarge,float radius,float degrees,float worldScale,const char* source="table",const float* offset=nullptr,const ScopeGlassCapture* parts=nullptr,float steadied=NAN){
    static bool was{};static uint64_t last{};static unsigned lines{};static uint32_t drawnBefore{};
    const uint64_t now=GetTickCount64();
    if(!shown&&!was)return;
    if(shown&&was&&now<last+500)return;
    if(lines>=400)return;
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-scope-lens.log",lines?"a":"w")||!f)return;
    if(!lines)fprintf(f,"# lens scope step 2c (ScopeLensLog=0 turns this off). key: the held gun's number (weapon+0x58). eyepiece: the measured eyepiece used, or none (the lens floats on the scope's axis as before). distance: middle of the eyes to the eyepiece; offAxis: the eyepiece's centre from the line along the scope through the eyes; radius: the lens after enlarging; view: angle the scope picture covers; drawn: lens frames drawn at Present since the last line; place: drawn = the drawn gun's placement data (ScopeLensPlacement), table = the measured muzzle-marker offset; offset: the glass from the muzzle (side, along, up; game units); steady: how far the steadied picture points from the gun at that moment (ScopeLensSteady; off = steadying off). eye0/eye1: each eye's distance to the eyepiece and how far the eyepiece's centre is off the scope's line through that eye (eye 0 is the game's first eye); near: the game's near clipping plane; frame: average time between frames since the previous line (on a 'shown' line: while the lens was down); lensView: CPU time of the lens's extra view per frame. A 'parts' line follows each 'shown' line: the eyepiece table's offset and bone, then the same glass point as each of the drawn gun's parts (bones 0-7) would place it, with that part's drawn size (1 = true size)\n");
    const uint32_t drawn=scopeLensDrawn.load();
    const float zero[3]{};const float* o=offset?offset:zero;
    if(shown)fprintf(f,"%llu lens %s key=%08x eyepiece=%s place=%s offset=%.1f,%.1f,%.1f distance=%.1fcm offAxis=%.1fcm enlarge=%.2f radius=%.1fmm view=%.1fdeg magnification=%g scale=%g drawn=%u",
        now,was?"showing":"shown",key,e?e->name:"none",e?source:"none",o[0],o[1],o[2],distance*100,std::sqrt(rel.x*rel.x+rel.y*rel.y)*100,enlarge,radius*1000,degrees,scopeMagnification.load(),worldScale,drawn-drawnBefore);
    const uint64_t frameTicks=scopeFrameTicks.exchange(0),frames=scopeFrames.exchange(0),replayTicks=scopeReplayTicks.exchange(0),replays=scopeReplays.exchange(0);
    const float nearPlane=scopeSceneNear.load();
    if(shown)fprintf(f," eye0 off=%.1fcm dist=%.1fcm eye1 off=%.1fcm dist=%.1fcm near=%.1fcm frame=%.2fms lensView=%.2fms",
        scopeEyeOff[0]*100,scopeEyeDist[0]*100,scopeEyeOff[1]*100,scopeEyeDist[1]*100,nearPlane/worldScale*100,
        ScopeTicksToMs(frameTicks,frames),ScopeTicksToMs(replayTicks,replays));
    if(shown){if(steadied==steadied)fprintf(f," steady=%.2fdeg\n",steadied);else fprintf(f," steady=off\n");}
    else fprintf(f,"%llu lens hidden drawn=%u frame=%.2fms\n",now,drawn-drawnBefore,ScopeTicksToMs(frameTicks,frames));
    if(shown&&!was&&e) {
        fprintf(f,"%llu parts table=%.1f,%.1f,%.1f bone=%d",now,e->offset[0],e->offset[1],e->offset[2],e->bone);
        if(parts&&parts->valid){fprintf(f," count=%u",parts->parts);for(uint32_t i=0;i<parts->parts&&i<8;i++)fprintf(f," p%u=%.1f,%.1f,%.1f size=%.3f",i,parts->each[i][0],parts->each[i][1],parts->each[i][2],parts->size[i]);}
        else fprintf(f," none captured");
        fprintf(f,"\n");++lines;
    }
    fclose(f);++lines;last=now;was=shown;drawnBefore=drawn;
}
using WeaponMuzzle=uintptr_t(__thiscall*)(void*,CameraMath::Matrix*,int,bool);
using WeaponAim=CameraMath::Matrix*(__thiscall*)(void*,CameraMath::Matrix*,bool,bool);
using WeaponDraw=void(__thiscall*)(void*,void*,void*);
using Skeleton=void(__cdecl*)(void*,void*,uint32_t,uint32_t,void*);
using Attachment=uintptr_t(__cdecl*)(void*,void*,int,CameraMath::Matrix*,bool);
using Bounds=void(__thiscall*)(void*,void*);
WeaponMuzzle originalWeaponMuzzle{};
WeaponAim originalWeaponAim{};
WeaponDraw originalWeaponDraw{};
WeaponDraw originalActorDraw{};
Skeleton originalSkeleton{};
Attachment originalAttachment{};
Bounds originalBounds{};
using SenseUpdate=void(__thiscall*)(void*,float);
using InputAxis=float(__thiscall*)(void*,uint32_t,bool);
SenseUpdate originalSenseUpdate{};
Getter originalPlayerWorld{};
InputAxis originalInputAxis{};
// Experimental upstream pitch correction. Unlike LockVerticalCamera this
// changes the native aiming state, before the animated camera is composed.
bool nativeLookPitchLock{};
bool nativeLookHeading{};
// Cover camera follows controller aim (CoverFollow.h). [VR] CoverCameraFollow
// (default 1); off = the still cover camera of the cover-pointing build.
// While held (stateMutex), the VR view keeps the heading it had on entering
// cover, so the camera's swing moves the viewpoint around Jensen without
// turning the view; aim, shots and crosshair use that same held base.
// coverFollowReady: the native look hook it needs was accepted at startup;
// coverFollowWanted: the setting (CoverCameraFollow / VR settings menu, transport 24).
// Turned off while held, the hold releases through its normal path.
std::atomic<bool> coverCameraFollow{true},coverFollowReady{},coverFollowWanted{true};
constexpr float coverFollowLeash=15.f*CoverFollow::Pi/180,coverFollowRate=180.f*CoverFollow::Pi/180;
// Up/down (Mark: peeking over and looking down, as the mouse does): the
// camera's measured pitch is pulled toward the aim's pitch beyond a 12 degree
// leash at up to 120 degrees/second. Look pitch +1 = camera up (measured).
constexpr float coverPitchLeash=12.f*CoverFollow::Pi/180,coverPitchRate=120.f*CoverFollow::Pi/180;
constexpr float coverPitchLimit=75.f*CoverFollow::Pi/180;
struct CoverCameraState {
    bool held{};CameraMath::Matrix heading{}; // rows 0-2 of the view base at entry
    // Scope opened from cover (Mark, November 16: "difficult to activate it
    // and it was quick to exit"). The game's scope camera (IronSight) is part
    // of the cover stay: the hold continues, the left stick stays native so
    // the lean is kept, and the look is not pushed while scoped.
    bool scoped{};
    bool entryYawValid{},restore{};float entryYaw{},followYaw{};
    uint64_t releaseAt{};double lastStep{};
    uint64_t lookCalls{},sets{},pitchSets{},scopedFrames{};float maxFollowDeg{},maxCameraTurnDeg{},minCameraPitchDeg{},maxCameraPitchDeg{};
} coverCamera;
bool CoverScopedFromCover(){std::lock_guard lock(stateMutex);return coverCamera.held&&coverCamera.scoped;}
bool nativeCameraPosition{};
uint64_t nativePositionUsed{},nativePositionFallback{},nativePositionLogTick{};
float nativePositionPeak{},nativePositionSprintPeak{};
NativeHeading::Sample nativeHeadingSample; // guarded by stateMutex
uint64_t nativeHeadingUsed{},nativeHeadingFallback{},nativeHeadingLogTick{};
float nativeHeadingPeakDelta{};
// [VR] NativeLookHeadingMaxDeg. The aiming yaw may only replace the camera's
// heading while the two still agree about where the player is facing. A
// scripted third-person shot (takedown, Icarus, Typhoon) swings the camera away
// from the body on a frame that still reports Combat ownership and a same-frame
// aiming sample, so every existing guard passes and the substitution lands a
// heading tens of degrees from the rendered scene. Measured 2026-10-20 in
// Mark's camera log: ordinary play peaks under 0.2 deg per 2 s window, while the
// windows containing scripted-camera transitions recorded 90.3 and 114.5 deg.
// Reject rather than clamp: a partial heading is not a heading anyone aimed.
// 0 restores the pre-2026-10-20 behaviour of always substituting.
// The limit alone is not enough. A scripted shot ENDS by swinging the camera
// back onto the body, so the disagreement sweeps down through the limit instead
// of stopping at it, and the first frame under the limit is still tens of
// degrees wrong. Measured 2026-10-20 with the limit at 60: the log recorded an
// applied maxRemovedDeg of 59.9694, then 32.7, 17.8 and 5.7 on the way down,
// and Mark still saw the artifact at the tail of two of five takedowns. So the
// rejection latches: once out, stay out until the two headings have agreed
// within nativeHeadingCalmDeg for a continuous nativeHeadingCalmMs, rather
// than resuming the moment the sweep crosses the limit. Ordinary play sits at
// 0.1 deg, so the latch clears almost immediately in normal movement.
// The limit is 5 because that is where the measurement put it, not a guess. In
// Mark's 2026-10-20 session, 56 logged windows under the latched build split
// cleanly: 53 of them applied between 0 and 1.22 deg, and the only others were
// 12.29, 32.48 and 51.03, with nothing in between. The first limit of 60 sat
// above all three anomalies it was meant to catch, so they were applied and
// never latched. 5 leaves four times the headroom over the observed normal
// maximum and still rejects at well under half the smallest anomaly.
// One source of truth for the default. It used to be written twice - here and
// as the INI read's fallback string - and on 2026-10-20 they diverged: the
// initialiser moved to 5 while the fallback stayed 60, so an absent key read
// back 60 and silently kept the old behaviour through a rebuild, an install and
// a headset test. Install() formats its fallback from this constant.
constexpr float nativeHeadingMaxDegDefault=5.f;
uint64_t nativeHeadingRejected{},nativeHeadingCalmSince{};
float nativeHeadingMaxDeg=nativeHeadingMaxDegDefault,nativeHeadingRejectedPeak{};
bool nativeHeadingLatched{};
constexpr float nativeHeadingCalmDeg=2.f;
constexpr uint64_t nativeHeadingCalmMs=250;
bool nativeHeadingWasUsed{};
using NativeLookInput=float*(__thiscall*)(void*,float*,void*);
using NativeLookSet=void(__thiscall*)(void*,const float*);
NativeLookInput originalNativeLookInput{};
std::atomic<bool> directSnapReady{};
bool directSnapEnabled{}; // stateMutex
DirectSnap::Request directSnapRequest; // stateMutex
bool SnapForeground(){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);return pid==GetCurrentProcessId();}
bool FollowAllowed(uintptr_t actor,uintptr_t manager,uint64_t now){ // stateMutex held
    return followBody.ready(actor,manager,now)&&current.active&&requested&&!recenterRequested&&
        uintptr_t(current.playerInstance)==actor&&current.managerAddress==manager&&
        !screenReasons&&!gameMenuOpen&&!wheelOpen&&!conversationCamera.load()&&!readerOpen.load()&&
        cameraModeIndex.load()==0&&SnapForeground();
}
bool DirectSnapEligible(uint64_t now){ // stateMutex held
    return directSnapReady && directSnapEnabled && motionControls && requested && current.active &&
        !screenReasons && !gameMenuOpen && !wheelOpen && !conversationCamera.load() &&
        current.playerInstance && current.managerAddress && current.tracking.rightController.valid &&
        now>=current.tracking.tick && now-current.tracking.tick<250;
}
std::atomic<uint64_t> nativeLookCalls{},nativeLookApplied{};
std::atomic<float> nativeLookBefore{},nativeLookAfter{},nativeLookYaw{};

bool NativeCoverActiveLocked() { // stateMutex held
    auto now=GetTickCount64();
    if(!requested || !current.active || screenReasons || gameMenuOpen || wheelOpen ||
       immersiveScopeActive || scopeScreen || !GunController(current.tracking).valid ||
       now<current.tracking.tick || now-current.tracking.tick>=250)return false;
    return NativeCover::Mode(base,current.managerAddress,reinterpret_cast<uintptr_t>(current.playerInstance),HandMeshDiagnostic::Read);
}
bool NativeCoverActive() {
    std::lock_guard lock(stateMutex);return NativeCoverActiveLocked();
}
bool NativeCombatCamera(void* instance,uintptr_t manager) {
    __try {
        if(!instance || !manager)return false;
        auto pc=reinterpret_cast<unsigned char*>(manager+0x6f0);
        if(*reinterpret_cast<void**>(manager+0x30)!=pc ||
           *reinterpret_cast<void**>(pc+0xaa0)!=instance)return false;
        auto mode=*reinterpret_cast<uint16_t*>(pc+0x774);
        if(mode>=19)return false;
        auto camera=*reinterpret_cast<unsigned char**>(pc+0x778+mode*0x24+8);
        return camera==pc+0xc0 && *reinterpret_cast<uintptr_t*>(camera)==base+0xaa7918-0x400000;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Validate live ownership and current camera mode, not just last frame's mode.
// No retained engine object pointers and no engine calls while holding our lock.
// The player's own look controller (any camera mode).
bool NativeLookPlayer(void* self,void* context,void* instance,uintptr_t manager) {
    __try {
        auto p=static_cast<unsigned char*>(self);
        if(!p || !context || !instance || !manager ||
           *reinterpret_cast<uintptr_t*>(p)!=base+0xab4ca4-0x400000)return false;
        auto index=*reinterpret_cast<uint32_t*>(p+0x20);
        if(index>0xffffff)return false;
        auto registry=*reinterpret_cast<uintptr_t*>(base+0x19e1870-0x400000);
        if(!registry)return false;
        auto entry=reinterpret_cast<unsigned char*>(registry+index*8);
        if(entry[0]&2)return false;
        auto owner=*reinterpret_cast<unsigned char**>(entry+4);
        if(!owner || owner!=context || *reinterpret_cast<void**>(owner+0x20)!=instance)return false;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
bool NativeLookOwner(void* self,void* context,void* instance,uintptr_t manager) {
    return NativeLookPlayer(self,context,instance,manager) && NativeCombatCamera(instance,manager);
}
bool CoverPointingFrame(CameraMath::Matrix& frame);
// In cover (view base held), turn the player's look yaw toward the controller's
// aim with a 15 degree leash and a 180 degree/second cap. Pitch untouched.
void CoverLookFollow(void* self,float* result) {
    for(int i=0;i<4;i++)if(!std::isfinite(result[i]))return;
    {std::lock_guard lock(stateMutex);if(!coverCamera.held||coverCamera.restore||coverCamera.scoped)return;}
    CameraMath::Matrix aim;float desired{},desiredPitch{};
    const bool framed=CoverPointingFrame(aim);
    const bool pointing=framed && CoverFollow::YawFromForward(aim.m+8,desired);
    const bool pitching=framed && CoverFollow::PitchFromForward(aim.m+8,desiredPitch);
    alignas(16) float angles[4];memcpy(angles,result,sizeof(angles));
    bool set=false;
    {
        std::lock_guard lock(stateMutex);
        if(!coverCamera.held||coverCamera.restore||coverCamera.scoped)return;
        ++coverCamera.lookCalls;
        const double ms=PreciseMs();
        if(!coverCamera.entryYawValid){coverCamera.entryYaw=coverCamera.followYaw=angles[2];coverCamera.entryYawValid=true;coverCamera.lastStep=ms;}
        double dt=(ms-coverCamera.lastStep)/1000.;coverCamera.lastStep=ms;
        if(!(dt>0)||dt>.1)dt=.1;
        // Start from the game's own current yaw every time, so its own turns
        // (rounding a corner, swapping cover, the mouse) are kept; push only
        // when the aim is past the leash.
        coverCamera.followYaw=angles[2];
        if(pointing) {
            const float next=CoverFollow::Follow(angles[2],desired,coverFollowLeash,float(coverFollowRate*dt));
            if(next!=angles[2]) {
                coverCamera.followYaw=next;angles[2]=next;set=true;++coverCamera.sets;
                coverCamera.maxFollowDeg=std::max(coverCamera.maxFollowDeg,std::abs(CoverFollow::Wrap(next-coverCamera.entryYaw))*57.2957795f);
            }
        }
        float cameraPitch{};
        if(pitching && CoverFollow::PitchFromForward(current.originalWorld.m+8,cameraPitch)) {
            const float need=CoverFollow::PitchNeed(cameraPitch,desiredPitch,coverPitchLeash,float(coverPitchRate*dt));
            // Look pitch +1 tilts the camera up: measured in play (camera log,
            // "pitch sign learned sign=1 ... flips=0", camera -63..67 degrees).
            // Learning it per session failed when the game held the camera
            // level before leaning out (it gave up; Mark could not look down).
            // The look is kept within +/-coverPitchLimit so it cannot wind up
            // while the game holds the camera level.
            float next=angles[0]+need;
            next=std::clamp(next,-coverPitchLimit,coverPitchLimit);
            if(need!=0 && std::isfinite(next) && next!=angles[0]){angles[0]=next;set=true;++coverCamera.pitchSets;}
            coverCamera.minCameraPitchDeg=std::min(coverCamera.minCameraPitchDeg,cameraPitch*57.2957795f);
            coverCamera.maxCameraPitchDeg=std::max(coverCamera.maxCameraPitchDeg,cameraPitch*57.2957795f);
        }
    }
    if(set){reinterpret_cast<NativeLookSet>(base+0x7a90a0-0x400000)(self,angles);memcpy(result,angles,sizeof(angles));}
}
float* __fastcall NativeLookInputHook(void* self,void*,float* out,void* context) {
    ++nativeLookCalls;
    float* result=originalNativeLookInput(self,out,context);
    if(!result || result!=out){CancelDirectSnap();return result;}
    void* instance{};uintptr_t manager{};
    {
        std::lock_guard lock(stateMutex);
        auto now=GetTickCount64();
        if(!motionControls || !requested || !current.active || screenReasons || gameMenuOpen ||
           wheelOpen || conversationCamera.load() || !current.tracking.rightController.valid ||
           now<current.tracking.tick || now-current.tracking.tick>=250){
            directSnapRequest.Clear();
            if(menuTurnGuardOn && ((screenReasons&2u) || gameMenuOpen) && current.playerInstance &&
               std::isfinite(result[2])) {
                alignas(16) float back[4];memcpy(back,result,sizeof(back));
                if(menuTurnGuard.Menu(self,current.playerInstance,now,back[2])) {
                    reinterpret_cast<NativeLookSet>(base+0x7a90a0-0x400000)(self,back);
                    memcpy(result,back,sizeof(back));
                }
            }
            return result;
        }
        instance=current.playerInstance;manager=current.managerAddress;
    }
    if(!NativeLookOwner(self,context,instance,manager)){
        CancelDirectSnap();
        if(coverCameraFollow && NativeLookPlayer(self,context,instance,manager))CoverLookFollow(self,result);
        return result;
    }
    for(int i=0;i<4;i++)if(!std::isfinite(result[i])){CancelDirectSnap();return result;}
    {
        // Leaving cover: turn the look back to where it faced on entry, so the
        // first-person view continues at the held heading without a jump.
        std::lock_guard lock(stateMutex);
        if(coverCamera.restore && coverCamera.entryYawValid && std::isfinite(coverCamera.entryYaw)) {
            alignas(16) float back[4];memcpy(back,result,sizeof(back));back[2]=coverCamera.entryYaw;
            reinterpret_cast<NativeLookSet>(base+0x7a90a0-0x400000)(self,back);
            memcpy(result,back,sizeof(back));coverCamera.restore=false;
        }
    }
    float snapDegrees=0;
    {
        bool focused=SnapForeground();
        std::lock_guard lock(stateMutex);auto now=GetTickCount64();
        snapDegrees=directSnapRequest.Take(now,reinterpret_cast<uintptr_t>(instance),manager,
            focused && DirectSnapEligible(now) && current.playerInstance==instance && current.managerAddress==manager);
    }
    // Native setter uses MOVAPS: supply an explicitly aligned vector. Preserve
    // components not intentionally changed. Consume snaps only on this game thread.
    alignas(16) float angles[4];memcpy(angles,result,sizeof(angles));
    if(nativeLookPitchLock){nativeLookBefore=angles[0];nativeLookYaw=angles[2];angles[0]=0;}
    bool menuTurnUndone=false;
    if(menuTurnGuardOn) {
        std::lock_guard lock(stateMutex);
        menuTurnUndone=menuTurnGuard.Play(self,instance,GetTickCount64(),menuTurnGuardMs,angles[2]);
    }
    if(snapDegrees!=0) {
        angles[2]=DirectSnap::Turn(angles[2],snapDegrees);
        std::lock_guard lock(stateMutex);menuTurnGuard.Release(self,instance,angles[2]);
    }
    // Apply through the same setter as snap. Only acknowledge a verified write.
    std::unique_lock<std::mutex> followLock(stateMutex,std::defer_lock);
    float step=0;
    const float beforeFollow=angles[2];
    // Snap degrees are already included in angles. Transfer the measured
    // headset residual separately so the view turns by exactly the snap.
    const bool positionSnap=snapDegrees!=0&&physicalWalking&&snapPositionFollow;
    bool positionAllowed=false;
    if(!menuTurnUndone&&(snapDegrees!=0?(snapRealign||positionSnap):physicalRotation.load())){
        followLock.lock();
        if(FollowAllowed(uintptr_t(instance),manager,GetTickCount64())){
            positionAllowed=positionSnap;
            if(!snapDegrees||snapRealign)step=followBody.takeTurn();
            if(step)angles[2]=std::remainder(beforeFollow+step,PhysicalFollow::Tau);
        }
    }
    if(nativeLookPitchLock || snapDegrees!=0 || menuTurnUndone || step){
        reinterpret_cast<NativeLookSet>(base+0x7a90a0-0x400000)(self,angles);
        if(step||positionAllowed){
            const float stored=*reinterpret_cast<float*>(static_cast<unsigned char*>(self)+0x38);
            if(std::abs(std::remainder(stored-angles[2],PhysicalFollow::Tau))<.00001f){
                followBody.confirmed(step);
                if(positionAllowed)followBody.snapPending=true;
            }else angles[2]=beforeFollow;
        }
        memcpy(result,angles,sizeof(angles));
    }
    if(followLock.owns_lock())followLock.unlock();
    if(nativeLookPitchLock) {
        nativeLookAfter=*reinterpret_cast<float*>(static_cast<unsigned char*>(self)+0x30);
        if(nativeLookApplied.fetch_add(1)==0) {
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                fprintf(f,"nativeLookPitchLock firstApply pitchBefore=%g pitchAfter=%g yaw=%g self=%p\n",
                    nativeLookBefore.load(),nativeLookAfter.load(),nativeLookYaw.load(),self);fclose(f);
            }
        }
    }
    if(nativeLookHeading) {
        std::lock_guard lock(stateMutex);
        nativeHeadingSample={manager,reinterpret_cast<uintptr_t>(instance),
            *reinterpret_cast<const uint32_t*>(base+0x1c7bfc8-0x400000),angles[2],true};
    }
    return result;
}
bool DirectionWorld(DirectionConfig::Source source,CameraMath::Matrix& result,CameraMath::Matrix* native=nullptr,uintptr_t manager=0) {
    std::lock_guard lock(stateMutex);
    auto now=GetTickCount64();
    if(source==DirectionConfig::Source::Mouse || !requested || !current.active || !current.playerInstance || screenReasons ||
       (manager && manager!=current.managerAddress) || now<current.tracking.tick || now-current.tracking.tick>=250)return false;
    if(native)*native=current.originalWorld;
    if(source==DirectionConfig::Source::Headset){result=current.world;return true;}
    auto aim=DirectionConfig::Aim(source,current.tracking);
    if(!motionControls || !aim)return false;
    auto baseWorld=(current.nativeHeading||coverCamera.held||current.heightOffset!=0)?current.controllerBase:RenderBase(current.originalWorld);
    result=CameraMath::HeadWorld(baseWorld,reference,aim->aim,current.scale);
    return true;
}
// The visible palm in world space (the grip pose the hand model is aligned to).
bool HandPosition(bool left,float* out) {
    std::lock_guard lock(stateMutex);
    const auto now=GetTickCount64();
    const auto& grip=left?current.tracking.leftGrip:current.tracking.rightGrip;
    if(!motionControls||!requested||!current.active||screenReasons||!grip.valid||now<current.tracking.tick||now-current.tracking.tick>=250)return false;
    const auto baseWorld=(current.nativeHeading||coverCamera.held||current.heightOffset!=0)?current.controllerBase:RenderBase(current.originalWorld);
    const auto world=CameraMath::HeadWorld(baseWorld,reference,grip.pose,current.scale);
    for(int i=0;i<3;i++){out[i]=world.m[12+i];if(!std::isfinite(out[i]))return false;}
    return true;
}
// Cover aiming (November 16): the gun stays in Jensen's hands, the right
// controller aims. One frame, the controller's own pointing ray in the game's
// camera axes (row 2 forward, row 3 position), is given to the gun's shot
// ray, a rocket's launch ray and the cover crosshair, so all three meet at
// the same point. No frame (tracking lost, menus) = the game's own aim.
bool CoverPointingFrame(CameraMath::Matrix& frame) {
    if(!DirectionWorld(GunSource(),frame))return false;
    const float* f=frame.m+8;const float n=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
    return std::isfinite(n) && std::abs(n-1.f)<.02f &&
        std::isfinite(frame.m[12]) && std::isfinite(frame.m[13]) && std::isfinite(frame.m[14]);
}

// Optional, read-only DXSense diagnostics for the supported executable. Never
// change native results; unknown layouts disable only these extra probes.
using InteractionHit=InteractionDiagnostics::Hit;
struct InteractionSample {
    uint64_t tick{};bool active{},substituted{},selected{};unsigned count{};
    CameraMath::Matrix native{},aim{};InteractionHit hits[4]{};
    uintptr_t selectedObject{};float scale{};unsigned source{};
};
thread_local InteractionSample interactionSample;
std::atomic<uint64_t> interactionNextSample{};
std::atomic<unsigned> interactionSampleCount{};
bool interactionProbesReady{};
bool handPush{},bodyPushReady{};
std::atomic<bool> handPushLog{},handPushReady{},bodyPushLog{};
// [VR] ObjectHitSound (default 1): a pushed object makes its own impact sound. Read at launch;
// the VR menu changes both while playing.
std::atomic<bool> objectHitSound{};bool objectHitSoundReady{};std::atomic<int> objectHitSoundStrength{ObjectHitSound::DefaultStrengthPercent};
// Hit haptics (HitHaptics.h): HitHaptics, ObjectHitHaptics, HitHapticsStrength, read at launch.
// Pulses are counted here and sent to the companion with each frame (RenderInfo::hitHaptics).
bool hitHaptics=true,objectHitHaptics=true;int hitHapticsPercent=HitHaptics::DefaultPercent;
std::atomic<uint32_t> hitHapticWord{};
// hand: the physical controller, HitHaptics::Right or Left.
void HitHapticPulse(int hand,float amplitude) {
    const uint8_t strength=HitHaptics::Strength(amplitude,hitHapticsPercent);
    if(!strength)return;
    uint32_t word=hitHapticWord.load(std::memory_order_relaxed);
    while(!hitHapticWord.compare_exchange_weak(word,HitHaptics::Add(word,hand,strength),std::memory_order_relaxed)){}
}
inline int GunHapticHand(){return leftHanded?HitHaptics::Left:HitHaptics::Right;}
// Once per contact with an object, as for its sound (a contact that continues does not repeat).
ObjectHitSound::Recent objectHapticRecent;
// Touching people and things, each with its own switch in [VR]. Hits on people are off unless
// turned on, there or in VR Settings > Hands (transport 33).
// See HandPunch.h and HandPunchRuntime.inl.
std::atomic<bool> handPunch{},handPunchReady{};std::atomic<bool> handPunchLog{}; // HandPunch: a fast empty hand knocks out
bool handPunchCivilians{}; // HandPunchCivilians: not only enemies
std::atomic<bool> protectStoryCharacters{true};
bool handPunchBody{};      // HandPunchBody: measure to the body, not only where they stand
std::atomic<bool> handNpcBump{};std::atomic<bool> handTakedownLog{}; // Optional native contact experiment and reward diagnostics.
bool handKnockdown{},handKnockdownReady{}; // [VR] HandKnockdown (default 1): experimental recoverable shoves; launch setting.
// [VR] HandKnockdownNoEnergy (default 1): with HandKnockdown, a hit you cannot afford knocks down instead.
bool handKnockdownNoEnergy{};
// [VR] HandKnockdownStayPut (default 1): with HandKnockdown, the routine restarts where the person
// got up instead of moving them to its saved spot (that move came with the collapse, a71a8d4 log).
bool handKnockdownStayPut{};
// [VR] HandKnockdownMidEnd (default 1): with HandKnockdown, end the get-up once they stand steady,
// the game's ordinary way (not marked cancelled), so the queued routine follows at once.
bool handKnockdownMidEnd{};
// [VR] HandShoveWake (default 1): with HandKnockdown, a light shove uses the game's own knockout,
// then the mod starts the game's own wake-up ("WakeUp") 4 s later. 0 uses KnockDown/GetUp.
bool handShoveWake{};
// [VR] HandShovePause (default 1): with HandShoveWake, pause a person's routine the game's own way
// (0x653490, as for an overheard conversation) before the knockout, so it survives it and is
// resumed after the wake-up. Without the pause the game wipes it (11c022d: on=0 paused=0 state=0).
bool handShovePause{};
// [VR] HandShoveRepeat (default 1): with HandShoveWake, a person knocked down again while the mod
// still follows them keeps that follow's record (their paused routine and standing height)
// instead of a blank one, so their routine still resumes (December 3 log: a second follow said
// routine=none and they collapsed); light shoves are then allowed on them too; and a follow not
// updated for 30 s is let go, so it cannot hold one of the 16 places forever. 0: as 17e889e.
bool handShoveRepeat{};
// [VR] HandShoveIdle (default 1): with HandShoveWake, someone with nothing playing after the
// wake-up (no routine, or one that did not resume) is asked for "Idle", as KnockDown/GetUp did.
bool handShoveIdle{};
bool handHitTakedowns{},handTakedownReady{}; // Native energy and rewards, separately switchable.
std::atomic<bool> weaponHit{},weaponHitLethal{}; // WeaponHit, WeaponHitLethal: a fast weapon hits; kills enemies
bool weaponPush{};         // WeaponPush: a held weapon pushes objects, like an empty hand
std::atomic<float> handPunchSpeed{HandPunch::DefaultSpeedMetres};
float handPunchReach=HandPunch::DefaultReachMetres;
// Hooked, and something that hits is turned on.
bool PunchOn(){return handPunchReady&&(handPunch||weaponHit||handNpcBump);}
unsigned handPunchLines{};
bool InstallHandPunch();
void InstallSoundTrace(); // [VR] SoundTraceLog, diagnostic, off by default
// [VR] LeftHanded=1 (default 0): left-handed mirror mode, stage 1 (hands). See
// ModelHandAlignment::swapHands and MirrorPose.
std::atomic<unsigned> leftHandedMirrored{},leftHandedMirrorFailed{};
// Failure reasons, [0] not scoped, [1] immersive scope: 0 left hand not placed, 1 mirror
// not built, 2-6 MirrorPose's reason 1-5.
std::atomic<unsigned> leftHandedFail[2][7]{};
std::atomic<bool> leftHandedLog{},wantLeftLog{}; // [VR] LeftHandedLog=1 (default 0)
// [VR] LeftHandedScopeMirror=1 (default 1): while scoped the gun, shots and scope view stay
// mirrored. 0 restores bc72688: all three unmirrored while scoped (two-handed steering in
// the scope then turns the wrong way).
bool leftHandedScopeMirror=true;
// [VR] ScopeKeepsAim=1 (default 1): the immersive scope keeps the gun where the hand held
// it. Out of the scope the gun follows Jensen's hand animation; in the scope that is off
// (hands aside), and the view used to fall back to the controller plus the stored grip or
// DeusExHRVR-weapons.ini offset, which can point a few degrees away and roll. Now the
// gun's last hold relative to the controller is kept through the scope, for the view and
// the shots. 0 restores the stored offsets. ScopeKeepsAimLog=1 (default 0) writes
// DeusExHRVR-scope-aim.log, one line per scope entry (at most 200): how far the kept aim
// is from the stored one.
bool scopeKeepsAim=true;std::atomic<bool> scopeKeepsAimLog{};
// [VR] ScopeGestureLog=1 (default 0) writes DeusExHRVR-scope-gesture.log: while the gun
// controller is within 60 cm of the head, at most five lines a second and 600 lines in
// all, where its aim pose is relative to the head and which raise-to-eye limit it misses,
// plus whether the scope may start (to find why the gesture never starts on a headset).
std::atomic<bool> scopeGestureLog{};
// [VR] ScopeGestureBarrel=1 (default): raise-to-eye tests where the gun's barrel points,
// which two-handed steering turns away from the right controller's own direction.
// 0 tests the controller's own direction, as before.
bool scopeGestureBarrel=true;
// The barrel in the gun controller's aim axes, from the latest weapon pose (same thread).
CameraMath::Vector gestureBarrel{0,0,-1};uint64_t gestureBarrelTick{};
// [VR] ScopeLevelWithHead=1 (default 1): the immersive scope picture is turned to the
// head's roll, so tilting the head no longer tilts the world in the scope (it is shown
// fixed to the headset). 0 keeps the gun's own roll.
bool scopeLevelWithHead=true;
CameraMath::Matrix scopeAimOffset{};uint32_t scopeAimKey{};void* scopeAimInstance{};bool scopeAimKnown{};
float AngleDegrees(const CameraMath::Vector& a,const CameraMath::Vector& b) {
    const float d=a.x*b.x+a.y*b.y+a.z*b.z,la=std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z),lb=std::sqrt(b.x*b.x+b.y*b.y+b.z*b.z);
    if(!(la>0&&lb>0))return NAN;
    return std::acos(std::clamp(d/(la*lb),-1.f,1.f))*57.29578f;
}
void ScopeAimLine(const char* format,...) {
    static unsigned lines{};
    if(!scopeKeepsAimLog||lines>=200)return;
    FILE* f{};if(LogState::open(9,&f,"DeusExHRVR-scope-aim.log",lines?"a":"w"))return;
    ++lines;fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);fputc('\n',f);LogState::close(9,f,lines>=200);
}
float handPushRadiusMetres=HandPush::DefaultRadiusMetres,handPushStrength=1.f;
bool handPushShove=true;
std::atomic<float> bodyPushScale{};
unsigned handPushLogLines{};
// Forgiving aim (November 21): see ForgivingAim.h. [VR] ForgivingAim=0 turns it
// off; ForgivingAimDegrees sets the cone around the aim line (default 15).
bool forgivingAimEnabled{};
bool counterAssist{};
thread_local CounterAim::Miss counterMiss[2]{};
// Head and custom aim leave the previous carry preference in place.
std::atomic<bool> carryHandPreference{},carryUsesHandControls{};
// [VR] HandContactInteract=0 turns off choosing the item at your hand; HandContactCm is the distance.
bool handContact{};float handContactMetres=.15f;
// [VR] HandContactExact=0: no separate search at the hand.
bool handContactExact{};
thread_local unsigned contactTouchingCount{};
// [VR] HandContactThroughItems=0: another usable item in the line keeps the prompt.
bool handThroughItems{};
thread_local unsigned contactThrough{};
// [VR] InteractionFromHand=0 goes back to the controller's aim pose;
// InteractionHandTiltDegrees tilts the empty hand's line toward the palm.
bool interactionFromHand{};float interactionHandTilt=15.f;
std::atomic<uint64_t> leftPromptTick{};
// [VR] LeftHandCarryThrow=0 keeps the throw on the right trigger.
bool leftCarryThrow{};
std::atomic<bool> grabActive{},grabLeft{};
bool carriedThrowAim{}; // [VR] CarriedThrowAim=0 keeps native camera-based throws
// [VR] CarriedItemAtHand=0 restores native object carrying and body dragging.
// CarriedItemHandCm (0 to 40, default 3) is the gap between the palm and the object's surface.
bool carriedItemAtHand{};float carriedItemHandMetres=.03f;
float carrySurfacePoint[3]{};uint64_t carrySurfaceTick{};uintptr_t carrySurfaceOwner{};
float carriedGrabPoint[3]{},carriedLocalContact[4]{};uintptr_t carriedGrabOwner{},carriedContactBody{};
bool carriedGrabPointValid{},carriedContactTried{},carriedContactValid{};
unsigned carriedPlacementLogCount[2]{};
// Two-handed weapons, stage one. [VR] TwoHandedWeapons=0 turns it off;
// TwoHandedWeaponsLog=1 writes DeusExHRVR-twohand.log.
bool twoHandedWeapons{};std::atomic<bool> twoHandedLog{};
// [VR] TwoHandedAim=0 leaves all aiming on the right hand.
bool twoHandedAim{};
std::atomic<uint64_t> leftSteerTick{};
std::atomic<uint64_t> rightHandEmptyTick{}; // the holder shows no weapon in the right hand
// First-person takedowns, off by default (Mark: an odd experience, not the right
// implementation). [VR] FirstPersonTakedowns=1 turns them on;
// FirstPersonTakedownsLog=1 writes DeusExHRVR-takedown.log.
std::atomic<bool> firstPersonTakedowns{},takedownLog{},takedownStarted{},takedownEnded{};
std::atomic<uint64_t> takedownHoldTick{},takedownDarkTick{};
std::atomic<uint32_t> takedownDarkness{};
thread_local bool takedownRideDrawing{}; // inside the player's draw during the ride-along
void TakedownNote(const char* what,uint64_t frame) {
    static unsigned lines{};
    if(!takedownLog.load()||lines>=200)return;
    ++lines;FILE* f{};
    if(!LogState::open(14,&f,"DeusExHRVR-takedown.log","a")&&f){fprintf(f,"[%llu] %s frame=%llu\n",GetTickCount64(),what,frame);LogState::close(14,f,lines>=200);}
}
// The wrist HUD follows the visible hands: [0] left on the weapon, [1] right while steering.
std::mutex twoHandHudMutex;
TwoHandSteer::HudShift twoHandHud[2];
uint64_t twoHandHudTick[2]{};
// hand: 0 the support hand, 1 the gun hand. Slots are physical wrists, so left-handed
// mode stores the support hand at [1] and the gun hand at [0].
void PublishTwoHandHud(int hand,const TwoHandSteer::HudShift* shift) {
    if(leftHanded)hand=1-hand;
    std::lock_guard lock(twoHandHudMutex);
    twoHandHudTick[hand]=shift?GetTickCount64():0;
    if(shift)twoHandHud[hand]=*shift;
}
Transport::Pose TwoHandHudPose(bool right,const Transport::Pose& grip) {
    if(!twoHandedWeapons)return grip;
    TwoHandSteer::HudShift shift;
    {
        std::lock_guard lock(twoHandHudMutex);
        const auto tick=twoHandHudTick[right?1:0];const auto now=GetTickCount64();
        if(!tick||now<tick||now-tick>=250)return grip;
        shift=twoHandHud[right?1:0];
    }
    return TwoHandSteer::ApplyShift(grip,shift);
}
std::atomic<bool> leftOnWeapon{},gameSprintHeld{};
std::atomic<bool> nativeSprintBlocked{true};
std::atomic<uint64_t> nativeSprintTick{},twoHandCancelGeneration{};
std::atomic<uint64_t> leftNearWeaponTick{};
bool SprintBlocksTwoHand() {
    const auto tick=nativeSprintTick.load();const auto now=GetTickCount64();
    return gameSprintHeld.load()||nativeSprintBlocked.load()||!tick||now<tick||now-tick>=250;
}
void CancelTwoHandForSprint() {
    leftOnWeapon=false;leftNearWeaponTick=0;leftSteerTick=0;
    ++twoHandCancelGeneration;
    PublishTwoHandHud(0,nullptr);PublishTwoHandHud(1,nullptr);
}
// Camera update owns these reads; no native function calls or game-memory writes.
bool ReadSprintMemory(uintptr_t address,void* destination,size_t size) {
    if(address<0x10000||address>UINTPTR_MAX-size)return false;
    __try {memcpy(destination,reinterpret_cast<const void*>(address),size);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// [VR] BodyPushLog=1 (default 0) writes DeusExHRVR-body-push.log, replaced each launch,
// at most 4000 lines. Observation only, for designing hand nudges: what the game's own
// walk-into-object push does. It watches the body's collision search (caller 0x4C53B3)
// and the push it applies (caller 0x689E73). Nothing is pushed or changed by it.
// BodyPushLog=0 turns it off.
using BodyOverlapFn=int(__thiscall*)(uintptr_t,void*,int,void*,int);
using BodyForceFn=void(__thiscall*)(void*,const float*,const float*);
BodyOverlapFn originalBodyOverlap{};
BodyForceFn originalBodyForce{};
unsigned bodyPushLines{};
struct BodyProxySettings{bool have{};uint8_t b9d{},b9e{},b9f{};uintptr_t filter{};float radius{},length{};};
BodyProxySettings bodyProxy{};
uint64_t bodySearchLast{},bodyForceLast{};unsigned bodySearchSince{},bodyForceSince{};
uintptr_t VA(uintptr_t preferred);
void BodyPushLine(const char* format,...) {
    if(!bodyPushLog||bodyPushLines>=4000)return;
    FILE* f{};
    if(LogState::open(5,&f,"DeusExHRVR-body-push.log",bodyPushLines?"a":"w"))return;
    ++bodyPushLines;
    fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    if(bodyPushLines>=4000)fputs(" [log full]",f);
    fputc('\n',f);LogState::close(5,f,bodyPushLines>=4000);
}
uintptr_t Rel(uintptr_t a){return a?a-base+0x400000:0;}
// What one hit's other shape is: usable owner? physics body? body kind?
void BodyDescribe(void* other,uintptr_t& owner,int& usable,uintptr_t& body,int& kind,float& mass) {
    owner=0;usable=0;body=0;kind=-99;mass=NAN;
    void* descriptor{};
    auto o=reinterpret_cast<void*(__cdecl*)(void*,void**)>(VA(0x688ed0))(other,&descriptor);
    owner=reinterpret_cast<uintptr_t>(o);
    if(descriptor){auto* d=static_cast<unsigned char*>(descriptor);usable=*reinterpret_cast<uint32_t*>(d)&&d[0x10];}
    auto* b=reinterpret_cast<unsigned char*(__thiscall*)(void*)>(VA(0x5b2900))(other);
    body=reinterpret_cast<uintptr_t>(b);
    if(!b)return;
    mass=reinterpret_cast<float(__thiscall*)(void*)>(VA(0x4f8960))(b);
    void* bo=reinterpret_cast<void*(__thiscall*)(void*)>(VA(0x4f8880))(b);
    if(bo)kind=reinterpret_cast<int(__cdecl*)(void*)>(VA(0x6f42d0))(bo);
}
void BodySearchNote(uintptr_t self,void* hits,int found,void* shape) {
    __try {
        auto* sh=static_cast<unsigned char*>(shape);
        const uintptr_t world=self-0x10;
        BodyProxySettings now{};now.have=true;
        now.b9d=sh[0x9d];now.b9e=sh[0x9e];now.b9f=sh[0x9f];
        now.filter=*reinterpret_cast<uintptr_t*>(world+0x2330);
        now.radius=*reinterpret_cast<float*>(sh+0x60);now.length=*reinterpret_cast<float*>(sh+0x64);
        const bool changed=!bodyProxy.have||now.b9d!=bodyProxy.b9d||now.b9e!=bodyProxy.b9e||now.b9f!=bodyProxy.b9f||now.filter!=bodyProxy.filter;
        bodyProxy=now;
        const float scale=bodyPushScale.load();
        const float cm=scale>0?100.f/scale:1.f;
        if(changed)BodyPushLine("body-search-settings filter=%08X shape9d=%02X shape9e=%02X shape9f=%02X radiusCm=%.1f lengthCm=%.1f (hand searches use 9d=0C 9e=42 9f=01, filter 00688FE0)",
            unsigned(Rel(now.filter)),now.b9d,now.b9e,now.b9f,now.radius*cm,now.length*cm);
        ++bodySearchSince;
        const uint64_t t=GetTickCount64();
        if(found<=0||t<bodySearchLast+250)return;
        bodySearchLast=t;
        char text[1600]{};
        int used=sprintf_s(text,"body-search found=%d searchesSinceLast=%u",found,bodySearchSince);
        bodySearchSince=0;
        for(int i=0;i<found&&i<20&&used>0&&size_t(used)<sizeof(text)-200;i++) {
            auto* hit=static_cast<unsigned char*>(hits)+i*0x80;
            void* a=*reinterpret_cast<void**>(hit+0x58);void* b=*reinterpret_cast<void**>(hit+0x5c);
            void* other=a==shape?b:b==shape?a:nullptr;
            if(!other){used+=sprintf_s(text+used,sizeof(text)-used," [%d notPaired]",i);continue;}
            uintptr_t owner{},body{};int usable{},kind{};float mass{};
            BodyDescribe(other,owner,usable,body,kind,mass);
            used+=sprintf_s(text+used,sizeof(text)-used," [%d owner=%08X usable=%d body=%d kind=%d mass=%.1f]",i,unsigned(owner),usable,int(body!=0),kind,mass);
        }
        BodyPushLine("%s",text);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
// Frame-by-frame record of an object the body walks into (BodyPushLog): its speed and
// how far its centre has moved, every movement update for 0.6 s from first contact,
// with the walk push applied that frame and whether a hand pushed it too. Shows whether
// walking gives an object an instant jump in speed (a collision) or a build-up (the push).
struct BodyTrack{uintptr_t body{},owner{};uint64_t start{};float mass{};float centre[3]{};float forceThisFrame{};
    unsigned frames{};int kind{-99};int used{};char text[3600]{};};
BodyTrack bodyTracks[2]{};
struct BodyRecent{uintptr_t body{};uint64_t tick{};};
BodyRecent bodyRecent[16]{};
std::atomic<uintptr_t> handPushLastBody{};std::atomic<uint64_t> handPushLastTick{};
void BodyTrackForce(void* body,const float* force,uint64_t now) {
    __try {
        const uintptr_t b=reinterpret_cast<uintptr_t>(body);
        const float mag=std::sqrt(force[0]*force[0]+force[1]*force[1]+force[2]*force[2]);
        for(auto& t:bodyTracks)if(t.body==b){t.forceThisFrame+=mag;return;}
        // A new contact: this body was not pushed by the walk push in the last 0.5 s.
        BodyRecent* same=nullptr;BodyRecent* oldest=&bodyRecent[0];
        for(auto& r:bodyRecent){if(r.body==b)same=&r;if(r.tick<oldest->tick)oldest=&r;}
        const bool recent=same&&now>=same->tick&&now-same->tick<500;
        BodyRecent* slot=same?same:oldest;
        slot->body=b;slot->tick=now;
        if(recent)return;
        for(auto& t:bodyTracks)if(!t.body) {
            t={};t.body=b;t.start=now;t.forceThisFrame=mag;
            t.mass=reinterpret_cast<float(__thiscall*)(void*)>(VA(0x4f8960))(body);
            void* bo=reinterpret_cast<void*(__thiscall*)(void*)>(VA(0x4f8880))(body);
            t.owner=reinterpret_cast<uintptr_t>(bo);
            if(bo)t.kind=reinterpret_cast<int(__cdecl*)(void*)>(VA(0x6f42d0))(bo);
            const float* c=reinterpret_cast<const float*>(static_cast<unsigned char*>(body)+0x80);
            for(int j=0;j<3;j++)t.centre[j]=c[j];
            return;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
void BodyTrackFrame(uint64_t now) {
    for(auto& t:bodyTracks) {
        if(!t.body)continue;
        const float scale=bodyPushScale.load();const float cm=scale>0?100.f/scale:1.f;
        bool ok=true;float speed=NAN,moved=NAN;
        __try {
            alignas(16) float v[4]{};
            reinterpret_cast<void*(__thiscall*)(void*,float*)>(VA(0x4f8aa0))(reinterpret_cast<void*>(t.body),v);
            const float* c=reinterpret_cast<const float*>(t.body+0x80);
            float d[3]{};for(int j=0;j<3;j++)d[j]=c[j]-t.centre[j];
            speed=std::sqrt(HandPush::Dot(v,v))*cm;moved=std::sqrt(HandPush::Dot(d,d))*cm;
        } __except(EXCEPTION_EXECUTE_HANDLER) {ok=false;}
        const bool hand=handPushLastBody.load()==t.body&&now>=handPushLastTick.load()&&now-handPushLastTick.load()<50;
        if(ok&&t.used>=0&&size_t(t.used)<sizeof(t.text)-48)
            t.used+=sprintf_s(t.text+t.used,sizeof(t.text)-t.used," %llu:%.0f/%.1f/%.0f%s",now-t.start,speed,moved,t.forceThisFrame,hand?"H":"");
        t.forceThisFrame=0;++t.frames;
        if(!ok||now>=t.start+600) {
            BodyPushLine("walk-contact owner=%08X kind=%d mass=%.1f frames=%u (ms:speedCmS/movedCm/walkForce, H=hand pushed too)%s%s",
                unsigned(t.owner),t.kind,t.mass,t.frames,t.text,ok?"":" [unreadable]");
            t={};
        }
    }
}
int __fastcall BodyOverlapHook(uintptr_t self,void*,void* hits,int max,void* shape,int flag) {
    const int found=originalBodyOverlap(self,hits,max,shape,flag);
    if(bodyPushLog&&reinterpret_cast<uintptr_t>(_ReturnAddress())==VA(0x4c53b8)) {
        BodySearchNote(self,hits,found,shape);
        BodyTrackFrame(GetTickCount64());
    }
    return found;
}
void BodyForceNote(void* body,const float* force,const float* point,const float* before,const float* after) {
    __try {
        ++bodyForceSince;
        const uint64_t t=GetTickCount64();
        if(t<bodyForceLast+100)return;
        bodyForceLast=t;
        auto* b=static_cast<unsigned char*>(body);
        const float mass=reinterpret_cast<float(__thiscall*)(void*)>(VA(0x4f8960))(body);
        int kind=-99;
        void* bo=reinterpret_cast<void*(__thiscall*)(void*)>(VA(0x4f8880))(body);
        if(bo)kind=reinterpret_cast<int(__cdecl*)(void*)>(VA(0x6f42d0))(bo);
        alignas(16) float v[4]{};
        reinterpret_cast<void*(__thiscall*)(void*,float*)>(VA(0x4f8aa0))(body,v);
        const float* c=reinterpret_cast<const float*>(b+0x80);
        const float mag=std::sqrt(force[0]*force[0]+force[1]*force[1]+force[2]*force[2]);
        const float scale=bodyPushScale.load();
        const float cm=scale>0?100.f/scale:1.f;
        float lever[3]{};for(int j=0;j<3;j++)lever[j]=point[j]-c[j];
        BodyPushLine("body-push owner=%08X kind=%d mass=%.2f force=%.2f,%.2f,%.2f magnitude=%.2f magnitudePerMass=%.3f leverCm=%.1f bodySpeedCmS=%.1f forceReachedBody=%d callsSinceLast=%u scale=%.1f",
            unsigned(reinterpret_cast<uintptr_t>(bo)),kind,mass,force[0],force[1],force[2],mag,mass>0?mag/mass:-1.f,
            std::sqrt(HandPush::Dot(lever,lever))*cm,std::sqrt(HandPush::Dot(v,v))*cm,int(memcmp(before,after,16)!=0),bodyForceSince,scale);
        bodyForceSince=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
void __fastcall BodyForceHook(void* body,void*,const float* force,const float* point) {
    const bool mine=bodyPushLog&&reinterpret_cast<uintptr_t>(_ReturnAddress())==VA(0x689e78);
    float before[4]{},after[4]{};
    if(mine)ReadSprintMemory(reinterpret_cast<uintptr_t>(body)+0xe0,before,sizeof(before));
    originalBodyForce(body,force,point);
    if(mine) {
        ReadSprintMemory(reinterpret_cast<uintptr_t>(body)+0xe0,after,sizeof(after));
        BodyForceNote(body,force,point,before,after);
        BodyTrackForce(body,force,GetTickCount64());
    }
}
std::atomic<uintptr_t> grabManager{},forgivingPlayer{};
std::atomic<uint64_t> grabStart{};
std::atomic<bool> forgivingAimLog{}; // [VR] ForgivingAimLog=1 writes its diagnostic lines
InteractionSurfaceTrace::Recorder surfaceTrace;
std::atomic<uint64_t> surfaceLadderTick{};
bool surfaceLogRequested{};
thread_local LadderTrace::Palms ladderPalms{};
thread_local bool ladderLeftTracked{};
// [VR] InteractionTimingLog=1: DeusExHRVR-interaction-timing.log, replaced each launch,
// one summary a second plus carry start/end, at most 3600 lines. Off by default.
std::atomic<bool> restartTiming{},interactionTimingLog{};bool timingStarted{};
InteractionTiming::Second timingSecond;
uint64_t timingLast{},timingNextWrite{};unsigned timingLines{};double timingMicros{};
std::atomic<unsigned> timingHandItemMoved{},timingHandItemSkipped{},timingHandItemPull{};
std::atomic<unsigned> timingThrowCalls{},timingThrowApplied{};std::atomic<uint64_t> timingThrowLast{};
uint64_t TimingNow(){LARGE_INTEGER v{};QueryPerformanceCounter(&v);return uint64_t(v.QuadPart);}
void TimingLine(const char* text) {
    if(!interactionTimingLog||timingLines>=3600)return;
    FILE* f{};
    if(LogState::open(8,&f,"DeusExHRVR-interaction-timing.log",timingStarted?"a":"w"))return;
    timingStarted=true;++timingLines;
    fprintf(f,"%llu %s\n",GetTickCount64(),text);LogState::close(8,f,timingLines>=3600);
}
float forgivingTan=.26795f;
ForgivingAim::Selector forgivingSelector;
thread_local bool forgivingRayActive{};
thread_local uintptr_t forgivingSelected{};
thread_local float forgivingSelectedPoint[3]{};
thread_local CameraMath::Matrix forgivingRay;
unsigned forgivingFaults{};
// [VR] InteractionFromEye=0 asks the game only from the hand.
bool interactionFromEye{};
// What the game's line met in this update, for the interaction log.
thread_local bool pathHitSeen{};
thread_local uintptr_t pathHitOwner{};
// The barrel's line while a gun is in the right hand; written once a frame by
// UpdateHandPointers so the interaction search makes no extra engine calls.
CameraMath::Matrix barrelLine; // stateMutex
uint64_t barrelLineTick{};     // stateMutex
// One hand's interaction line: the barrel, or the visible palm along the fingers.
// Falls back to the aim pose whenever the hand's pose is unavailable.
bool InteractionLine(DirectionConfig::Source source,CameraMath::Matrix& result) {
    if(!DirectionWorld(source,result))return false;
    // The game only follows this line through the forgiving-aim update.
    if(!interactionFromHand||!forgivingAimEnabled||!interactionProbesReady||
       (source!=DirectionConfig::Source::Controller&&source!=DirectionConfig::Source::LeftController))return true;
    const bool left=source==DirectionConfig::Source::LeftController;
    std::lock_guard lock(stateMutex);
    const auto now=GetTickCount64();
    // The barrel belongs to the gun hand (the left one in left-handed mode).
    if(left==leftHanded&&barrelLineTick&&now>=barrelLineTick&&now-barrelLineTick<100){result=barrelLine;return true;}
    const auto& grip=left?current.tracking.leftGrip:current.tracking.rightGrip;
    if(!grip.valid)return true;
    const auto baseWorld=(current.nativeHeading||coverCamera.held||current.heightOffset!=0)?current.controllerBase:RenderBase(current.originalWorld);
    const auto hand=CameraMath::HeadWorld(baseWorld,reference,grip.pose,current.scale);
    float origin[3],dir[3];
    if(!HandPointer::Line(hand.m,left,interactionHandTilt,origin,dir))return true;
    const float target[3]={origin[0]+dir[0],origin[1]+dir[1],origin[2]+dir[2]};
    CameraMath::Matrix line;
    if(ForgivingAim::RayMatrix(result,origin,target,line))result=line;
    return true;
}
// The interaction ray: steered onto the chosen object, otherwise the setting's.
bool InteractionWorld(CameraMath::Matrix& target,uintptr_t manager=0) {
    const auto source=forgivingRayActive&&forgivingSelector.LastPlan().hand==1?
        DirectionConfig::Source::LeftController:InteractionSource();
    // Validate the selected hand, preserving DirectionWorld's shared game,
    // freshness and manager guards even when using a prepared interaction ray.
    if(!DirectionWorld(source,target,nullptr,manager))return false;
    if(forgivingRayActive)target=forgivingRay;
    return true;
}
using InteractionResolve=void*(__cdecl*)(void*,void**);
using InteractionEvent=void*(__thiscall*)(void*,void*,void*,void*,void*,void*);
InteractionResolve originalInteractionResolve{};
InteractionEvent originalInteractionEvent{};
uintptr_t VA(uintptr_t preferred);
struct ThroughHit {void* object{};float point[4]{};};
// The owner of a physics object, if it is a usable item.
uintptr_t UsableOwnerRaw(void* object) {
    __try {
        void* descriptor{};
        const auto owner=reinterpret_cast<uintptr_t>(originalInteractionResolve(object,&descriptor));
        if(!owner||!descriptor)return 0;
        const auto* d=static_cast<const unsigned char*>(descriptor);
        return *reinterpret_cast<const uint32_t*>(d)&&d[0x10]?owner:0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
}
// The same line, mask and filter as the game's, with extra items ignored.
bool ThroughCastRaw(uint32_t mask,const unsigned char* startRaw,const unsigned char* endRaw,void** ignored,unsigned count,bool gameFilter,ThroughHit& out) {
    using Query=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void**,unsigned);
    using SetFilter=void(__thiscall*)(void*,void*);
    void* world{};bool filterSet=false,ok=false;uintptr_t savedFilter{};
    auto* chain=reinterpret_cast<uintptr_t*>(VA(0x1c7cc30));
    alignas(16) unsigned char hit[0x200];
    alignas(16) float start[4],end[4];
    __try {
        memcpy(start,startRaw,sizeof(start));memcpy(end,endRaw,sizeof(end));
        memset(hit,0,sizeof(hit));
        world=*reinterpret_cast<void**>(VA(0x1c7bf64));
        if(!world)return false;
        if(gameFilter) {
            savedFilter=*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(world)+0x2328);
            *chain=savedFilter;
            reinterpret_cast<SetFilter>(VA(0x4c7660))(world,reinterpret_cast<void*>(VA(0x689050)));
            filterSet=true;
        }
        const auto query=reinterpret_cast<Query>((*reinterpret_cast<uintptr_t**>(world))[0x54/4]);
        const bool contact=query(world,mask,start,end,hit,ignored,count);
        if(contact&&*reinterpret_cast<const uint32_t*>(hit)==2&&*reinterpret_cast<void**>(hit+0x0c)) {
            out.object=*reinterpret_cast<void**>(hit+0x0c);
            memcpy(out.point,hit+0x10,sizeof(out.point));
            ok=true;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=false;}
    __try {
        if(filterSet){reinterpret_cast<SetFilter>(VA(0x4c7660))(world,reinterpret_cast<void*>(savedFilter));*chain=0;}
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=false;}
    return ok;
}
bool ThroughCommitRaw(unsigned char* frame,const ThroughHit& hit) {
    __try {
        memcpy(frame+0xcc,&hit.object,sizeof(hit.object));
        memcpy(frame+0xd0,hit.point,sizeof(hit.point));
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// On success the game's own hit record holds the real hit on the item under the hand.
bool ReachTouchedItem(unsigned char* frame,uint32_t mask,bool gameFilter,uintptr_t target,void*& object) {
    const auto first=UsableOwnerRaw(object);
    if(!first||first==target)return false;
    uintptr_t ids[ForgivingAim::MaxThrough+1]{forgivingPlayer.load()};
    if(!ids[0])return false;
    ThroughHit last{};unsigned passed=0;
    const bool reached=ForgivingAim::ReachThrough(target,first,ids,1,ForgivingAim::MaxThrough+1,[&](uintptr_t* list,unsigned count,uintptr_t& next) {
        if(!ThroughCastRaw(mask,frame+0x60,frame+0x30,reinterpret_cast<void**>(list),count,gameFilter,last))return false;
        next=UsableOwnerRaw(last.object);
        return true;
    },&passed);
    if(!reached||!ThroughCommitRaw(frame,last))return false;
    object=last.object;
    if(passed>contactThrough)contactThrough=passed;
    return true;
}
void* __cdecl InteractionResolveHook(void* object,void** descriptor){
    auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    auto frame=static_cast<const unsigned char*>(_AddressOfReturnAddress())+3*sizeof(void*);
    // Observe the real hit only. Substituting a different physics object here
    // leaves the caller's hit point and obstruction checks referring to the old one.
    const bool lineSite=caller==base+0x68a100-0x400000||caller==base+0x68a2b5-0x400000||caller==base+0x68a3b5-0x400000;
    if(lineSite&&handThroughItems&&senseQueries&&forgivingRayActive&&object) {
        const auto& plan=forgivingSelector.LastPlan();
        if(plan.aimed&&plan.touch)
            ReachTouchedItem(const_cast<unsigned char*>(frame),caller==base+0x68a3b5-0x400000?0x84249983u:0x84a49983u,
                caller==base+0x68a2b5-0x400000,plan.owner,object);
    }
    auto result=originalInteractionResolve(object,descriptor);
    if(lineSite&&senseQueries){pathHitSeen=true;pathHitOwner=reinterpret_cast<uintptr_t>(result);}
    if(interactionSample.active&&interactionSample.count<4&&
       (caller==base+0x68a100-0x400000||caller==base+0x68a2b5-0x400000)){
        auto& hit=interactionSample.hits[interactionSample.count++];
        hit.site=caller-base+0x400000;hit.object=reinterpret_cast<uintptr_t>(result);
        if(result&&descriptor&&*descriptor){hit.descriptor=reinterpret_cast<uintptr_t>(*descriptor);InteractionDiagnostics::ReadHit(&hit,frame,*descriptor);}
    }
    return result;
}
void* __fastcall InteractionEventHook(void* out,void*,void* object,void* descriptor,void* point,void* player,void* manager){
    auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    auto result=originalInteractionEvent(out,object,descriptor,point,player,manager);
    const bool selection=caller==base+0x68a180-0x400000||caller==base+0x68a783-0x400000;
    if(selection&&senseQueries&&point) {
        forgivingSelected=reinterpret_cast<uintptr_t>(object);
        memcpy(forgivingSelectedPoint,point,sizeof(forgivingSelectedPoint));
    }
    if(interactionSample.active&&selection){
        interactionSample.selected=true;interactionSample.selectedObject=reinterpret_cast<uintptr_t>(object);
    }
    return result;
}
uintptr_t VA(uintptr_t preferred);
// The game announces a grab's start (0x53) and end (0x54) with the name GrabObject.
using GrabDispatch=int(__cdecl*)(int,void*,void*);
GrabDispatch originalGrabDispatch{};
int __cdecl GrabDispatchHook(int id,void* value,void* key) {
    if((id==0x53||id==0x54)&&reinterpret_cast<uintptr_t>(value)==VA(0xaa6124)&&
       key&&reinterpret_cast<uintptr_t>(key)==forgivingPlayer.load()) {
        if(id==0x53){
            // Changing method while already carrying must not swap triggers mid-grab.
            carryUsesHandControls=leftCarryThrow&&carryHandPreference.load();
            grabLeft=GamepadBridge::LastInteractWasLeft();grabStart=GetTickCount64();
            // Freeze the accepted hit at grab start. Selection continues updating
            // while carrying and must not replace this object's contact point.
            carriedGrabPointValid=CarriedHand::Fresh(grabStart.load(),carrySurfaceTick);
            memcpy(carriedGrabPoint,carrySurfacePoint,sizeof(carriedGrabPoint));
            carriedGrabOwner=carrySurfaceOwner;
            carriedContactTried=carriedContactValid=false;carriedContactBody=0;carriedPlacementLogCount[0]=carriedPlacementLogCount[1]=0;
            grabActive=true;
        }
        else grabActive=false;
        if(interactionTimingLog)TimingLine(id==0x53?"carry start":"carry end");
        if(forgivingAimLog) {
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"left carry %s leftHand=%d\n",id==0x53?"start":"end",int(grabLeft.load()));fclose(f);}
        }
    }
    return originalGrabDispatch(id,value,key);
}
// The player's grab object, learned from the game's own target message.
void GrabNoteManager(void* self,void* message) {
    __try {
        const auto handle=*reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(self)+0x10);
        if(handle==0x7fffffff)return;
        const auto owner=reinterpret_cast<uintptr_t(__cdecl*)(uint32_t)>(VA(0x6082a0))(handle);
        if(owner&&owner==*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(message)+0x20)&&owner==forgivingPlayer.load())
            grabManager=reinterpret_cast<uintptr_t>(self);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
using GrabTarget=void(__thiscall*)(void*,void*);
GrabTarget originalGrabTarget{};
void __fastcall GrabTargetHook(void* self,void*,void* message) {
    if(senseQueries&&message)GrabNoteManager(self,message);
    originalGrabTarget(self,message);
}
int GrabStateRaw(uintptr_t manager) {
    __try {return *reinterpret_cast<int*>(manager+0x128);}
    __except(EXCEPTION_EXECUTE_HANDLER) {return -1;}
}
// Safety net if an end announcement is ever missed: states 0 and 1 mean nothing is held.
void GrabTick(uint64_t now) {
    if(!grabActive.load()||now-grabStart.load()<500)return;
    const auto manager=grabManager.load();
    if(!manager)return;
    const int state=GrabStateRaw(manager);
    if(state==0||state==1)grabActive=false;
}
using CarriedDirection=float*(__cdecl*)(float*,float,float);
CarriedDirection originalCarriedDirection{};
float* __cdecl CarriedDirectionHook(float* out,float pitchScale,float pitchBias) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress())-base+0x400000;
    auto result=originalCarriedDirection(out,pitchScale,pitchBias);
    const bool site=CarriedThrowAim::Caller(caller);
    bool applied=false;
    if(carriedThrowAim&&result&&grabActive.load()&&site) {
        CameraMath::Matrix hand;
        // The hand that began the grab owns the throw until that grab ends.
        // Aim only: do not move the object, change strength or use swing velocity.
        if(DirectionWorld(grabLeft.load()?DirectionConfig::Source::LeftController:DirectionConfig::Source::Controller,hand))
            applied=CarriedThrowAim::Direction(result,hand.m+8);
    }
    if(interactionTimingLog&&site) {
        ++timingThrowCalls;
        if(applied)++timingThrowApplied;
        const auto now=GetTickCount64();
        const auto last=timingThrowLast.exchange(now);
        if(CarriedThrowAim::NewBurst(now,last))TimingLine(applied?"throw code applied":"throw code ran, not applied");
    }
    return result;
}
using CarriedSetPosition=void*(__thiscall*)(void*,const float*);
CarriedSetPosition originalCarriedSetPosition{};
bool CarriedBodyRaw(uintptr_t manager,unsigned offset,int& state,uintptr_t& body) {
    __try {
        state=*reinterpret_cast<int*>(manager+0x128);
        body=*reinterpret_cast<uintptr_t*>(manager+offset);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Native physics vectors and quaternions are aligned 16-byte values. 0x4CECB0
// is the game's quaternion/vector transform, also used by 0x4FD4C0 for pivots.
bool CarriedRotateRaw(const float* rotation,const float* vector,float* out,bool inverse=false) {
    __try {
        alignas(16) float q[4],v[4]{vector[0],vector[1],vector[2],0},r[4]{};
        memcpy(q,rotation,sizeof(q));
        float n=0;for(int i=0;i<4;i++){if(!std::isfinite(q[i]))return false;n+=q[i]*q[i];}
        if(std::abs(n-1.f)>.02f)return false;
        if(inverse)for(int i=0;i<3;i++)q[i]=-q[i];
        reinterpret_cast<void*(__thiscall*)(void*,float*,const float*)>(VA(0x4cecb0))(q,r,v);
        for(int i=0;i<3;i++){if(!std::isfinite(r[i]))return false;out[i]=r[i];}
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
#include "CarryAttachmentRuntime.inl"

bool CarriedGeometryRaw(uintptr_t manager,uintptr_t caller,const float* native,float scale,
                        float* contact,float* anchor) {
    __try {
        const auto body=*reinterpret_cast<uintptr_t*>(manager+0xa0);
        if(!body)return false;
        const auto* center=reinterpret_cast<const float*>(body+0x80);
        const auto* rotation=reinterpret_cast<const float*>(body+0x90);
        if(!carriedContactTried) {
            carriedContactTried=true;carriedContactBody=body;
            const auto handle=*reinterpret_cast<uint32_t*>(manager+0x14);
            const auto owner=handle==0x7fffffff?0:reinterpret_cast<uintptr_t(__cdecl*)(uint32_t)>(VA(0x6082a0))(handle);
            float offset[3]{};
            carriedContactValid=carriedGrabPointValid&&owner&&owner==carriedGrabOwner&&
                CarriedHand::Contact(carriedGrabPoint,center,scale,offset)&&
                CarriedRotateRaw(rotation,offset,carriedLocalContact,true);
            if(interactionTimingLog)TimingLine(carriedContactValid?"carry contact captured":"carry contact unavailable; using palm offset");
        }
        if(!carriedContactValid||body!=carriedContactBody)return false;
        // Attached call 0x66055E takes [esp+60h]; its next rotation call takes
        // [esp+40h]. Use that upcoming rotation, not last frame's body rotation.
        if(caller==CarriedHand::HoldReturn)rotation=native-8;
        if(!CarriedRotateRaw(rotation,carriedLocalContact,contact))return false;
        if(caller==CarriedHand::PullReturn) {
            const auto constraint=*reinterpret_cast<uintptr_t*>(manager+0x9c);
            // 0x4FD4C0 = body.position + rotate(body.rotation, constraint+0x10).
            if(!constraint||*reinterpret_cast<uintptr_t*>(constraint+0x160)!=body)return false;
            if(!CarriedRotateRaw(rotation,reinterpret_cast<const float*>(constraint+0x10),anchor))return false;
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
bool CarriedHandTarget(uintptr_t manager,int state,uintptr_t caller,bool left,const float* native,float* out) {
    if(carriedAttachmentReady&&CarriedHand::BoxState(state)&&caller==CarriedHand::PullReturn) {
        CameraMath::Matrix target{};alignas(16) float q[4]{};
        bool fitted{};
        if(AttachmentPose(manager,target,q,fitted)&&AttachmentPullRaw(manager,target,q,native,out)){
            if(fitted)boxDisplay.publish(attachmentFit,GetTickCount64(),grabStart.load());
            return true;
        }
    }
    float palm[3]{},direction[3]{},scale{};
    if(!HandPosition(left,palm))return false;
    {
        std::lock_guard lock(stateMutex);
        const auto& grip=left?current.tracking.leftGrip:current.tracking.rightGrip;
        if(!grip.valid)return false;
        const auto baseWorld=(current.nativeHeading||coverCamera.held||current.heightOffset!=0)?current.controllerBase:RenderBase(current.originalWorld);
        const auto world=CameraMath::HeadWorld(baseWorld,reference,grip.pose,current.scale);
        for(int i=0;i<3;i++)direction[i]=world.m[i]*(left?1.f:-1.f);
        scale=current.scale;
    }
    if(!std::isfinite(scale)||scale<=0)return false;
    float contact[3]{},anchor[3]{};
    const bool body=state==7;
    const bool measured=!body&&CarriedGeometryRaw(manager,caller,native,scale,contact,anchor);
    // Move only the ragdoll's existing drag handle, never its body's origin.
    const bool moved=body?CarriedHand::Target(palm,direction,0,native,CarriedHand::MaxJumpMetres*scale,out):
        measured?CarriedHand::ContactTarget(palm,contact,anchor,carriedItemHandMetres*scale,native,CarriedHand::MaxJumpMetres*scale,out):
        CarriedHand::Target(palm,direction,(CarriedHand::DefaultExtentMetres+carriedItemHandMetres)*scale,native,CarriedHand::MaxJumpMetres*scale,out);
    const unsigned logSite=caller==CarriedHand::PullReturn?0:1;
    if(interactionTimingLog&&carriedPlacementLogCount[logSite]<6) {
        ++carriedPlacementLogCount[logSite];
        char line[512]{};
        sprintf_s(line,"carry placement state=%d site=%s mode=%s moved=%d scale=%.2f palm=%.2f,%.2f,%.2f native=%.2f,%.2f,%.2f target=%.2f,%.2f,%.2f contact=%.2f,%.2f,%.2f anchor=%.2f,%.2f,%.2f",
            state,caller==CarriedHand::PullReturn?"pull":"hold",body?"body":measured?"surface":"fallback",int(moved),scale,
            palm[0],palm[1],palm[2],native[0],native[1],native[2],out[0],out[1],out[2],
            contact[0],contact[1],contact[2],anchor[0],anchor[1],anchor[2]);
        TimingLine(line);
    }
    return moved;
}
void* __fastcall CarriedPositionHook(void* self,void*,const float* position) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress())-base+0x400000;
    if(caller==CarriedHand::HoldReturn&&attachmentTargetApplied&&attachmentUpdate&&
       reinterpret_cast<uintptr_t>(self)==attachmentBody)return originalCarriedSetPosition(self,position);
    if(carriedItemAtHand&&position&&CarriedHand::Site(caller)&&grabActive.load()) {
        const auto manager=grabManager.load();
        int state=-1;uintptr_t body{};
        if(manager&&CarriedBodyRaw(manager,CarriedHand::BodyOffset(caller),state,body)&&
           CarriedHand::Supported(state,caller)&&body==reinterpret_cast<uintptr_t>(self)) {
            alignas(16) float moved[4]{position[0],position[1],position[2],position[3]};
            if(CarriedHandTarget(manager,state,caller,grabLeft.load(),position,moved)) {
                if(interactionTimingLog){++timingHandItemMoved;if(CarriedHand::ReplaceCallerTarget(caller))++timingHandItemPull;}
                if(CarriedHand::ReplaceCallerTarget(caller)) {
                    memcpy(const_cast<float*>(position),moved,3*sizeof(float));
                    return originalCarriedSetPosition(self,position);
                }
                return originalCarriedSetPosition(self,moved);
            }
            if(interactionTimingLog)++timingHandItemSkipped;
        }
    }
    return originalCarriedSetPosition(self,position);
}
// Observe the game's own validation once. Never initiate a climb or call the
// validator ourselves. It writes internal state even on some rejections.
using LadderValidator=unsigned char(__thiscall*)(void*,void*,void*,void*);
LadderValidator originalLadderValidator{};
void CopyLadderCheck(void* self,void* slot,void* entry,LadderTrace::Check& c){
    __try {
        auto* owner=*static_cast<unsigned char**>(self);
        if(owner)c.actor=*reinterpret_cast<uintptr_t*>(owner+0x20);
        c.local=c.actor&&c.actor==forgivingPlayer.load();
        auto* object=*static_cast<unsigned char**>(slot);
        c.id=reinterpret_cast<uintptr_t>(object);
        if(!c.accepted||!c.local||!object)return;
        memcpy(&c.entry,entry,sizeof(c.entry));
        c.output=LadderTrace::finitePoint(c.entry);
        // Successful validation read indices 0 and 1 via 0x612D00.
        // Mirror its optional 0x4C7D70 transform on copied values only.
        auto* data=*reinterpret_cast<unsigned char**>(object+0x10);
        if(!data)return;
        auto* points=*reinterpret_cast<unsigned char**>(data+0x30);
        if(!points)return;
        memcpy(&c.a,points+16,sizeof(c.a));memcpy(&c.b,points+32,sizeof(c.b));
        auto* parent=*reinterpret_cast<unsigned char**>(object+0x0c);
        if(parent&&*reinterpret_cast<uintptr_t*>(parent+0x2e8)){
            auto* matrices=*reinterpret_cast<float**>(parent+0xb0);
            const int index=*reinterpret_cast<int16_t*>(data+8);
            if(!matrices||index<0)return;
            const auto* m=matrices+16*index;
            c.a=LadderTrace::transform(c.a,m);c.b=LadderTrace::transform(c.b,m);
        }
        c.points=LadderTrace::finitePoint(c.a)&&LadderTrace::finitePoint(c.b);
    } __except(EXCEPTION_EXECUTE_HANDLER){c.fault=true;c.points=false;}
}
uintptr_t LadderActor(void* self){
    __try {
        auto* owner=*static_cast<unsigned char**>(self);
        return owner?*reinterpret_cast<uintptr_t*>(owner+0x20):0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
unsigned char __fastcall LadderValidatorHook(void* self,void*,void* slot,void* entry,void* direction){
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress())-base+0x400000;
    const auto accepted=originalLadderValidator(self,slot,entry,direction);
    if(caller-5==LadderGrip::Gate::Request&&LadderGrip::gate.enabled.load()){
        const auto actor=LadderActor(self);
        if(!actor)LadderGrip::gate.reset();
        else if(actor==forgivingPlayer.load())LadderGrip::gate.observe(GetTickCount64(),actor,accepted!=0);
    }
    if(LadderTrace::log.active.load()){
        LadderTrace::Check c{};c.site=caller-5;c.accepted=accepted!=0;
        const auto now=GetTickCount64();
        CopyLadderCheck(self,slot,entry,c);
        LadderTrace::log.native(now,c);
    }
    return accepted;
}
bool InstallLadderValidator(){
    auto ladderTarget=reinterpret_cast<void*>(VA(0x69a2d0));
    if(memcmp(reinterpret_cast<void*>(VA(0x69a2d0)),"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x54\x8b\x45\x10",12)||
       memcmp(reinterpret_cast<void*>(VA(0x69aa04)),"\xe8\xc7\xf8\xff\xff\x84\xc0",7)||
       memcmp(reinterpret_cast<void*>(VA(0x69aa5d)),"\xe8\x6e\xf8\xff\xff\x84\xc0",7)||
       memcmp(reinterpret_cast<void*>(VA(0x69a5c6)),"\xe8\x05\xfd\xff\xff\x84\xc0",7)||
       memcmp(reinterpret_cast<void*>(VA(0x69a7e0)),"\xe8\xeb\xfa\xff\xff\x84\xc0",7)||
       memcmp(reinterpret_cast<void*>(VA(0x612d00)),"\x55\x8b\xec\x83\xe4\xf0\x8b\x51\x10\x8b\x45\x0c",12))return false;
    if(MH_CreateHook(ladderTarget,(void*)&LadderValidatorHook,(void**)&originalLadderValidator)!=MH_OK)return false;
    if(MH_EnableHook(ladderTarget)==MH_OK)return true;
    MH_RemoveHook(ladderTarget);return false;
}
void InstallInteractionProbes(){
    wchar_t diagConfig[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,diagConfig,nullptr);
    LogState::displayOverride=GetPrivateProfileIntW(L"VR",L"DisplayFollowLog",0,diagConfig)!=0;
    devObservers=GetPrivateProfileIntW(L"VR",L"DeveloperMenu",0,diagConfig)!=0;
    SaveNotices::start(diagConfig,devObservers,base);
    WaterEffects::install(diagConfig,devObservers,base);
    interactionDiagLog=GetPrivateProfileIntW(L"VR",L"InteractionDiagnosticLog",0,diagConfig)!=0;
    forgivingAimEnabled=GetPrivateProfileIntW(L"VR",L"ForgivingAim",1,diagConfig)!=0;
    counterAssist=GetPrivateProfileIntW(L"VR",L"CounterInteractionAssist",1,diagConfig)!=0;
    forgivingSelector.ConfigureContact(
        GetPrivateProfileIntW(L"VR",L"HandContactStableHand",1,diagConfig)!=0,
        GetPrivateProfileIntW(L"VR",L"HandContactRetry",1,diagConfig)!=0);
    forgivingAimLog=GetPrivateProfileIntW(L"VR",L"ForgivingAimLog",0,diagConfig)!=0;
    surfaceLogRequested=GetPrivateProfileIntW(L"VR",L"InteractionSurfaceLog",0,diagConfig)!=0;
    surfaceTrace.start(surfaceLogRequested&&forgivingAimEnabled);
    interactionTimingLog=GetPrivateProfileIntW(L"VR",L"InteractionTimingLog",0,diagConfig)!=0;
    {
        LARGE_INTEGER rate{};QueryPerformanceFrequency(&rate);
        if(rate.QuadPart>0){timingMicros=1000000./double(rate.QuadPart);if(interactionTimingLog)TimingLine("started");}
        else interactionTimingLog=false;
    }
    interactionFromEye=GetPrivateProfileIntW(L"VR",L"InteractionFromEye",1,diagConfig)!=0;
    objectHitSoundReady=ObjectHitSound::Matches(base);
    objectHitSound=objectHitSoundReady&&GetPrivateProfileIntW(L"VR",L"ObjectHitSound",1,diagConfig)!=0;
    objectHitSoundStrength=std::clamp(int(GetPrivateProfileIntW(L"VR",L"ObjectHitSoundStrength",ObjectHitSound::DefaultStrengthPercent,diagConfig)),ObjectHitSound::MinStrengthPercent,ObjectHitSound::MaxStrengthPercent);
    hitHaptics=GetPrivateProfileIntW(L"VR",L"HitHaptics",1,diagConfig)!=0;
    objectHitHaptics=GetPrivateProfileIntW(L"VR",L"ObjectHitHaptics",1,diagConfig)!=0;
    hitHapticsPercent=HitHaptics::ClampPercent(int(GetPrivateProfileIntW(L"VR",L"HitHapticsStrength",HitHaptics::DefaultPercent,diagConfig)));
    leftCarryThrow=GetPrivateProfileIntW(L"VR",L"LeftHandCarryThrow",1,diagConfig)!=0;
    carriedThrowAim=GetPrivateProfileIntW(L"VR",L"CarriedThrowAim",1,diagConfig)!=0;
    carriedItemAtHand=GetPrivateProfileIntW(L"VR",L"CarriedItemAtHand",1,diagConfig)!=0;
    {
        wchar_t carryText[32]{};GetPrivateProfileStringW(L"VR",L"CarriedItemHandCm",L"3",carryText,32,diagConfig);
        const float cm=float(_wtof(carryText));
        if(std::isfinite(cm)&&cm>=0.f&&cm<=40.f)carriedItemHandMetres=cm*.01f;
    }
    handContact=GetPrivateProfileIntW(L"VR",L"HandContactInteract",1,diagConfig)!=0;
    handPush=GetPrivateProfileIntW(L"VR",L"HandPush",1,diagConfig)!=0; // on by default from v0.8.1
    handPushLog=GetPrivateProfileIntW(L"VR",L"HandPushLog",0,diagConfig)!=0;
    weaponPush=GetPrivateProfileIntW(L"VR",L"WeaponPush",1,diagConfig)!=0;
    handPushReady=(handPush||weaponPush)&&HandPushNative::Matches(base);
    {
        wchar_t pushText[32]{};GetPrivateProfileStringW(L"VR",L"HandPushCm",L"8",pushText,32,diagConfig);
        const float cm=float(_wtof(pushText));
        if(std::isfinite(cm)&&cm>=3.f&&cm<=20.f)handPushRadiusMetres=cm*.01f;
        wchar_t strengthText[32]{};GetPrivateProfileStringW(L"VR",L"HandPushStrength",L"1",strengthText,32,diagConfig);
        const float strength=float(_wtof(strengthText));
        if(std::isfinite(strength)&&strength>=.25f&&strength<=4.f)handPushStrength=strength;
        handPushShove=GetPrivateProfileIntW(L"VR",L"HandPushShove",1,diagConfig)!=0;
    }
    handPunch=GetPrivateProfileIntW(L"VR",L"HandPunch",0,diagConfig)!=0;
    handPunchCivilians=GetPrivateProfileIntW(L"VR",L"HandPunchCivilians",1,diagConfig)!=0;
    RefreshStoryProtection(diagConfig);
    handPunchBody=GetPrivateProfileIntW(L"VR",L"HandPunchBody",1,diagConfig)!=0;
    weaponHit=GetPrivateProfileIntW(L"VR",L"WeaponHit",0,diagConfig)!=0;
    weaponHitLethal=GetPrivateProfileIntW(L"VR",L"WeaponHitLethal",1,diagConfig)!=0;
    handPunchLog=GetPrivateProfileIntW(L"VR",L"HandPunchLog",0,diagConfig)!=0;
    handNpcBump=GetPrivateProfileIntW(L"VR",L"HandNpcBump",0,diagConfig)!=0;
    handTakedownLog=GetPrivateProfileIntW(L"VR",L"HandTakedownLog",0,diagConfig)!=0;
    handKnockdown=GetPrivateProfileIntW(L"VR",L"HandKnockdown",1,diagConfig)!=0;
    handKnockdownNoEnergy=handKnockdown&&GetPrivateProfileIntW(L"VR",L"HandKnockdownNoEnergy",1,diagConfig)!=0;
    handKnockdownStayPut=handKnockdown&&GetPrivateProfileIntW(L"VR",L"HandKnockdownStayPut",1,diagConfig)!=0;
    handKnockdownMidEnd=handKnockdown&&GetPrivateProfileIntW(L"VR",L"HandKnockdownMidEnd",1,diagConfig)!=0;
    handShoveWake=handKnockdown&&GetPrivateProfileIntW(L"VR",L"HandShoveWake",1,diagConfig)!=0;
    handShovePause=handShoveWake&&GetPrivateProfileIntW(L"VR",L"HandShovePause",1,diagConfig)!=0;
    handShoveRepeat=handShoveWake&&GetPrivateProfileIntW(L"VR",L"HandShoveRepeat",1,diagConfig)!=0;
    handShoveIdle=handShoveWake&&GetPrivateProfileIntW(L"VR",L"HandShoveIdle",1,diagConfig)!=0;
    handHitTakedowns=handKnockdown||GetPrivateProfileIntW(L"VR",L"HandHitTakedowns",0,diagConfig)!=0;
    {
        wchar_t punchText[32]{};GetPrivateProfileStringW(L"VR",L"HandPunchSpeed",L"4",punchText,32,diagConfig);
        const float speed=float(_wtof(punchText));
        if(std::isfinite(speed)&&speed>=HandPunch::MinSpeedMetres&&speed<=HandPunch::MaxSpeedMetres)handPunchSpeed=speed;
        wchar_t reachText[32]{};GetPrivateProfileStringW(L"VR",L"HandPunchReachCm",L"35",reachText,32,diagConfig);
        const float reach=float(_wtof(reachText));
        if(std::isfinite(reach)&&reach>=20.f&&reach<=60.f)handPunchReach=reach*.01f;
    }
    // Hooked when off too, doing nothing, so the VR menu can turn it on while playing.
    handPunchReady=InstallHandPunch();
    InstallSoundTrace();
    bodyPushLog=GetPrivateProfileIntW(L"VR",L"BodyPushLog",0,diagConfig)!=0;
    if((devObservers||bodyPushLog)&&HandPushNative::Matches(base)) {
        // Observation only: the game's own walk-into-object search and push.
        auto overlap=reinterpret_cast<void*>(base+0x50f1c0-0x400000);
        auto force=reinterpret_cast<void*>(base+0x4f9020-0x400000);
        const bool callers=!memcmp(reinterpret_cast<void*>(base+0x4c53b3-0x400000),"\xe8",1)&&
            !memcmp(reinterpret_cast<void*>(base+0x689e73-0x400000),"\xe8",1);
        if(callers&&MH_CreateHook(overlap,(void*)&BodyOverlapHook,(void**)&originalBodyOverlap)==MH_OK) {
            if(MH_CreateHook(force,(void*)&BodyForceHook,(void**)&originalBodyForce)==MH_OK)
                bodyPushReady=MH_EnableHook(overlap)==MH_OK&&MH_EnableHook(force)==MH_OK;
        }
        BodyPushLine("startup bodyPushLog=1 hooks=%d",int(bodyPushReady));
    }
    handContactExact=handContact&&GetPrivateProfileIntW(L"VR",L"HandContactExact",1,diagConfig)!=0;
    {
        wchar_t contactText[32]{};GetPrivateProfileStringW(L"VR",L"HandContactCm",L"15",contactText,32,diagConfig);
        const float cm=float(_wtof(contactText));
        if(std::isfinite(cm)&&cm>=5.f&&cm<=40.f)handContactMetres=cm*.01f;
    }
    interactionFromHand=GetPrivateProfileIntW(L"VR",L"InteractionFromHand",1,diagConfig)!=0;
    {
        wchar_t tiltText[32]{};GetPrivateProfileStringW(L"VR",L"InteractionHandTiltDegrees",L"15",tiltText,32,diagConfig);
        const float tilt=float(_wtof(tiltText));
        if(std::isfinite(tilt)&&tilt>=-30.f&&tilt<=60.f)interactionHandTilt=tilt;
    }
    twoHandedWeapons=GetPrivateProfileIntW(L"VR",L"TwoHandedWeapons",1,diagConfig)!=0;
    twoHandedLog=twoHandedWeapons&&GetPrivateProfileIntW(L"VR",L"TwoHandedWeaponsLog",0,diagConfig)!=0;
    twoHandedAim=twoHandedWeapons&&GetPrivateProfileIntW(L"VR",L"TwoHandedAim",1,diagConfig)!=0;
    leftHanded=GetPrivateProfileIntW(L"VR",L"LeftHanded",0,diagConfig)!=0;
    wantLeftLog=GetPrivateProfileIntW(L"VR",L"LeftHandedLog",0,diagConfig)!=0;
    leftHandedLog=leftHanded&&wantLeftLog;
    leftHandedScopeMirror=GetPrivateProfileIntW(L"VR",L"LeftHandedScopeMirror",1,diagConfig)!=0;
    scopeKeepsAim=GetPrivateProfileIntW(L"VR",L"ScopeKeepsAim",1,diagConfig)!=0;
    scopeKeepsAimLog=GetPrivateProfileIntW(L"VR",L"ScopeKeepsAimLog",0,diagConfig)!=0;
    scopeGestureLog=GetPrivateProfileIntW(L"VR",L"ScopeGestureLog",0,diagConfig)!=0;
    scopeGestureBarrel=GetPrivateProfileIntW(L"VR",L"ScopeGestureBarrel",1,diagConfig)!=0;
    scopeLevelWithHead=GetPrivateProfileIntW(L"VR",L"ScopeLevelWithHead",1,diagConfig)!=0;
    if(leftHanded) {
        ModelHandAlignment::swapHands=true; // two-handed weapons work in its mirror world
        ModelWristHud::swapWrists=true;     // the wrist HUD pieces change wrists
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"leftHanded active=1 method=poseMirror\n");fclose(f);}
    }
    float forgivingDegrees=15.f;
    {
        wchar_t degreesText[32]{};GetPrivateProfileStringW(L"VR",L"ForgivingAimDegrees",L"15",degreesText,32,diagConfig);
        const float value=float(_wtof(degreesText));
        if(std::isfinite(value)&&value>=3.f&&value<=40.f)forgivingDegrees=value;
    }
    forgivingTan=std::tan(forgivingDegrees*.0174532925f);
    const bool roomLog=GetPrivateProfileIntW(L"VR",L"RoomscaleLog",0,diagConfig)!=0;
    if(!interactionDiagLog&&!forgivingAimEnabled){
        if(roomLog)RoomscaleTrace::log.start(false);
        return;
    }
    auto resolve=reinterpret_cast<void*>(base+0x688ed0-0x400000);
    auto event=reinterpret_cast<void*>(base+0x688e80-0x400000);
    bool match=!memcmp(resolve,"\x8b\x4c\x24\x04\x57",5)&&!memcmp(event,"\x8b\x54\x24\x08\x8b\xc1",6);
    // Guard the native caller stack layout as well as callee entry points.
    auto checkCall=[&](uintptr_t preferred){
        auto at=reinterpret_cast<const unsigned char*>(base+preferred-0x400000);
        int32_t relative{};memcpy(&relative,at+1,4);
        return at[0]==0xe8&&reinterpret_cast<uintptr_t>(at+5)+relative==reinterpret_cast<uintptr_t>(resolve);
    };
    match=match&&checkCall(0x68a0fb)&&checkCall(0x68a2b0);
    handContactExact=handContactExact&&checkCall(0x68a3b0);
    handThroughItems=handContactExact&&GetPrivateProfileIntW(L"VR",L"HandContactThroughItems",1,diagConfig)!=0;
    bool madeResolve=false,madeEvent=false;
    if(match){
        madeResolve=MH_CreateHook(resolve,(void*)&InteractionResolveHook,(void**)&originalInteractionResolve)==MH_OK;
        if(madeResolve)madeEvent=MH_CreateHook(event,(void*)&InteractionEventHook,(void**)&originalInteractionEvent)==MH_OK;
        if(madeResolve&&madeEvent)interactionProbesReady=MH_EnableHook(resolve)==MH_OK&&MH_EnableHook(event)==MH_OK;
    }
    if(!interactionProbesReady){
        if(madeResolve){MH_DisableHook(resolve);MH_RemoveHook(resolve);}
        if(madeEvent){MH_DisableHook(event);MH_RemoveHook(event);}
    }
    if(forgivingAimEnabled&&!interactionProbesReady)forgivingAimEnabled=false;
    const bool ladderLog=GetPrivateProfileIntW(L"VR",L"LadderInteractionLog",0,diagConfig)!=0;
    // Install capabilities once. A valid left-hand plan still requires Both Hands.
    const bool ladderGrip=GetPrivateProfileIntW(L"VR",L"LeftGripLadder",1,diagConfig)!=0;
    if(!devObservers&&!ladderLog&&!ladderGrip&&!roomLog)PlayerPages::cold.fetch_or(PlayerPages::bit(PlayerPages::Ladder));
    if(devObservers||ladderLog||ladderGrip||roomLog){
        const bool installed=forgivingAimEnabled&&interactionProbesReady&&InstallLadderValidator();
        ladderObserver=installed;
        LadderGrip::gate.enabled.store(installed&&ladderGrip);
        if(ladderLog||roomLog)LadderTrace::log.start(installed);
        if(roomLog)RoomscaleTrace::log.start(LadderTrace::log.active.load());
    }
    // Grip-to-drop also needs the player's grab events with native throws and placement.
    {
        auto dispatch=reinterpret_cast<void*>(VA(0x8206d0)),target=reinterpret_cast<void*>(VA(0x661680));
        bool carryHooks=forgivingAimEnabled&&!memcmp(dispatch,"\x83\xec\x0c\x8b\x4c\x24\x18",7)&&!memcmp(target,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x08\x56\x8b\xf1",12);
        bool madeDispatch=false,madeTarget=false;
        if(carryHooks)madeDispatch=MH_CreateHook(dispatch,(void*)&GrabDispatchHook,(void**)&originalGrabDispatch)==MH_OK;
        if(madeDispatch)madeTarget=MH_CreateHook(target,(void*)&GrabTargetHook,(void**)&originalGrabTarget)==MH_OK;
        carryHooks=madeDispatch&&madeTarget&&MH_EnableHook(dispatch)==MH_OK&&MH_EnableHook(target)==MH_OK;
        if(!carryHooks) {
            if(madeDispatch){MH_DisableHook(dispatch);MH_RemoveHook(dispatch);}
            if(madeTarget){MH_DisableHook(target);MH_RemoveHook(target);}
            leftCarryThrow=false;
            carriedThrowAim=false;
            carriedItemAtHand=false;
        }
        if(carryHooks&&carriedThrowAim) {
            auto direction=reinterpret_cast<void*>(VA(CarriedThrowAim::Address));
            auto callMatches=[&](uintptr_t site) {
                const auto* p=reinterpret_cast<const unsigned char*>(VA(site));int32_t rel{};memcpy(&rel,p+1,4);
                return p[0]==0xe8&&uintptr_t(p+5)+rel==uintptr_t(direction);
            };
            const bool matchDirection=!memcmp(direction,CarriedThrowAim::Bytes,sizeof(CarriedThrowAim::Bytes))&&
                callMatches(0x661e13)&&callMatches(0x66210f);
            const bool made=matchDirection&&MH_CreateHook(direction,(void*)&CarriedDirectionHook,(void**)&originalCarriedDirection)==MH_OK;
            carriedThrowAim=made&&MH_EnableHook(direction)==MH_OK;
            if(made&&!carriedThrowAim){MH_DisableHook(direction);MH_RemoveHook(direction);}
        }
        if(carryHooks&&carriedItemAtHand) {
            auto setPosition=reinterpret_cast<void*>(VA(CarriedHand::Address));
            auto callMatches=[&](uintptr_t site) {
                const auto* p=reinterpret_cast<const unsigned char*>(VA(site));int32_t rel{};memcpy(&rel,p+1,4);
                return p[0]==0xe8&&uintptr_t(p+5)+rel==uintptr_t(setPosition);
            };
            const bool matchPosition=!memcmp(setPosition,CarriedHand::Bytes,sizeof(CarriedHand::Bytes))&&
                callMatches(CarriedHand::PullCall)&&callMatches(CarriedHand::HoldCall);
            const bool made=matchPosition&&MH_CreateHook(setPosition,(void*)&CarriedPositionHook,(void**)&originalCarriedSetPosition)==MH_OK;
            carriedItemAtHand=made&&MH_EnableHook(setPosition)==MH_OK;
            if(made&&!carriedItemAtHand){MH_DisableHook(setPosition);MH_RemoveHook(setPosition);}
            if(interactionTimingLog)TimingLine(carriedItemAtHand?"carried item at hand ready":"carried item at hand unavailable");
        }
    }
    InstallCarryAttachment(diagConfig);
    if(forgivingAimLog){FILE* aimLog{};if(!fopen_s(&aimLog,"DeusExHRVR-camera.log","a")){
        fprintf(aimLog,"forgiving aim enabled=%d degrees=%g layoutMatch=%d\n",int(forgivingAimEnabled),double(forgivingDegrees),int(match));fclose(aimLog);
    }}
    if(!interactionDiagLog)return;
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-interaction.log","a")){
        fprintf(f,"Interaction diagnostics ready=%d layoutMatch=%d maxSamples=300 intervalMs=2000\n",int(interactionProbesReady),int(match));fclose(f);
    }
}
void RecordInteractionTransform(const CameraMath::Matrix& aim){
    if(interactionSample.active){interactionSample.aim=aim;interactionSample.substituted=true;}
}
void WriteInteractionSample(){
    auto& s=interactionSample;FILE* f{};
    if(LogState::open(7,&f,"DeusExHRVR-interaction.log","a"))return;
    fprintf(f,"sample tick=%llu source=%u substituted=%d selectedEvent=%d selectedObject=%p candidates=%u scale=%g nativeOrigin=%g,%g,%g aimOrigin=%g,%g,%g aimForward=%g,%g,%g\n",
        s.tick,s.source,int(s.substituted),int(s.selected),reinterpret_cast<void*>(s.selectedObject),s.count,s.scale,
        s.native.m[12],s.native.m[13],s.native.m[14],s.aim.m[12],s.aim.m[13],s.aim.m[14],s.aim.m[8],s.aim.m[9],s.aim.m[10]);
    for(unsigned i=0;i<s.count;++i){
        const auto& h=s.hits[i];float dx=h.point[0]-h.origin[0],dy=h.point[1]-h.origin[1],dz=h.point[2]-h.origin[2];
        float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        fprintf(f," candidate site=%x object=%p descriptor=%p readable=%d type=%u origin=%g,%g,%g hit=%g,%g,%g distanceUnits=%g reachUnits=%g exceedsReach=%d extended=%d extraRangeSquared=%g\n",
            unsigned(h.site),reinterpret_cast<void*>(h.object),reinterpret_cast<void*>(h.descriptor),int(h.readable),h.type,
            h.origin[0],h.origin[1],h.origin[2],h.point[0],h.point[1],h.point[2],distance,h.range,int(h.readable&&distance>h.range),int(h.extended),h.extraRangeSquared);
    }
    LogState::close(7,f,interactionSampleCount.load()>=300);
}

uintptr_t VA(uintptr_t preferred);
// The game's own candidate search (0x689310): same pool, filter, ignore record,
// capsule shape, flags and hit layout, with a wider capsule along the aim line.
// Game thread, inside the interaction update. No C++ objects with destructors
// here, so a fault inside a game call is caught and reported.
// Adds to `out`. contactShell > 0 searches a small sphere of that radius at the hand,
// because the game returns at most 32 hits and the wide search can fill them.
bool ForgivingQueryRaw(const char*& why,void* self,const float* origin,const float* dir,float minRadius,const float* hand,float contactReach,ForgivingAim::Candidate* out,unsigned& count,float contactShell=0,bool* mayHoldMore=nullptr,CounterAim::List* counters=nullptr) {
    const bool contactOnly=contactShell>0;
    using Alloc=void*(__thiscall*)(uintptr_t);
    using Release=void(__thiscall*)(uintptr_t,void*);
    using SetByte=void(__thiscall*)(void*,int);
    using SetIgnore=void(__thiscall*)(void*,void*);
    using Capsule=void(__thiscall*)(void*,float,float,const float*,const float*);
    using SetVector=void(__thiscall*)(void*,const float*);
    using FromTo=void*(__thiscall*)(float*,const float*,const float*);
    using SetFilter=void(__thiscall*)(uintptr_t,void*);
    using Overlap=int(__thiscall*)(uintptr_t,void*,int,void*,int);
    using Resolve=void*(__cdecl*)(void*,void**);
    uintptr_t world{};void* shape{};bool filterSet{},ownerSet{};uintptr_t savedFilter{};
    auto* ownerSlot=reinterpret_cast<uintptr_t*>(VA(0x00e9aa34));
    const float length=contactOnly?1.f:ForgivingAim::SearchUnits;
    const float wide=forgivingTan*length;
    const float radius=contactOnly?contactShell:(wide>minRadius?wide:minRadius);
    alignas(16) unsigned char hits[0x80*32];
    alignas(16) float position[4]{origin[0]+dir[0]*length*.5f,origin[1]+dir[1]*length*.5f,origin[2]+dir[2]*length*.5f,1.f};
    if(contactOnly){if(!hand){why="hand unavailable";return false;}position[0]=hand[0];position[1]=hand[1];position[2]=hand[2];}
    alignas(16) const float identity[4]{0,0,0,1.f};
    alignas(16) const float axis[4]{0,0,1.f,0};
    alignas(16) const float toward[4]{dir[0],dir[1],dir[2],0};
    alignas(16) float rotation[4]{0,0,0,1.f};
    alignas(16) uintptr_t ignore[4]{};
    bool ok=false;
    __try {
        world=*reinterpret_cast<uintptr_t*>(VA(0x01c7bf64));
        const uintptr_t player=*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(self)+8);
        if(!world||!player){why=!world?"world unavailable":"player unavailable";return false;}
        const uintptr_t ownerValue=*reinterpret_cast<uintptr_t*>(*reinterpret_cast<uintptr_t*>(player+8)+0x5c);
        reinterpret_cast<FromTo>(VA(0x4cf900))(rotation,axis,toward);
        shape=reinterpret_cast<Alloc>(VA(0x50f020))(world+0x10);
        if(!shape){why="shape allocation failed";return false;}
        reinterpret_cast<SetByte>(VA(0x4fb620))(shape,0x0c);
        savedFilter=*reinterpret_cast<uintptr_t*>(world+0x2330);
        reinterpret_cast<SetFilter>(VA(0x4c7680))(world,reinterpret_cast<void*>(VA(0x688fe0)));
        filterSet=true;
        ignore[0]=player;
        reinterpret_cast<SetIgnore>(VA(0x4fb5e0))(shape,ignore);
        reinterpret_cast<Capsule>(VA(0x4fcd50))(shape,radius,length,position,identity);
        reinterpret_cast<SetByte>(VA(0x4fb550))(shape,0x42);
        reinterpret_cast<SetVector>(VA(0x4fd100))(shape,position);
        reinterpret_cast<SetVector>(VA(0x4fd140))(shape,rotation);
        memset(hits,0,sizeof(hits));
        *ownerSlot=ownerValue;ownerSet=true;
        const int found=reinterpret_cast<Overlap>(VA(0x50f1c0))(world+0x10,hits,0x20,shape,1);
        *ownerSlot=0;ownerSet=false;
        if(interactionTimingLog)InteractionTiming::AddQuery(timingSecond,found);
        if(mayHoldMore&&found>=32)*mayHoldMore=true;
        auto* trace=surfaceTrace.enabled?&surfaceTrace.live.sides[surfaceTrace.hand]:nullptr;
        if(trace&&found>=32)++trace->full;
        for(int i=0;i<found&&i<32;i++) {
            auto* hit=hits+0x80*i;
            void* object=*reinterpret_cast<void**>(hit+0x58);
            int slot=0;
            if(trace){
                ++trace->total;
                if(object==shape){slot=1;++trace->slot58;}
                else if(*reinterpret_cast<void**>(hit+0x5c)==shape){slot=2;++trace->slot5c;}
            }
            if(!object)continue;
            void* descriptor{};
            auto* owner=static_cast<unsigned char*>(reinterpret_cast<Resolve>(VA(0x688ed0))(object,&descriptor));
            if(!owner||!descriptor)continue;
            auto* d=static_cast<unsigned char*>(descriptor);
            if(!*reinterpret_cast<uint32_t*>(d)||!d[0x10])continue;
            const float reach=*reinterpret_cast<const float*>(d+4)*316.05f;
            if(!std::isfinite(reach)||reach<=0)continue;
            if(mayHoldMore)*mayHoldMore=true; // usable, before any distance filter
            // Keep named actors from the broad overlap even if both native
            // points miss the cone. Do not call actor APIs under the query filter.
            if(counters){
                uintptr_t desc{};unsigned id{};
                if(ReadSprintMemory(uintptr_t(owner)+8,&desc,sizeof(desc))&&desc>=65536&&desc<=UINTPTR_MAX-0x18&&
                   ReadSprintMemory(desc+0x14,&id,sizeof(id)))counters->add(uintptr_t(owner),reach,id);
            }
            const auto* point=reinterpret_cast<const float*>(hit);
            float score{};
            bool usable=ForgivingAim::Score(origin,dir,point,reach,forgivingTan,minRadius,score);
            const auto* position2=reinterpret_cast<const float*>(owner+0x20);
            float score2{};
            if(ForgivingAim::Score(origin,dir,position2,reach,forgivingTan,minRadius,score2)&&(!usable||score2<score)) {
                point=position2;score=score2;usable=true;
            }
            // Hand contact is measured to the object's own position.
            if(trace)trace->add(reinterpret_cast<uintptr_t>(owner),reinterpret_cast<const float*>(hit),
                position2,contactShell,reach,usable?score:-1.f,slot,point==position2);
            float handDistance=ForgivingAim::NoContact;
            if(hand&&contactReach>0) {
                const float hx=position2[0]-hand[0],hy=position2[1]-hand[1],hz=position2[2]-hand[2];
                const float d2=std::sqrt(hx*hx+hy*hy+hz*hz);
                const float measured=contactOnly?ForgivingAim::ContactDistance(contactShell,d2):d2;
                if(std::isfinite(measured)&&measured<=contactReach*ForgivingAim::ContactKeep&&measured<=reach)handDistance=measured;
            }
            if(!usable) {
                if(handDistance>=ForgivingAim::NoContact)continue;
                point=position2;score=1e6f;
            }
            ForgivingAim::Candidate c{};
            c.owner=reinterpret_cast<uintptr_t>(owner);c.score=score;
            c.point[0]=point[0];c.point[1]=point[1];c.point[2]=point[2];
            c.handDistance=handDistance;
            c.contactPoint[0]=position2[0];c.contactPoint[1]=position2[1];c.contactPoint[2]=position2[2];
            ForgivingAim::MergeCandidate(out,count,c,contactReach);
        }
        ok=true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {why="query exception";ok=false;}
    __try {
        if(ownerSet)*ownerSlot=0;
        if(filterSet)reinterpret_cast<SetFilter>(VA(0x4c7680))(world,reinterpret_cast<void*>(savedFilter));
        if(shape)reinterpret_cast<Release>(VA(0x50ef00))(world+0x10,shape);
    } __except(EXCEPTION_EXECUTE_HANDLER) {if(ok)why="cleanup exception";ok=false;}
    return ok;
}
// [VR] ForgivingAimLog=1: DeusExHRVR-interaction-path.log, replaced each launch, at
// most 4000 lines. One line when the selection changes, and one for each kind of miss.
unsigned pathLogLines{};bool pathLogStarted{};
uintptr_t pathLastSelected{},pathLastMissOwner{},pathLastMissHit{};
int pathLastMissKind{-1};bool pathLastMissEye{};uint64_t pathLastMissAt{};
float pathEye[3]{},pathScale{1};
void PathLog(const char* format,...) {
    if(!forgivingAimLog||pathLogLines>=4000)return;
    FILE* f{};
    if(LogState::open(6,&f,"DeusExHRVR-interaction-path.log",pathLogStarted?"a":"w"))return;
    pathLogStarted=true;++pathLogLines;
    fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    fputc('\n',f);LogState::close(6,f,pathLogLines>=4000);
}
void PathResult(const ForgivingAim::Plan& plan,uintptr_t selected,uint64_t now) {
    const char* hand=plan.hand?"left":"right";
    const char* via=!plan.aimed?"line":plan.touch?"touch":"point";
    if(selected!=pathLastSelected) {
        if(selected)PathLog("selected item=%p hand=%s via=%s from=%s throughItems=%u",reinterpret_cast<void*>(selected),hand,via,plan.aimed?(plan.fromEye?"eye":"hand"):"hand",contactThrough);
        else PathLog("cleared item=%p",reinterpret_cast<void*>(pathLastSelected));
        pathLastSelected=selected;
    }
    if(!plan.aimed||selected==plan.owner)return;
    // 0 the line met nothing usable, 1 it met the target and the game's rules declined, 2 it met another item
    const int kind=!pathHitSeen||!pathHitOwner?0:pathHitOwner==plan.owner?1:2;
    if(kind==pathLastMissKind&&plan.owner==pathLastMissOwner&&plan.fromEye==pathLastMissEye&&pathHitOwner==pathLastMissHit&&now-pathLastMissAt<500)return;
    pathLastMissKind=kind;pathLastMissOwner=plan.owner;pathLastMissEye=plan.fromEye;pathLastMissHit=pathHitOwner;pathLastMissAt=now;
    const float dx=plan.point[0]-pathEye[0],dy=plan.point[1]-pathEye[1],dz=plan.point[2]-pathEye[2];
    const float eyeCm=std::sqrt(dx*dx+dy*dy+dz*dz)/pathScale*100.f;
    static const char* const why[3]={"line met nothing usable","game rules declined it","line met another item"};
    PathLog("miss item=%p hand=%s via=%s from=%s eyeCm=%.0f touching=%u result=%s other=%p selectedInstead=%p touchedItemBlocked=%s",
        reinterpret_cast<void*>(plan.owner),hand,via,plan.fromEye?"eye":"hand",eyeCm,contactTouchingCount,why[kind],
        reinterpret_cast<void*>(kind==2?pathHitOwner:0),reinterpret_cast<void*>(selected),plan.touch&&kind==2?"yes":"no");
}
// The items at the hand first, so a crowded room cannot push them out of the list.
bool ForgivingSearch(const char*& why,void* self,const ForgivingAim::Frame& f,const float* hand,ForgivingAim::Candidate* out,unsigned& count,CounterAim::List* counters) {
    count=0;
    if(handContactExact&&hand&&f.contactReach>0) {
        const bool shells=ForgivingAim::SearchShells([&](float share,bool& mayHoldMore) {
            return ForgivingQueryRaw(why,self,f.origin,f.dir,f.minRadius,hand,f.contactReach,out,count,f.contactReach*share,&mayHoldMore);
        });
        if(!shells)return false;
    }
    return ForgivingQueryRaw(why,self,f.origin,f.dir,f.minRadius,hand,f.contactReach,out,count,0,nullptr,counters);
}
bool PunchIsDown(void* actor);
bool PunchTag(void* actor,int tag);
// Same live skeleton layout as PunchBones. Read just the two original indices,
// never the compacted hit list or the punch system's scratch storage.
bool CounterTorso(const CounterAim::Target& target,float scale,float* point){
    __try {
        const auto owner=target.owner;
        auto* actor=reinterpret_cast<unsigned char*(__cdecl*)(uintptr_t)>(VA(0x786450))(owner);
        if(!actor||!*reinterpret_cast<void**>(actor+0x64)||PunchIsDown(actor)||PunchTag(actor,HandPunch::TagEnemy))return false;
        auto model=reinterpret_cast<uintptr_t(__thiscall*)(uintptr_t)>(VA(0x60af10))(owner+0x218);
        uintptr_t list{},matrices{};unsigned count{};
        float root[3]{},spine[3]{},neck[3]{};
        if(!model||!ReadSprintMemory(model+0x68,&list,sizeof(list))||
           !ReadSprintMemory(list,&count,sizeof(count))||count!=96||
           !ReadSprintMemory(owner+0xb0,&matrices,sizeof(matrices))||!matrices||
           !ReadSprintMemory(owner+0x20,root,sizeof(root))||
           !ReadSprintMemory(matrices+13*64+0x30,spine,sizeof(spine))||
           !ReadSprintMemory(matrices+14*64+0x30,neck,sizeof(neck)))return false;
        return CounterAim::Point(root,spine,neck,scale,point);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool CounterClear(uintptr_t target,const float* eye,const float* point){
    void* player=reinterpret_cast<void*>(forgivingPlayer.load());
    alignas(16) float start[]{eye[0],eye[1],eye[2],1.f},end[]{point[0],point[1],point[2],1.f};
    ThroughHit hit{};
    // Single first hit. Ignore only Jensen. No filter change or hit substitution.
    return player&&ThroughCastRaw(0x84a49983u,reinterpret_cast<const unsigned char*>(start),
        reinterpret_cast<const unsigned char*>(end),&player,1,false,hit)&&UsableOwnerRaw(hit.object)==target;
}
// One decision per update. See ForgivingAim.h.
void ForgivingBegin(void* self) {
    forgivingRayActive=false;forgivingSelected=0;
    contactTouchingCount=0;contactThrough=0;pathHitSeen=false;pathHitOwner=0;
    forgivingSelector.ClearPlan();
    const auto method=interactionMethod.load();
    static unsigned lastMethod=~0u;
    if(lastMethod!=method){forgivingSelector.Reset();lastMethod=method;counterMiss[0]=counterMiss[1]={};}
    const auto setting=DirectionConfig::Interaction::Primary(method);
    const bool twoHands=method==DirectionConfig::Interaction::Both;
    const auto now=GetTickCount64();
    if(LadderTrace::log.active.load())ladderPalms={};
    ladderLeftTracked=false;
    if(surfaceTrace.enabled){
        auto& t=surfaceTrace.live;t={};t.tick=now;t.frame=frameId.load();t.mode=cameraModeIndex.load();
        t.controller=setting==DirectionConfig::Source::Controller;
        t.held=forgivingSelector.Held();
    }
    float scale{};
    {
        std::lock_guard lock(stateMutex);
        if(coverCamera.held){forgivingSelector.Reset();return;}
        scale=current.scale;
    }
    if(!std::isfinite(scale)||scale<=0){forgivingSelector.Reset();return;}
    const bool contactOn=handContact&&setting==DirectionConfig::Source::Controller;
    CameraMath::Matrix lines[2]{};
    ForgivingAim::Candidate lists[2][32]{};
    ForgivingAim::HandInput hands[2]{};
    CounterAim::List counters[2]{};
    const bool tryCounter=counterAssist&&interactionFromEye&&setting==DirectionConfig::Source::Controller&&
        handPunchReady&&!grabActive.load()&&cameraModeIndex.load()==0;
    float palms[2][3]{};bool havePalm[2]{};
    for(int i=0;i<(twoHands?2:1);i++) {
        // A hand that is not tracking simply takes no part.
        if(!InteractionLine(i?DirectionConfig::Source::LeftController:setting,lines[i]))continue;
        auto& frame=hands[i].frame;
        for(int j=0;j<3;j++){frame.dir[j]=lines[i].m[8+j];frame.origin[j]=lines[i].m[12+j];}
        if(!ForgivingAim::Normalize(frame.dir)||!std::isfinite(frame.origin[0])||!std::isfinite(frame.origin[1])||!std::isfinite(frame.origin[2]))continue;
        frame.tanCone=forgivingTan;frame.minRadius=ForgivingAim::MinRadiusMetres*scale;
        havePalm[i]=contactOn&&HandPosition(i!=0,palms[i]);
        frame.contactReach=havePalm[i]?handContactMetres*scale:0.f;
        if(LadderTrace::log.active.load()&&havePalm[i]){
            ladderPalms.scale=scale;ladderPalms.mask|=1u<<i;
            ladderPalms.pos[i]={palms[i][0],palms[i][1],palms[i][2]};
        }
        if(surfaceTrace.enabled){
            surfaceTrace.hand=i;
            auto& s=surfaceTrace.live.sides[i];
            s.origin.set(frame.origin);s.dir.set(frame.dir);s.reach=frame.contactReach;
            if(havePalm[i])s.palm.set(palms[i]);
            surfaceTrace.live.scale=scale;
        }
        unsigned count{};
        const char* why="unknown";
        if(!ForgivingSearch(why,self,frame,havePalm[i]?palms[i]:nullptr,lists[i],count,
            tryCounter?&counters[i]:nullptr)) {
            forgivingSelector.Reset();
            InteractionFailureLog::failed(why,forgivingFaults,forgivingAimEnabled);
            return;
        }
        hands[i].list=lists[i];hands[i].count=count;hands[i].valid=true;
    }
    if(!hands[0].valid&&!hands[1].valid){forgivingSelector.Reset();return;}
    ForgivingAim::ViewInput view{};
    {
        CameraMath::Matrix head{};
        if(DirectionWorld(DirectionConfig::Source::Headset,head)) {
            for(int j=0;j<3;j++){view.eye[j]=head.m[12+j];view.forward[j]=head.m[8+j];}
            view.valid=ForgivingAim::Normalize(view.forward)&&std::isfinite(view.eye[0])&&std::isfinite(view.eye[1])&&std::isfinite(view.eye[2]);
            view.eyeAllowed=interactionFromEye;
        }
    }
    const bool down=GamepadBridge::InteractionHeld(now);
    const auto& plan=forgivingSelector.Update(hands,view,now,down);
    if(tryCounter&&!plan.aimed&&!forgivingSelector.Held()&&view.valid&&hands[plan.hand].valid){
        const auto& frame=hands[plan.hand].frame;
        auto& miss=counterMiss[plan.hand];
        const auto& list=counters[plan.hand];
        if(list.count&&miss.recent(now,frame,scale)){
            const auto retry=CounterAim::Choose(list,plan.hand,frame,view,
                [scale](const CounterAim::Target& t,float* p){return CounterTorso(t,scale,p);},
                [&](uintptr_t owner,const float* p){return CounterClear(owner,view.eye,p);});
            if(forgivingSelector.TryCounter(retry,hands,view)&&surfaceTrace.enabled)
                surfaceTrace.live.counter=true;
            miss={};
        }else if(list.count)miss.record(now,frame);
        else miss={};
    }
    ladderLeftTracked=hands[1].valid&&view.valid;
    if(surfaceTrace.enabled){
        auto& t=surfaceTrace.live;t.ready=true;t.down=down;t.view=view;t.plan=plan;
        for(int i=0;i<2;i++)t.sides[i].merged(hands[i],view,t.held);
    }
    pathScale=scale;for(int j=0;j<3;j++)pathEye[j]=view.eye[j];
    const auto& line=lines[plan.hand];
    forgivingRay=line;forgivingRayActive=true;
    if(!plan.aimed)return;
    if(handContactExact&&plan.touch) {
        for(int h=0;h<2;h++)for(unsigned i=0;hands[h].valid&&i<hands[h].count;i++) {
            const auto& c=lists[h][i];
            if(c.handDistance<ForgivingAim::NoContact)++contactTouchingCount;
        }
    }
    float backed[3]{};
    const float* origin=hands[plan.hand].frame.origin;
    if(plan.fromEye)origin=view.eye;
    else if(plan.touch&&havePalm[plan.hand]&&ForgivingAim::BackedOrigin(palms[plan.hand],plan.point,ForgivingAim::ContactBackMetres*scale,backed))origin=backed;
    CameraMath::Matrix aimed;
    if(ForgivingAim::RayMatrix(line,origin,plan.point,aimed))forgivingRay=aimed;
}
void ForgivingEnd() {
    const auto now=GetTickCount64();
    const auto selected=forgivingSelected;
    if(selected)counterMiss[0]=counterMiss[1]={};
    if(selected){memcpy(carrySurfacePoint,forgivingSelectedPoint,sizeof(carrySurfacePoint));carrySurfaceTick=now;carrySurfaceOwner=selected;}
    if(forgivingAimLog)PathResult(forgivingSelector.LastPlan(),selected,now);
    forgivingSelector.Note(selected,forgivingSelectedPoint,now);
    leftPromptTick.store(selected&&forgivingSelector.HeldHand()==1?now:0,std::memory_order_relaxed);
    if(LadderGrip::gate.enabled.load()){
        const bool free=ladderLeftTracked&&forgivingRayActive&&cameraModeIndex.load()==0&&
            !selected&&!forgivingSelector.Held()&&!forgivingSelector.LastPlan().aimed&&!grabActive.load();
        LadderGrip::gate.sense(now,forgivingPlayer.load(),free);
    }
    forgivingRayActive=false;
    if(LadderTrace::log.active.load()){
        ladderPalms.player=forgivingPlayer.load();ladderPalms.selected=selected;
        ladderPalms.mode=cameraModeIndex.load();
        LadderTrace::log.sense(now,frameId.load(),ladderPalms);
    }
    if(surfaceTrace.enabled){
        auto& t=surfaceTrace.live;
        if(!t.ready)t.down=GamepadBridge::InteractionHeld(now);
        t.seen=pathHitSeen;t.line=pathHitOwner;t.through=contactThrough;t.selected=selected;
        surfaceTrace.finish(surfaceLadderTick.load());
    }
    contactTouchingCount=0;
}
void TimingFinish(uint64_t begin,uint64_t afterBegin,uint64_t afterGame) {
    if(restartTiming.exchange(false)){timingSecond={};timingLast=timingNextWrite=0;}
    const auto done=TimingNow();
    const auto gap=timingLast?begin-timingLast:0;
    timingLast=begin;
    InteractionTiming::AddUpdate(timingSecond,afterBegin-begin,afterGame-afterBegin,done-afterGame,gap,grabActive.load());
    const auto tick=GetTickCount64();
    if(tick<timingNextWrite)return;
    timingNextWrite=tick+1000;
    char line[340]{};
    const int used=InteractionTiming::Format(timingSecond,timingMicros,line,sizeof(line));
    if(used>0&&size_t(used)<sizeof(line))
        sprintf_s(line+used,sizeof(line)-used," throwCalls=%u throwApplied=%u handItemMoved=%u handItemPull=%u handItemSkipped=%u",timingThrowCalls.exchange(0),timingThrowApplied.exchange(0),timingHandItemMoved.exchange(0),timingHandItemPull.exchange(0),timingHandItemSkipped.exchange(0));
    timingSecond={};
    TimingLine(line);
    timingLast=0; // the file write is not part of the next gap
}
// Independent physical contact search: no padded interaction geometry, no
// locomotion-list edits and no retained native pointers across game updates.
// [VR] HandPushLog=1 writes DeusExHRVR-hand-push.log, replaced each launch, at most
// 6000 lines: one summary each second, at most one line per hand every 200 ms while the
// hand touches something pushable, and one line ~0.3 s after each push saying whether
// the object moved. HandPushLog=0 (the default) turns it off.
enum PushReject{RejNoPair,RejNoOther,RejNoBody,RejDuplicate,RejNoOwner,RejKind,RejAug,RejNotMoving,RejForce,RejCentre,RejCount};
const char* const pushRejectName[RejCount]={"noPair","noOther","noBody","duplicate","noOwner","kind","augmentation","handNotMoving","force","centre"};
const char* const pushForceName[HandPush::ForceWhyCount]={"ok","input","notToward","receding","magnitude"};
const char* const pushStepName[HandPush::StepWhyCount]={"ok","invalid","sameSample","noHistory","tooSoon","jump","tooFast","tooSlow"};
struct PushStats {
    InteractionFailureLog::ContactFaults faults{};
    unsigned queries{},raw{},pairs{},withBody{},eligible{},pushed{},forceAdded{},forceNotAdded{},centreFallback{},shoves{};
    float lastShoveCmS{NAN};
    unsigned reject[RejCount]{},force[HandPush::ForceWhyCount]{},kind1{},kind2{},kindOther{};
    uintptr_t lastOwner{};int lastKind{-99},lastForce{-1};float lastMass{NAN},lastInwardCmS{NAN},lastMagnitude{NAN};
    void Add(const PushStats& o) {
        queries+=o.queries;raw+=o.raw;pairs+=o.pairs;withBody+=o.withBody;eligible+=o.eligible;pushed+=o.pushed;
        forceAdded+=o.forceAdded;forceNotAdded+=o.forceNotAdded;centreFallback+=o.centreFallback;shoves+=o.shoves;
        for(int i=0;i<RejCount;i++)reject[i]+=o.reject[i];
        for(int i=0;i<HandPush::ForceWhyCount;i++)force[i]+=o.force[i];
        kind1+=o.kind1;kind2+=o.kind2;kindOther+=o.kindOther;
    }
};
struct PushTracked{uintptr_t body{},owner{};uint64_t tick{};float centre[3]{},scale{};};
PushTracked pushTracked[8]{};
unsigned pushTrackedNext{};
void HandPushLine(const char* format,...) {
    if(!handPushLog||handPushLogLines>=6000)return;
    FILE* f{};
    if(LogState::open(4,&f,"DeusExHRVR-hand-push.log",handPushLogLines?"a":"w"))return;
    ++handPushLogLines;
    fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    if(handPushLogLines>=6000)fputs(" [log full]",f);
    fputc('\n',f);LogState::close(4,f,handPushLogLines>=6000);
}
void PushStatsText(char* out,size_t size,const PushStats& s) {
    int used=sprintf_s(out,size,"searches=%u found=%u paired=%u withBody=%u kind1=%u kind2=%u kindOther=%u eligible=%u pushed=%u forceAdded=%u forceNotAdded=%u atCentre=%u shoves=%u",
        s.queries,s.raw,s.pairs,s.withBody,s.kind1,s.kind2,s.kindOther,s.eligible,s.pushed,s.forceAdded,s.forceNotAdded,s.centreFallback,s.shoves);
    for(int i=0;i<RejCount&&used>0&&size_t(used)<size;i++)if(s.reject[i])used+=sprintf_s(out+used,size-used," refused.%s=%u",pushRejectName[i],s.reject[i]);
    for(int i=1;i<HandPush::ForceWhyCount&&used>0&&size_t(used)<size;i++)if(s.force[i])used+=sprintf_s(out+used,size-used," force.%s=%u",pushForceName[i],s.force[i]);
}
// Bodies a hand touched recently (either hand), so only a new contact gets the shove.
struct ShoveRecent{uintptr_t body{};uint64_t tick{};};
ShoveRecent shoveRecent[8]{};
bool ShoveNewContact(uintptr_t body,uint64_t now) {
    ShoveRecent* same=nullptr;ShoveRecent* oldest=&shoveRecent[0];
    for(auto& r:shoveRecent){if(r.body==body)same=&r;if(r.tick<oldest->tick)oldest=&r;}
    const bool fresh=!(same&&now>=same->tick&&now-same->tick<=HandPush::ShoveAgainMs);
    ShoveRecent* slot=same?same:oldest;slot->body=body;slot->tick=now;
    return fresh;
}
// The pushed object's own impact sound, made as the game's collision code makes one.
// speed: the hand's, world units per second. Only inside HandPushRaw's guarded block.
ObjectHitSound::Recent objectHitRecent;
void QueueObjectHitSound(unsigned char* body,const float* at,float speed) {
    if(!objectHitSoundReady||!objectHitSound||!objectHitRecent.Take(reinterpret_cast<uintptr_t>(body),GetTickCount64()))return;
    auto* manager=*reinterpret_cast<unsigned char**>(VA(0xe9ab00));
    if(!manager)return;
    // No first body (the hand has none); the sound is the object's own.
    auto* emitter=reinterpret_cast<unsigned char*(__thiscall*)(void*,void*,void*,void*)>(VA(0x515150))(manager,nullptr,body,nullptr);
    if(!emitter)return;
    const float strength=ObjectHitSound::Strength(speed,HandPush::VelocityFieldFactor,objectHitSoundStrength.load());
    alignas(16) const float position[4]{at[0],at[1],at[2],1.f};
    memcpy(emitter+ObjectHitSound::ImpactPosition,position,sizeof(position));
    *reinterpret_cast<float*>(emitter+ObjectHitSound::ImpactStrength)=strength;
    *reinterpret_cast<float*>(emitter+ObjectHitSound::ImpactCount)=1.f;
    emitter[ObjectHitSound::ImpactFlag]=1;
    if(handPushLog) {
        auto* definition=*reinterpret_cast<uint32_t**>(emitter+ObjectHitSound::Definition);
        HandPushLine("object-sound body=%p definition=%u strength=%.1f",body,definition?definition[2]:0u,strength);
    }
}
// The game's walk push finds objects with the body's collision shape: no search filter,
// shape settings 08/2B, no owner value (BodyPushLog, November 24). The usable-item filter
// the pickup search uses excludes these objects. This searches a sphere at the hand the
// same way and pushes what the walk push would: physics bodies of kind 1 or 2, kind 2
// only with the augmentation the game checks. Returns pushes, or -1 on a fault.
// from: the hand's previous sample, or null. With it, the search is a capsule along the
// path from there to palm, and each contact is judged where the path came nearest the
// object, along the direction the hand was moving.
// ignoreOwner: the held weapon, when its own points are what touches.
int HandPushRaw(void* player,const float* palm,const float* from,const float* velocity,bool moving,float scale,float dt,
                uintptr_t* pushed,unsigned& pushedCount,PushStats& st,void* ignoreOwner=nullptr,int hapticHand=-1) {
    uintptr_t world{},savedFilter{};void* shape{};bool filterSet{};
    alignas(16) unsigned char hits[0x80*32]{};
    alignas(16) float position[4]{palm[0],palm[1],palm[2],1};
    alignas(16) float rotation[4]{0,0,0,1};
    alignas(16) const float identity[4]{0,0,0,1};
    alignas(16) const float axis[4]{0,0,1.f,0};
    float length=.001f*scale;
    const float* start=palm;
    if(from) {
        alignas(16) float toward[4]{palm[0]-from[0],palm[1]-from[1],palm[2]-from[2],0};
        const float travelled=std::sqrt(HandPush::Dot(toward,toward));
        if(std::isfinite(travelled)&&travelled>.01f*scale) {
            for(int j=0;j<3;j++){toward[j]/=travelled;position[j]=(from[j]+palm[j])*.5f;}
            length=travelled;start=from;
            __try{reinterpret_cast<void*(__thiscall*)(float*,const float*,const float*)>(VA(0x4cf900))(rotation,axis,toward);}
            __except(EXCEPTION_EXECUTE_HANDLER){st.faults.search=true;return -1;}
        }
    }
    alignas(16) uintptr_t ignore[4]{reinterpret_cast<uintptr_t>(player),0,0,0};
    int result=0;
    __try {
        world=*reinterpret_cast<uintptr_t*>(VA(0x1c7bf64));
        if(!world||!player)return 0;
        shape=reinterpret_cast<void*(__thiscall*)(uintptr_t)>(VA(0x50f020))(world+0x10);
        if(!shape)return 0;
        reinterpret_cast<void(__thiscall*)(void*,int)>(VA(0x4fb620))(shape,0x08);
        reinterpret_cast<void(__thiscall*)(void*,void*)>(VA(0x4fb5e0))(shape,ignore);
        reinterpret_cast<void(__thiscall*)(void*,float,float,const float*,const float*)>(VA(0x4fcd50))(
            shape,handPushRadiusMetres*scale,length,position,identity);
        reinterpret_cast<void(__thiscall*)(void*,int)>(VA(0x4fb550))(shape,0x2b);
        reinterpret_cast<void(__thiscall*)(void*,const float*)>(VA(0x4fd100))(shape,position);
        reinterpret_cast<void(__thiscall*)(void*,const float*)>(VA(0x4fd140))(shape,rotation);
        savedFilter=*reinterpret_cast<uintptr_t*>(world+0x2330);filterSet=true;
        reinterpret_cast<void(__thiscall*)(uintptr_t,void*)>(VA(0x4c7680))(world,nullptr);
        const int found=reinterpret_cast<int(__thiscall*)(uintptr_t,void*,int,void*,int)>(VA(0x50f1c0))(
            world+0x10,hits,32,shape,1);
        reinterpret_cast<void(__thiscall*)(uintptr_t,void*)>(VA(0x4c7680))(world,reinterpret_cast<void*>(savedFilter));filterSet=false;
        ++st.queries;if(found>0)st.raw+=unsigned(found);
        for(int i=0;i<found&&i<32&&pushedCount<4;i++) {
            auto* hit=hits+i*0x80;
            void* a=*reinterpret_cast<void**>(hit+0x58);void* b=*reinterpret_cast<void**>(hit+0x5c);
            if(a!=shape&&b!=shape){++st.reject[RejNoPair];continue;}
            ++st.pairs;
            void* other=a==shape?b:a;if(!other){++st.reject[RejNoOther];continue;}
            auto* body=reinterpret_cast<unsigned char*(__thiscall*)(void*)>(VA(0x5b2900))(other);
            if(!body){++st.reject[RejNoBody];continue;}
            ++st.withBody;
            bool duplicate=false;
            for(unsigned j=0;j<pushedCount;j++)if(pushed[j]==reinterpret_cast<uintptr_t>(body))duplicate=true;
            if(duplicate){++st.reject[RejDuplicate];continue;}
            void* bodyOwner=reinterpret_cast<void*(__thiscall*)(void*)>(VA(0x4f8880))(body);
            if(!bodyOwner||bodyOwner==player||bodyOwner==ignoreOwner){++st.reject[RejNoOwner];continue;}
            const int kind=reinterpret_cast<int(__cdecl*)(void*)>(VA(0x6f42d0))(bodyOwner);
            st.lastKind=kind;st.lastOwner=reinterpret_cast<uintptr_t>(bodyOwner);
            if(kind==1)++st.kind1;else if(kind==2)++st.kind2;else ++st.kindOther;
            if(kind!=1&&kind!=2){++st.reject[RejKind];continue;}
            if(kind==2) {
                auto aug=reinterpret_cast<void*(__cdecl*)(void*)>(VA(0x65ba80))(player);
                if(!aug||!reinterpret_cast<bool(__thiscall*)(void*,int)>(VA(0x65c2e0))(aug,0x2e)){++st.reject[RejAug];continue;}
            }
            ++st.eligible;
            const float mass=reinterpret_cast<float(__thiscall*)(void*)>(VA(0x4f8960))(body);
            st.lastMass=mass;
            if(!moving){++st.reject[RejNotMoving];continue;}
            const float* centre=reinterpret_cast<const float*>(body+0x80);
            if(!HandPush::Finite(centre)){++st.reject[RejCentre];continue;}
            // Where along the path the hand met this object (the push lands there). Whether the
            // hand was moving toward it is judged from where this stretch of path began: at the
            // nearest point itself the object is always to the side.
            float contact[3]{};HandPush::Nearest(start,palm,centre,contact);
            alignas(16) float point[4]{centre[0],centre[1],centre[2],1},bodyVelocity[4]{},force[4]{};
            reinterpret_cast<void*(__thiscall*)(void*,float*)>(VA(0x4f8aa0))(body,bodyVelocity);
            // The velocity field is not in world units per second (see VelocityFieldFactor).
            alignas(16) float field[4]{bodyVelocity[0],bodyVelocity[1],bodyVelocity[2],bodyVelocity[3]};
            for(int j=0;j<3;j++)bodyVelocity[j]*=HandPush::VelocityFieldFactor;
            float inward=NAN,magnitude=NAN;
            const int why=HandPush::HorizontalForce(start,point,velocity,bodyVelocity,mass,scale,dt,force,&inward,&magnitude,handPushStrength);
            // Push where the hand is, as the walk push pushes off-centre: a hand high on
            // a barrel tips it. Falls back to the centre if the hand is implausibly far.
            {
                float lever[3]{};for(int j=0;j<3;j++)lever[j]=contact[j]-centre[j];
                if(std::sqrt(HandPush::Dot(lever,lever))<=HandPush::MaxLeverMetres*scale){point[0]=contact[0];point[1]=contact[1];point[2]=contact[2];}
                else ++st.centreFallback;
            }
            ++st.force[why];st.lastForce=why;st.lastInwardCmS=inward*100.f/scale;st.lastMagnitude=magnitude;
            if(why!=HandPush::ForceOk){++st.reject[RejForce];continue;}
            float before[4]{},after[4]{};
            memcpy(before,body+0xe0,sizeof(before));
            reinterpret_cast<void(__thiscall*)(void*)>(VA(0x4f8c00))(body);
            reinterpret_cast<void(__thiscall*)(void*,const float*,const float*)>(VA(0x4f9020))(body,force,point);
            memcpy(after,body+0xe0,sizeof(after));
            if(memcmp(before,after,sizeof(before)))++st.forceAdded;else ++st.forceNotAdded;
            {const float speed=std::sqrt(HandPush::Dot(velocity,velocity));QueueObjectHitSound(body,point,speed);
             if(objectHitHaptics&&hapticHand>=0&&scale>0&&objectHapticRecent.Take(reinterpret_cast<uintptr_t>(body),GetTickCount64()))
                 HitHapticPulse(hapticHand,HitHaptics::ObjectAmplitude(speed/scale));}
            // First contact: an instant shove with the game's own set-velocity call.
            alignas(16) float shoved[4]{};float target=NAN;
            if(handPushShove&&ShoveNewContact(reinterpret_cast<uintptr_t>(body),GetTickCount64())&&
               HandPush::Shove(velocity,field,mass,handPushStrength,shoved,&target)) {
                reinterpret_cast<void(__thiscall*)(void*,const float*)>(VA(0x4f8e30))(body,shoved);
                ++st.shoves;st.lastShoveCmS=target*HandPush::VelocityFieldFactor*100.f/scale;
            }
            pushed[pushedCount++]=reinterpret_cast<uintptr_t>(body);++result;++st.pushed;
            handPushLastBody=reinterpret_cast<uintptr_t>(body);handPushLastTick=GetTickCount64();
            if(handPushLog) {
                auto& t=pushTracked[pushTrackedNext++%8];
                t.body=reinterpret_cast<uintptr_t>(body);t.owner=reinterpret_cast<uintptr_t>(bodyOwner);t.tick=GetTickCount64();t.scale=scale;
                for(int j=0;j<3;j++)t.centre[j]=centre[j];
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {st.faults.search=true;result=-1;}
    __try {
        if(filterSet)reinterpret_cast<void(__thiscall*)(uintptr_t,void*)>(VA(0x4c7680))(world,reinterpret_cast<void*>(savedFilter));
        if(shape)reinterpret_cast<void(__thiscall*)(uintptr_t,void*)>(VA(0x50ef00))(world+0x10,shape);
    } __except(EXCEPTION_EXECUTE_HANDLER) {st.faults.cleanup=true;result=-1;}
    return result;
}
// Gates in the order they are checked; the log names the first one that failed.
enum PushGate{GateReady,GateRequested,GateMotion,GateHands,GateActive,GateReference,GateScreen,GateMenu,GateScope,
    GateSuspended,GateCarrying,GateRecenter,GateCamera,GateTracking,GateCombat,GateDt,GateCount};
const char* const pushGateName[GateCount]={"notReady","vrOff","motionControlsOff","controllerHandsOff","notActive",
    "noReference","virtualScreen","menu","scope","handsHidden","carrying","recentering","notPlayerCamera","trackingStale",
    "notCombatCamera","gameTime"};
struct PushSecond {
    uint64_t start{};unsigned updates{},eligible{},gate[GateCount]{};
    unsigned handInvalid[2]{},step[2][HandPush::StepWhyCount]{};float maxSpeedCmS[2]{};
    PushStats hands[2];
};
#include "HandPunchRuntime.inl"
#include "SoundTraceRuntime.inl"
WeaponPose PunchWeaponPose(); // where the held weapon is; defined after ReadWeaponPose
void UpdateHandPush(float dt) {
    static HandPunch::Speed punchSpeed[PunchStrikers];
    static HandPunch::Path punchPath[PunchStrikers];
    static HandPush::Motion gunMotion[PunchGunPoints];static void* gunHeld{};
    PunchSample punch;
    float gunPoints[PunchGunPoints][3]{};bool gunValid{};
    // The muzzle is read before the state lock, as the crosshair does.
    WeaponPose gunPose;
    const bool punching=PunchOn();
    if(weaponPush||(punching&&weaponHit))gunPose=PunchWeaponPose();
    if(!gunPose.active||gunPose.nativeCover||!gunPose.weapon||gunPose.weapon!=gunHeld) {
        for(auto& m:gunMotion)m.Reset();
        for(int i=2;i<PunchStrikers;i++){punchSpeed[i].Reset();punchPath[i].Reset();}
    }
    gunHeld=gunPose.active&&!gunPose.nativeCover?gunPose.weapon:nullptr;
    static HandPush::Motion motion[2];
    static CameraMath::Matrix oldBase{};static Transport::Pose oldReference{};
    static bool haveBase{};static uint64_t lastTick{};
    static PushSecond second{};static uint64_t lastEvent[2]{};
    float points[2][3]{},scale{};bool valid[2]{},eligible{};void* player{};uint64_t tick{},poseTime{};
    int gate=GateCount;
    const auto now=GetTickCount64();
    {
        std::lock_guard lock(stateMutex);
        gate=!(handPushReady||punching)?GateReady:!requested?GateRequested:!motionControls?GateMotion:!controllerHands?GateHands:
            !current.active?GateActive:!referenceValid?GateReference:screenReasons?GateScreen:
            (gameMenuOpen||wheelOpen)?GateMenu:(immersiveScopeActive||scopeScreen||handsAsideForScope.load())?GateScope:
            handsSuspendedByMode.load()?GateSuspended:grabActive.load()?GateCarrying:recenterRequested?GateRecenter:
            !activeCameraIsPlayer.load()?GateCamera:!(current.tracking.tick<=now&&now-current.tracking.tick<100)?GateTracking:
            !NativeCombatCamera(current.playerInstance,current.managerAddress)?GateCombat:GateCount;
        eligible=gate==GateCount;
        if(eligible) {
            player=current.playerInstance;scale=current.scale;tick=current.tracking.tick;bodyPushScale=scale;
            poseTime=current.tracking.displayTime?current.tracking.displayTime/1000:tick*1000;
            const auto frame=(current.nativeHeading||coverCamera.held||current.heightOffset!=0)?current.controllerBase:RenderBase(current.originalWorld);
            // Camera cuts, snap turns and recentering must not become hand blows.
            float baseDelta[3]{};for(int j=0;j<3;j++)baseDelta[j]=frame.m[12+j]-oldBase.m[12+j];
            bool discontinuity=!haveBase||memcmp(&recenterPose,&oldReference,sizeof(recenterPose))!=0||
                HandPush::Dot(baseDelta,baseDelta)>.05f*.05f*scale*scale;
            if(haveBase)for(int j=0;j<12;j++)if(std::abs(frame.m[j]-oldBase.m[j])>.03f)discontinuity=true;
            if(discontinuity){for(auto& m:motion)m.Reset();for(auto& m:gunMotion)m.Reset();for(auto& p:punchPath)p.Reset();}
            oldBase=frame;oldReference=recenterPose;haveBase=true;
            for(int hand=0;hand<2;hand++) {
                const auto& grip=hand?current.tracking.leftGrip:current.tracking.rightGrip;
                const auto empty=rightHandEmptyTick.load();
                // The gun hand pushes only when empty; in left-handed mode that is the left hand.
                const bool gunHand=(hand==1)==leftHanded;
                valid[hand]=grip.valid&&(gunHand?(empty&&now>=empty&&now-empty<100):
                    (controllerHandsLeft.load()&&!leftOnWeapon.load()));
                if(valid[hand]) {
                    auto world=CameraMath::HeadWorld(frame,reference,grip.pose,scale);
                    for(int j=0;j<3;j++)points[hand][j]=world.m[12+j];
                }
                // Tracking space, so the body's own movement is not a punch.
                if(punching) {
                    if(valid[hand]) {
                        const float local[3]{grip.pose.position.x,grip.pose.position.y,grip.pose.position.z};
                        punch.hand[hand].speed=punch.hand[hand].pointSpeed=punchSpeed[hand].Step(local,poseTime);
                    }
                    else punchSpeed[hand].Reset();
                }
                // A held weapon touches with points from the grip to the muzzle, and is as fast as
                // the hand holding it: a turn of the wrist alone moves the far end fast.
                if(gunHand&&grip.valid&&!valid[hand]&&gunHeld) {
                    auto world=CameraMath::HeadWorld(frame,reference,grip.pose,scale);
                    float length=0;for(int j=0;j<3;j++){const float d=gunPose.muzzle.m[12+j]-world.m[12+j];length+=d*d;}
                    length=std::sqrt(length)/scale;
                    gunValid=std::isfinite(length)&&length<1.8f;
                    for(int i=0;gunValid&&i<PunchGunPoints;i++) {
                        const float t=float(i)/float(PunchGunPoints-1);
                        for(int j=0;j<3;j++)gunPoints[i][j]=world.m[12+j]+(gunPose.muzzle.m[12+j]-world.m[12+j])*t;
                        float local[3]{grip.pose.position.x,grip.pose.position.y,grip.pose.position.z};
                        if(i)HandPunch::Local(gunPoints[i],frame.m,scale,local);
                        punch.hand[2+i].pointSpeed=punchSpeed[2+i].Step(local,poseTime);
                        punch.hand[2+i].speed=punch.hand[2].pointSpeed;
                    }
                }
            }
            if(!gunValid){for(auto& m:gunMotion)m.Reset();for(int i=2;i<PunchStrikers;i++){punchSpeed[i].Reset();punchPath[i].Reset();}}
            if(punching) {
                const auto headWorld=CameraMath::HeadWorld(frame,reference,current.tracking.head,scale);
                for(int j=0;j<3;j++)punch.head[j]=headWorld.m[12+j];
                punch.player=player;punch.scale=scale;
            }
        }
    }
    if(handPushLog&&handPushLogLines==0)
        HandPushLine("startup enabled=%d signatures=%d search=bodyStyle+path radiusCm=%.1f strength=%.2f maxForce=%.0f maxPerMass=%.1f pushPoint=contact jumpCm=%.0f pushSpeedCmS=%.0f maxSpeedCmS=%.0f shove=%d lightMass=%.0f velocityFactor=%.1f bodyPushLog=%d",
            int(handPush),int(handPushReady),handPushRadiusMetres*100.f,handPushStrength,HandPush::NativeMaxForce*handPushStrength,HandPush::NativeMaxPerMass*handPushStrength,
            HandPush::JumpMetres*100.f,HandPush::PushSpeedMetres*100.f,HandPush::MaxSpeedMetres*100.f,int(handPushShove),HandPush::LightMass,HandPush::VelocityFieldFactor,int(bodyPushReady));
    if(handPushLog) {
        // About 0.3 s after a push: did the object's centre move?
        for(auto& t:pushTracked) {
            if(!t.body||now<t.tick+300)continue;
            float c[3]{};
            if(ReadSprintMemory(t.body+0x80,c,sizeof(c))&&HandPush::Finite(c)) {
                float d[3]{};for(int j=0;j<3;j++)d[j]=c[j]-t.centre[j];
                HandPushLine("after-push object=%p movedCm=%.2f delta=%.2f,%.2f,%.2f msSincePush=%llu",
                    reinterpret_cast<void*>(t.owner),t.scale>0?std::sqrt(HandPush::Dot(d,d))*100.f/t.scale:-1.f,d[0],d[1],d[2],now-t.tick);
            }
            else HandPushLine("after-push object=%p unreadable",reinterpret_cast<void*>(t.owner));
            t={};
        }
        ++second.updates;
        if(!eligible)++second.gate[gate];
    }
    const bool gameTime=std::isfinite(dt)&&dt>=.001f&&dt<=.1f;
    if(punching) {
        if(handPunchLog)PunchSummary(now,!eligible?pushGateName[gate]:!gameTime?pushGateName[GateDt]:nullptr,punch.hand[0].speed,punch.hand[1].speed,punch.hand[2].speed,punch.hand[PunchStrikers-1].pointSpeed);
        if(!eligible||!gameTime){PunchClear();for(auto& p:punchSpeed)p.Reset();for(auto& p:punchPath)p.Reset();}
    }
    if(eligible&&!gameTime&&handPushLog)++second.gate[GateDt];
    auto flush=[&]() {
        if(!handPushLog||!second.start)return;
        if(now<second.start+1000)return;
        char text[1400]{};
        int used=sprintf_s(text,"second updates=%u eligible=%u",second.updates,second.eligible);
        for(int i=0;i<GateCount&&used>0;i++)if(second.gate[i])used+=sprintf_s(text+used,sizeof(text)-used," blocked.%s=%u",pushGateName[i],second.gate[i]);
        HandPushLine("%s",text);
        for(int hand=0;hand<2;hand++) {
            const auto& st=second.hands[hand];
            if(!second.handInvalid[hand]&&!st.queries)continue;
            char steps[300]{};int su=0;
            for(int i=0;i<HandPush::StepWhyCount&&su>=0&&size_t(su)<sizeof(steps);i++)if(second.step[hand][i])su+=sprintf_s(steps+su,sizeof(steps)-su," move.%s=%u",pushStepName[i],second.step[hand][i]);
            char a[900]{};PushStatsText(a,sizeof(a),st);
            HandPushLine("second hand=%s notUsableHand=%u maxSpeedCmS=%.0f%s | %s",hand?"left":"right",
                second.handInvalid[hand],second.maxSpeedCmS[hand],steps,a);
        }
        second={};second.start=now;
    };
    if(handPushLog&&!second.start)second.start=now;
    if(!eligible||!gameTime) {
        for(auto& m:motion)m.Reset();for(auto& m:gunMotion)m.Reset();haveBase=false;lastTick=0;flush();return;
    }
    if(tick==lastTick){flush();return;}
    lastTick=tick;
    if(handPushLog)++second.eligible;
    uintptr_t pushed[4]{};unsigned count{};
    for(int hand=0;hand<2;hand++) {
        float velocity[3]{};
        if(!valid[hand]){motion[hand].Reset();punchPath[hand].Reset();if(handPushLog)++second.handInvalid[hand];continue;}
        const bool moving=motion[hand].Step(points[hand],scale,tick,velocity);
        if(handPushLog) {
            ++second.step[hand][motion[hand].why];
            if(moving)second.maxSpeedCmS[hand]=std::max(second.maxSpeedCmS[hand],std::sqrt(HandPush::Dot(velocity,velocity))*100.f/scale);
        }
        if(punching&&punchPath[hand].Step(points[hand],scale,poseTime)) {
            auto& p=punch.hand[hand];p.valid=true;
            for(int j=0;j<3;j++){p.from[j]=punchPath[hand].from[j];p.to[j]=points[hand][j];}
        }
        if(!handPushReady||!handPush)continue;
        PushStats st{};
        // Detection uses the real path; pushing uses the speed capped as accepted.
        float pushVelocity[3]{};HandPush::PushVelocity(velocity,scale,pushVelocity);
        const int result=HandPushRaw(player,points[hand],moving?motion[hand].pathStart:nullptr,pushVelocity,moving,scale,dt,pushed,count,st,nullptr,hand);
        if(result<0){
            handPushReady=false;for(auto& m:motion)m.Reset();
            st.faults.pushDisabled(false,hand);
            if(handPushLog)HandPushLine("fault: hand pushing turned off for this launch");
            continue;
        }
        if(handPushLog) {
            second.hands[hand].Add(st);
            if(st.eligible&&(st.pushed||now>=lastEvent[hand]+200)) {
                lastEvent[hand]=now;
                char a[900]{};PushStatsText(a,sizeof(a),st);
                HandPushLine("hand=%s move=%s speedCmS=%.0f object=%p kind=%d mass=%.2f inwardCmS=%.1f force=%s magnitude=%.2f shoveCmS=%.0f | %s",
                    hand?"left":"right",pushStepName[motion[hand].why],moving?std::sqrt(HandPush::Dot(velocity,velocity))*100.f/scale:0.f,
                    reinterpret_cast<void*>(st.lastOwner),st.lastKind,st.lastMass,st.lastInwardCmS,
                    st.lastForce>=0?pushForceName[st.lastForce]:"-",st.lastMagnitude,st.shoves?st.lastShoveCmS:0.f,a);
            }
        }
    }
    for(int i=0;gunValid&&i<PunchGunPoints;i++) {
        float velocity[3]{};
        if(punching&&punchPath[2+i].Step(gunPoints[i],scale,poseTime)) {
            auto& p=punch.hand[2+i];p.valid=p.weapon=true;
            for(int j=0;j<3;j++){p.from[j]=punchPath[2+i].from[j];p.to[j]=gunPoints[i][j];}
        }
        if(!gunMotion[i].Step(gunPoints[i],scale,tick,velocity))continue;
        if(!handPushReady||!weaponPush)continue;
        PushStats st{};
        float pushVelocity[3]{};HandPush::PushVelocity(velocity,scale,pushVelocity);
        if(HandPushRaw(player,gunPoints[i],gunMotion[i].pathStart,pushVelocity,true,scale,dt,pushed,count,st,gunPose.instance,GunHapticHand())<0) {
            handPushReady=false;
            st.faults.pushDisabled(true,i);
            if(handPushLog)HandPushLine("fault: hand pushing turned off for this launch");
            break;
        }
        if(handPushLog&&st.pushed)
            HandPushLine("weapon point=%d speedCmS=%.0f object=%p kind=%d mass=%.2f shoves=%u",i,
                std::sqrt(HandPush::Dot(velocity,velocity))*100.f/scale,reinterpret_cast<void*>(st.lastOwner),st.lastKind,st.lastMass,st.shoves);
    }
    if(punching){punch.tick=now;PunchPublish(punch);}
    flush();
}
void __fastcall SenseUpdateHook(void* self,void*,float dt) {
    auto previous=senseQueries;
    {std::lock_guard lock(stateMutex);
        senseQueries=current.active && current.playerInstance &&
            *reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8)==current.playerInstance;
    }
    bool sample=false;
    uint64_t now{};
    const bool forgivingDrive=forgivingAimEnabled&&interactionProbesReady&&!previous&&senseQueries&&dt>0;
    uint64_t timingBegin{},timingAfterBegin{},timingAfterGame{};
    if(forgivingDrive) {
        forgivingPlayer=*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(self)+8);
        GrabTick(GetTickCount64());
        if(interactionTimingLog)timingBegin=TimingNow();
        ForgivingBegin(self);
        if(interactionTimingLog)timingAfterBegin=TimingNow();
    }
    if(interactionDiagLog&&interactionProbesReady&&!previous&&senseQueries&&dt>0&&interactionSampleCount.load()<300){
        now=GetTickCount64();
        auto next=interactionNextSample.load();
        sample=now>=next&&interactionNextSample.compare_exchange_strong(next,now+2000);
    }
    if(sample){
        interactionSample={};interactionSample.active=true;interactionSample.tick=now;
        std::lock_guard lock(stateMutex);interactionSample.native=current.originalWorld;
        interactionSample.scale=current.scale;interactionSample.source=unsigned(InteractionSource());
    }
    const bool pushUpdate=!previous&&senseQueries;
    // Hand nudges search before the game's update, like the pickup search.
    if(pushUpdate&&(handPushReady||PunchOn()))UpdateHandPush(dt);
    originalSenseUpdate(self,dt);senseQueries=previous;
    if(forgivingDrive&&interactionTimingLog)timingAfterGame=TimingNow();
    if(forgivingDrive)ForgivingEnd();
    if(forgivingDrive&&interactionTimingLog)TimingFinish(timingBegin,timingAfterBegin,timingAfterGame);
    if(sample){interactionSample.active=false;++interactionSampleCount;WriteInteractionSample();}
}
uintptr_t VA(uintptr_t preferred);
void* __fastcall PlayerWorldHook(void* self,void*) {
    if(projectileShot) {
        // A player rocket's launch frame is asking where the player camera
        // looks (see ProjectileAim.h). Answer with the gun barrel, but only
        // for a real PlayerCamera; anything else keeps the native answer.
        auto native=static_cast<float*>(originalPlayerWorld(self));
        auto shot=projectileShot;
        if(++shot->queries==1 && native)for(int i=0;i<3;i++)shot->nativeForward[i]=native[8+i];
        if(projectileCamera && native && *reinterpret_cast<uintptr_t*>(self)==VA(ProjectileAim::playerCameraVtable)) {
            ++shot->applied;return const_cast<float*>(projectileCamera);
        }
        return native;
    }
    if(throwQueries || throwPreview) {
        // A grenade throw is asking which way the player camera faces. The game
        // keeps only this matrix's orientation (the release point is the hand
        // bone), so answering with the chosen aim turns the throw and nothing
        // else. DirectionWorld refuses a camera that is not the current
        // manager's PlayerCamera, and every unavailable case (menus, scope,
        // tracking loss, ThrowAim=Mouse) keeps the native answer.
        // A prediction for the marker asks the same question; it is not counted.
        const bool sample=throwQueries && !throwPreview;
        auto native=static_cast<float*>(originalPlayerWorld(self));
        if(sample)++throwSample.queries;
        thread_local CameraMath::Matrix throwTarget;
        const auto throwSource=leftHanded&&throwAim.load()==DirectionConfig::Source::Controller?DirectionConfig::Source::LeftController:throwAim.load();
        if(native && DirectionWorld(throwSource,throwTarget,nullptr,ThrowAim::ManagerOf(self))) {
            if(sample && throwSample.applied++==0){ThrowAim::CopyRows(throwSample.native,native);ThrowAim::CopyRows(throwSample.used,throwTarget.m);}
            return throwTarget.m;
        }
        if(sample && native && throwSample.queries==1){ThrowAim::CopyRows(throwSample.native,native);ThrowAim::CopyRows(throwSample.used,native);}
        return native;
    }
    if(senseQueries) {
        thread_local CameraMath::Matrix target;
        if(InteractionWorld(target)){RecordInteractionTransform(target);++interactionQueries;return target.m;}
    }
    return originalPlayerWorld(self);
}
using ThrowFunction=uintptr_t(__thiscall*)(void*,void*,void*,void*,void*);
ThrowFunction originalThrow{};
uintptr_t VA(uintptr_t preferred);
// Where the player's next throw should first hit, with the game's own launch
// setup and collision (see ThrowAim.h). Game thread only. No C++ objects with
// destructors here, so a fault inside a game call is caught and reported.
struct ThrowPrediction {
    unsigned reason{}; // 0 ok; 1 no player, 2 no inventory, 3 not the player's grenade slot, 4 no grenade selected,
                       // 5 none left, 6 placed type (mine), 7 launch setup gave nothing, 8 no collision world,
                       // 9 no contact within the game's range, 10 fault inside a game call
    float start[3]{},dir[3]{},landing[3]{};float angle{},speed{};unsigned segments{};
    float normal[3]{};bool normalValid{};   // facing of the surface at the landing (game axes)
};
using CollisionQuery=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void*);
// One segment through the game's collision query, as 0x75C370 asks it.
bool QuerySegment(CollisionQuery query,void* world,void* owner,const float* p0,const float* p1,float* hit) {
    alignas(16) unsigned char out[0x200];
    memset(out,0,sizeof(out));
    if(!query(world,ThrowAim::collisionHash,p0,p1,out,owner))return false;
    memcpy(hit,out+0x10,12);return true;
}
bool PredictThrowRaw(void* instance,ThrowPrediction& p) {
    __try {
        if(!instance){p.reason=1;return false;}
        using InventoryOf=unsigned char*(__cdecl*)(void*);
        auto inventory=reinterpret_cast<InventoryOf>(VA(ThrowAim::inventoryOf))(instance);
        if(!inventory){p.reason=2;return false;}
        auto weapon=*reinterpret_cast<unsigned char**>(inventory+0x18);
        if(!weapon || *reinterpret_cast<uintptr_t*>(weapon)!=VA(ThrowAim::secondaryVtable) ||
           *reinterpret_cast<void**>(weapon+0x64)!=instance){p.reason=3;return false;}
        auto data=*reinterpret_cast<unsigned char**>(weapon+0x88);
        if(!data){p.reason=4;return false;}
        if(*reinterpret_cast<uint32_t*>(data+8)==2){p.reason=6;return false;}
        using Count=int(__thiscall*)(void*);
        if(reinterpret_cast<Count>(VA(ThrowAim::grenadeCount))(weapon)<=0){p.reason=5;return false;}
        alignas(16) float angles[16]{};alignas(16) float target[4]{};alignas(16) float frame[16]{};
        float speed=0;
        using Setup=int(__thiscall*)(void*,float*,float*,float*,float*,int);
        // Same call as the real throw at 0x75DB80 (bone selector 0).
        int count=reinterpret_cast<Setup>(VA(ThrowAim::launchSetup))(weapon,angles,target,frame,&speed,0);
        if(count<1 || !(speed>0)){p.reason=7;return false;}
        // 0x75DB85-0x75DBA4: 45 degrees unless the stored index picks a candidate.
        // That angle is the game's random spread around the aim (see ThrowAim.h),
        // so it is logged only; the marker launches along the aim, its centre.
        float angle=45.f;
        auto index=*reinterpret_cast<uint32_t*>(weapon+0x84);
        if(index<16 && index+1<=uint32_t(count))angle=angles[index];
        alignas(16) float v[4];ThrowAim::LaunchVelocity(frame,0.f,speed,v);
        auto world=*reinterpret_cast<unsigned char**>(VA(ThrowAim::collisionWorld));
        if(!world){p.reason=8;return false;}
        auto query=reinterpret_cast<CollisionQuery>((*reinterpret_cast<uintptr_t**>(world))[0x58/4]);
        for(int i=0;i<3;i++){p.start[i]=frame[12+i];p.dir[i]=v[i]/speed;}
        p.angle=angle;p.speed=speed;
        auto collide=[query,world,instance](const float* p0,const float* p1,float* hit){return QuerySegment(query,world,instance,p0,p1,hit);};
        alignas(16) float hitFrom[4],hitTo[4];
        if(!ThrowAim::PredictLanding(frame+12,v,collide,p.landing,&p.segments,hitFrom,hitTo)){p.reason=9;return false;}
        p.normalValid=ThrowAim::SurfaceNormal(hitFrom,hitTo,p.landing,collide,p.normal);
        p.reason=0;return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {p.reason=10;return false;}
}
bool PredictThrow(void* instance,ThrowPrediction& p) {
    const bool previous=throwPreview;throwPreview=true;
    bool ok=PredictThrowRaw(instance,p);
    throwPreview=previous;return ok;
}
void NoteMarker(const char* what,unsigned reason) {
    if(!throwLog.load()||markerNotes.fetch_add(1)>=200)return;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-throw.log","a"))return;
    fprintf(f,"marker %s tick=%llu reason=%u\n",what,GetTickCount64(),reason);fclose(f);
}
// Remote detonate: the game's own test 0x66BC70 (see ThrowAim.h), read each
// camera update on the game thread. Only used while the marker owns the throw
// input (with ThrowMarker=0 the layout already sends a held RB).
std::atomic<bool> detonateReady{};std::atomic<unsigned> detonateNotes{};
void NoteDetonate(const char* what,uint64_t heldMs) {
    if(detonateNotes.fetch_add(1)>=200)return;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-throw.log","a"))return;
    fprintf(f,"detonate %s tick=%llu heldMs=%llu\n",what,GetTickCount64(),heldMs);fclose(f);
}
bool ReadDetonateReady(void* instance) {
    __try {
        if(!instance)return false;
        using InventoryOf=unsigned char*(__cdecl*)(void*);
        auto inventory=reinterpret_cast<InventoryOf>(VA(ThrowAim::inventoryOf))(instance);
        return inventory && *reinterpret_cast<uint32_t*>(inventory+ThrowAim::detonateField)!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Called at the end of each camera update; the marker works only while the throw button is held.
void UpdateThrowMarker() {
    thread_local unsigned lastReason=~0u;thread_local bool wasAiming=false;
    void* instance{};
    {std::lock_guard lock(stateMutex);if(current.active)instance=current.playerInstance;}
    {
        const bool ready=MarkerOn() && ReadDetonateReady(instance);
        if(ready!=detonateReady.exchange(ready))NoteDetonate(ready?"ready":"cleared",0);
    }
    const bool aiming=MarkerOn() && throwAiming.load();
    if(!aiming) {
        if(wasAiming){std::lock_guard lock(throwMarkerMutex);throwMarker.valid=false;}
        wasAiming=false;lastReason=~0u;return;
    }
    ThrowPrediction p{};
    bool ok=instance && PredictThrow(instance,p);
    if(!instance)p.reason=1;
    {
        std::lock_guard lock(throwMarkerMutex);
        throwMarker.valid=ok;throwMarker.tick=GetTickCount64();
        throwMarker.normalValid=ok && p.normalValid;
        if(ok)memcpy(throwMarker.point,p.landing,sizeof(throwMarker.point));
        if(ok)memcpy(throwMarker.normal,p.normal,sizeof(throwMarker.normal));
    }
    // One line when aiming starts and whenever the outcome changes, not per frame.
    if(!wasAiming || p.reason!=lastReason)NoteMarker(ok?"shown":"hidden",p.reason);
    wasAiming=true;lastReason=p.reason;
}
// The game's launch frame for a real throw (0x763D90's result), logged only.
using LaunchFrameFunction=float*(__cdecl*)(float*,void*,void*,void*,float,void*,void*);
LaunchFrameFunction originalLaunchFrame{};
// Outside a throw the same function builds every other projectile's launch
// frame (rockets); ProjectileLaunch handles the player's own shots.
float* ProjectileLaunch(float* out,void* owner,void* b,void* c,float speed,void* d,void* target);
float* __cdecl LaunchFrameHook(float* out,void* a,void* b,void* c,float angle,void* d,void* e) {
    if(!throwQueries && !throwPreview)return ProjectileLaunch(out,a,b,c,angle,d,e);
    auto result=originalLaunchFrame(out,a,b,c,angle,d,e);
    if(throwQueries && !throwPreview && result && !throwSample.actualSeen) {
        throwSample.actualSeen=true;
        for(int i=0;i<3;i++){throwSample.actualStart[i]=result[12+i];throwSample.actualForward[i]=result[8+i];}
    }
    return result;
}
// One line per throw, written the moment it happens (DeusExHRVR-throw.log).
// queries=0 means the game never asked the player camera: an NPC throw, or a
// path this build does not change.
void WriteThrowLine(const ThrowAim::Sample& s) {
    if(!throwLog.load())return;
    auto n=throwCount.fetch_add(1)+1;
    if(n>ThrowAim::maxLogLines)return;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-throw.log","a"))return;
    fprintf(f,"throw %u tick=%llu aim=%s queries=%u applied=%u handsSuspended=%d rowAnglesDeg=%.1f,%.1f,%.1f"
              " native=%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f used=%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f%s\n",
        n,GetTickCount64(),DirectionConfig::Name(throwAim),s.queries,s.applied,int(handsSuspendedByMode.load()),
        ThrowAim::RowAngleDeg(s.native,s.used),ThrowAim::RowAngleDeg(s.native+4,s.used+4),ThrowAim::RowAngleDeg(s.native+8,s.used+8),
        s.native[0],s.native[1],s.native[2],s.native[4],s.native[5],s.native[6],s.native[8],s.native[9],s.native[10],
        s.used[0],s.used[1],s.used[2],s.used[4],s.used[5],s.used[6],s.used[8],s.used[9],s.used[10],
        n==ThrowAim::maxLogLines?" (last line this launch)":"");
    if(s.predicted || s.actualSeen) {
        // The marker's model against what the game built: start points and
        // launch directions should agree; dirAngleDeg is the gap between them.
        fprintf(f,"  marker throw %u heldMs=%llu predicted=%d landed=%d angleDeg=%.2f speed=%.3f start=%.1f,%.1f,%.1f dir=%.4f,%.4f,%.4f landing=%.1f,%.1f,%.1f"
                  " | game start=%.1f,%.1f,%.1f forward=%.4f,%.4f,%.4f seen=%d dirAngleDeg=%.2f surface=%d %.3f,%.3f,%.3f\n",
            n,s.heldMs,int(s.predicted),int(s.landed),s.angleDeg,s.speed,
            s.predictedStart[0],s.predictedStart[1],s.predictedStart[2],s.predictedDir[0],s.predictedDir[1],s.predictedDir[2],
            s.predictedLanding[0],s.predictedLanding[1],s.predictedLanding[2],
            s.actualStart[0],s.actualStart[1],s.actualStart[2],s.actualForward[0],s.actualForward[1],s.actualForward[2],int(s.actualSeen),
            s.actualSeen&&s.predicted?ThrowAim::RowAngleDeg(s.predictedDir,s.actualForward):-1.f,
            int(s.normalValid),s.normal[0],s.normal[1],s.normal[2]);
    }
    fclose(f);
}
uintptr_t __fastcall ThrowHook(void* self,void*,void* a,void* b,void* c,void* d) {
    const bool previous=throwQueries;
    throwSample={};throwQueries=true;
    throwSample.heldMs=throwHeldMs.exchange(0);
    if(MarkerOn()) {
        // What the marker would have shown at this exact moment, for the log.
        void* instance{};
        {std::lock_guard lock(stateMutex);if(current.active)instance=current.playerInstance;}
        ThrowPrediction p{};
        if(instance && *reinterpret_cast<void**>(static_cast<unsigned char*>(self)+0x64)==instance) {
            throwSample.landed=PredictThrow(instance,p);
            throwSample.predicted=p.reason==0||p.reason==9;
            memcpy(throwSample.predictedStart,p.start,12);memcpy(throwSample.predictedDir,p.dir,12);
            memcpy(throwSample.predictedLanding,p.landing,12);throwSample.angleDeg=p.angle;throwSample.speed=p.speed;
            memcpy(throwSample.normal,p.normal,12);throwSample.normalValid=p.normalValid;
        }
    }
    auto result=originalThrow(self,a,b,c,d);
    throwQueries=previous;
    WriteThrowLine(throwSample);
    return result;
}
// SprintDirection.h. The direction to sprint in, taken where the game reads the stick for movement.
// raw: that read was given as it is, so the velocity has to be turned.
struct SprintFrame {uintptr_t instance{};float to[2]{};uint64_t tick{};bool raw{};};
std::mutex sprintFrameMutex;
SprintFrame sprintFrame;
bool NativeSprinting() {
    const auto tick=nativeSprintActiveTick.load(),now=GetTickCount64();
    return nativeSprintActive.load()&&tick&&now>=tick&&now-tick<250;
}
void TakeSprintFrame() {
    SprintFrame next;
    const auto source=SprintSource();
    CameraMath::Matrix direction;
    if(source!=DirectionConfig::Source::Mouse&&!NativeCoverActive()&&!CoverScopedFromCover()&&DirectionWorld(source,direction)) {
        {std::lock_guard lock(stateMutex);next.instance=reinterpret_cast<uintptr_t>(current.playerInstance);}
        next.tick=GetTickCount64();
        std::lock_guard lock(sprintFrameMutex);
        // Pointing straight up or down: keep going the way he is.
        if(!SprintDirection::Heading(direction.m+8,next.to)) {
            if(!sprintFrame.raw||sprintFrame.instance!=next.instance)next.tick=0;
            else memcpy(next.to,sprintFrame.to,sizeof(next.to));
        }
        next.raw=next.tick&&next.instance&&NativeSprinting();
    }
    std::lock_guard lock(sprintFrameMutex);
    sprintFrame=next;
}
// The angle from the way this instance faces to the direction. raw: whether the stick was given as it is.
bool SprintAngle(uintptr_t instance,float& angle,bool& raw) {
    SprintFrame f;
    {std::lock_guard lock(sprintFrameMutex);f=sprintFrame;}
    const auto now=GetTickCount64();float yaw{};
    if(!instance||f.instance!=instance||!f.tick||now<f.tick||now-f.tick>=250)return false;
    raw=f.raw;
    return ReadSprintMemory(instance+0x38,&yaw,4)&&SprintDirection::Angle(yaw,f.to,angle);
}
// [VR] SprintDirectionLog=1 writes DeusExHRVR-sprint.log, replaced each launch, at most 1500 lines.
void SprintDirectionLine(uintptr_t instance,float angle,const float* before,const float* after) {
    static unsigned lines{};static uint64_t last{};static float from[2]{};static uint64_t fromTick{};
    const auto now=GetTickCount64();
    if(!sprintDirectionLog||lines>=1500||(lines&&now<last+100))return;
    last=now;
    float at[2]{},yaw{},moved=-1,heading=0;
    ReadSprintMemory(instance+0x38,&yaw,4);
    if(ReadSprintMemory(instance+0x20,at,sizeof(at))) {
        if(fromTick&&now>fromTick&&now-fromTick<300){const float x=at[0]-from[0],y=at[1]-from[1];moved=std::hypot(x,y)*1000.f/float(now-fromTick);heading=std::atan2(y,x)*57.29578f;}
        from[0]=at[0];from[1]=at[1];fromTick=now;
    }
    FILE* f{};if(LogState::open(13,&f,"DeusExHRVR-sprint.log",lines?"a":"w"))return;
    if(!lines)fprintf(f,"# degrees on the ground; faces = Jensen, game = what the game made, sent = what it was given (units a second), moved = how he really went\n");
    ++lines;
    fprintf(f,"%llu source=%s faces=%.1f turn=%.1f game=%.1f/%.0f sent=%.1f/%.0f moved=%.1f/%.0f\n",now,DirectionConfig::Name(SprintSource()),
        std::atan2(-std::cos(yaw),std::sin(yaw))*57.29578f,angle*57.29578f,std::atan2(before[1],before[0])*57.29578f,std::hypot(before[0],before[1]),
        std::atan2(after[1],after[0])*57.29578f,std::hypot(after[0],after[1]),heading,moved);
    LogState::close(13,f,lines>=1500);
}
using PlayerVelocity=float*(__thiscall*)(void*,float*);
using PlayerLocalVelocity=float*(__cdecl*)(float*,void*,int);
PlayerVelocity originalPlayerVelocity{};
PlayerLocalVelocity originalPlayerLocalVelocity{};
// Same owner lookup as 7B89D5 -> 7A9080, then 7B89E0.
uintptr_t VelocityActor(uintptr_t self){
    uintptr_t index{},table{},owner{},player{};
    unsigned char flags{};
    if(!self||!ReadSprintMemory(self+0x20,&index,4)||index>0xffffff||
       !ReadSprintMemory(base+0x19e1870-0x400000,&table,4)||!table)return 0;
    const auto slot=table+8*index;
    if(!ReadSprintMemory(slot,&flags,1)||(flags&2)||!ReadSprintMemory(slot+4,&owner,4)||
       !owner||!ReadSprintMemory(owner+0x20,&player,4))return 0;
    return player;
}
// 0x7B89C0: the player's velocity in the world. Only his controller has this function.
float* __fastcall PlayerVelocityHook(void* self,void*,float* out) {
    auto* result=originalPlayerVelocity(self,out);
    uintptr_t instance{};
    {std::lock_guard lock(sprintFrameMutex);if(sprintFrame.raw)instance=sprintFrame.instance;}
    float angle{};bool raw{};
    if(result&&SprintAngle(instance,angle,raw)&&raw&&std::isfinite(result[0])&&std::isfinite(result[1])) {
        const float before[2]{result[0],result[1]};
        SprintDirection::Turn(result,angle);
        SprintDirectionLine(instance,angle,before,result);
    }
    if(physicalWalking&&result&&result==out&&!NativeSprinting()){
        std::unique_lock lock(stateMutex,std::try_to_lock);
        if(lock.owns_lock()&&followBody.actor&&
           FollowAllowed(VelocityActor(uintptr_t(self)),current.managerAddress,GetTickCount64()))
            followBody.offer(result);
    }
    return result;
}
// 0x7B6E80: his present speed along his own axes (x sideways, y ahead).
float* __cdecl PlayerLocalVelocityHook(float* out,void* who,int matrix) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress())-base+0x400000;
    auto* result=originalPlayerLocalVelocity(out,who,matrix);
    if(!result||matrix||(caller!=SprintDirection::StartRead&&caller!=SprintDirection::StopRead&&caller!=SprintDirection::SpeedRead))return result;
    uint32_t instance{};float angle{};bool raw{};
    if(!ReadSprintMemory(reinterpret_cast<uintptr_t>(who)+0x20,&instance,4)||!SprintAngle(instance,angle,raw))return result;
    if(caller==SprintDirection::SpeedRead&&!raw)return result;
    if(std::isfinite(result[0])&&std::isfinite(result[1]))SprintDirection::Turn(result,-angle);
    return result;
}
float __fastcall InputAxisHook(void* self,void*,uint32_t index,bool requireActive) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress())-base+0x400000;
    float value=originalInputAxis(self,index,requireActive);
    // The game reads strafe first, then walk, once each for movement.
    bool raw=false;
    if(sprintDirectionReady&&(caller==SprintDirection::StrafeRead||caller==SprintDirection::WalkRead)) {
        bool mine;{std::lock_guard lock(stateMutex);mine=index==current.inputIndex;}
        if(mine) {
            if(caller==SprintDirection::StrafeRead)TakeSprintFrame();
            std::lock_guard lock(sprintFrameMutex);raw=sprintFrame.raw;
        }
    }
    if(NativeCoverActive()||CoverScopedFromCover())return value; // native cover movement/peeking axes, also scoped from cover
    auto walk=walkAction.load(),strafe=strafeAction.load();
    const auto source=movementDirection.load();
    const unsigned response=motionControls?movementResponse.load():0;
    if((source==DirectionConfig::Source::Mouse&&response==0) || !walk || !strafe || (self!=walk && self!=strafe))return value;
    {std::lock_guard lock(stateMutex);if(index!=current.inputIndex)return value;}
    CameraMath::Matrix target,native;
    if(!DirectionWorld(source==DirectionConfig::Source::Mouse?DirectionConfig::Source::Headset:source,target,&native))return value;
    // Both locomotion actions must be evaluated: W can become a strafe even
    // when the original strafe action is zero/inactive. Call the trampoline
    // for the partner axis so the pair is rotated exactly once.
    float x=self==strafe?value:originalInputAxis(strafe,index,requireActive);
    float y=self==walk?value:originalInputAxis(walk,index,requireActive);
    if(!std::isfinite(x) || !std::isfinite(y))return value;
    auto shaped=CameraMath::MovementResponse(x,y,response);
    auto axes=raw||source==DirectionConfig::Source::Mouse?shaped:CameraMath::ReorientMovement(shaped.strafe,shaped.walk,native,target);
    if(DiagnosticOptions::runtime)++movementAxes;
    if(DiagnosticOptions::runtime && std::abs(x)+std::abs(y)>.01f) {
        std::lock_guard lock(stateMutex);
        lastMoveInput[0]=x;lastMoveInput[1]=y;
        lastMoveOutput[0]=axes.strafe;lastMoveOutput[1]=axes.walk;
        lastMoveHeading=CameraMath::HeadingDelta(native,target);
    }
    return self==strafe?axes.strafe:axes.walk;
}
bool ResolveNativePair(WeaponPose& pose,MuzzleQueryDiagnostic::Site site=MuzzleQueryDiagnostic::Camera,void* subject=nullptr);
WeaponPose ReadWeaponPose(bool resolve=true,MuzzleQueryDiagnostic::Site site=MuzzleQueryDiagnostic::Camera,void* subject=nullptr,bool hands=false) {
    WeaponPose pose;
    {
        std::lock_guard lock(stateMutex);pose=weaponPose;
        if(hands && !pose.weapon && unarmedHandPose.active)pose=unarmedHandPose;
        auto now=GetTickCount64();
        pose.active=pose.active && (!drawing.active || drawing.scale==pose.scale) && current.active && requested && !screenReasons && now>=pose.tick && now-pose.tick<250;
    }
    pose.nativeCover=NativeCoverActive();
    // Native animation is read at consumption time, not retained as a learned
    // grip or a previous-frame offset. No state mutex held during engine calls.
    if(resolve && pose.active && pose.nativeRequested && !pose.nativeCover &&
       (controllerHandsForceFallback.load() || !ResolveNativePair(pose,site,subject))) {
        // A rejected hand model must not disable the original floating weapon
        // or its firing ray. Use the uncalibrated controller muzzle consistently.
        pose.nativeValid=false;pose.nativeRequested=false;pose.muzzle=pose.controllerRaw;
        pose.active=NativeHandWeapon::Rigid(pose.muzzle);
    }
    // Left-handed mode: the gun is moved as a mirror image of its right-handed hold (see
    // ModelHandAlignment::MirrorGun), for its draw and its shots alike. Hand placement
    // reads the pose with resolve=false and stays right-handed until MirrorPose.
    if(leftHanded&&resolve&&pose.active&&!pose.nativeCover) {
        CameraMath::Matrix c{};
        if(ModelHandAlignment::MirrorGun(pose.muzzle,pose.mirrorTarget,c)) {
            pose.muzzle=CameraMath::Multiply(pose.muzzle,c);
            if(pose.nativeValid)pose.delta=CameraMath::Multiply(pose.delta,c);
            pose.controllerRaw=CameraMath::Multiply(pose.controllerRaw,c);
        }
    }
    return pose;
}
WeaponPose PunchWeaponPose(){return ReadWeaponPose(true,MuzzleQueryDiagnostic::Aim);}

uint32_t RigidFault(const CameraMath::Matrix& m) {
    for(float v:m.m)if(!std::isfinite(v))return 1;
    if(std::abs(m.m[15]-1.f)>.01f)return 2;
    for(int r=0;r<3;r++)for(int c=r;c<3;c++) {
        float dot=0;for(int j=0;j<3;j++)dot+=m.m[r*4+j]*m.m[c*4+j];
        if(std::abs(dot-(r==c?1.f:0.f))>.02f)return 3;
    }
    return 0;
}
bool RigidWeaponMatrix(const CameraMath::Matrix& m) {
    for(float v:m.m)if(!std::isfinite(v))return false;
    if(std::abs(m.m[15]-1.f)>.01f)return false;
    for(int r=0;r<3;r++)for(int c=r;c<3;c++) {
        float dot=0;for(int j=0;j<3;j++)dot+=m.m[r*4+j]*m.m[c*4+j];
        if(std::abs(dot-(r==c?1.f:0.f))>.02f)return false;
    }
    return true;
}
// CRASHED THE GAME 2026-10-14, 1:32 PM, while Mark was calibrating. The dump
// (dxhrdc_66_crash_2026_10_14T17_32_6C0.mdmp) is an access violation reading
// 0x4B1 at DXHRDC.exe+0x34F3E7 = 0x74F3E7 - the fourth instruction of this very
// function:
//     0074F3E4  mov eax,[esi+78h]           ; weapon->+0x78
//     0074F3E7  cmp byte ptr [eax+4B1h],0   ; <- eax was NULL
// The game assumes +0x78 is live and does not check it. The mod calls here with
// `pose.weapon`, which ReadWeaponPose allows to be up to 250 ms STALE - so a
// weapon torn down inside that window (a switch, a holster, a calibration tap)
// leaves a dead pointer that the game then walks off.
//
// Checked here rather than at the call site because every caller has the same
// exposure. The vtable test is the one the weapon path already uses elsewhere.
bool WeaponMuzzleSafe(void* weapon) {
    if(!weapon)return false;
    auto w=static_cast<unsigned char*>(weapon);
    // Still a weapon object, not freed memory that happens to be mapped.
    if(*reinterpret_cast<uintptr_t*>(w)!=base+0xab1944-0x400000)return false;
    // The exact field the faulting instruction dereferences.
    if(!*reinterpret_cast<void**>(w+0x78))return false;
    return true;
}
uintptr_t NativeWeaponMuzzle(void* weapon,CameraMath::Matrix* out,int barrel,bool firstPerson) {
    if(!WeaponMuzzleSafe(weapon))return 0;
    auto previous=nativeWeaponQuery;nativeWeaponQuery=true;
    auto result=originalWeaponMuzzle(weapon,out,barrel,firstPerson);
    nativeWeaponQuery=previous;return result;
}
// One line per player projectile, written when it is launched
// (DeusExHRVR-projectile.log, at most 300 per launch of the game).
void WriteProjectileLine(const ProjectileAim::Shot& s) {
    if(!projectileLog.load())return;
    auto n=projectileCount.fetch_add(1)+1;
    if(n>ProjectileAim::maxLogLines)return;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-projectile.log","a"))return;
    fprintf(f,"shot %u tick=%llu aim=%s queries=%u applied=%u handsSuspended=%d barrelGapDeg=%.1f"
              " native=%.3f,%.3f,%.3f used=%.3f,%.3f,%.3f launch=%.3f,%.3f,%.3f start=%.1f,%.1f,%.1f"
              " nativeToLaunchDeg=%.1f usedToLaunchDeg=%.1f%s\n",
        n,GetTickCount64(),ProjectileAim::ReasonName(s.reason),s.queries,s.applied,int(handsSuspendedByMode.load()),s.barrelGapDeg,
        s.nativeForward[0],s.nativeForward[1],s.nativeForward[2],s.usedForward[0],s.usedForward[1],s.usedForward[2],
        s.launchForward[0],s.launchForward[1],s.launchForward[2],s.start[0],s.start[1],s.start[2],
        ProjectileAim::AngleDeg(s.nativeForward,s.launchForward),ProjectileAim::AngleDeg(s.usedForward,s.launchForward),
        n==ProjectileAim::maxLogLines?" (last line this launch)":"");
    fclose(f);
}
// Launch frame (0x763D90) of a projectile that is not a throw. Only the
// player's own shots with no explicit target are changed (ProjectileAim.h):
// the hand must be driving the gun and the launch matrix must be that gun's
// barrel. NPC shots pass straight through and are not logged.
float* ProjectileLaunch(float* out,void* owner,void* b,void* c,float speed,void* d,void* target) {
    void* player{};
    {std::lock_guard lock(stateMutex);if(current.active)player=current.playerInstance;}
    if(!owner || owner!=player || !projectileAim.load())return originalLaunchFrame(out,owner,b,c,speed,d,target);
    const bool cover=NativeCoverActive();
    ProjectileAim::Shot shot{};
    alignas(16) float camera[16]{};
    if(!gunFiring)shot.reason=ProjectileAim::NotGunFire;
    else if(target)shot.reason=ProjectileAim::HasTarget;
    else if(!c)shot.reason=ProjectileAim::NotRigid;
    else if(cover) {
        // In cover the rocket leaves Jensen's own barrel (the game's launch
        // position). Its ray comes from the right controller, so it flies to
        // the point the cover crosshair marks. No controller frame = native.
        auto pose=ReadWeaponPose(false);
        CameraMath::Matrix frame;
        if(!experimentalMotionControls || !pose.active || pose.owner!=owner || pose.weapon!=gunFiring || !CoverPointingFrame(frame))
            return originalLaunchFrame(out,owner,b,c,speed,d,target);
        std::memcpy(camera,frame.m,sizeof(camera));
        for(int i=0;i<3;i++)shot.usedForward[i]=camera[8+i];
        shot.reason=ProjectileAim::CoverPointing;
    }
    else {
        auto pose=ReadWeaponPose(false);
        CameraMath::Matrix launch;std::memcpy(launch.m,c,sizeof(launch.m));
        if(!experimentalMotionControls || !pose.active || pose.owner!=owner || pose.weapon!=gunFiring)shot.reason=ProjectileAim::HandsInactive;
        else if(!RigidWeaponMatrix(launch))shot.reason=ProjectileAim::NotRigid;
        else {
            // The barrel points along -row 1 of the muzzle (FiringFromMuzzle).
            const float hand[3]{-pose.muzzle.m[4],-pose.muzzle.m[5],-pose.muzzle.m[6]};
            const float barrel[3]{-launch.m[4],-launch.m[5],-launch.m[6]};
            shot.barrelGapDeg=ProjectileAim::AngleDeg(hand,barrel);
            if(shot.barrelGapDeg<0 || shot.barrelGapDeg>ProjectileAim::maxBarrelGapDeg)shot.reason=ProjectileAim::BarrelMismatch;
            else {
                ProjectileAim::CameraFromMuzzle(launch.m,camera);
                for(int i=0;i<3;i++)shot.usedForward[i]=camera[8+i];
                shot.reason=ProjectileAim::Applied;
            }
        }
    }
    auto previousShot=projectileShot;auto previousCamera=projectileCamera;
    projectileShot=&shot;projectileCamera=(shot.reason==ProjectileAim::Applied||shot.reason==ProjectileAim::CoverPointing)?camera:nullptr;
    auto result=originalLaunchFrame(out,owner,b,c,speed,d,target);
    projectileShot=previousShot;projectileCamera=previousCamera;
    if(result)for(int i=0;i<3;i++){shot.launchForward[i]=result[8+i];shot.start[i]=result[12+i];}
    WriteProjectileLine(shot);
    return result;
}
// PrimaryWeapon fire (0x752D10, thiscall, no stack arguments, result in eax):
// marks which gun is firing so ProjectileLaunch changes only its shots.
using GunFireFunction=uintptr_t(__thiscall*)(void*);
GunFireFunction originalGunFire{};
uintptr_t __fastcall GunFireHook(void* self,void*) {
    auto previous=gunFiring;gunFiring=self;
    auto result=originalGunFire(self);
    gunFiring=previous;return result;
}
// Frame and pivot are immutable model data. The live bone/muzzle are never cached.
bool NativeModelFrame(void* model,const std::shared_ptr<const HandOnlyGeometry::Plan>& plan,
                      CameraMath::Matrix& frame,ModelHandAlignment::V& pivot,InteractionCurl::Definition* curl=nullptr,
                      InteractionCurl::Definition* pinch=nullptr) {
    static std::mutex guard;
    static InteractionCurl::Definition cachedCurl{},cachedPinch{};
    static std::shared_ptr<const HandOnlyGeometry::Plan> previous;
    static CameraMath::Matrix cachedFrame{};static ModelHandAlignment::V cachedPivot{};
    static bool ready{};static uint64_t retryAfter{};
    std::lock_guard lock(guard);
    if(previous!=plan){previous=plan;ready=false;retryAfter=0;}
    if(!ready && GetTickCount64()>=retryAfter){
        retryAfter=GetTickCount64()+1000;
        uint32_t list{},header[2]{};std::array<unsigned char,223*64> raw{};
        if(HandMeshDiagnostic::Read(uintptr_t(model)+0x68,&list,4) && list &&
           HandMeshDiagnostic::Read(list,header,sizeof(header)) && header[0]==plan->boneCount && header[1] &&
           HandOnlyGeometry::ReadBlock(header[1],raw.data(),plan->boneCount*64)) {
            std::array<ModelHandAlignment::Segment,223> segments{};
            for(unsigned i=0;i<plan->boneCount;i++){
                float xyz[3]{};memcpy(xyz,raw.data()+i*64+0x20,sizeof(xyz));
                for(int j=0;j<3;j++)segments[i].pivot[j]=xyz[j];
                memcpy(&segments[i].parent,raw.data()+i*64+0x38,4);
            }
            ready=NativeHandWeapon::Frame(segments,cachedFrame,cachedPivot,plan->boneCount);
            if(ready && controllerHandsInteractCurl)cachedCurl=InteractionCurl::Build(segments,plan->boneCount,false,handGripClose);
            if(ready && controllerHandsInteractCurl)cachedPinch=InteractionCurl::Build(segments,plan->boneCount,false,true,true);
        }
    }
    if(!ready)return false;frame=cachedFrame;pivot=cachedPivot;if(curl)*curl=cachedCurl;if(pinch)*pinch=cachedPinch;return true;
}
bool LeftModelFrame(void* model,const std::shared_ptr<const HandOnlyGeometry::Plan>& plan,
                      CameraMath::Matrix& frame,ModelHandAlignment::V& pivot,InteractionCurl::Definition* curl=nullptr,
                      InteractionCurl::Definition* pinch=nullptr) {
    static std::mutex guard;
    static InteractionCurl::Definition cachedCurl{},cachedPinch{};
    static std::shared_ptr<const HandOnlyGeometry::Plan> previous;
    static CameraMath::Matrix cachedFrame{};static ModelHandAlignment::V cachedPivot{};
    static bool ready{};static uint64_t retryAfter{};
    std::lock_guard lock(guard);
    if(previous!=plan){previous=plan;ready=false;retryAfter=0;}
    if(!ready && GetTickCount64()>=retryAfter){
        retryAfter=GetTickCount64()+1000;
        uint32_t list{},header[2]{};std::array<unsigned char,223*64> raw{};
        if(HandMeshDiagnostic::Read(uintptr_t(model)+0x68,&list,4) && list &&
           HandMeshDiagnostic::Read(list,header,sizeof(header)) && header[0]==plan->boneCount && header[1] &&
           HandOnlyGeometry::ReadBlock(header[1],raw.data(),plan->boneCount*64)) {
            std::array<ModelHandAlignment::Segment,223> segments{};
            for(unsigned i=0;i<plan->boneCount;i++){
                float xyz[3]{};memcpy(xyz,raw.data()+i*64+0x20,sizeof(xyz));
                for(int j=0;j<3;j++)segments[i].pivot[j]=xyz[j];
                memcpy(&segments[i].parent,raw.data()+i*64+0x38,4);
            }
            ready=ModelHandAlignment::BuildLeftFrame(segments,cachedFrame,plan->boneCount);
            cachedCurl={};cachedPinch={};
            if(ready && controllerHandsInteractCurl && handGripClose)cachedCurl=InteractionCurl::Build(segments,plan->boneCount,true,true);
            if(ready && controllerHandsInteractCurl && handGripClose)cachedPinch=InteractionCurl::Build(segments,plan->boneCount,true,true,true);
        }
    }
    if(!ready)return false;frame=cachedFrame;pivot=cachedPivot;if(curl)*curl=cachedCurl;if(pinch)*pinch=cachedPinch;return true;
}
bool ReadNativePalm(WeaponPose& pose,CameraMath::Matrix& skin,CameraMath::Matrix& delta) {
    if(!pose.owner || !pose.weapon)return false;
    uint32_t model{},bones{},owner{};
    if(!HandMeshDiagnostic::Read(uintptr_t(pose.weapon)+0x64,&owner,4) || owner!=uintptr_t(pose.owner) ||
       !NativeHandWeapon::OwnerModel(uintptr_t(pose.owner),HandMeshDiagnostic::Read,model,bones)){if(DiagnosticOptions::hands)++nativePairOwnerFailed;return false;}
    auto plan=HandOnlyGeometry::Prepare(reinterpret_cast<void*>(uintptr_t(model)));
    if(!plan){if(DiagnosticOptions::hands)++nativePairModelFailed;return false;}
    CameraMath::Matrix frame{},bone{};ModelHandAlignment::V pivot{};
    if(!NativeModelFrame(reinterpret_cast<void*>(uintptr_t(model)),plan,frame,pivot)){if(DiagnosticOptions::hands)++nativePairModelFailed;return false;}
    if(!HandMeshDiagnostic::Read(uintptr_t(bones)+130*sizeof(bone),&bone,sizeof(bone)) ||
       !NativeHandWeapon::Skin(bone,pivot,skin) || !NativeHandWeapon::Delta(skin,frame,pose.gripTarget,delta)){if(DiagnosticOptions::hands)++nativePairBoneFailed;return false;}
    return true;
}
bool ResolveNativePair(WeaponPose& pose,MuzzleQueryDiagnostic::Site site,void* subject) {
    pose.nativeValid=false;
    auto fail=[](){if(DiagnosticOptions::hands)++nativePairFailed;return false;};
    if(nativePairFault.load() || handsSuspendedByMode.load() || handsAsideForScope.load() || handsFarFromBody.load() ||
       !activeCameraIsPlayer.load())return fail();
    CameraMath::Matrix skin{},delta{},native{};
    if(!ReadNativePalm(pose,skin,delta))return fail();
    auto nativeResult=NativeWeaponMuzzle(pose.weapon,&native,0,true);
    bool relevant=site==MuzzleQueryDiagnostic::Camera ||
        ((site==MuzzleQueryDiagnostic::Attachment || site==MuzzleQueryDiagnostic::Draw)?subject==pose.instance:subject==pose.weapon);
    if(!NativeHandWeapon::Rigid(native)){
        if(DiagnosticOptions::hands)++nativePairMuzzleFailed;
        if(DiagnosticOptions::hands){
        MuzzleQueryDiagnostic::Sample sample{};sample.tick=GetTickCount64();sample.frame=frameId.load();
        sample.weapon=uintptr_t(pose.weapon);sample.instance=uintptr_t(pose.instance);sample.owner=uintptr_t(pose.owner);
        sample.nativeReturn=nativeResult;sample.matrix=native;sample.relevant=relevant;sample.safe=WeaponMuzzleSafe(pose.weapon);
        sample.poseAge=sample.tick>=pose.tick?sample.tick-pose.tick:UINT64_MAX;
        sample.weaponAge=sample.tick>=pose.equippedTick?sample.tick-pose.equippedTick:UINT64_MAX;
        sample.mode=cameraModeIndex.load();sample.buttons=pose.buttons;sample.pad=pose.diagnosticPad;
        auto read=HandMeshDiagnostic::Read;uint32_t info{},definition{},firstPerson{};uint8_t byte{};
        read(sample.weapon+0x58,&sample.key,4);
        if(read(sample.weapon+0x78,&info,4) && info){
            if(read(info+0x4b0,&byte,1))sample.sourceOnOwner=byte;
            if(read(info+0x4b1,&byte,1))sample.dualBarrel=byte;
        }
        if(read(sample.weapon+0x70,&firstPerson,4) && firstPerson && read(firstPerson+0x1b,&byte,1))sample.firstPersonFlag=byte;
        if(read(sample.weapon+0x7c,&definition,4) && definition && read(definition+0x520,&byte,1))sample.attachment=int(int8_t(byte));
        MuzzleQueryDiagnostic::Failure(site,sample);
        }
        return fail();
    }
    if(DiagnosticOptions::hands)MuzzleQueryDiagnostic::Success(site,relevant,uintptr_t(pose.weapon),GetTickCount64());
    pose.muzzle=CameraMath::Multiply(native,delta);pose.nativeSkin=skin;pose.delta=delta;
    pose.nativeValid=true;if(DiagnosticOptions::hands)++nativePairUsed;return true;
}
// SEH, so an out-of-range index cannot take the process down. Deliberately no
// locals that need unwinding, which MSVC forbids in a __try.
static bool ProbeAttachment(void* src,void* inst,int bone,CameraMath::Matrix* out) {
    __try {
        originalAttachment(src,inst,bone,out,false);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// One shot per F8. The file IO is the same explicit-request convention the rest
// of the capture block uses; it is never scheduled.
void ProbeHandBones(void* src,void* inst,const CameraMath::Matrix& muzzle) {
    auto sample=handProbeSamples.fetch_add(1)+1;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-camera.log","a") || !f)return;
    int lo=controllerHandsProbeFrom,hi=controllerHandsProbeTo;
    if(lo<0)lo=0;
    if(hi>lo+256)hi=lo+256;
    fprintf(f,"handProbe sample=%u muzzle=(%.1f,%.1f,%.1f) range=%d-%d source=%p instance=%p\n",
        sample,muzzle.m[12],muzzle.m[13],muzzle.m[14],lo,hi,src,inst);
    for(int b=lo;b<hi;b++) {
        CameraMath::Matrix a{};
        if(!ProbeAttachment(src,inst,b,&a)) {
            fprintf(f,"handProbe sample=%u bone=%d faulted\n",sample,b);continue;
        }
        if(!RigidWeaponMatrix(a)) {
            fprintf(f,"handProbe sample=%u bone=%d notRigid\n",sample,b);continue;
        }
        float d=0;for(int j=0;j<3;j++){float e=a.m[12+j]-muzzle.m[12+j];d+=e*e;}
        fprintf(f,"handProbe sample=%u bone=%d pos=(%.1f,%.1f,%.1f) muzzleDist=%.1f\n",
            sample,b,a.m[12],a.m[13],a.m[14],std::sqrt(d));
    }
    fclose(f);
}
uintptr_t __cdecl AttachmentHook(void* source,void* instance,int bone,CameraMath::Matrix* out,bool previousFrame) {
    auto result=originalAttachment(source,instance,bone,out,previousFrame);
    if(experimentalMotionControls && !nativeWeaponQuery && instance && out) {
        auto pose=ReadWeaponPose(true,MuzzleQueryDiagnostic::Attachment,instance);
        bool corrected=false;
        // Probe here and nowhere else: these pointers are the game's, live on
        // this call. Requiring its own result to be a valid rigid matrix also
        // keeps us out of a half-built actor during a load.
        if(controllerHandsProbe && pose.active && pose.weapon && instance==pose.owner
           && RigidWeaponMatrix(*out) && handProbeSamples.load()<8) {
            auto now=GetTickCount64();
            if(now>=handProbeNextTick.load()) {
                CameraMath::Matrix probeMuzzle;
                NativeWeaponMuzzle(pose.weapon,&probeMuzzle,0,true);
                if(RigidWeaponMatrix(probeMuzzle)) {
                    handProbeNextTick.store(now+2000);
                    ProbeHandBones(source,instance,probeMuzzle);
                }
            }
        }
        if(pose.active && !pose.nativeCover && instance==pose.instance && RigidWeaponMatrix(*out)) {
            CameraMath::Matrix nativeMuzzle;
            NativeWeaponMuzzle(pose.weapon,&nativeMuzzle,0,true);
            if(RigidWeaponMatrix(nativeMuzzle)) {
                // Effects ask the Instance attachment getter directly, rather
                // than PrimaryWeapon's firing matrix. Preserve each attachment's
                // offset (flash, shell ejection, etc.) relative to the barrel.
                auto delta=pose.nativeValid?pose.delta:CameraMath::Multiply(CameraMath::InverseRigid(nativeMuzzle),pose.muzzle);
                *out=CameraMath::Multiply(*out,delta);++controllerAttachments;corrected=true;
            }
        }
        if(pose.active && (instance==pose.instance || instance==pose.owner)) {
            auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress())-base+0x400000;
            std::lock_guard lock(attachmentTraceMutex);
            for(auto& t:attachmentTrace)if(!t.queries || (t.caller==caller && t.bone==bone && t.owner==(instance==pose.owner))) {
                t.caller=caller;t.bone=bone;t.owner=instance==pose.owner;++t.queries;t.corrected+=corrected;
                break;
            }
        }
    }
    return result;
}
void __fastcall BoundsHook(void* self,void*,void* volume) {
    originalBounds(self,volume);
    if(!experimentalMotionControls || !volume || *reinterpret_cast<uintptr_t*>(self)!=base+0xaaf854-0x400000)return;
    // Cell lookup (0x5c8950) has no callback for type 10 (Everything):
    // forcing it here caused an indirect call through zero while loading.
    // Enlarge only finite bounds, preserving their native centre.
    //
    // From upstream PR #8 by Carnuntum: enlarge every gun, not only while the
    // controller pose is active. A weapon equipped while the level loads (the
    // pistol) has its volume taken before the pose is active, so it kept the
    // native size and vanished once the hand left the view around the game
    // camera's own heading - the weapon-switch-plus-roomscale-turn report.
    if(NativeBounds::ExpandWeapon(volume,4.f*liveWorldScale.Active()))++controllerBounds;
}
uintptr_t __fastcall WeaponMuzzleHook(void* self,void*,CameraMath::Matrix* out,int barrel,bool firstPerson) {
    auto result=NativeWeaponMuzzle(self,out,barrel,firstPerson);
    if(senseQueries)return result;
    if(experimentalMotionControls && out) {
        auto pose=ReadWeaponPose(true,MuzzleQueryDiagnostic::Muzzle,self);
        if(pose.active && !pose.nativeCover && pose.weapon==self){
            *out=pose.nativeValid?CameraMath::Multiply(*out,pose.delta):pose.muzzle;++controllerMuzzles;
        }
    }
    return result;
}
// Shot log (December 6; under ScopeLensLog, DeusExHRVR-scope-shots.log, at most 300 lines).
// Mark: shots miss the lens's crosshair unless his eye is right at the lens. Each player shot
// takes its direction from 0x762E80 (called from the hit calculation 0x763370, return address
// 0x7633E3): the aim matrix from 0x750DC0 (WeaponAimHook) plus a random cone (0x761AA0 gives its
// angle). Logged per shot: the angle between the shot's direction and the aim's forward row
// (the game's random spread), between that aim and the last aim the mod gave (is the shot
// using the gun's line?), whether the lens showed, and each eye's distance and offset from the
// eyepiece at that moment.
std::mutex shotAimMutex;CameraMath::Matrix shotAim{};uint64_t shotAimTick{};
using ShotSpread=float*(__cdecl*)(float*,const float*,float,int,int);
ShotSpread originalShotSpread{};
float ShotAngle(const float* a,const float* b) {
    const float la=std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]),lb=std::sqrt(b[0]*b[0]+b[1]*b[1]+b[2]*b[2]);
    if(!(la>1e-9f&&lb>1e-9f))return NAN;
    return std::acos(std::clamp((a[0]*b[0]+a[1]*b[1]+a[2]*b[2])/(la*lb),-1.f,1.f))*57.29578f;
}
float* __cdecl ShotSpreadHook(float* out,const float* aim,float a,int b,int flag) {
    float* result=originalShotSpread(out,aim,a,b,flag);
    if(reinterpret_cast<uintptr_t>(_ReturnAddress())!=VA(0x7633e3)||!out||!aim)return result;
    CameraMath::Matrix given;uint64_t givenTick;{std::lock_guard lock(shotAimMutex);given=shotAim;givenTick=shotAimTick;}
    const uint64_t now=GetTickCount64();
    bool lens;{std::lock_guard lock(stateMutex);lens=current.scopeValid;}
    const float spread=ShotAngle(out,aim+8);
    const float fromGiven=givenTick&&now<givenTick+1000?ShotAngle(aim+8,given.m+8):NAN;
    // Straight shots (ScopeLensNoSpread): only while the lens shows, and only for a shot that uses
    // the aim the mod just gave the player's gun (so no other shooter's shot is changed). The
    // direction keeps its length and becomes the aim's forward row (the scope's line).
    bool straight=false;float steadyShift=NAN;
    if(scopeLensNoSpread&&lens&&fromGiven<.01f) {
        const float lo=std::sqrt(out[0]*out[0]+out[1]*out[1]+out[2]*out[2]);
        const float la=std::sqrt(aim[8]*aim[8]+aim[9]*aim[9]+aim[10]*aim[10]);
        if(lo>1e-6f&&la>1e-6f){for(int i=0;i<3;i++)out[i]=aim[8+i]/la*lo;straight=true;}
        // Follow the steadied crosshair: the aim's forward in the unsteadied scope's axes, then
        // the same in the steadied scope's axes (ScopeLensSteadyShots).
        float raw[9],held[9];uint64_t tick;{std::lock_guard lock(shotAimMutex);memcpy(raw,shotSteadyRaw,sizeof raw);memcpy(held,shotSteadyHeld,sizeof held);tick=shotSteadyTick;}
        if(straight&&scopeLensSteadyShots&&scopeLensSteady&&tick&&now<tick+250) {
            float local[3],v[3]{};
            for(int i=0;i<3;i++)local[i]=(raw[i*3]*aim[8]+raw[i*3+1]*aim[9]+raw[i*3+2]*aim[10])/la;
            for(int i=0;i<3;i++)for(int j=0;j<3;j++)v[j]+=local[i]*held[i*3+j];
            const float lv=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
            if(lv>1e-6f){steadyShift=ShotAngle(v,aim+8);for(int i=0;i<3;i++)out[i]=v[i]/lv*lo;}
        }
    }
    if(!scopeLensLog)return result;
    static unsigned lines{};if(lines>=300)return result;
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-scope-shots.log",lines?"a":"w")||!f)return result;
    if(!lines)fprintf(f,"# one line per player shot (ScopeLensLog=0 turns this off). spread: degrees between the shot's direction and the aim's forward (the game's random cone); aimVsMod: degrees between that aim and the last aim the mod gave the game (0 = the gun's line); lens: the lens showed; straight: the spread was removed (ScopeLensNoSpread; dir is then the scope's line); steadied: degrees the shot was turned to follow the steadied crosshair (ScopeLensSteadyShots; nan = not); eye0/eye1: distance to the eyepiece and offset from the scope's line (the last lens log values); args: the cone function's inputs; dir: the shot's direction\n");
    fprintf(f,"%llu shot spread=%.3fdeg aimVsMod=%.3fdeg lens=%d straight=%d steadied=%.3fdeg eye0 dist=%.1fcm off=%.1fcm eye1 dist=%.1fcm off=%.1fcm args=%g,%d,%d dir=%.4f,%.4f,%.4f\n",
        now,spread,fromGiven,int(lens),int(straight),steadyShift,scopeEyeDist[0]*100,scopeEyeOff[0]*100,scopeEyeDist[1]*100,scopeEyeOff[1]*100,a,b,flag,out[0],out[1],out[2]);
    fclose(f);++lines;
    return result;
}
CameraMath::Matrix* __fastcall WeaponAimHook(void* self,void*,CameraMath::Matrix* out,bool firstPerson,bool forceCamera) {
    auto result=originalWeaponAim(self,out,firstPerson,forceCamera);
    // DXSense may also ask the weapon for an aim ray. Interaction selection
    // must use its own setting even when the gun follows the controller.
    if(senseQueries) {
        CameraMath::Matrix target;
        if(out && InteractionWorld(target)){RecordInteractionTransform(target);*out=target;++interactionQueries;}
        return result;
    }
    if(experimentalMotionControls && out) {
        auto pose=ReadWeaponPose(true,MuzzleQueryDiagnostic::Aim,self);
        // Player hit calculation 0x763370 and aim-ray getter 0x750ef0 both
        // use this matrix, bypassing WeaponMuzzle for ordinary player shots.
        // Keep the game's spread, collision and damage calculation intact.
        if(pose.active && !pose.nativeCover && pose.weapon==self) {
            *out=CameraMath::FiringFromMuzzle(pose.muzzle);++controllerAimQueries;
            if(scopeLensLog||scopeLensNoSpread){std::lock_guard lock(shotAimMutex);shotAim=*out;shotAimTick=GetTickCount64();}
        }
        // Cover: Jensen's gun, mesh and muzzle effects stay native; the shot
        // ray (spread, collision and damage still the game's) is the
        // controller's pointing ray, the same one the cover crosshair uses.
        else if(pose.active && pose.nativeCover && pose.weapon==self) {
            CameraMath::Matrix frame;
            if(CoverPointingFrame(frame)){*out=frame;++coverPointingQueries;}
        }
    }
    return result;
}

// Cover crosshair target: where the right controller's pointing ray meets the
// world, using the collision filter and two ignored instances of the native
// reticle at 804850 (the player and the gun) and the gun's own range.
// Does not run the firing function, random spread, damage or projectile logic.
bool CoverTargetRaw(void* owner,const CameraMath::Matrix& aim,float* target) {
    __try {
        using Inventory=unsigned char*(__cdecl*)(void*);
        auto inventory=reinterpret_cast<Inventory>(VA(0x66af40))(owner);
        auto weapon=inventory?*reinterpret_cast<unsigned char**>(inventory+0x14):nullptr;
        if(!weapon || *reinterpret_cast<uintptr_t*>(weapon)!=VA(0xab1944) ||
           *reinterpret_cast<void**>(weapon+0x64)!=owner || (weapon[0x50]&4))return false;
        using Enabled=bool(__thiscall*)(void*);
        if(!reinterpret_cast<Enabled>((*reinterpret_cast<uintptr_t**>(weapon))[7])(weapon))return false;
        using Range=float(__thiscall*)(void*);
        const float range=reinterpret_cast<Range>(VA(0x74ec80))(weapon);
        alignas(16) float end[4]{};
        if(!CoverCrosshair::Endpoint(aim.m,range,end))return false;
        void* ignored[2]={owner,nullptr};
        auto handle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
        if(handle!=0x7fffffff) {
            using Instance=void*(__cdecl*)(uint32_t);
            ignored[1]=reinterpret_cast<Instance>(VA(0x6082a0))(handle);
        }
        auto world=*reinterpret_cast<void**>(VA(0x1c7bf64));
        if(!world)return false;
        using Query=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void**,unsigned);
        auto query=reinterpret_cast<Query>((*reinterpret_cast<uintptr_t**>(world))[0x54/4]);
        alignas(16) unsigned char hit[0x200]{};
        alignas(16) float start[4]{aim.m[12],aim.m[13],aim.m[14],1};
        bool contact=query(world,0xc72c1ba3,start,end,hit,ignored,2);
        memcpy(target,contact?reinterpret_cast<float*>(hit+0x10):end,12);
        return CoverCrosshair::Valid(target);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// First-person gameplay with the gun at the controller: not cover, a scope, a
// menu, the wheel, or a camera mode the hands step aside for.
// [VR] ReaderHidesCrosshair (default 1; 0 = the crosshair stays): while a readable is on the gun hand
// and its gun is hidden (ReaderHidesGun), the mod's crosshair is hidden too. Mark, December 9: "laser -
// doesn't show when the weapon is unequipped, but the mod's crosshair does".
std::atomic<bool> readerHidesCrosshair{true};
inline bool CrosshairPausedForReader() {
    return readerHidesCrosshair.load(std::memory_order_relaxed)&&readerOpen.load(std::memory_order_relaxed)&&
        readerInHand.load(std::memory_order_relaxed)&&readerHidesGun.load(std::memory_order_relaxed)&&
        readerLeftHand.load(std::memory_order_relaxed)==leftHanded;
}
bool FirstPersonAimLocked(bool requireRight=true) { // stateMutex held
    auto now=GetTickCount64();
    if(!requested || !current.active || screenReasons || gameMenuOpen || wheelOpen ||
       immersiveScopeActive || scopeScreen || !experimentalMotionControls ||
       handsSuspendedByMode.load() || handsAsideForScope.load() || !activeCameraIsPlayer.load() ||
       (requireRight&&!GunController(current.tracking).valid) || now<current.tracking.tick || now-current.tracking.tick>=250)return false;
    return NativeCombatCamera(current.playerInstance,current.managerAddress);
}
// The ray shots use: the controller's in cover, the barrel's in first person.
bool CrosshairFrame(bool cover,CameraMath::Matrix& aim) {
    if(cover)return CoverPointingFrame(aim);
    auto pose=ReadWeaponPose(true,MuzzleQueryDiagnostic::Aim);
    if(!pose.active || pose.nativeCover || !pose.weapon)return false;
    aim=CameraMath::FiringFromMuzzle(pose.muzzle);
    return true;
}
void UpdateCoverTarget() {
    bool ok=false,pointing=false;float point[3]{};void* owner{};
    const bool cover=NativeCoverActive();
    const auto mode=crosshairMode.load();
    const bool coverShown=cover&&CoverCrosshair::ShowsThird(mode);
    bool firstShown=false;
    if(!cover&&CoverCrosshair::ShowsFirst(mode)){std::lock_guard lock(stateMutex);firstShown=FirstPersonAimLocked()&&!CrosshairPausedForLens()&&!CrosshairPausedForReader();}
    if(coverShown||firstShown) {
        {std::lock_guard lock(stateMutex);owner=current.playerInstance;}
        CameraMath::Matrix aim;
        pointing=CrosshairFrame(cover,aim);
        ok=owner && pointing && CoverTargetRaw(owner,aim,point);
    }
    static int previous=-1;const int status=coverShown?(ok?2:pointing?1:3):0;
    if(previous!=status) {
        previous=status;FILE* f{};
        if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
            fprintf(f,"cover controls=%s target=%s point=%.2f,%.2f,%.2f\n",coverShown?(pointing?"controller":"no-controller"):"off",
                ok?"valid":"unavailable",point[0],point[1],point[2]);fclose(f);
        }
    }
    std::lock_guard lock(stateMutex);
    current.coverTargetValid=ok;
    if(ok)memcpy(current.coverTarget,point,sizeof(point));
}
// Where a hand's line first meets the world, or the end of the line. Same
// collision filter as the crosshair; ignores the player and the held gun.
bool HandPointerRaw(void* owner,const CameraMath::Matrix& line,float range,float* target) {
    __try {
        alignas(16) float end[4]{};
        if(!CoverCrosshair::Endpoint(line.m,range,end))return false;
        void* ignored[2]={owner,nullptr};
        using Inventory=unsigned char*(__cdecl*)(void*);
        auto inventory=reinterpret_cast<Inventory>(VA(0x66af40))(owner);
        auto weapon=inventory?*reinterpret_cast<unsigned char**>(inventory+0x14):nullptr;
        if(weapon&&*reinterpret_cast<uintptr_t*>(weapon)==VA(0xab1944)) {
            auto handle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
            if(handle!=0x7fffffff) {
                using Instance=void*(__cdecl*)(uint32_t);
                ignored[1]=reinterpret_cast<Instance>(VA(0x6082a0))(handle);
            }
        }
        auto world=*reinterpret_cast<void**>(VA(0x1c7bf64));
        if(!world)return false;
        using Query=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void**,unsigned);
        auto query=reinterpret_cast<Query>((*reinterpret_cast<uintptr_t**>(world))[0x54/4]);
        alignas(16) unsigned char hit[0x200]{};
        alignas(16) float start[4]{line.m[12],line.m[13],line.m[14],1};
        bool contact=query(world,0xc72c1ba3,start,end,hit,ignored,2);
        memcpy(target,contact?reinterpret_cast<float*>(hit+0x10):end,12);
        return CoverCrosshair::Valid(target);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Once a frame, outside the state lock: the barrel line, then each shown pointer.
void UpdateHandPointers() {
    const auto mode=handPointerMode.load();
    const auto now=GetTickCount64();
    const bool cover=NativeCoverActive();
    bool eligible{},rightTracked{};void* owner{};float scale{};
    {std::lock_guard lock(stateMutex);eligible=!cover&&FirstPersonAimLocked(false);rightTracked=GunController(current.tracking).valid;owner=current.playerInstance;scale=current.scale;}
    bool haveBarrel=false;CameraMath::Matrix barrel;
    if(eligible&&rightTracked&&(interactionFromHand||mode!=HandPointer::Off)) {
        const auto emptyTick=rightHandEmptyTick.load(std::memory_order_relaxed);
        const bool empty=emptyTick&&now>=emptyTick&&now-emptyTick<250;
        if(!empty) {
            auto pose=ReadWeaponPose(true,MuzzleQueryDiagnostic::Aim);
            if(pose.active&&!pose.nativeCover&&pose.weapon){barrel=CameraMath::FiringFromMuzzle(pose.muzzle);haveBarrel=true;}
        }
    }
    {std::lock_guard lock(stateMutex);barrelLineTick=haveBarrel?now:0;if(haveBarrel)barrelLine=barrel;}
    bool valid[2]{};float point[2][3]{};
    if(eligible&&owner&&scale>0&&InteractionSource()==DirectionConfig::Source::Controller) {
        for(int hand=0;hand<2;hand++) {
            if(!HandPointer::Shows(mode,hand==1)||(hand==1&&(!BothHandsInteract()||!forgivingAimEnabled||!interactionProbesReady)))continue;
            CameraMath::Matrix line;
            valid[hand]=InteractionLine(hand?DirectionConfig::Source::LeftController:DirectionConfig::Source::Controller,line)&&
                HandPointerRaw(owner,line,HandPointer::RangeMetres*scale,point[hand]);
        }
    }
    std::lock_guard lock(stateMutex);
    for(int hand=0;hand<2;hand++) {
        current.handPointerValid[hand]=valid[hand];
        if(valid[hand])memcpy(current.handPointer[hand],point[hand],sizeof(point[hand]));
    }
}
// Ceiling guard: how much room is above the player, measured straight up from the
// body with the same collision query as the crosshair. Runs outside the state lock;
// the camera uses the newest result on its next update.
bool CeilingRaw(void* owner,float x,float y,float z,bool useAhead,float aheadX,float aheadY,float& room) {
    __try {
        room=CeilingGuard::NoCeiling;
        void* ignored[2]={owner,nullptr};
        using Inventory=unsigned char*(__cdecl*)(void*);
        auto inventory=reinterpret_cast<Inventory>(VA(0x66af40))(owner);
        auto weapon=inventory?*reinterpret_cast<unsigned char**>(inventory+0x14):nullptr;
        if(weapon && *reinterpret_cast<uintptr_t*>(weapon)==VA(0xab1944)) {
            auto handle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
            if(handle!=0x7fffffff)ignored[1]=reinterpret_cast<void*(__cdecl*)(uint32_t)>(VA(0x6082a0))(handle);
        }
        auto world=*reinterpret_cast<void**>(VA(0x1c7bf64));
        if(!world)return false;
        using Query=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void**,unsigned);
        auto query=reinterpret_cast<Query>((*reinterpret_cast<uintptr_t**>(world))[0x54/4]);
        alignas(16) unsigned char hit[0x200]{};
        alignas(16) float start[4]{x,y,z+40.f,1};
        alignas(16) float end[4]{x,y,z+900.f,0};
        if(query(world,0xc72c1ba3,start,end,hit,ignored,ignored[1]?2u:1u)) {
            const float height=*reinterpret_cast<float*>(hit+0x18)-z;
            // A hit this low means the ray began inside something: not a ceiling.
            if(std::isfinite(height)&&height>=150.f)room=height;
        }
        if(useAhead) {
            // Only if nothing solid stands between the player and that point.
            alignas(16) float from[4]{x,y,z+120.f,1};
            alignas(16) float to[4]{aheadX,aheadY,z+120.f,0};
            memset(hit,0,sizeof(hit));
            if(!query(world,0xc72c1ba3,from,to,hit,ignored,ignored[1]?2u:1u)) {
                alignas(16) float aheadStart[4]{aheadX,aheadY,z+40.f,1};
                alignas(16) float aheadEnd[4]{aheadX,aheadY,z+900.f,0};
                memset(hit,0,sizeof(hit));
                if(query(world,0xc72c1ba3,aheadStart,aheadEnd,hit,ignored,ignored[1]?2u:1u)) {
                    const float height=*reinterpret_cast<float*>(hit+0x18)-z;
                    if(std::isfinite(height)&&height>=150.f&&height<room)room=height;
                }
            }
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
void UpdateCeilingRoom() {
    float room=CeilingGuard::NoCeiling;
    static CeilingGuard::Ahead ahead;
    if(ceilingGuardOn.load()&&ceilingCrouched.load()) {
        // Carrying (the load could read as a ceiling) or a screen, wheel or scope:
        // keep the last measurement so the view does not rise in a low space.
        if(grabActive.load())return;
        void* owner{};bool ready{},paused{};
        {std::lock_guard lock(stateMutex);owner=current.playerInstance;ready=requested&&current.active;paused=screenReasons||gameMenuOpen||wheelOpen||immersiveScopeActive;}
        if(ready&&paused)return;
        if(owner&&ready&&handBodyOriginValid.load()) {
            const float x=handBodyOrigin[0].load(),y=handBodyOrigin[1].load(),z=handBodyOrigin[2].load();
            float aheadX=x,aheadY=y;
            const bool useAhead=ceilingLookAhead.load()&&ahead.Update(x,y,double(GetTickCount64()),aheadX,aheadY);
            if(!CeilingRaw(owner,x,y,z,useAhead,aheadX,aheadY,room))room=CeilingGuard::NoCeiling;
        } else ahead.Reset();
    } else ahead.Reset();
    ceilingRoom.store(room);
}
// The game's own crosshair would mark where Jensen's camera looks, not where
// the controller points. 0x804A30 (called only by the reticle controller's
// update, 0x805230) gives the reticle type to show; 0 is the answer the game
// itself gives with Show Reticle turned off. While the controller crosshair
// is valid and the companion has it ready, cover gets that 0. Every other
// state gets the game's own answer.
using ReticleType=uint32_t(__thiscall*)(void*,void*);
ReticleType originalReticleType{};
// [VR] KeepScopeReticle (default 1): see CoverCrosshair::KeptWithReticleOff. 0 hides the
// scope reticles too when the Crosshair setting hides the game's crosshair (v0.8.1).
bool keepScopeReticle=true;
// [VR] ScopeLensKeepMarkings (default 1, with ScopeLens=1; December 7): while the lens shows, the
// scope reticles (5, 6, 9, 10, 11; ScopeLens::IsScopeReticle) are never hidden by the Crosshair
// setting or by the mod's own crosshair. Without it, Crosshair 1st person or Both hid the lens
// markings whenever the mod's crosshair showed (FirstPersonAimLocked pauses only for the
// full-view scope). 0 = as before.
bool scopeLensKeepMarkings=true;
// Lens scope step 4 log (under [VR] ScopeLensLog, which needs ScopeLens=1): which reticle type
// the game asks for with which gun, in and out of the game's own scope. A line in
// DeusExHRVR-scope-reticle.log each time the gun, the type or the scope state changes; at most
// 300 lines a launch. The type is the descriptor's first value, as 0x804A30 reads it.
void LogReticleType(uint32_t key,uint32_t type,const void* descriptor,bool gameScope,bool lens){
    static uint32_t lastKey=~0u,lastType=~0u;static int lastScope=-1,lastLens=-1;static unsigned lines{};
    if(key==lastKey&&type==lastType&&int(gameScope)==lastScope&&int(lens)==lastLens)return;
    lastKey=key;lastType=type;lastScope=int(gameScope);lastLens=int(lens);
    if(lines>=300)return;
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-scope-reticle.log",lines?"a":"w")||!f)return;
    if(!lines)fprintf(f,"# lens scope step 4 (ScopeLensLog=0 turns this off): the reticle type the game asks for. key: the held gun's number (weapon+0x58; none = no gun). type: 5 default scope, 6 crossbow scope, 9 scope with distance metering, 10 rocket launcher (names from the mod's notes); other numbers are ordinary crosshairs. gameScope: the game's own scope is on. lens: the lens is showing. descriptor: where the game keeps that reticle's settings (changes when it switches)\n");
    fprintf(f,"%llu key=%08x type=%u gameScope=%d lens=%d descriptor=%p\n",GetTickCount64(),key,type,int(gameScope),int(lens),descriptor);
    fclose(f);++lines;
}
uint32_t __fastcall ReticleTypeHook(void* self,void*,void* descriptor) {
    bool hide{},keepScope{},lens{};
    {
        std::lock_guard lock(stateMutex);
        lens=current.scopeValid;
        if(scopeLensLog&&descriptor) {
            const uint32_t key=weaponPose.weapon?*reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(weaponPose.weapon)+0x58):~0u;
            LogReticleType(key,*static_cast<const uint32_t*>(descriptor),descriptor,immersiveScopeActive||scopeScreen,current.scopeValid);
        }
        // Ours replaces the game's whenever it is showing. In cover the game's would mark
        // the camera's aim, not the controller's, so "off" there hides it too.
        const auto mode=crosshairMode.load();
        const bool ours=current.coverTargetValid && (current.tracking.reserved&1);
        // Off means no ordinary crosshair, including the game's in first person.
        const bool cover=NativeCoverActiveLocked();
        const bool bySetting=cover?!CoverCrosshair::ShowsThird(mode):mode==CoverCrosshair::Off;
        const bool byOurs=cover?ours:(CoverCrosshair::ShowsFirst(mode)&&ours&&FirstPersonAimLocked());
        hide=bySetting||byOurs;
        // Hidden only by the setting: keep what the game keeps with its own reticle off.
        keepScope=keepScopeReticle&&bySetting&&!byOurs;
    }
    if(hide&&lens&&scopeLensKeepMarkings) {
        const uint32_t type=originalReticleType(self,descriptor);
        if(ScopeLens::IsScopeReticle(type))return type;
    }
    if(hide&&keepScope) {
        const uint32_t type=originalReticleType(self,descriptor);
        if(CoverCrosshair::KeptWithReticleOff(type))return type;
    }
    static int last=-1;
    if(last!=int(hide)) {
        last=int(hide);FILE* f{};
        if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"cover reticle native hidden=%d\n",int(hide));fclose(f);}
    }
    return hide?0u:originalReticleType(self,descriptor);
}

// Lens scope step 4 test ([VR] ScopeLensMarkings=1, default 0; development only, not headset
// tested). The reticle controller's update (0x805230) asks the held gun's reticle selector
// (0x761940) which reticle to show; the selector picks from the gun's settings
// (primaryweaponsettings_database: [weapon+0x7C]+0x114, entries 0x2C4 bytes from +0x2B8, count
// +0x2BC, reticle at entry+0x50, on/off byte entry+0x2C0). While the lens shows, the controller's
// own call (return address 0x805299) gets the gun's scope entry instead: the enabled entry whose
// condition is "in state 0x68" (the state the game's scope tests). Every other caller of
// 0x761940 gets the game's own answer. Log: DeusExHRVR-scope-markings.log (ScopeLensLog);
// pictures of the lens view: ScopeLensMarkingsImages=1 (default 1; 0 = none).
bool scopeLensMarkings{},scopeLensMarkingsImages{true};
std::atomic<uint32_t> markingsType{}; // the scope reticle type given (5, 6, 9, 10, 11)
std::atomic<uint32_t> markingsKey{};std::atomic<uint64_t> markingsSince{};
using ReticleSelect=void*(__thiscall*)(void*);
ReticleSelect originalReticleSelect{};
std::mutex markingsLogMutex;
void MarkingsLog(const char* format,...) {
    if(!scopeLensLog)return;
    std::lock_guard lock(markingsLogMutex);
    static unsigned lines{};if(lines>=300)return;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-scope-markings.log",lines?"a":"w")||!f)return;
    if(!lines)fprintf(f,"# lens scope step 4 test (ScopeLensMarkings=1; ScopeLensLog=0 turns this log off). key: the gun's number (weapon+0x58). lens: the lens shows. game: the reticle the game chose (type/update format). given: what the reticle controller got (the scope entry while the lens shows). scope: the gun's scope entry (none = not found). Types: 5 default scope, 6 crossbow-style scope, 9 distance metering, 10 rocket launcher, 11 laser\n");
    va_list a;va_start(a,format);vfprintf(f,format,a);va_end(a);
    fclose(f);++lines;
}
const unsigned char* ScopeMarkingsDescriptor(const unsigned char* weapon) {
    if(*reinterpret_cast<const uintptr_t*>(weapon)!=VA(0xab1944))return nullptr; // PrimaryWeapon
    auto data=*reinterpret_cast<const unsigned char* const*>(weapon+0x7c);if(!data)return nullptr;
    auto block=data+0x114;
    auto list=*reinterpret_cast<const unsigned char* const*>(block+0x2b8);
    const uint32_t count=*reinterpret_cast<const uint32_t*>(block+0x2bc);
    if(!list||count>64)return nullptr;
    for(uint32_t i=0;i<count;i++) {
        auto e=list+i*0x2c4;
        if(e[0]==0&&e[1]==0&&*reinterpret_cast<const int32_t*>(e+4)==0x68&&e[0x2c0])return e+0x50;
    }
    return nullptr;
}
void* __fastcall ReticleSelectHook(void* weapon,void*) {
    void* chosen=originalReticleSelect(weapon);
    if(!scopeLensMarkings||!weapon||!chosen||reinterpret_cast<uintptr_t>(_ReturnAddress())!=VA(0x805299))return chosen;
    auto w=static_cast<unsigned char*>(weapon);
    bool lens;{std::lock_guard lock(stateMutex);lens=current.scopeValid;}
    const auto scope=ScopeMarkingsDescriptor(w);
    const uint32_t key=*reinterpret_cast<uint32_t*>(w+0x58);
    void* given=chosen;
    if(lens&&scope) {
        given=const_cast<unsigned char*>(scope);
        if(markingsKey.load()!=key){markingsKey=key;markingsSince=GetTickCount64();}
        markingsType=*static_cast<const uint32_t*>(given);
    } else markingsKey=0;
    static uint32_t lastKey=~0u;static void* lastChosen{};static void* lastGiven{};static int lastLens=-1;
    if(key!=lastKey||chosen!=lastChosen||given!=lastGiven||int(lens)!=lastLens) {
        lastKey=key;lastChosen=chosen;lastGiven=given;lastLens=int(lens);
        auto d=static_cast<const uint32_t*>(chosen);auto g=static_cast<const uint32_t*>(given);
        if(scope)MarkingsLog("%llu key=%08x lens=%d game=%u/%u given=%u/%u scope=%u/%u\n",GetTickCount64(),key,int(lens),d[0],d[1],g[0],g[1],
            reinterpret_cast<const uint32_t*>(scope)[0],reinterpret_cast<const uint32_t*>(scope)[1]);
        else MarkingsLog("%llu key=%08x lens=%d game=%u/%u given=%u/%u scope=none\n",GetTickCount64(),key,int(lens),d[0],d[1],g[0],g[1]);
    }
    return given;
}

// Step 4, the markings only in the lens ([VR] ScopeLensMarkingsLensOnly=1, default 1, with
// ScopeLensMarkings=1; 0 = the test above, the markings where the game puts them).
// The game's draws reach the eyes later than the game builds them, so a draw can only be
// told apart by data it carries (HUD work, November 12). As the wrist HUD does, the reticle
// movie is moved far off screen: down by 3,000 then 6,000 of its own units (_root._y through
// the reticle controller's own movie wrapper, controller+0x20, after its update 0x805230).
// A Scaleform draw whose Y row (draw parameters +0x1c, element [7]) lies beyond 25,000 is
// then one of its draws. In the eyes those draws are dropped. In the lens's extra view they
// are put back by a World translation that undoes the move exactly, learned in the first
// second from one of its draws seen at both distances (the move is linear in distance), and
// drawn with the game's own flat HUD mapping placed on the scope's axis, the HUD's height
// matching the lens rim (ScopeLensMarkingsScale, percent, default 100).
// Fallbacks: if no such draw is seen within 1.5 s, or the move cannot be learned, the movie is
// put back where it was for that raise of the lens (the markings then show as in the test).
// Logged to DeusExHRVR-scope-markings.log (ScopeLensLog=0 turns it off).
bool scopeLensMarkingsLensOnly{true};float scopeLensMarkingsScale{1.f};
thread_local bool uiLensMarkings{};
thread_local const HandWheel::Draw* uiWheel{};
constexpr double markingsParkA=3000,markingsParkB=6000;
constexpr float markingsRecogniseY=25000;
std::atomic<uint64_t> markingsParkStart{},markingsUnparkTick{};
std::atomic<bool> markingsParked{},markingsGaveUp{},markingsLearned{};
std::atomic<unsigned> markingsRecognised{},markingsEyeDropped{},markingsLensDrawn{},markingsLensWaiting{},markingsNotIdentity{};
float markingsShift[3]{}; // render thread: the World translation that undoes the move
using ReticleUpdate=void(__thiscall*)(void*,float);
ReticleUpdate originalReticleUpdate{};
void __fastcall ReticleUpdateHook(void* self,void*,float elapsed) {
    originalReticleUpdate(self,elapsed);
    if(!scopeLensMarkingsLensOnly||!self||*static_cast<uintptr_t*>(self)!=VA(0xabddcc))return;
    static bool parked{},gaveUp{},everParked{};static double original{},target{};static uint64_t start{};static unsigned seenAtStart{};
    const uint64_t now=GetTickCount64();
    bool lens;{std::lock_guard lock(stateMutex);lens=current.scopeValid;}
    const bool given=lens&&markingsKey.load()!=0;
    void* wrapper=HudIsolationCheck::rootVtable?HudIsolationCheck::LiveWrapper(*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+0x20)):nullptr;
    auto unpark=[&](const char* why) {
        const bool ok=wrapper&&HudIsolationCheck::Write(wrapper,"_root._y",original);
        parked=false;markingsParked=false;markingsUnparkTick=GetTickCount64();
        MarkingsLog("%llu put back (%s) y=%.2f ok=%d recognised=%u eyeDropped=%u lensDrawn=%u lensWaiting=%u notIdentity=%u\n",now,why,original,int(ok),
            markingsRecognised.load(),markingsEyeDropped.load(),markingsLensDrawn.load(),markingsLensWaiting.load(),markingsNotIdentity.load());
    };
    if(!given) {
        gaveUp=false;markingsGaveUp=false;
        if(parked)unpark("lens down");
        return;
    }
    if(gaveUp)return;
    if(!wrapper) {
        static unsigned n{};if(n++<4)MarkingsLog("%llu no movie wrapper (vtable %08x): markings left in place\n",now,unsigned(HudIsolationCheck::rejectedVtable));
        if(parked){parked=false;markingsParked=false;markingsUnparkTick=now;}
        gaveUp=true;return;
    }
    double y{};
    if(!HudIsolationCheck::Read(wrapper,"_root._y",y)) {
        MarkingsLog("%llu could not read _root._y (type %u ok %d): markings left in place\n",now,HudIsolationCheck::readType,int(HudIsolationCheck::readSucceeded));
        if(parked)unpark("read failed");
        gaveUp=true;return;
    }
    if(!parked) {
        // Still where this code left it (the lens went down without an update): keep the
        // recorded home, do not take the moved position as home.
        if(!(everParked&&std::abs(y-target)<0.5))original=y;
        start=now;seenAtStart=markingsRecognised.load();parked=everParked=true;
        markingsParkStart=now;markingsParked=true;
        MarkingsLog("%llu moved off screen: home y=%.2f read y=%.2f wrapper=%s learned=%d\n",now,original,y,
            HudIsolationCheck::KindOf(wrapper)==HudIsolationCheck::Kind::Root?"root":"child",int(markingsLearned.load()));
    } else if(std::abs(y-target)>0.5) {
        original=y;
        MarkingsLog("%llu the game moved the markings: new home y=%.2f\n",now,original);
    }
    if(markingsGaveUp.load()){unpark("the move could not be learned");gaveUp=true;return;}
    if(now-start>1500&&markingsRecognised.load()==seenAtStart){unpark("no moved draw seen in 1.5 s");gaveUp=true;return;}
    target=original+(markingsLearned.load()||now-start>=500?markingsParkB:markingsParkA);
    if(std::abs(y-target)>0.5&&!HudIsolationCheck::Write(wrapper,"_root._y",target)) {
        MarkingsLog("%llu could not write _root._y\n",now);
        unpark("write failed");gaveUp=true;
    }
}
// Objective markers hidden while the lens shows (December 7; Mark: "Can we suppress objective
// markers when scoped?"). [VR] ScopeLensHideObjectives=1 (default; 0 = shown as before). The
// markers are the game's NsObjectivesLocatorMovieController movie: vtable 0xABD25C (from the
// game's RTTI, as for the reticle's 0xABDDCC), update at slot 6 = 0x7FA730, the same shape as the
// reticle's 0x805230 (thiscall, one float, ret 4; calls the base update 0x7C06C0 first). After each
// update, while the lens shows, its movie's _root._alpha is set to 0; when the lens goes down the
// value read before is put back. Logged to DeusExHRVR-scope-markings.log (ScopeLensLog).
bool scopeLensHideObjectives{true};
using ObjectivesUpdate=void(__thiscall*)(void*,float);
ObjectivesUpdate originalObjectivesUpdate{};
void __fastcall ObjectivesUpdateHook(void* self,void*,float elapsed) {
    originalObjectivesUpdate(self,elapsed);
    if(!scopeLensHideObjectives||!self||*static_cast<uintptr_t*>(self)!=VA(0xabd25c))return;
    static bool hidden{},gaveUp{};static double original{100};static unsigned notes{};
    const uint64_t now=GetTickCount64();
    bool lens;{std::lock_guard lock(stateMutex);lens=current.scopeValid;}
    if(!lens&&!hidden){gaveUp=false;return;}
    void* wrapper=HudIsolationCheck::rootVtable?HudIsolationCheck::LiveWrapper(*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+0x20)):nullptr;
    if(!lens) {
        const bool ok=wrapper&&HudIsolationCheck::Write(wrapper,"_root._alpha",original);
        hidden=false;
        if(notes<40){++notes;MarkingsLog("%llu objective markers shown again (lens down) alpha=%.1f ok=%d\n",now,original,int(ok));}
        return;
    }
    if(gaveUp)return;
    double alpha{};
    if(!wrapper||!HudIsolationCheck::Read(wrapper,"_root._alpha",alpha)) {
        if(notes<40){++notes;MarkingsLog("%llu objective markers: %s, left shown\n",now,wrapper?"could not read _root._alpha":"no movie wrapper");}
        gaveUp=true;return;
    }
    if(!hidden) {
        original=alpha>.5?alpha:100;hidden=true;
        if(notes<40){++notes;MarkingsLog("%llu objective markers hidden (lens up) alpha was %.1f\n",now,alpha);}
    } else if(alpha>.5) original=alpha; // the game set it again: keep its latest value for later
    if(alpha!=0&&!HudIsolationCheck::Write(wrapper,"_root._alpha",0)) {
        if(notes<40){++notes;MarkingsLog("%llu objective markers: could not write _root._alpha, left shown\n",now);}
        HudIsolationCheck::Write(wrapper,"_root._alpha",original);hidden=false;gaveUp=true;
    }
}
// Render thread. True for a draw of the moved reticle movie. Learns the move while it lasts.
bool MarkingsRecognise(unsigned char* primitiveState,const float* projection) {
    if(!scopeLensMarkingsLensOnly||!primitiveState)return false;
    const uint64_t now=GetTickCount64();
    if(!markingsParked.load(std::memory_order_relaxed)&&now>markingsUnparkTick.load(std::memory_order_relaxed)+300)return false;
    const auto params=*reinterpret_cast<const float* const*>(primitiveState+0x1c);
    const auto data=*reinterpret_cast<const float* const*>(primitiveState+0x20);
    if(!params||!data)return false;
    static unsigned candidates{},samples{};
    if(!std::isfinite(params[7])||std::abs(params[7])<markingsRecogniseY) {
        // Diagnosis if nothing is recognised: other far-out draws while the movie is moved.
        if(markingsRecognised.load(std::memory_order_relaxed)==0&&candidates<12&&std::isfinite(params[3])&&
           (std::abs(params[7])>5000||std::abs(params[3])>40000)) {
            ++candidates;
            MarkingsLog("%llu unrecognised far draw rows %.1f %.1f %.1f %.1f | %.1f %.1f %.1f %.1f depth %.5f %.5f %.5f %.2f p8=%.3f p9=%.3f\n",now,
                params[0],params[1],params[2],params[3],params[4],params[5],params[6],params[7],data[0],data[1],data[2],data[3],projection[8],projection[9]);
        }
        return false;
    }
    ++markingsRecognised;
    if(samples<16) {
        ++samples;
        MarkingsLog("%llu markings draw (%s) material=%08x rows %.1f %.1f %.1f %.1f | %.1f %.1f %.1f %.1f depth %.5f %.5f %.5f %.2f p0=%.4f p5=%.4f p8=%.3f p9=%.3f\n",now,
            scopeLensPass?"lens":"eye",*reinterpret_cast<const uint32_t*>(primitiveState+0xc),
            params[0],params[1],params[2],params[3],params[4],params[5],params[6],params[7],data[0],data[1],data[2],data[3],
            projection[0],projection[5],projection[8],projection[9]);
    }
    static uint64_t lastStats{};
    if(now>lastStats+1000) {
        lastStats=now;
        MarkingsLog("%llu each second: recognised=%u eyeDropped=%u lensDrawn=%u lensWaiting=%u notIdentity=%u learned=%d shift %.1f %.1f %.2f\n",now,
            markingsRecognised.load(),markingsEyeDropped.load(),markingsLensDrawn.load(),markingsLensWaiting.load(),markingsNotIdentity.load(),
            int(markingsLearned.load()),markingsShift[0],markingsShift[1],markingsShift[2]);
    }
    if(markingsLearned.load(std::memory_order_relaxed)||markingsGaveUp.load(std::memory_order_relaxed))return true;
    // Learning: one reference draw (its material and its scale rows), seen at 3,000 (0.25-0.48 s
    // after the move) and 6,000 (0.75-1 s). Each of its X, Y and depth translations moves in
    // proportion to the distance; the median of each window is used.
    static struct { uint64_t start; bool ref, decided; uint32_t material; float sig[4]; float a[16][3]; unsigned na; float b[16][3]; unsigned nb; float tiltA, tiltB; } m{};
    const uint64_t start=markingsParkStart.load();
    if(m.start!=start){m={};m.start=start;}
    if(m.decided||!start)return true;
    const uint64_t t=now-start;
    const uint32_t material=*reinterpret_cast<const uint32_t*>(primitiveState+0xc);
    const float sig[4]={params[0],params[1],params[4],params[5]};
    if(!m.ref&&t>=100&&t<400){m.ref=true;m.material=material;memcpy(m.sig,sig,sizeof(sig));}
    bool same=m.ref&&material==m.material;
    for(int i=0;same&&i<4;i++)same=std::abs(sig[i]-m.sig[i])<=1e-3f*std::max(1.f,std::abs(m.sig[i]));
    if(same&&t>=250&&t<480&&m.na<16){m.a[m.na][0]=params[3];m.a[m.na][1]=params[7];m.a[m.na][2]=data[3];m.tiltA=data[2];++m.na;}
    if(same&&t>=750&&t<1000&&m.nb<16){m.b[m.nb][0]=params[3];m.b[m.nb][1]=params[7];m.b[m.nb][2]=data[3];m.tiltB=data[2];++m.nb;}
    if(t<1000)return true;
    m.decided=true;
    auto median=[](float (*v)[3],unsigned n,int c){float x[16];for(unsigned i=0;i<n;i++)x[i]=v[i][c];std::sort(x,x+n);return x[n/2];};
    if(m.na<3||m.nb<3) {
        MarkingsLog("%llu could not learn the move: reference draw seen %u times at 3,000 and %u at 6,000 (ref=%d)\n",now,m.na,m.nb,int(m.ref));
        markingsGaveUp=true;return true;
    }
    float k[3];
    for(int c=0;c<3;c++)k[c]=(median(m.b,m.nb,c)-median(m.a,m.na,c))/float(markingsParkB-markingsParkA);
    const bool ok=std::isfinite(k[0])&&std::isfinite(k[1])&&std::isfinite(k[2])&&std::abs(k[1])>=5&&std::abs(k[1])<=100;
    MarkingsLog("%llu move per unit: x %.4f y %.4f depth %.5f (tilt %.5f then %.5f; samples %u, %u) %s\n",now,k[0],k[1],k[2],m.tiltA,m.tiltB,m.na,m.nb,
        ok?"accepted":"REJECTED (y must be 5-100)");
    if(!ok){markingsGaveUp=true;return true;}
    for(int c=0;c<3;c++)markingsShift[c]=-k[c]*float(markingsParkB);
    markingsLearned=true;
    return true;
}
// ---- Readables in the hand, design A (settings and notes at readerOnly) ----
void ReaderLogf(const char* format,...) {
    static std::atomic<unsigned> lines{};
    if(!readerLog.load(std::memory_order_relaxed)||lines++>=400)return;
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-reader.log","a"))return;
    fprintf(f,"%llu ",GetTickCount64());
    va_list a;va_start(a,format);vfprintf(f,format,a);va_end(a);fclose(f);
}
// The page on the 1280 x 720 stage, in pixels, as clip units. The e-reader's body (findings.md:
// X 390.15-904.55, Y 39.45-639.45, movie 9729). The newspaper until its live size is read: its
// container settled after the intro (X 130-1154, placed at Y 36.4, 1182.35 tall as authored).
void ReaderSetRect(float x0,float y0,float x1,float y1) {
    readerRectPx[0]=x0;readerRectPx[1]=y0;readerRectPx[2]=x1;readerRectPx[3]=y1;
    readerRect[0]=x0/640.f-1;readerRect[1]=1-y1/360.f;readerRect[2]=x1/640.f-1;readerRect[3]=1-y0/360.f;
}
// Game thread: after the open reader's base update.
void ReaderUpdateWrapper(void* wrapper,uint64_t generation) {
    if(!generation||generation!=readerSession.state().generation)return;
    static uint64_t seenOpen{};static bool parked{},gaveUp{},everParked{},sized{},scrollNoted{};
    static double home{},target{};static uint64_t parkTick{};static unsigned seenAtPark{};
    static char limits[48]{};
    const uint64_t open=readerOpenTick.load(),now=GetTickCount64();
    const int kind=readerKind.load();
    if(generation!=seenOpen) {
        seenOpen=generation;parked=gaveUp=everParked=sized=scrollNoted=false;home=target=0;limits[0]=0;
        readerGaveUp=false;readerBadShift=false;readerSeen=0;readerOnStage=0;readerOffStage=0;readerNotIdentity=0;
        for(int i=0;i<2;i++){readerDrawMin[i]=1e9f;readerDrawMax[i]=-1e9f;}
        // Until the live size is read: the e-reader's body; the newspaper's visible paper as measured
        // live on December 8 (X 217-1067, Y 142.2-1103.8; its height changes with the article).
        if(kind==1)ReaderSetRect(390.15f,39.45f,904.55f,639.45f);else ReaderSetRect(217,142.2f,1067,1103.8f);
    }
    if(!wrapper) {
        if(!gaveUp){gaveUp=true;readerGaveUp=true;ReaderLogf("no movie wrapper (vtable %08x): reader stays as before\n",unsigned(HudIsolationCheck::rejectedVtable));}
        return;
    }
    auto unpark=[&](const char* why) {
        const bool ok=HudIsolationCheck::Write(wrapper,"_root._y",home);
        parked=false;readerParked=false;readerUnparkTick=GetTickCount64();
        ReaderLogf("put back (%s) y=%.2f ok=%d seen=%u onStage=%u offStage=%u notIdentity=%u\n",why,home,int(ok),
            readerSeen.load(),readerOnStage.load(),readerOffStage.load(),readerNotIdentity.load());
    };
    const bool inHand=readerInHand.load(std::memory_order_relaxed);

    if(kind==2&&inHand&&readerNoIntro.load(std::memory_order_relaxed)) {
        static uint64_t speedNoted{};
        const char* ts="_global.caurina.transitions.ASTweener._timeScale";
        double before{};const bool read=HudIsolationCheck::Read(wrapper,ts,before);
        const unsigned beforeType=HudIsolationCheck::readType;
        bool wrote=true;
        if(!read||before!=readerTweenTimeScale)wrote=HudIsolationCheck::Write(wrapper,ts,readerTweenTimeScale);
        // Finish the tweens already running.
        double count{};
        const bool counted=HudIsolationCheck::Read(wrapper,"_global.caurina.transitions.ASTweener._tweenList.length",count);
        static int form{-1};static uint64_t formNoted{};
        int finished=0,missing=0;bool writeFailed=false;
        if(counted&&count>0) {
            const int n=int(std::min(count,64.0));
            for(int i=0;i<n;i++) {
                char base[96];int used=-1;
                for(int f=(form<0?0:form);f<(form<0?2:form+1)&&used<0;f++) {
                    sprintf_s(base,f==0?"_global.caurina.transitions.ASTweener._tweenList.%d":"_global.caurina.transitions.ASTweener._tweenList[%d]",i);
                    double unused{};HudIsolationCheck::Read(wrapper,base,unused);
                    if(HudIsolationCheck::readSucceeded&&HudIsolationCheck::readType!=0&&HudIsolationCheck::readType!=1)used=f;
                }
                if(used<0){++missing;continue;}
                form=used;
                char path[128];
                sprintf_s(path,"%s.timeStart",base);bool ok=HudIsolationCheck::Write(wrapper,path,0);
                sprintf_s(path,"%s.timeComplete",base);ok=HudIsolationCheck::Write(wrapper,path,0)&&ok;
                if(ok)++finished;else writeFailed=true;
            }
        }
        if(formNoted!=generation&&(counted&&count>0||now-open>=1500)) {
            formNoted=generation;
            ReaderLogf("newspaper running animations: list %s %.0f, entries reached as %s, finished %d, not reached %d%s\n",
                counted?"length":"length NOT READ",count,form==0?"_tweenList.N":form==1?"_tweenList[N]":"NEITHER FORM",finished,missing,
                writeFailed?", a time write FAILED":"");
        }
        if(speedNoted!=generation) {
            speedNoted=generation;
            double after{},scale{};
            const bool readAfter=HudIsolationCheck::Read(wrapper,ts,after);
            double engine{};HudIsolationCheck::Read(wrapper,"_global.TweenEngine",engine);
            const unsigned engineType=HudIsolationCheck::readType;
            const bool scaleRead=HudIsolationCheck::Read(wrapper,"_root.newsReader_mc.newspaperContainer_mc._xscale",scale);
            ReaderLogf("newspaper animation speed-up: before %s %.1f (type %u), write %s, after %s %.1f; TweenEngine type %u; container scale %s %.1f\n",
                read?"read":"NOT READ",before,beforeType,wrote?"ok":"FAILED",readAfter?"read":"NOT READ",after,engineType,
                scaleRead?"read":"NOT READ",scale);
        }
    }

    // The newspaper's live size, read every frame from the open (December 8, Mark on 87dac61: "it shows up
    // in the old place first then moves"; it was read only after the 1.5 s intro). During the intro
    // (scale 80-100%, 1 s) the page follows it, so the paper stays at its corner in the hand. Logged once
    // the intro has settled.
    if(kind==2&&inHand&&readerPage.load(std::memory_order_relaxed)) {
        double r[4]{},c[4]{};
        const char* rp[4]={"_root.newsReader_mc._x","_root.newsReader_mc._y","_root.newsReader_mc._xscale","_root.newsReader_mc._yscale"};
        const char* cp[4]={"_root.newsReader_mc.newspaperContainer_mc._x","_root.newsReader_mc.newspaperContainer_mc._y",
                           "_root.newsReader_mc.newspaperContainer_mc._width","_root.newsReader_mc.newspaperContainer_mc._height"};
        bool ok=true;
        for(int i=0;i<4&&ok;i++)ok=HudIsolationCheck::Read(wrapper,rp[i],r[i])&&HudIsolationCheck::Read(wrapper,cp[i],c[i]);
        // The visible paper is the container's background_mc (December 8): the container's own box also
        // holds the full-width header banner and the footer tab hung 80 px below the paper, so its corner
        // is not the paper's (resizeLayout, enewspaper_a-14162 actions 0x00dab1: the background is
        // stretched to the longer article's bottom + 10; bottom_mc at background bottom - 48). Authored
        // background X 89-939 of the container's 2-1026.
        double b[4]{};
        const char* bp[4]={"_root.newsReader_mc.newspaperContainer_mc.background_mc._x","_root.newsReader_mc.newspaperContainer_mc.background_mc._y",
                           "_root.newsReader_mc.newspaperContainer_mc.background_mc._width","_root.newsReader_mc.newspaperContainer_mc.background_mc._height"};
        bool paper=ok;
        for(int i=0;i<4&&paper;i++)paper=HudIsolationCheck::Read(wrapper,bp[i],b[i]);
        paper=paper&&b[2]>300&&b[2]<=c[2]+1&&b[3]>200&&b[3]<=c[3]+1&&b[0]>-50&&b[1]>-50;
        // The container's own scale (its intro grows it), when ReaderNoIntro is off or a write slipped.
        double cs[2]{100,100};
        if(paper&&!(HudIsolationCheck::Read(wrapper,"_root.newsReader_mc.newspaperContainer_mc._xscale",cs[0])&&
                    HudIsolationCheck::Read(wrapper,"_root.newsReader_mc.newspaperContainer_mc._yscale",cs[1])&&
                    cs[0]>10&&cs[0]<=200&&cs[1]>10&&cs[1]<=200))cs[0]=cs[1]=100;
        double x0=0,y0=0,x1=0,y1=0;
        if(ok) {
            const double sx=r[2]/100,sy=r[3]/100,kx=cs[0]/100,ky=cs[1]/100;
            if(paper){x0=r[0]+sx*(c[0]+kx*b[0]);x1=x0+sx*kx*b[2];y0=r[1]+sy*(c[1]+ky*b[1]);y1=y0+sy*ky*b[3];}
            else {x0=r[0]+sx*c[0];x1=x0+sx*c[2];y0=r[1]+sy*c[1];y1=y0+sy*c[3];}
            ok=x1-x0>300&&x1-x0<2000&&y1-y0>200&&y1-y0<6000&&x0>-600&&x0<1280&&y0>-600&&y0<720;
        }
        if(ok)ReaderSetRect(float(x0),float(y0),float(x1),float(y1));
        if(!sized&&now-open>=1500) {
            sized=true;
            ReaderLogf("newspaper size %s (%s): root x %.1f y %.1f scale %.1f %.1f; container x %.1f y %.1f w %.1f h %.1f; paper x %.1f y %.1f w %.1f h %.1f; page px %.1f %.1f - %.1f %.1f\n",
                ok?"used":"NOT USED (kept the authored size)",paper?"the visible paper":"the whole container, paper not read",
                r[0],r[1],r[2],r[3],c[0],c[1],c[2],c[3],b[0],b[1],b[2],b[3],x0,y0,x1,y1);
        }
    }
    // The e-reader's live position (December 8: the authored body looked about 117 px off in Mark's
    // screenshot). Its body is the unnamed background at (42.85, 39.45) in _root.IReader_mc, 2.009 x
    // 2.344 times 256 px (findings.md / ireader-bounds.txt), so 514.3 x 600.1 px at 100%.
    if(kind==1&&inHand&&readerPage.load(std::memory_order_relaxed)&&!sized&&now-open>=500) {
        sized=true;
        double r[4]{};
        const char* rp[4]={"_root.IReader_mc._x","_root.IReader_mc._y","_root.IReader_mc._xscale","_root.IReader_mc._yscale"};
        bool ok=true;
        for(int i=0;i<4&&ok;i++)ok=HudIsolationCheck::Read(wrapper,rp[i],r[i]);
        double x0=0,y0=0,x1=0,y1=0;
        if(ok) {
            const double sx=r[2]/100,sy=r[3]/100;
            x0=r[0]+sx*42.85;x1=x0+sx*514.3;y0=r[1]+sy*39.45;y1=y0+sy*600.1;
            ok=x1-x0>150&&x1-x0<2000&&y1-y0>150&&y1-y0<2000&&x0>-600&&x0<1280&&y0>-600&&y0<720;
        }
        if(ok)ReaderSetRect(float(x0),float(y0),float(x1),float(y1));
        ReaderLogf("e-reader size %s: root x %.1f y %.1f scale %.1f %.1f; page px %.1f %.1f - %.1f %.1f\n",
            ok?"used":"NOT USED (kept the authored size)",r[0],r[1],r[2],r[3],x0,y0,x1,y1);
    }
    // No newspaper scrolling while in the hand: hold its limits out of reach (canScroll compares the
    // footer's stage Y with m_bottomLimit_num and the current Y with m_topLimit_num).
    if(kind==2&&inHand&&readerNoScroll.load(std::memory_order_relaxed)) {
        const char* bases[2]={"_root.newsReader_mc.","_root."};
        if(!limits[0]&&!scrollNoted)for(auto b:bases) {
            char p[64];double v{};snprintf(p,sizeof(p),"%sm_bottomLimit_num",b);
            if(HudIsolationCheck::Read(wrapper,p,v)){strcpy_s(limits,b);ReaderLogf("scroll limits found at %s (bottom limit %.1f)\n",b,v);break;}
        }
        if(limits[0]) {
            char p[64];double v{};
            snprintf(p,sizeof(p),"%sm_bottomLimit_num",limits);
            if(!HudIsolationCheck::Read(wrapper,p,v)||v!=90000)HudIsolationCheck::Write(wrapper,p,90000);
            snprintf(p,sizeof(p),"%sm_topLimit_num",limits);
            if(!HudIsolationCheck::Read(wrapper,p,v)||v!=-90000)HudIsolationCheck::Write(wrapper,p,-90000);
        } else if(!scrollNoted&&now-open>=3000){scrollNoted=true;ReaderLogf("scroll limits NOT FOUND: the newspaper still scrolls\n");}
    }
    if(inHand&&readerPage.load(std::memory_order_relaxed)&&readerControlsOnBorder.load(std::memory_order_relaxed)) {
        static uint64_t controlsNoted{};
        const bool left=readerLeftHand.load(std::memory_order_relaxed);
        if(kind==2) {
            const char* cp[4]={"_root.newsReader_mc.newspaperContainer_mc._x","_root.newsReader_mc.newspaperContainer_mc._y",
                               "_root.newsReader_mc.newspaperContainer_mc._xscale","_root.newsReader_mc.newspaperContainer_mc._yscale"};
            const char* bp[4]={"_root.newsReader_mc.newspaperContainer_mc.background_mc._x","_root.newsReader_mc.newspaperContainer_mc.background_mc._y",
                               "_root.newsReader_mc.newspaperContainer_mc.background_mc._width","_root.newsReader_mc.newspaperContainer_mc.background_mc._height"};
            double c[4]{},b[4]{};bool ok=true;
            for(int i=0;i<4&&ok;i++)ok=HudIsolationCheck::Read(wrapper,cp[i],c[i])&&HudIsolationCheck::Read(wrapper,bp[i],b[i]);
            ok=ok&&c[2]>10&&c[3]>10&&b[2]>300&&b[3]>200;
            const bool hid=HudIsolationCheck::Write(wrapper,"_root.newsReader_mc.legendManager_mc.template0_mc._alpha",0);
            double exitX{},exitW{},scrollW{};
            const bool exitRead=HudIsolationCheck::Read(wrapper,"_root.newsReader_mc.legendManager_mc.template1_mc._x",exitX);
            if(exitRead&&exitX!=0)HudIsolationCheck::Write(wrapper,"_root.newsReader_mc.legendManager_mc.template1_mc._x",0);
            if(!HudIsolationCheck::Read(wrapper,"_root.newsReader_mc.legendManager_mc.template1_mc._width",exitW)||!(exitW>10&&exitW<400))exitW=100;
            HudIsolationCheck::Read(wrapper,"_root.newsReader_mc.legendManager_mc.template0_mc._width",scrollW);
            double lx{},ly{};bool placed=false;
            if(ok) {
                const double kx=c[2]/100,ky=c[3]/100,paperLeft=c[0]+kx*b[0],paperRight=c[0]+kx*(b[0]+b[2]),paperBottom=c[1]+ky*(b[1]+b[3]);
                lx=left?paperRight-exitW-12:paperLeft+12;ly=paperBottom+8;
                placed=HudIsolationCheck::Write(wrapper,"_root.newsReader_mc.legendManager_mc._x",lx)&&
                       HudIsolationCheck::Write(wrapper,"_root.newsReader_mc.legendManager_mc._y",ly);
            }
            if(controlsNoted!=generation&&now-open>=1500) {
                controlsNoted=generation;
                ReaderLogf("newspaper controls %s: prompts at x %.1f y %.1f (%s hand); Scroll hidden %s (width %.1f), Exit width %.1f, Exit x was %s %.1f\n",
                    placed?"moved below the paper":"NOT MOVED (paper not read)",lx,ly,left?"left":"right",hid?"ok":"FAILED",scrollW,exitW,
                    exitRead?"read":"NOT READ",exitX);
            }
        } else if(kind==1) {
            // Same rule as the newspaper's Exit (Mark, December 9, on 337f69e: "The B button on the e-reader, I
            // don't like where it is. It's good on the newspaper"): under the body's bottom edge, 12 px in from
            // the side away from the holding hand. Body X 42.85-557.15; the prompt is 128.6 px wide; its authored
            // Y (637.95) already sits under the bottom edge. 337f69e mirrored the authored overhang instead
            // (x -68.85), half outside the body.
            const double want=left?557.15-12-128.6:42.85+12,wantY=637.95;
            double x{};const bool read=HudIsolationCheck::Read(wrapper,"_root.IReader_mc.close_btn_mc._x",x);
            bool wrote=true;
            if(!read||x!=want)wrote=HudIsolationCheck::Write(wrapper,"_root.IReader_mc.close_btn_mc._x",want);
            if(controlsNoted!=generation&&now-open>=1500) {
                controlsNoted=generation;
                ReaderLogf("e-book Close prompt at x %.1f y %.1f (%s hand): %s, was %s %.1f\n",want,wantY,left?"left":"right",
                    wrote?"ok":"write FAILED",read?"read":"NOT READ",x);
            }
        }
    }
    // Only the reader in the hand: move its movie off screen.
    const bool want=inHand&&readerOnly.load(std::memory_order_relaxed)&&!markingsParked.load(std::memory_order_relaxed);
    if(!want||gaveUp) {
        if(parked)unpark(!want?"switched off":"gave up");
        return;
    }
    double y{};
    if(!HudIsolationCheck::Read(wrapper,"_root._y",y)) {
        ReaderLogf("could not read _root._y (type %u ok %d): reader stays as before\n",HudIsolationCheck::readType,int(HudIsolationCheck::readSucceeded));
        if(parked)unpark("read failed");
        gaveUp=true;readerGaveUp=true;return;
    }
    if(!parked) {
        if(!(everParked&&std::abs(y-target)<0.5))home=y;
        target=home+readerPark;parked=everParked=true;readerParked=true;parkTick=now;seenAtPark=readerSeen.load();
        ReaderLogf("%s open: moved off screen, home y=%.2f (read %.2f), wrapper=%s, hand=%s\n",kind==1?"e-reader":"newspaper",home,y,
            HudIsolationCheck::KindOf(wrapper)==HudIsolationCheck::Kind::Root?"root":"child",readerLeftHand.load()?"left":"right");
    } else if(std::abs(y-target)>0.5) {
        home=y;target=home+readerPark;
        ReaderLogf("the game moved the reader: new home y=%.2f\n",home);
    }
    if(readerBadShift.load()){unpark("its draws did not land on the stage");gaveUp=true;readerGaveUp=true;return;}
    if(now-parkTick>1500&&readerSeen.load()==seenAtPark){unpark("no moved draw seen in 1.5 s");gaveUp=true;readerGaveUp=true;return;}
    if(std::abs(y-target)>0.5&&!HudIsolationCheck::Write(wrapper,"_root._y",target)){unpark("write failed");gaveUp=true;readerGaveUp=true;}
}
void ReaderAfterUpdate(void* self) {
    const auto session=readerSession.state();
    if(!readerSession.matches(ReaderSession::Source::Controller,self,session.generation))return;
    void* wrapper=HudIsolationCheck::rootVtable?HudIsolationCheck::LiveWrapper(*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+0x20)):nullptr;
    ReaderUpdateWrapper(wrapper,session.generation);
}
// Game thread, from the reader's close: put its movie back if this code moved it.
bool ReaderClosed(void* self) {
    const auto session=readerSession.state();
    if(!readerSession.matches(ReaderSession::Source::Controller,self,session.generation))return false;
    if(readerParked.load()) {
        void* wrapper=HudIsolationCheck::rootVtable?HudIsolationCheck::LiveWrapper(*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+0x20)):nullptr;
        double y{};
        if(wrapper&&HudIsolationCheck::Read(wrapper,"_root._y",y))HudIsolationCheck::Write(wrapper,"_root._y",y-readerPark);
        readerParked=false;readerUnparkTick=GetTickCount64();
    }
    ReaderLogf("closed: seen=%u onStage=%u offStage=%u notIdentity=%u gaveUp=%d; draws placed at x %.0f to %.0f, y %.0f to %.0f px\n",
        readerSeen.load(),readerOnStage.load(),readerOffStage.load(),readerNotIdentity.load(),int(readerGaveUp.load()),
        readerDrawMin[0].load(),readerDrawMax[0].load(),readerDrawMin[1].load(),readerDrawMax[1].load());
    readerController=nullptr;
    readerSession.close(ReaderSession::Source::Controller,self,session.generation);
    return true;
}
#if defined(_M_IX86)
// These callbacks run only at the synthetic coordinator's freshly validated
// pre-frame boundary. Render code consumes the existing copied reader state.
bool IndependentEligible(bool allowReader){
    const unsigned reasons=CurrentScreenReasons();
    return readerInHand.load()&&!IndependentPageCalibrationBusy()&&
        (reasons&~(allowReader?64u:0u))==0;
}
uint64_t IndependentPlace(void* owner,void* wrapper,bool left,uint64_t now){
    if(readerSession.state().source!=ReaderSession::Source::None||!readerInHand.load()||
        !HudIsolationCheck::LiveWrapper(wrapper))return 0;
    const auto generation=readerSession.open(ReaderSession::Source::Independent,owner,1,left,now);
    if(generation){
        BeginReaderDepth(generation,1);
        readerLeftHand=left;readerKind=1;readerOpenTick=now;readerController=nullptr;readerOpen=true;
    }
    return generation;
}
bool IndependentPlacementUpdate(void* owner,void* wrapper,uint64_t generation){
    if(!readerSession.matches(ReaderSession::Source::Independent,owner,generation)||
        !HudIsolationCheck::LiveWrapper(wrapper))return false;
    ReaderUpdateWrapper(wrapper,generation);return !readerGaveUp.load();
}
void IndependentRemove(void* owner,void* wrapper,uint64_t generation,bool alive){
    const bool ours=readerSession.matches(ReaderSession::Source::Independent,owner,generation);
    if(alive&&HudIsolationCheck::LiveWrapper(wrapper)){
        HudIsolationCheck::Write(wrapper,"_root._alpha",0);
        double y{};
        if(ours&&readerParked.load()&&HudIsolationCheck::Read(wrapper,"_root._y",y))
            HudIsolationCheck::Write(wrapper,"_root._y",y-readerPark);
    }
    if(ours){
        ReaderSession::depthTag=0;
        readerParked=false;readerUnparkTick=0;readerOpen=false;readerController=nullptr;
        readerSession.close(ReaderSession::Source::Independent,owner,generation);
    }
}
unsigned independentVisibleDrawBaseline{};
bool IndependentVisible(void* wrapper,bool show){
    if(!HudIsolationCheck::LiveWrapper(wrapper)||!HudIsolationCheck::Write(wrapper,"_root._alpha",show?100:0))return false;
    if(show)independentVisibleDrawBaseline=readerOnStage.load();
    return true;
}
bool IndependentPresented(void* owner,void* wrapper,uint64_t generation){
    return readerSession.matches(ReaderSession::Source::Independent,owner,generation)&&
        HudIsolationCheck::LiveWrapper(wrapper)&&readerParked.load()&&!readerGaveUp.load()&&
        readerOnStage.load()!=independentVisibleDrawBaseline;
}
bool SecretaryStyleValid(void* wrapper,uint64_t generation){
    using namespace SecretaryExperiment;
    if(!PickupRuntime::enabled||!PickupRuntime::pages||!PickupRuntime::pages->active())return false;
    auto& page=PickupRuntime::pages->active()->coordinator;
    return readerSession.matches(ReaderSession::Source::Independent,&page,generation)&&
        page.stylingOwner(wrapper,generation)&&HudIsolationCheck::LiveWrapper(wrapper)&&BoundaryRuntime::MutationWindow();
}
void IndependentStyle(void* wrapper,uint64_t generation){
    using namespace SecretaryExperiment;
    if(!FunctionalRuntime::yellow||!HudIsolationCheck::LiveWrapper(wrapper))return;
    const auto table=*reinterpret_cast<const uintptr_t* const*>(wrapper);
    const ColorApi api{reinterpret_cast<ColorApi::Get>(table[23]),reinterpret_cast<ColorApi::Set>(table[24]),
        NativeCalls::at<ColorApi::Drop>(0x858ab0)};
    if(PickupRuntime::enabled){
        if(!SecretaryStyleValid(wrapper,generation))return;
        auto& session=*PickupRuntime::pages->active();
        const auto backing=session.backdrop.apply({api,{NativeCalls::at<TextApi::Invoke>(0x72f830),api.drop},SecretaryStyleValid},wrapper,generation);
        char line[256]{};sprintf_s(line,"secretary theme backdrop result=%u stage=%s lookup=%d type=%u alias=%d size=%.2fx%.2f",
            unsigned(backing),session.backdrop.stage(),int(session.backdrop.lookupOk()),session.backdrop.lookupType(),
            int(session.backdrop.aliasOk()),session.backdrop.width(),session.backdrop.height());PickupRuntime::Log(line);
        if(backing!=ReaderBackdropTheme::Result::Applied||!SecretaryStyleValid(wrapper,generation))return;
        const auto text=session.theme.apply(api,wrapper,generation,0xe9b94f,0xeee7d5,true,SecretaryStyleValid);
        sprintf_s(line,"secretary theme gold title / ivory body result=%u",unsigned(text));PickupRuntime::Log(line);
        if(text!=ReaderTextTheme::Result::Applied&&text!=ReaderTextTheme::Result::Unchanged&&SecretaryStyleValid(wrapper,generation)){
            const auto restored=session.backdrop.restore();
            sprintf_s(line,"secretary theme backing rollback result=%u",unsigned(restored));PickupRuntime::Log(line);
        }
        if((text==ReaderTextTheme::Result::Applied||text==ReaderTextTheme::Result::Unchanged)&&SecretaryStyleValid(wrapper,generation)){
            const ReaderAccentTheme::Api accentApi{{api,{NativeCalls::at<TextApi::Invoke>(0x72f830),api.drop},SecretaryStyleValid},NativeCalls::CreateMovieObject};
            const auto metadata=session.metadata.apply(accentApi,wrapper,generation,session.metadataCharacters,session.bodyCharacters);
            sprintf_s(line,"secretary theme amber metadata result=%u stage=%s chars=%u",unsigned(metadata),session.metadata.stage(),session.metadataCharacters);PickupRuntime::Log(line);
            if(!SecretaryStyleValid(wrapper,generation))return;
            const auto header=session.header.apply(accentApi,wrapper,generation,true);
            sprintf_s(line,"secretary theme header result=%u stage=%s",unsigned(header),session.header.stage());PickupRuntime::Log(line);
            if(!SecretaryStyleValid(wrapper,generation))return;
            const auto accents=session.accents.apply(accentApi,wrapper,generation);
            sprintf_s(line,"secretary theme accents result=%u stage=%s target=%u",unsigned(accents),session.accents.stage(),session.accents.target());PickupRuntime::Log(line);
        }
        return;
    }
    const auto result=FunctionalRuntime::Theme().apply(api,wrapper,generation,0xe9b94f,true);
    if(result==ReaderTextTheme::Result::Applied||result==ReaderTextTheme::Result::Unchanged)
        FunctionalRuntime::Log("yellow title/body verified");
    else if(result==ReaderTextTheme::Result::RestoreFailed)
        FunctionalRuntime::Log("yellow failed; original colors could not both be restored");
    else if(result==ReaderTextTheme::Result::Restored)
        FunctionalRuntime::Log("yellow failed; both original colors restored");
    else FunctionalRuntime::Log("yellow not applied; original colors untouched");
}
#endif
// Render thread: true for a draw of the moved reader movie. Checks where the move's undo puts it.
bool ReaderRecognise(unsigned char* primitiveState) {
    if(!primitiveState)return false;
    if(!readerParked.load(std::memory_order_relaxed)&&GetTickCount64()>readerUnparkTick.load(std::memory_order_relaxed)+300)return false;
    const auto params=*reinterpret_cast<const float* const*>(primitiveState+0x1c);
    if(!params||!*reinterpret_cast<void* const*>(primitiveState+0x20))return false;
    if(!std::isfinite(params[7])||params[7]<readerRecogniseY)return false;
    ++readerSeen;
    const float y=params[7]-readerUnitsPerMove*float(readerPark);
    const bool onStage=y>-30000&&y<60000; // stage twips; the newspaper reaches about 24,400
    if(onStage)++readerOnStage;else ++readerOffStage;
    if(onStage&&std::isfinite(params[3])) {
        const float px[2]={params[3]/20.f,y/20.f}; // twips to pixels
        for(int i=0;i<2;i++) {
            float lo=readerDrawMin[i].load(std::memory_order_relaxed),hi=readerDrawMax[i].load(std::memory_order_relaxed);
            if(px[i]<lo)readerDrawMin[i].store(px[i],std::memory_order_relaxed);
            if(px[i]>hi)readerDrawMax[i].store(px[i],std::memory_order_relaxed);
        }
    }
    static unsigned samples{};
    if(samples<8){++samples;ReaderLogf("reader draw y row %.1f -> %.1f on stage %d (x row %.1f)\n",params[7],y,int(onStage),params[3]);}
    const unsigned on=readerOnStage.load(),off=readerOffStage.load();
    if(on+off>=40&&off>on&&!readerBadShift.load())readerBadShift=true;
    return true;
}
// The lens's HUD mapping: the game's own flat HUD (clip -1..1, a 16:9 picture) placed on the
// scope picture's axis, its height reaching the lens rim (scopeMarkTan) when the eye is on axis.
CameraMath::Matrix MarkingsLensTransform(const Snapshot& s) {
    const auto& e=s.scopeValid?s.scopeEye:s.tracking.eyes[0];
    const float l=std::tan(e.left),r=std::tan(e.right),u=std::tan(e.up),d=std::tan(e.down);
    CameraMath::Matrix m;m.m[10]=1;m.m[15]=1;
    if(!(r-l>1e-6f)||!(u-d>1e-6f))return CameraMath::HiddenHudTransform();
    if(s.scopeWindow.rect>0&&s.scopeMarkTan>0) {
        // The rocket launcher's rectangle: its half width is scopeMarkTan in the picture, its half
        // height that times rect. The game's targeting frame is stretched to its edges (other types:
        // the whole HUD).
        const bool frame=markingsType.load(std::memory_order_relaxed)==10;
        const float fx=frame?rocketFrameX:1.f,fy=frame?rocketFrameY:1.f;
        m.m[0]=2*s.scopeMarkTan/(fx*(r-l))*scopeLensMarkingsScale;
        m.m[5]=2*s.scopeMarkTan*s.scopeWindow.rect/(fy*(u-d))*scopeLensMarkingsScale;
        m.m[12]=-(r+l)/(r-l);m.m[13]=-(u+d)/(u-d);
        return m;
    }
    float rim=s.scopeMarkTan>0?s.scopeMarkTan:.95f*(u-d)*.5f;
    // The game's scope artwork for types 5, 6 and 9 is a small eyepiece glass inside a dark
    // housing and a black surround: the glass is about 0.29 of the HUD's half height (lens
    // pictures, December 6 ~10:08 PM run: silenced sniper rifle and tranquilizer rifle). Sized
    // by the HUD's height, the housing filled the lens like a tube (Mark). Enlarged so the glass
    // reaches the lens rim and the housing lies outside it. Other types (the rocket launcher's
    // frame) keep the HUD's height.
    const uint32_t type=markingsType.load(std::memory_order_relaxed);
    if(type==5||type==6||type==9)rim*=3.4f;
    rim*=scopeLensMarkingsScale;
    m.m[5]=rim*2/(u-d);
    m.m[0]=rim*(16.f/9.f)*2/(r-l);
    m.m[12]=-(r+l)/(r-l);m.m[13]=-(u+d)/(u-d);
    return m;
}

// Only the normal first-person camera. Never extend the lifetime of a weapon,
// aim, interaction or camera pose to get around the tracking freshness check.
bool PausedPlayerLocked() {
    return current.active && requested && referenceValid && current.playerInstance &&
        activeCameraIsPlayer && cameraModeIndex.load()==0 && !handsSuspendedByMode &&
        !handsFarFromBody && !holdingPlayerBase && !conversationCamera && !readerOpen &&
        !screenReasons && !immersiveScopeActive && !scopeScreen;
}
bool PausedHandModels(){
    return experimentalMotionControls && controllerHands &&
        controllerHandsMode==15 && controllerHandsModelAlignment.load();
}
bool WheelHandsLocked(){
    return wheelHandsPending && !gameMenuOpen && PausedPlayerLocked() && PausedHandModels();
}
bool MenuViewLocked(){
    return menuLivePending && !wheelOpen && PausedPlayerLocked();
}
// Same predicates as the live menu path, plus the picture actually
// submitted. Numeric flags only. The diagnostic never selects a view.
void MenuSampleLocked(unsigned frame,const Transport::RenderInfo& pair,bool anchored,bool mixed){
    if(!DeviceStatus::follow.tag)return;
    const auto bit=[](bool value,unsigned n){return unsigned(value)<<n;};
    const bool open=gameMenuOpen;
    unsigned state=bit(current.active,0)|bit(requested,1)|bit(referenceValid,2)|bit(current.playerInstance,3)|
        bit(activeCameraIsPlayer,4)|bit(handsSuspendedByMode,5)|bit(handsFarFromBody,6)|bit(holdingPlayerBase,7)|
        bit(conversationCamera.load()!=nullptr,8)|bit(readerOpen,9)|bit(immersiveScopeActive,10)|bit(scopeScreen,11)|
        bit(wheelOpen,12)|bit(menuLivePending,13)|bit(MenuViewLocked(),14)|bit(current.leveled,15)|
        ((unsigned(cameraModeIndex.load())&255u)<<16)|((screenReasons&255u)<<24);
    unsigned picture=(pair.mode&3u)|((pair.eyeMask&3u)<<2)|bit(anchored,4)|bit(mixed,5)|
        bit(DeviceScreen::tag(pair.coverState)!=0,6)|bit(wheelSample.camera.menuAnchored,7)|
        bit(hideMenuBorder,8)|bit(menuBorderDraws[0]!=0,9)|bit(menuBorderDraws[1]!=0,10)|
        bit(menuNoBlur,11)|bit(menuBlurSkipped!=0,12)|bit(menuOwner.load()!=nullptr,13)|
        bit(DeviceScreen::session.live,14)|bit(recenterRequested,15);
    DeviceStatus::follow.sample(GetTickCount64(),open,frame,state,picture,unsigned(pair.tracking.id));
}
bool DeviceViewLocked(){
    return DeviceScreen::session.live && screenReasons==1u && interactionScreen &&
        requested && referenceValid && !recenterRequested && current.playerInstance &&
        activeCameraIsPlayer && cameraModeIndex.load()==5 &&
        (deviceRender.shopConversation?deviceRender.shopConversation==conversationCamera.load():
            !conversationCamera&&!holdingPlayerBase) && !gameMenuOpen && !readerOpen && !wheelOpen &&
        !scopeScreen && !immersiveScopeActive && !DeviceScreen::session.blocked();
}
// F9 normally releases a stuck dialogue. During a verified trade keep
// this conversation and retire all hits and poses from the old placement.
void RecenterShopLocked(){
    if(!deviceRender.shopConversation||!DeviceViewLocked())return;
    DeviceSurface::shopRecenter();
    ShopLog::event("recenter",DeviceScreen::session.pointer(),unsigned(frameId.load()));
    deviceRender.shopStart=GetTickCount64();
    deviceRender.centerShop=true;
    ++pauseGeneration;
}
bool PausedHandsLocked(){
    return WheelHandsLocked() || (PausedHandModels() &&
        (MenuViewLocked() || (DeviceViewLocked()&&!handsSuspendedByMode&&!handsFarFromBody)));
}
void BeginTrackedPause(){
    ++pauseGeneration;
    if(DiagnosticOptions::hands){
        wheelHandPoses=0;wheelGunHidden=0;wheelSamples=0;
        wheelSceneFrames=0;wheelMixedPoses=0;wheelMissingEye=0;
    }
    // Drop the support pose and steering without changing held buttons.
    leftNearWeaponTick=0;leftSteerTick=0;++twoHandCancelGeneration;
    PublishTwoHandHud(0,nullptr);PublishTwoHandHud(1,nullptr);
}
// Scaleform access stays on the game thread. Only the controller that
// actually opened QuickSelector can move this movie or put it back.
HandWheel::Movie wheelMovie;
void* WheelWrapper(void* self){
    if(!self||!HudIsolationCheck::rootVtable)return nullptr;
    return HudIsolationCheck::LiveWrapper(*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+0x20));
}
#if defined(_M_IX86)
namespace DeviceHands {bool install();void complete(void*,bool);}
#include "DeviceCard.inl"
namespace DeviceLogger {
std::atomic<bool> enabled{};
std::atomic<uint64_t> taggedUntil{};
// A child HUD movie shares a root with e.g. CodeCollector. Use only the
// LogUpdates controller's own prefix, never all the draws from that root.
struct Clip {uintptr_t root{};char path[208]{};};
thread_local Clip clip;
thread_local bool moving{};
void observe(void* self){
    if(!self||moving||HudIsolationCheck::SafePointer(self,0)!=reinterpret_cast<void*>(VA(0xabc4cc)))return;
    auto wrapper=WheelWrapper(self);
    clip={};
    if(!wrapper)return;
    char prefix[160]="_root";
    if(HudIsolationCheck::KindOf(wrapper)==HudIsolationCheck::Kind::Child){
        HudIsolationCheck::SafeText(HudIsolationCheck::SafePointer(wrapper,0x50),prefix,sizeof prefix);
        wrapper=HudIsolationCheck::SafePointer(wrapper,0x40);
        if(!prefix[0]||prefix[0]=='('||strlen(prefix)>=sizeof(prefix)-1)return;
    }
    if(HudIsolationCheck::KindOf(wrapper)!=HudIsolationCheck::Kind::Root)return;
    clip.root=uintptr_t(wrapper); // identity only, never used as a pointer
    snprintf(clip.path,sizeof clip.path,"%s.MainLogger_mc._y",prefix);
}
bool move(void* live,double& home){
    if(!enabled||moving||!live||uintptr_t(live)!=clip.root)return false;
    const auto now=GetTickCount64();
    const auto page=DeviceSurface::current(DeviceScreen::session.pointer(),now);
    if(!page.tag||page.kind==DeviceSurface::Kind::Other||!(page.axes[7]>0&&page.axes[11]>0)||
       HudIsolationCheck::KindOf(live)!=HudIsolationCheck::Kind::Root||
       !HudIsolationCheck::Read(live,clip.path,home)||std::abs(home)>720)return false;
    if(!HudIsolationCheck::Write(live,clip.path,home+DeviceSurface::noticeShift))return false;
    moving=true;taggedUntil=now+250;
    return true;
}
void restore(void* live,double home){
    HudIsolationCheck::Write(live,clip.path,home);
    moving=false;
}
}
#endif
void MovieAfterUpdate(void* self){
#if defined(_M_IX86)
    DeviceLogger::observe(self);
    DeviceCard::observe(self);
#endif
    if(!self||self!=wheelMovie.owner){ReaderAfterUpdate(self);return;}
    wheelMovie.Update(WheelWrapper(self),HudIsolationCheck::Read,HudIsolationCheck::Write,
        GetTickCount64(),wheelOpen&&!gameMenuOpen&&!readerOpen,DiagnosticOptions::hands);
}
void NoteWheel(bool open,void* self=nullptr){
    wheelOpen=open;
    if(wheelMovie.owner){
        void* live=self==wheelMovie.owner&&wheelMovie.wrapper?WheelWrapper(self):nullptr;
        wheelMovie.Finish(live,HudIsolationCheck::Read,HudIsolationCheck::Write,GetTickCount64());
    }
    if(!open)return;
    menuLivePending=false;
    wheelMovie={};
    const auto wheel=controllerHands&&controllerHandsMode==15&&controllerHandsModelAlignment&&!handsConfigPath.empty()
        ?WheelSettings::Read(handsConfigPath.c_str()):WheelSettings::Values{};
    const bool live=wheel.available();
    wheelHeadPending=live&&self&&wheel.mode==WheelSettings::Values::on;
    wheelHandsPending=live;
    if(live){
        BeginTrackedPause();
        if(wheelHeadPending){
            wheelMovie.owner=self;wheelMovie.left=leftHanded;
            wheelSceneSync=GetPrivateProfileIntW(L"VR",L"HandWheelSceneSync",1,handsConfigPath.c_str())!=0;
            wheelMovie.clearBackground=GetPrivateProfileIntW(L"VR",L"HandWheelNoBlur",1,handsConfigPath.c_str())!=0;
            const auto now=GetTickCount64();
            HandWheel::Anchor anchor{};anchor.left=leftHanded;
            std::unique_lock lock(stateMutex,std::try_to_lock);
            wheelMovie.mode=lock?"camera":"busy";
            if(lock&&WheelHandsLocked()&&!recenterRequested){
                Transport::Tracking t{};
                wheelSample.reader.Read(channel,t,now);
                wheelMovie.mode=HandWheel::Place(t,leftHanded,now,anchor);
            }
            // A busy camera may retry on the first fresh paused sample.
            HandWheel::Open(anchor,now,wheelMovie.mode,WheelSettings::meters(wheel.inches));
        }
    }
}
void BeginCameraPosesLocked(){
    weaponPose={};unarmedHandPose={};
    // Under the same lock that replaces current and resolves the new holder.
    // Closing the wheel alone still leaves the old camera in place.
    if((wheelHandsPending && !wheelOpen) || (menuLivePending && !gameMenuOpen)){
        menuLivePending=false;
        wheelHandsPending=false;wheelHeadPending=false;
        wheelSample={};
    }
}
void EndDeviceViewLocked(const char* reason="camera-ended"){
    if(!DeviceScreen::session.live.exchange(false))return;
    if(deviceRender.shopConversation&&ShopLog::live()){
        if(!strcmp(reason,"camera-invalid")){
            reason=screenReasons!=1u?"other-screen":!interactionScreen?"not-interacting":
                !requested?"vr-disabled":!referenceValid?"no-reference":recenterRequested?"recentering":
                !current.playerInstance?"no-player":!activeCameraIsPlayer?"not-player-camera":
                cameraModeIndex.load()!=5?"camera-mode":deviceRender.shopConversation!=conversationCamera.load()?
                "conversation-changed":gameMenuOpen?"game-menu":readerOpen?"reader":wheelOpen?"wheel":
                scopeScreen||immersiveScopeActive?"scope":DeviceScreen::session.blocked()?"shop-owner-changed":reason;
        }
        ShopLog::event(reason,DeviceScreen::session.shopVisit.load(),unsigned(frameId.load()),
            DWORD(GetTickCount64()-deviceRender.shopStart),screenReasons);
    }
#if defined(_M_IX86)
    DeviceLogger::enabled=false;
    DeviceCard::enabled=false;
    DevicePass::end();
    if(DeviceStatus::live()){
        DeviceStatus::event(DeviceStatus::Gate,unsigned(frameId.load()),0,screenReasons,
            unsigned(cameraModeIndex.load()),unsigned(activeCameraIsPlayer.load())|(unsigned(conversationCamera.load()!=nullptr)<<1));
        DeviceStatus::end(unsigned(frameId.load()),screenReasons);
    }
    DeviceBoardDepth::keepRequested=false;
#endif
    DeviceScreen::session.shopVisit=0;
    DeviceSurface::reset(false,deviceRender.hideOutgoing,GetTickCount64());
    KeypadTouch::enabled=false;
    KeypadTouch::hackEnabled=false;
    KeypadTouch::boardEnabled=KeypadTouch::panelEnabled=DeviceSurface::computerTouch=false;
    KeypadTouch::mailScroll=KeypadTouch::boardDrag=KeypadTouch::computerStop=false;
    if(DeviceTrace::live())DeviceTrace::end(screenReasons,cameraModeIndex.load(),menuBorderDraws[0],menuBorderDraws[1]);
    if(DiagnosticOptions::hands){
        FILE* f{};
        if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){
            fprintf(f,"device view end frame=%llu views=%u scenes=%u pairs=%u incomplete=%u hands=%u hiddenGuns=%u border=%u,%u\n",
                frameId.load(),wheelSamples.load(),wheelSceneFrames.load(),deviceRender.pairs,deviceRender.incomplete,
                wheelHandPoses.load(),wheelGunHidden.load(),menuBorderDraws[0].load(),menuBorderDraws[1].load());
            fclose(f);
        }
    }
    deviceRender={};wheelSample={};
}
// Called after the native camera update. Never make aim, movement, gestures
// or interaction believe that the player is back in gameplay.
void UpdateDeviceViewLocked(bool entering,bool firstPerson,bool dialogue,void* manager,
                            void* player,const CameraMath::Matrix& native,void* equipped){
    const bool same=player && player==current.playerInstance && uintptr_t(manager)==current.managerAddress;
    const bool shop=entering&&tradeOrigin&&tradeOrigin==conversationCamera.load()&&
        DeviceScreen::session.shopOnly()&&same&&screenReasons==1u&&cameraModeIndex.load()==5;
    if(entering&&ShopLog::live()&&(!deviceHooksReady||!shop))
        ShopLog::event(!deviceHooksReady?"device-hooks-missing":!same?"player-changed":"entry-conditions",
            DeviceScreen::session.serial.load(),unsigned(frameId.load()),unsigned(cameraModeIndex.load()),screenReasons);
    if(entering && deviceHooksReady && (shop||(!DeviceScreen::session.owners[unsigned(DeviceScreen::Page::Shop)] &&
       DeviceScreen::enter(firstPerson,same,dialogue,screenReasons,cameraModeIndex.load())))){
        wchar_t path[MAX_PATH]{};
        const auto size=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,path,nullptr);
        const bool live=size&&size<MAX_PATH&&GetPrivateProfileIntW(L"VR",L"DeviceLiveView",1,path);
        if(shop&&!live)ShopLog::event("live-view-off",DeviceScreen::session.serial.load());
        if(live){
            const auto trade=shop?ShopSettings::Read(path):ShopSettings::Values{};
            if(shop&&!trade.available()){
                ShopLog::event("shop-touch-off",DeviceScreen::session.serial.load());
                return;
            }
            bool alarms=false,canTrade=false;
#if defined(_M_IX86)
            const bool surfaces=GetPrivateProfileIntW(L"VR",L"DeviceSurface",1,path)!=0;
            const bool trace=DeviceTrace::enabled(path);
            const bool status=GetPrivateProfileIntW(L"VR",L"DeviceStatusLog",0,path)==1;
            const auto hooks=base&&(surfaces||trace||status)?DeviceTrace::install(base):0u;
            canTrade=surfaces&&hooks==1&&DeviceScreen::session.shopOnly();
            if(shop&&!canTrade)ShopLog::event(!surfaces?"surface-off":hooks!=1?"movie-hooks-missing":"overlapping-screen",
                DeviceScreen::session.serial.load(),unsigned(frameId.load()),hooks);
            alarms=surfaces&&hooks==1&&GetPrivateProfileIntW(L"VR",L"DeviceAlarmSurface",1,path);
#endif
            // The alarm movie may precede or follow the camera change.
            if(shop ? !canTrade : DeviceScreen::session.blocked(alarms)){EndDeviceViewLocked();return;}
            deviceRender={};
            if(shop){
                deviceRender.shopConversation=tradeOrigin;
                deviceRender.shopDistance=trade.inches;
                deviceRender.shopStart=GetTickCount64();
                // The displaced dialogue camera can be far from the actor.
                // The held player base, validated on entry, is used instead.
                holdingPlayerBase=false;
                handsFarFromBody=false;
            }
            deviceRender.hideBorder=GetPrivateProfileIntW(L"VR",L"GameMenuHideBorder",1,path)!=0;
            menuBorderDraws[0]=0;menuBorderDraws[1]=0;
            BeginTrackedPause();
            DeviceScreen::session.begin(alarms,shop);
#if defined(_M_IX86)
            DeviceSurface::reset(surfaces&&hooks==1);
            TerminalKeyboard::loginPrompts=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceLoginPrompts",1,path);
            TerminalKeyboard::loginField=TerminalKeyboard::loginPrompts&&GetPrivateProfileIntW(L"VR",L"DeviceLoginField",1,path);
            DeviceSurface::keypadEnabled=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceKeypadSurface",1,path);
            DeviceLogger::enabled=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceNotifications",1,path);
            deviceRender.hands=base&&GetPrivateProfileIntW(L"VR",L"DeviceHands",1,path)&&DeviceHands::install();
            const bool touch=DeviceSurface::enabled&&deviceRender.hands&&controllerHandsInteractCurl&&handGripClose;
            KeypadTouch::enabled=touch&&DeviceSurface::keypadEnabled&&GetPrivateProfileIntW(L"VR",L"DeviceKeypadTouch",1,path);
            KeypadTouch::haptics=KeypadTouch::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceKeypadHaptics",1,path);
            KeypadTouch::boardEnabled=touch&&GetPrivateProfileIntW(L"VR",L"DeviceBoardTouch",1,path);
            DeviceSurface::computerTouch=touch&&GetPrivateProfileIntW(L"VR",L"DeviceComputerTouch",1,path);
            KeypadTouch::panelEnabled=touch&&GetPrivateProfileIntW(L"VR",L"DevicePanelTouch",1,path);
            KeypadTouch::mailScroll=DeviceSurface::computerTouch&&GetPrivateProfileIntW(L"VR",L"DeviceMailScroll",1,path);
            KeypadTouch::boardDrag=KeypadTouch::boardEnabled&&GetPrivateProfileIntW(L"VR",L"DeviceBoardDrag",1,path);
            DeviceSurface::shopTouch=shop&&touch;
            KeypadTouch::shopScroll=DeviceSurface::shopTouch&&trade.scroll==ShopSettings::Values::on;
            KeypadTouch::shopCategories=KeypadTouch::shopScroll&&GetPrivateProfileIntW(L"VR",L"DeviceShopCategorySwipe",1,path);
            KeypadTouch::computerStop=(DeviceSurface::computerTouch||DeviceSurface::shopTouch)&&GetPrivateProfileIntW(L"VR",L"DeviceComputerGlass",1,path);
            KeypadTouch::deviceHaptics=touch&&GetPrivateProfileIntW(L"VR",L"DeviceTouchHaptics",1,path);
            KeypadTouch::shortLift=GetPrivateProfileIntW(L"VR",L"DeviceShortLift",1,path)!=0;
            KeypadTouch::earlyPoint=GetPrivateProfileIntW(L"VR",L"DeviceEarlyPoint",1,path)!=0;
            deviceRender.selective=GetPrivateProfileIntW(L"VR",L"DeviceSelectiveHands",1,path)!=0;
            deviceRender.boardDepth=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceBoardDepth",1,path)!=0;
            DeviceBoardDepth::keepRequested=deviceRender.boardDepth&&GetPrivateProfileIntW(L"VR",L"DeviceKeepBoardDepth",1,path)!=0;
            deviceRender.hideOutgoing=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceHideOutgoingBoard",1,path)!=0;
            deviceRender.panelDepth=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DevicePanelDepth",1,path)!=0;
            DeviceCard::enabled=DeviceSurface::enabled&&GetPrivateProfileIntW(L"VR",L"DeviceFlatCode",1,path);
            KeypadTouch::hackEnabled=KeypadTouch::enabled&&DeviceCard::enabled&&
                GetPrivateProfileIntW(L"VR",L"DeviceKeypadHackTouch",1,path);
            if(shop)ShopLog::event(deviceRender.hands?"entered":"entered-without-hands",DeviceScreen::session.pointer(),
                unsigned(frameId.load()),BodyView::mode.load(),unsigned(deviceRender.selective));
            DeviceStatus::begin(status,unsigned(frameId.load()),hooks,deviceRender.hands);
            DevicePass::begin(DeviceStatus::live());
            if(base&&trace){
                DeviceTrace::begin(DeviceScreen::session.pointer(),unsigned(frameId.load()),hooks,
                    screenReasons,cameraModeIndex.load(),DeviceTrace::owners());
            }
#endif
        }
    }
    if(!DeviceScreen::session.live)return;
    if(!same || !DeviceViewLocked()){EndDeviceViewLocked(!same?"player-changed":"camera-invalid");return;}
    deviceRender.native=native;
    deviceRender.weaponInstance=equipped;
    if(DeviceTrace::live())DeviceTrace::camera(native.m,current.controllerBase.m,current.world.m,current.scale,
        cameraModeIndex.load(),screenReasons,player);
}
// Rebuild just the view from the paused player base. Do not refresh the
// gameplay snapshot, weapon aim, interaction, locomotion or reference pose.
void WheelCameraLocked(const Transport::Tracking& live){
    auto& view=wheelSample.camera;
    if(view.active){wheelSample.priorWorld=view.world;wheelSample.havePrior=true;}
    const auto device=DeviceScreen::session.pointer();
    const bool menu=menuLivePending||device;
    const bool opening=menu&&!view.menuAnchored;
    const auto anchor=view.menuAnchor;
    view=current;
    if(device){
        view.active=true;view.deviceTag=device;
#if defined(_M_IX86)
        deviceRender.pose={};
#endif
        view.deviceFrame=wheelSample.frame;deviceRender.sceneCount=0;
        view.boardDepth=deviceRender.boardDepth;
        view.panelDepth=deviceRender.panelDepth||deviceRender.shopConversation;
        view.hideDeviceBorder=deviceRender.hideBorder;
        view.originalWorld=deviceRender.native;
    }
    if(menu){
        view.menuAnchored=true;
        view.menuAnchor=opening?current.tracking.head:anchor;
        if(opening&&levelMenu)view.menuAnchor.orientation=LevelHeading(view.menuAnchor.orientation);
        if(!device&&DiagnosticOptions::hands)++menuLiveFrames;
    }
    if(device&&deviceRender.centerShop){
        reference=recenterPose=LevelReference(live.head);
        turnPivot.reset(reference);followBody.pause();referenceTick=GetTickCount64();
        deviceRender.centerShop=false;
    }
    view.tracking=view.presentationTracking=live;
    view.world=CameraMath::HeadWorld(current.controllerBase,reference,live.head,current.scale);
    if(device&&deviceRender.shopConversation)
        DeviceSurface::anchorShop(device,view.world,view.scale,deviceRender.shopDistance);
    if(device&&DeviceSurface::enabled)
        DeviceSurface::track(DeviceSurface::controller(device,live,view.world,view.scale));
    view.view=CameraMath::InverseRigid(view.world);
    view.scopeValid=false;view.scopeBeamOwner=0;view.facingArrow=0;view.coverTargetValid=false;
    view.handPointerValid[0]=view.handPointerValid[1]=false;
    // Preserve each scale from the paused manager, just as the game camera
    // update does. Always derive from current, never from the previous eye.
    for(int col=0;col<3;col++){
        float scale=0;
        for(int row=0;row<3;row++)scale+=current.manager.m[row*4+col]*current.view.m[row*4+col];
        for(int row=0;row<3;row++)view.manager.m[row*4+col]=view.view.m[row*4+col]*scale;
        view.manager.m[12+col]+=(view.view.m[12+col]-current.view.m[12+col])*scale;
    }
}
// The game can build several views for one stereo pair across the previous
// pair's Present. DX11 frame-begin increments interface+58h after the buffer
// handoff. The worker copies this same value (base+68h) before handing back
// the buffers. Use the builder's counter, never the worker's copy.
uint64_t WheelSampleFrame(){
    const uint32_t presented=uint32_t(frameId.load());
#if defined(_M_IX86)
    if(base&&(menuLivePending||DeviceScreen::session.live||(wheelHeadPending&&wheelSceneSync))){
        __try {
            const auto renderer=*reinterpret_cast<const uintptr_t*>(VA(0xeaab48));
            if(renderer>=0x10000&&renderer<=UINTPTR_MAX-0x5c&&!(renderer&3u)&&
               *reinterpret_cast<const uintptr_t*>(renderer)==VA(0xa976fc)&&
               *reinterpret_cast<const uintptr_t*>(VA(0xa976fc)+0xc)==VA(0x538d20)&&
               !memcmp(reinterpret_cast<const void*>(VA(0x538d5c)),"\xff\x46\x58\x53\x8b\xce\xc6\x46\x40\x01",10)){
                const auto frame=*reinterpret_cast<const volatile uint32_t*>(renderer+0x58);
                return (uint64_t(renderer)<<32)|frame;
            }
        } __except(EXCEPTION_EXECUTE_HANDLER){}
    }
#endif
    // Separate key space for an unavailable renderer, stock wheel or opt-out.
    return presented;
}
// One sample per game-built frame for the player, camera, both eyes and HUD.
const WheelSample& WheelSampleLocked() {
    const auto generation=pauseGeneration.load();
    if(wheelSample.generation!=generation){
        wheelSample={};
        wheelSample.generation=generation;
    }
    const auto frame=WheelSampleFrame();
    if(wheelSample.frame!=frame){
        wheelSample.frame=frame;
        if((frame>>32)&&DiagnosticOptions::hands)++wheelSceneFrames;
        Transport::Tracking live{};
        if(wheelSample.reader.Read(channel,live,GetTickCount64())){
            if(live.id!=wheelSample.grips.id || !wheelSample.grips.valid){
                wheelSample.seconds=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                if(DiagnosticOptions::hands)++wheelSamples;
            }
            wheelSample.grips=live;
            if((wheelHeadPending||menuLivePending||DeviceScreen::session.live)&&!recenterRequested&&(live.reserved&Transport::HeadTracked))
                WheelCameraLocked(live);
        }else wheelSample.grips={};
        if(wheelOpen&&!gameMenuOpen&&HandWheel::active.load(std::memory_order_relaxed)&&!recenterRequested)
            HandWheel::Observe(wheelSample.grips,GetTickCount64());
    }
    return wheelSample;
}
const Snapshot& WheelViewLocked(){
    return (wheelHeadPending||menuLivePending||DeviceScreen::session.live)&&!recenterRequested&&wheelSample.camera.active?wheelSample.camera:current;
}
void SubmitHandActor(void* self,void* matrix,void* args,void* owner,float scale,bool wheel) {
    SlowFrame::Span actorTime(SlowFrame::Actor,frameId.load(),0,!wheel);
    handDrawScale=scale;
    ++handDraws;handDrawing=true;wheelHandDrawing=wheel;handPrimIndex=0;
#if defined(_M_IX86)
    BodyView::Actor bodyActor{uintptr_t(owner)};
#endif
    originalActorDraw(self,matrix,args);
    wheelHandDrawing=false;handDrawing=false;
    handPrimPieces.store(handPrimIndex);
}
void __fastcall ActorDrawHook(void* self,void*,void* matrix,void* args) {
    const auto slowToken=SlowFrame::live();
    const auto actorStart=slowToken?SlowFrame::now():0;
    FullBodyTrace::ActorScope traceActor;
    if(FullBodyTrace::enabled.load(std::memory_order_relaxed))FullBodyTrace::actor(frameId.load(),self);
    {
        // Riding along in a takedown: draw only his arms, and not his weapon. Only while the
        // camera code keeps confirming the hold, so a stall cannot leave him invisible.
        const auto tick=takedownHoldTick.load(std::memory_order_relaxed);
        if(tick) {
            const auto now=GetTickCount64();
            if(now>=tick&&now-tick<250) {
                auto instance=*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8);
                bool isPlayer=false,isWeapon=false;
                {
                    std::lock_guard lock(stateMutex);
                    isPlayer=instance&&instance==current.playerInstance;
                    isWeapon=instance&&instance==weaponPose.instance;
                }
                if(isWeapon)return;
                if(isPlayer) {
                    // Only the arms and hands are drawn, in the game's own animated pose.
                    if(HandDrawDiagnostic::hookStatus.load()!=1)return;
                    takedownRideDrawing=true;
                    originalActorDraw(self,matrix,args);
                    takedownRideDrawing=false;
                    return;
                }
            }
        }
    }
    if(fixedDialogueCamera) {
        // Held at Jensen's eyes in a conversation: his own head and body would
        // fill the view. current.playerInstance is PlayerCamera's Instance.
        std::lock_guard lock(stateMutex);
        if(holdingPlayerBase && current.active && current.playerInstance &&
           *reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8)==current.playerInstance)return;
    }
    if(experimentalMotionControls && (controllerHideArms || controllerHands)) {
        if(wheelHandsPending||menuLivePending||DeviceScreen::session.live){
            auto instance=*reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8);
            float scale{};
#if defined(_M_IX86)
            void* renderer{};
#endif
            {
                std::lock_guard lock(stateMutex);
                if(PausedHandsLocked() && instance==current.playerInstance)scale=current.scale;
#if defined(_M_IX86)
                // One owner for the tracked player mesh in device mode. A
                // normal actor visit and the end of the scene can both ask
                // for it, but only this player view can consume its draw.
                if(scale>0&&deviceRender.hands&&!controllerHandsForceFallback&&DeviceViewLocked())
                    renderer=reinterpret_cast<void*>(uintptr_t(WheelSampleFrame()>>32));
#endif
            }
            if(scale>0){
#if defined(_M_IX86)
                if(renderer){DeviceHands::complete(renderer,true);return;}
#endif
                if(HandDrawDiagnostic::hookStatus.load()==1)
                    SubmitHandActor(self,matrix,args,instance,scale,true);
                return;
            }
        }
        auto pose=ReadWeaponPose(false,MuzzleQueryDiagnostic::Camera,nullptr,true);
        const float worldScale=pose.scale; // one scale for the entire actor draw
        // A holstered/missing muzzle must not hide the unarmed hand.
        // Suppress only the equipped weapon owner's actor mesh in tracked
        // player view. Animation, physics and other actors still run normally.
        if(pose.active && pose.owner && *reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8)==pose.owner) {
            if(slowToken)SlowFrame::record({0,SlowFrame::PlayerEntry,GetCurrentThreadId(),0,frameId.load(),
                0,actorStart,SlowFrame::now(),0,0,0,0,0,0},slowToken);
            // THE CAMERA IS NOT AT HIS EYES (the game's own camera mode says so:
            // cover, a ladder, an animation-driven shot). Everything this feature
            // does assumes a first-person view, so it steps aside completely:
            // the actor draws natively and handDrawing stays false, so
            // SkeletonHook never touches the skin palette. Jensen renders as the
            // game intended - no stretch to the controller, no collapsed bones,
            // and nothing hidden. Only the hands feature yields; a user with
            // ControllerHands=0 sees no change at all.
            // Not at his eyes, by either test: the player camera is in a
            // third-person MODE, or the game is rendering from a different
            // CAMERA entirely (a cinematic, the Icarus landing). The exception is
            // a conversation, where FixedDialogueCamera holds the render base at
            // Jensen's own eyes - the view is at his eyes even though the active
            // camera is not his, so the hands belong there and stay.
            if(pose.nativeCover || (controllerHands &&
               (handsSuspendedByMode.load() ||
                (!activeCameraIsPlayer.load() && !holdingPlayerBase) ||
                (handsFarFromBody.load() && !holdingPlayerBase)))) {

                originalActorDraw(self,matrix,args);
                return;
            }
            // ControllerHands REPLACES the suppression rather than depending on
            // it: the mesh is drawn, and SkeletonHook keeps the hand bones while
            // collapsing every other bone, so only the hands reach the screen.
            if(!controllerHands || (controllerHandsModelAlignment.load() && controllerHandsMode==15 &&
               HandDrawDiagnostic::hookStatus.load()!=1)){++controllerHiddenArms;return;}
            // ControllerMuzzle() builds the muzzle from the controller's own hand
            // pose and pushes it forward along that pose's third row, which it
            // stores negated in the muzzle's second row. Undoing that push gives
            // the grip position back with no new transport data.
            float forward=controllerMuzzleForward*worldScale;
            for(int j=0;j<3;j++)handTarget[j]=pose.controllerRaw.m[12+j]+pose.controllerRaw.m[4+j]*forward;
            // The gun is held in the hand, so the transform that carries the gun
            // to the controller carries the hand with it.
            handDeltaValid=false;
            // pose.muzzle is built from the CONTROLLER, so it is valid with the
            // weapon holstered. Only the weapon's own muzzle is not. Modes
            // 12-13 use this one and never the weapon's, which is why they
            // behave the same armed and holstered.
            // The RAW controller muzzle, not pose.muzzle: the latter carries the
            // equipped weapon's saved grip offset, and one of Mark's weapons has
            // 0.91 m stored, which aimed the hand a metre off whenever it was
            // drawn. Preferred, with the calibrated muzzle as a fallback so the
            // feature still works if raw turns out to be unusable - but the
            // fallback is COUNTED, never silent, because it reintroduces exactly
            // the weapon dependence this change removed.
            auto rawFault=RigidFault(pose.controllerRaw);
            if(DiagnosticOptions::hands){
            handRawFault.store(rawFault);
            handRawW15=pose.controllerRaw.m[15];
            handRawRow0=pose.controllerRaw.m[0]*pose.controllerRaw.m[0]
                       +pose.controllerRaw.m[1]*pose.controllerRaw.m[1]
                       +pose.controllerRaw.m[2]*pose.controllerRaw.m[2];
            }
            handMuzzleValid=rawFault==0;
            if(handMuzzleValid){handMuzzle=pose.controllerRaw;if(DiagnosticOptions::hands)handRawUsed.fetch_add(1);}
            else {
                if(DiagnosticOptions::hands)handRawRejected.fetch_add(1);
                if(RigidWeaponMatrix(pose.muzzle)) {
                    handMuzzle=pose.muzzle;handMuzzleValid=true;if(DiagnosticOptions::hands)handFallbackUsed.fetch_add(1);
                }
            }
            handNativeMuzzleValid=false;
            if(pose.weapon) {
                CameraMath::Matrix nativeMuzzle;
                NativeWeaponMuzzle(pose.weapon,&nativeMuzzle,0,true);
                if(RigidWeaponMatrix(nativeMuzzle)) {
                    handNativeMuzzle=nativeMuzzle;handNativeMuzzleValid=true;
                    handWeaponKey=pose.weapon
                        ?*reinterpret_cast<uint32_t*>(
                             reinterpret_cast<unsigned char*>(pose.weapon)+0x58)
                        :0xffffffffu;
                    if(handWeaponKey!=handGripSeenKey) {
                        handGripSeenKey=handWeaponKey;
                        handGripRemeasure=true;
                    }
                    handDelta=CameraMath::Multiply(CameraMath::InverseRigid(nativeMuzzle),pose.muzzle);
                    handDeltaValid=true;
                }
            }
            if(!handNativeMuzzleValid)if(DiagnosticOptions::hands)handUnarmedDraws.fetch_add(1);
            SubmitHandActor(self,matrix,args,pose.owner,pose.scale,false);
            // One write per draw for the first three draws, then never again:
            // the structure is what is wanted, not a per-frame stream.
            if(DiagnosticOptions::hands && handPrimLogged<3) {
                ++handPrimLogged;
                FILE* f{};
                if(!fopen_s(&f,"DeusExHRVR-camera.log","a") && f) {
                    fprintf(f,"handPrims draw=%d pieces=%u shaderCalls=%u distinctShaders=%u\n",
                        handPrimLogged,handPrimIndex,handShaderCalls.load(),handShaderCount);
                    for(uint32_t i=0;i<handShaderCount;i++) {
                        bool shared=false;
                        for(uint32_t j=0;j<otherShaderCount;j++)
                            if(otherShaders[j]==handShaders[i]){shared=true;break;}
                        fprintf(f,"handPrims armShader=%08x sharedWithOtherDraws=%d\n",
                            unsigned(handShaders[i]),int(shared));
                    }
                    fprintf(f,"handPrims otherShadersSeen=%u\n",otherShaderCount);
                    for(uint32_t i=0;i<handPrimTraceCount;i++) {
                        const auto& t=handPrimTrace[i];
                        fprintf(f,"handPrims piece=%u primitive=%08x material=%08x flags=%08x\n",
                            t.index,unsigned(t.primitive),unsigned(t.material),t.flags);
                    }
                    fclose(f);
                }
                handPrimTraceCount=0;
            }
            return;
        }
    }
    originalActorDraw(self,matrix,args);
}
void MotionContext(HandWeaponMotionDiagnostic::Sample& sample,const WeaponPose& pose,unsigned site){
    sample.site=site;sample.frame=frameId.load();sample.tick=GetTickCount64();
    sample.weapon=uintptr_t(pose.weapon);sample.instance=uintptr_t(pose.instance);
    sample.sprint=handPoseSprinting.load();sample.nativeValid=pose.nativeValid;
    sample.skin=pose.nativeSkin;sample.delta=pose.delta;sample.target=pose.gripTarget;sample.muzzle=pose.muzzle;
    if(pose.weapon)HandMeshDiagnostic::Read(uintptr_t(pose.weapon)+0x58,&sample.key,4);
    std::lock_guard lock(stateMutex);sample.tracking=current.tracking.id;
    sample.base=current.controllerBase;sample.viewWorld=current.world;
}
void TwoHandNote(const char* what,uint32_t key,float spread,float reach,float gap,uint32_t weaponState=0,uint32_t pending=0) {
    static unsigned lines{};
    if(!twoHandedLog||lines>=200)return;
    ++lines;FILE* f{};
    if(!LogState::open(11,&f,"DeusExHRVR-twohand.log","a")&&f) {
        fprintf(f,"[%llu] %s weapon=%08x palmSpread=%.1f reach=%.1f handGap=%.1f state=%u pending=%u\n",GetTickCount64(),what,key,spread,reach,gap,weaponState,pending);
        LogState::close(11,f,lines>=200);
    }
}
float WorldDistance(const CameraMath::Matrix& a,const CameraMath::Matrix& b) {
    const float x=a.m[12]-b.m[12],y=a.m[13]-b.m[13],z=a.m[14]-b.m[14];
    return std::sqrt(x*x+y*y+z*z);
}
// After the left hand has been placed on the controller: while the grip holds it on
// the weapon, blend it to the game's own left-hand pose, carried along with the right
// hand. Returns how far it is on the weapon (0 to 1).
float TwoHandStep(CameraMath::Matrix* palette,const std::array<bool,223>& selected,const CameraMath::Matrix& leftFrame,
                  bool leftMoved,const std::array<CameraMath::Matrix,17>& nativeLeft,bool haveNative,
                  const CameraMath::Matrix& delta,bool paired,const CameraMath::Matrix& leftTarget,
                  const CameraMath::Matrix& rightTarget,float scale,void* weapon,
                  const CameraMath::Matrix& muzzle,float leftGrip,void* holder,bool poseActive,
                  const CameraMath::Matrix* physicalMirror) {
    static thread_local TwoHandAttach::State state;
    static thread_local uint64_t cancelled{};
    const auto generation=twoHandCancelGeneration.load();
    if(SprintBlocksTwoHand()||generation!=cancelled) {
        cancelled=generation;state.Cancel(leftOnWeapon.load());
        leftNearWeaponTick=0;leftSteerTick=0;
        PublishTwoHandHud(0,nullptr);
        return 0; // RestLeft has already placed the hand at its controller.
    }
    std::array<CameraMath::Matrix,17> placed{};
    bool valid=leftMoved&&haveNative&&paired&&selected[101];
    for(unsigned i=0;valid&&i<17;i++)if(selected[100+i]) {
        placed[i]=CameraMath::MoveSkinMatrix(nativeLeft[i],delta);
        valid=ModelHandAlignment::Finite(placed[i]);
    }
    float spread=NAN,reach=NAN;
    if(valid) {
        const auto palm=CameraMath::Multiply(leftFrame,ModelHandAlignment::Affine(placed[1]));
        valid=ModelHandAlignment::Finite(palm);
        if(valid){spread=WorldDistance(palm,rightTarget);reach=TwoHandAttach::GrabDistance(leftTarget.m+12,rightTarget.m+12,muzzle.m+12,palm.m+12);}
    }
    const float gap=WorldDistance(leftTarget,rightTarget);
    uint32_t key{};
    if(weapon)HandMeshDiagnostic::Read(uintptr_t(weapon)+0x58,&key,4);
    // Native sprint/transition state plus mapped sprint input; raw LB is left grip.
    const bool sprinting=SprintBlocksTwoHand();
    if(valid&&!sprinting&&key) {
        static thread_local uint32_t seen[32]{};static thread_local unsigned seenCount{};
        bool known=false;for(unsigned i=0;i<seenCount;i++)known=known||seen[i]==key;
        if(!known&&seenCount<32) {
            seen[seenCount++]=key;
            TwoHandNote(TwoHandAttach::Supported(spread)?"weapon supported":"weapon not supported",key,spread,reach,gap);
        }
    }
    // The same holder check the hand curl uses: is this weapon really out right now?
    uint32_t heldWeapon{},weaponVtable{},weaponState{},pendingWeapon{};
    const bool known=poseActive&&holder&&weapon&&
        HandMeshDiagnostic::Read(uintptr_t(holder)+0x14,&heldWeapon,4)&&heldWeapon==uintptr_t(weapon)&&
        HandMeshDiagnostic::Read(heldWeapon,&weaponVtable,4)&&weaponVtable==base+0xab1944-0x400000&&
        HandMeshDiagnostic::Read(heldWeapon+0x50,&weaponState,4)&&
        HandMeshDiagnostic::Read(uintptr_t(holder)+0x1c,&pendingWeapon,4);
    const auto weaponGrip=TwoHandAttach::GripFor(key);
    const bool ready=weaponGrip!=TwoHandAttach::Grip::None&&TwoHandAttach::WeaponReady(known,weaponState,pendingWeapon,throwAiming.load(),grabActive.load());
    const bool eligible=TwoHandAttach::Eligible(valid,sprinting,ready,state.attached,spread);
    const bool inReach=valid&&!sprinting&&ready&&TwoHandAttach::Supported(spread)&&reach<=TwoHandAttach::GrabMetres*scale;
    leftNearWeaponTick.store(inReach?GetTickCount64():0,std::memory_order_relaxed);
    {
        static thread_local bool gripWas{};
        const bool grip=leftGrip>.5f;
        if(grip&&!gripWas&&weapon)TwoHandNote(!valid?"press: no weapon pose":weaponGrip==TwoHandAttach::Grip::None?"press: one-handed weapon":!ready?"press: weapon not out":sprinting?"press: sprinting":
            !TwoHandAttach::Supported(spread)?"press: weapon not supported":inReach?"press: on the gun":"press: too far from the gun",key,spread,reach,gap,weaponState,pendingWeapon);
        gripWas=grip;
    }
    const bool wasAttached=state.attached;
    static thread_local uint32_t lastKey{};
    if(key!=lastKey){if(lastKey)state.Drop(leftOnWeapon.load());lastKey=key;}
    const float amount=state.Update(double(GetTickCount64()),leftOnWeapon.load(),eligible&&(state.attached||!state.broken),gap,scale);
    if(state.attached!=wasAttached)TwoHandNote(state.attached?"attached":(state.broken?"pulled away":"released"),key,spread,reach,gap);
    leftSteerTick.store(twoHandedAim&&weaponGrip==TwoHandAttach::Grip::Full&&state.attached&&eligible?GetTickCount64():0,std::memory_order_relaxed);
    if(!valid||amount<=0){PublishTwoHandHud(0,nullptr);return 0;}
    {
        // The cuff is carried by the wrist bone.
        const auto visible=CameraMath::Multiply(leftFrame,ModelHandAlignment::Affine(placed[selected[100]?0:1]));
        TwoHandSteer::HudShift shift;
        // Left-handed mode: both frames back in the physical world (the right controller).
        const bool made=physicalMirror?
            TwoHandSteer::MakeShift(ModelHandAlignment::MirrorWorld(visible,*physicalMirror),
                                    ModelHandAlignment::MirrorWorld(leftTarget,*physicalMirror),scale,amount,shift):
            TwoHandSteer::MakeShift(visible,leftTarget,scale,amount,shift);
        PublishTwoHandHud(0,made?&shift:nullptr);
    }
    if(!TwoHandSteer::BlendSupport(palette,selected,placed,leftFrame,amount)){
        PublishTwoHandHud(0,nullptr);
        return 0;
    }
    return amount;
}
// [VR] LeftHandedLog=1 (default 0): DeusExHRVR-left-handed.log, a count of mirrored
// and failed hand poses every 2 s, at most 400 lines.
unsigned leftHandedLogLines{};
void LeftHandedLine(const char* format,...) {
    if(!leftHandedLog||leftHandedLogLines>=400)return;
    FILE* f{};if(LogState::open(12,&f,"DeusExHRVR-left-handed.log",leftHandedLogLines?"a":"w"))return;
    ++leftHandedLogLines;fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);fputc('\n',f);LogState::close(12,f,leftHandedLogLines>=400);
}
void LeftHandedSummary() {
    if(!leftHandedLog)return;
    static uint64_t last{};const auto now=GetTickCount64();
    if(now<last+2000)return;
    last=now;
    auto f=[](int s,int r){return leftHandedFail[s][r].load();};
    LeftHandedLine("summary mirroredHands=%u mirrorFailed=%u | unscoped noLeft=%u noMirror=%u badInput=%u unpaired=%u notFinite=%u reflection=%u noBones=%u"
        " | scoped noLeft=%u noMirror=%u badInput=%u unpaired=%u notFinite=%u reflection=%u noBones=%u",
        leftHandedMirrored.load(),leftHandedMirrorFailed.load(),f(0,0),f(0,1),f(0,2),f(0,3),f(0,4),f(0,5),f(0,6),
        f(1,0),f(1,1),f(1,2),f(1,3),f(1,4),f(1,5),f(1,6));
}
bool TryModelHand(void* model,unsigned char* data,CameraMath::Matrix* palette,uint32_t n) {
    SlowFrame::Span handTime(SlowFrame::Hand,frameId.load(),0,!wheelHandDrawing);
    CameraMath::Matrix target{},leftTarget{};bool leftValid=false;uint32_t gripBits{};
    unsigned touchTag{},singleGrip{};uint64_t touchTick{};
    const bool wheel=wheelHandDrawing;
#if defined(_M_IX86)
    BodyView::Input body{};
#endif
    {
        SlowFrame::Span poseLock(SlowFrame::PoseLock,handTime.frame,0,handTime.token!=0);
        std::lock_guard lock(stateMutex);
        poseLock.seq=handTime.seq=current.slowSequence;
        poseLock.end();
        if(wheel&&!PausedHandsLocked())return false;
        const auto& tracking=wheel?WheelSampleLocked().grips:current.tracking;
        const auto now=GetTickCount64();
        const bool device=wheel&&DeviceViewLocked()&&wheelSample.camera.active;
        const auto grips=device?ModelHandAlignment::DeviceGrips(tracking,controllerHandsLeft.load()):0u;
        if(grips==Transport::LeftTracked||grips==Transport::RightTracked)singleGrip=grips;
        if(!requested || (!device&&(!current.active||screenReasons)) || !referenceValid || current.scale!=handDrawScale ||
           (device&&!grips)||
           !(singleGrip?ModelHandAlignment::PhysicalGripTarget(tracking,now,current.controllerBase,reference,current.scale,
                    target,singleGrip==Transport::LeftTracked):
             ModelHandAlignment::GripTarget(tracking,now,current.controllerBase,reference,current.scale,target))) {
            if(DiagnosticOptions::hands)++modelHandNoGrip;return false;
        }
        if(!singleGrip&&controllerHandsLeft.load())leftValid=
            ModelHandAlignment::GripTarget(tracking,now,current.controllerBase,reference,current.scale,leftTarget,true);
        gripBits=tracking.reserved;
        if(device&&KeypadTouch::anyEnabled()){touchTag=wheelSample.camera.deviceTag;touchTick=tracking.tick;}
#if defined(_M_IX86)
        if(BodyView::mode.load()&&leftValid&&activeCameraIsPlayer.load()&&!holdingPlayerBase&&
           !handsAsideForScope.load()&&!handsSuspendedByMode.load()&&!handsFarFromBody.load()&&
           (wheel||!gameMenuOpen)&&!immersiveScopeActive&&current.playerInstance){
            const auto& view=wheel?WheelViewLocked():current;
            const auto& eye=view.world.m;
            BodyView::viewAxes(body,view.controllerBase,view.world,reference,view.tracking.head);
            body.owner=uintptr_t(current.playerInstance);
            if(current.bodySeconds>0){
                body.player=current.bodyPlayer;
                body.motionSeconds=wheel?wheelSample.seconds:current.bodySeconds;
                body.world.p={eye[12],eye[13],body.player.z};
                body.height=eye[14]-body.player.z;
                body.heightOffset=view.bodyHeightOffset;
                body.down=-std::asin(std::clamp(eye[10],-1.f,1.f))/BodyView::rad;
                body.tick=GetTickCount64();body.frame=frameId.load();
            }else body.owner=0;
        }
#endif
    }
    auto plan=(HandDrawDiagnostic::hookStatus.load()==1)?HandOnlyGeometry::Prepare(model):nullptr;
    if(!plan || plan->boneCount!=n){if(DiagnosticOptions::hands)++modelHandBadModel;return false;}
    CameraMath::Matrix frame{};ModelHandAlignment::V pivot{};
    InteractionCurl::Definition curl,pinchCurl,leftPinch;
    if(singleGrip){
        const bool left=singleGrip==Transport::LeftTracked;
        const bool solved=left?LeftModelFrame(model,plan,frame,pivot,&curl):
            NativeModelFrame(model,plan,frame,pivot,&curl);
        if(!solved||!ModelHandAlignment::RestHand(palette,n,left?plan->leftBones:plan->bones,frame,target,left))
            return false;
        if(controllerHandsInteractCurl&&handGripClose&&curl.valid){
            const float amount=InteractionCurl::GripTarget(left?Transport::LeftGrip(gripBits):Transport::RightGrip(gripBits),false);
            if(amount>0)InteractionCurl::Apply(palette,n,curl,amount);
        }
        if(touchTag){
            const InteractionCurl::Definition absent{};
            KeypadTouch::pose(touchTag,touchTick,gripBits&(Transport::HeadTracked|singleGrip),
                handDrawScale,palette,n,left?absent:curl,left?curl:absent);
        }
        // Arm and torso IK require two measured wrists. Never invent an
        // opposite grip, submit its geometry or give it a touch sample.
        HandOnlyGeometry::Activate(uintptr_t(data),frameId.load(),plan,palette[left?101:130].m,left,false,!left);
        if(DiagnosticOptions::hands){++modelHandApplied;++wheelHandPoses;}
        if(DeviceTrace::live())++DeviceTrace::applied;
        return true;
    }
    if(!NativeModelFrame(model,plan,frame,pivot,controllerHandsInteractCurl?&curl:nullptr,controllerHandsInteractCurl?&pinchCurl:nullptr)){if(DiagnosticOptions::hands)++modelHandBadModel;return false;}
    auto pose=wheel?WeaponPose{}:ReadWeaponPose(false,MuzzleQueryDiagnostic::Camera,nullptr,true);
    bool capture=HandWeaponMotionDiagnostic::enabled && HandWeaponMotionDiagnostic::Wanted(0,frameId.load());
    HandWeaponMotionDiagnostic::Sample motion{};
    if(capture){MotionContext(motion,pose,0);motion.count=2;motion.before[0]=palette[129];motion.before[1]=palette[130];}
    // Readables on the gun hand with its weapon hidden (ReaderHidesGun): that hand is placed and posed as
    // an empty hand, at the controller, so the fist or pinch and the page corner (readerPinchHold, in the
    // controller's grip frame) apply as they do unarmed, and the support hand does not reach for the
    // hidden weapon. Mark, December 9, on 337f69e: "The weapon hand uses the weapon pose instead of the
    // pinch."
    const bool readingGunHand=readerFist.load(std::memory_order_relaxed)&&readerInHand.load(std::memory_order_relaxed)&&
        readerOpen.load(std::memory_order_relaxed)&&readerHidesGun.load(std::memory_order_relaxed)&&
        readerLeftHand.load(std::memory_order_relaxed)==leftHanded;
    // The game's own left-hand pose, before anything below replaces it.
    std::array<CameraMath::Matrix,17> nativeLeft{};CameraMath::Matrix twoHandDelta{};bool twoHandPaired=false;
    const bool haveNativeLeft=twoHandedWeapons&&pose.nativeRequested&&!readingGunHand&&n>116;
    if(haveNativeLeft)for(unsigned i=0;i<17;i++)nativeLeft[i]=palette[100+i];
    if(wheel){
        if(!ModelHandAlignment::RestHand(palette,n,plan->bones,frame,target,false))return false;
    }else if(pose.nativeRequested&&!readingGunHand){
        CameraMath::Matrix skin{},delta{};
        bool paired=pose.active && ReadNativePalm(pose,skin,delta);
        if(capture){motion.nativeValid=paired;motion.skin=skin;motion.delta=delta;}
        // Independent live check: simulation reconstruction must match the
        // original renderer output BEFORE either is modified. Fail closed.
        if(paired){
            if(DiagnosticOptions::hands)++nativePairCompared;
            float difference=NativeHandWeapon::Difference(ModelHandAlignment::Affine(palette[130]),skin);
            if(DiagnosticOptions::hands){
                auto maximum=nativePairMaxDifference.load();
                while(maximum<difference && !nativePairMaxDifference.compare_exchange_weak(maximum,difference)){}
            }
            if(difference>.05f){
                if(DiagnosticOptions::hands)++nativePairMismatch;nativePairFault=true;paired=false;
            }
        }
        // Preserve the approved unarmed hand even if a weapon query is unavailable.
        bool moved=paired?ModelHandAlignment::MoveWithDelta(palette,n,plan->bones,delta):
            ModelHandAlignment::Move(palette,n,plan->bones,frame,pose.gripTarget);
        if(!moved){if(DiagnosticOptions::hands)++modelHandBadTransform;return false;}
        if(paired){twoHandDelta=delta;twoHandPaired=true;}
    }else if(!ModelHandAlignment::Move(palette,n,plan->bones,frame,target)){
        if(DiagnosticOptions::hands)++modelHandBadTransform;return false;
    }
    // Before the capture below, which records palette[129] as its "after".
    if(controllerHandsNeutralWrist.load() &&
       !ModelHandAlignment::NeutralWrist(palette,n,plan->bones)){if(DiagnosticOptions::hands)++neutralWristFailed;}
    if(capture){motion.after[0]=palette[129];motion.after[1]=palette[130];HandWeaponMotionDiagnostic::Push(motion);}
    CameraMath::Matrix leftFrame{};ModelHandAlignment::V unused{};
    InteractionCurl::Definition leftCurl;
    bool leftMoved=leftValid && LeftModelFrame(model,plan,leftFrame,unused,&leftCurl,&leftPinch) &&
        ModelHandAlignment::RestLeft(palette,n,plan->leftBones,leftFrame,leftTarget);
    CameraMath::Matrix physicalMirror{};
    const bool havePhysicalMirror=leftHanded&&ModelHandAlignment::MirrorAcross(target,physicalMirror);
    const float onWeapon=twoHandedWeapons&&!wheel&&!readingGunHand&&(!leftHanded||havePhysicalMirror)?TwoHandStep(palette,plan->leftBones,leftFrame,leftMoved,nativeLeft,haveNativeLeft,
        twoHandDelta,twoHandPaired,leftTarget,pose.gripTarget,handDrawScale,pose.weapon,pose.muzzle,
        leftHanded?Transport::RightGrip(gripBits):Transport::LeftGrip(gripBits),pose.holder,pose.active,
        leftHanded?&physicalMirror:nullptr):0.f;
    if(controllerHandsInteractCurl){
        // Holstered is state 4 or 6 (InteractionCurl::Holstered); do not infer empty from a missing muzzle.
        // Validate the current holder association, not just a cached weapon address.
        uint32_t weapon{},vtable{},flags{},pending{};auto now=GetTickCount64();
        bool known=pose.active && pose.holder && pose.weapon &&
            HandMeshDiagnostic::Read(uintptr_t(pose.holder)+0x14,&weapon,4) && weapon==uintptr_t(pose.weapon) &&
            HandMeshDiagnostic::Read(weapon,&vtable,4) && vtable==base+0xab1944-0x400000 &&
            HandMeshDiagnostic::Read(weapon+0x50,&flags,4) &&
            HandMeshDiagnostic::Read(uintptr_t(pose.holder)+0x1c,&pending,4);
        // A known weapon keeps the strict check. With no weapon pose yet, ask the holder.
        const auto emptyTick=rightHandEmptyTick.load(std::memory_order_relaxed);
        const bool holderEmpty=!known&&curl.valid&&emptyTick&&now>=emptyTick&&now-emptyTick<250;
        const bool rightFree=wheel?curl.valid:InteractionCurl::Eligible(known,curl.valid,flags,pending)||holderEmpty;
        const uintptr_t rightOwner=known?uintptr_t(weapon):uintptr_t(model);
        // ReaderFist: the hand holding a readable sheet closes. The model's right hand is the gun hand
        // (the visual left in left-handed mode), its left the support hand.
        const bool readingFist=readerFist.load(std::memory_order_relaxed)&&readerInHand.load(std::memory_order_relaxed)&&
            readerOpen.load(std::memory_order_relaxed);
        const bool gunHandReads=readingFist&&readerLeftHand.load(std::memory_order_relaxed)==leftHanded;
        const bool supportHandReads=readingFist&&!gunHandReads;
        // ReaderPinch: the reading hand takes the pinch instead of the closed fist.
        const bool pinching=readingFist&&readerPinch.load(std::memory_order_relaxed);
        const auto& rightPose=gunHandReads&&pinching&&pinchCurl.valid?pinchCurl:curl;
        const auto& leftPose=supportHandReads&&pinching&&leftPinch.valid?leftPinch:leftCurl;
        if(handGripClose) {
            static thread_local InteractionCurl::GripEnvelope rightGrip,leftGrip;
            static thread_local CarriedBoxGrip::Transition rightBox,leftBox;
            // Rig selection is physical. Apply to the model hand before the
            // existing left-handed mirror, and never borrow a weapon or reader pose.
            const bool boxMode=GamepadBridge::CarriedBoxGripEnabled()&&!wheel&&!readingFist;
            const bool holding=grabActive.load(),ownerLeft=grabLeft.load();
            const bool modelRightOwns=ownerLeft==leftHanded;
            bool leftReady=leftMoved&&leftPose.valid;
            for(unsigned i=101;leftReady&&i<=116;i++)leftReady=plan->leftBones[i];
            const bool freeRight=boxMode&&rightFree&&curl.valid;
            const bool freeLeft=boxMode&&leftReady&&onWeapon==0;
            const auto seen=(now<<1)|uint64_t(plan->human);
            if(freeRight)boxModelSeen[leftHanded].store(seen);
            if(freeLeft)boxModelSeen[!leftHanded].store(seen);
            CarriedBoxGrip::Fit box{};
            if(boxMode&&holding)box=boxDisplay.read(now,grabStart.load(),ownerLeft,plan->human);
            const auto scene=frameId.load();
            const bool hookRight=box.valid()&&modelRightOwns&&freeRight;
            const bool hookLeft=box.valid()&&!modelRightOwns&&freeLeft;
            const float rightAmount=rightBox.step(now,scene,box,freeRight&&(!holding||hookRight),leftHanded,plan->human);
            const float leftAmount=leftBox.step(now,scene,box,freeLeft&&(!holding||hookLeft),!leftHanded,plan->human);
            // Open an existing fist a little earlier under the incoming pose.
            // Keep the normal control envelope on every other hand and mode.
            const float right=rightGrip.Update(now,scene,rightOwner,rightFree||(gunHandReads&&readingGunHand),gunHandReads?1.f:
                hookRight?0.f:
                // Left-handed mode: the model's right hand ends up as the visual left hand.
                InteractionCurl::GripTarget(leftHanded?Transport::LeftGrip(gripBits):Transport::RightGrip(gripBits),!wheel&&!leftHanded&&GamepadBridge::InteractionVisualHeld(now)),
                hookRight);
            if(right>0)InteractionCurl::Apply(palette,n,rightPose,right);
            if(rightAmount>0)InteractionCurl::Apply(palette,n,CarriedBoxGrip::Definition(rightBox.last,frame,curl,rightAmount),rightAmount);
            const float left=leftGrip.Update(now,scene,uintptr_t(model),leftReady,supportHandReads?1.f:
                hookLeft?0.f:
                InteractionCurl::GripTarget(leftHanded?Transport::RightGrip(gripBits):Transport::LeftGrip(gripBits),false),hookLeft);
            // On the weapon the fingers are the game's own grip.
            if(left>0&&onWeapon<1)InteractionCurl::Apply(palette,n,leftPose,left*(1-onWeapon));
            if(leftAmount>0)InteractionCurl::Apply(palette,n,CarriedBoxGrip::Definition(leftBox.last,leftFrame,leftCurl,leftAmount),leftAmount);
        } else {
            static thread_local InteractionCurl::Envelope envelope;
            float amount=envelope.Update(now,frameId.load(),rightOwner,rightFree||(gunHandReads&&readingGunHand),gunHandReads||(!wheel&&GamepadBridge::InteractionVisualHeld(now)));
            if(amount>0)InteractionCurl::Apply(palette,n,gunHandReads?rightPose:curl,amount);
        }
    }
    // Left-handed mode: both hands were placed in the mirror world (GripTarget), so one
    // reflection across the left grip's plane brings them back: each model hand takes the
    // mirror image of the other's pose, the gun hand at the left controller and the
    // support hand at the right one, or on the weapon (MirrorPose).
    if(leftHanded) {
        CameraMath::Matrix atLeft{};int reason=0;
        const bool built=leftMoved&&ModelHandAlignment::MirrorAcross(target,atLeft);
        const bool mirroredPose=built&&ModelHandAlignment::MirrorPose(palette,n,plan->bones,plan->leftBones,atLeft,atLeft,&reason);
        if(mirroredPose)++leftHandedMirrored;
        else {
            ++leftHandedMirrorFailed;
            ++leftHandedFail[handsAsideForScope.load()?1:0][!leftMoved?0:!built?1:1+reason];
        }
        LeftHandedSummary();
        // An unmirrored pose would show the wrong hand (a copy across the gun, or Jensen's
        // right hand at the left controller when the right controller is not tracked);
        // skip the frame instead (the caller hides the hands).
        if(!mirroredPose){if(DiagnosticOptions::hands)++modelHandBadTransform;return false;}
    }
    if(touchTag)KeypadTouch::pose(touchTag,touchTick,leftMoved?gripBits:gripBits&~Transport::LeftTracked,
        handDrawScale,palette,n,curl,leftCurl);
    HandOnlyGeometry::Activate(uintptr_t(data),frameId.load(),plan,palette[130].m,leftMoved);
#if defined(_M_IX86)
    if(plan->human&&(!leftMoved||!body.owner))
        FullBodyTrace::human(frameId.load(),!leftMoved?"noLeftPose":"noBodyInput");
    if(leftMoved&&body.owner){
        body.gripBlend=onWeapon;
        SlowFrame::Span bodyTime(SlowFrame::Body,frameId.load(),handTime.seq,!wheel);
        BodyView::activate(body,uintptr_t(model),*plan,uintptr_t(data),palette,
                           {BodyView::skinFrame(frame),BodyView::skinFrame(leftFrame)});
    }
#endif

    if(DiagnosticOptions::hands){++modelHandApplied;if(wheel)++wheelHandPoses;}
    if(wheel&&DeviceTrace::live())++DeviceTrace::applied;
    return true;
}
void __cdecl SkeletonHook(void* model,void* bones,uint32_t flags,uint32_t count,void* state) {
    const float worldScale=handDrawScale;
    // Discard transient capture windows, never saved calibration. A window
    // spanning two unit scales cannot establish a steady hand or grip.
    static float captureScale=LiveWorldScale::Default;
    if(handDrawing && captureScale!=worldScale){
        captureScale=worldScale;handSteadyValid=false;handSteadySince=0;
        handGripHavePrev=false;handGripSamples=0;handGripWindowOpen=false;
    }
    SlowFrame::Span skeletonTime(SlowFrame::Skeleton,0,0,handDrawing&&!wheelHandDrawing);
    if(skeletonTime.token)skeletonTime.frame=frameId.load();
    originalSkeleton(model,bones,flags,count,state);
    skeletonTime.end();
    FullBodyTrace::Skeleton traceSkeleton;
    if(FullBodyTrace::enabled.load(std::memory_order_relaxed)){
        uintptr_t palette{};
        if(state && *static_cast<uintptr_t*>(state)==base+0xa97524-0x400000)
            palette=*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(state)+0x10);
        traceSkeleton.begin(frameId.load(),uintptr_t(model),uintptr_t(bones),flags,count,palette,handDrawing,takedownRideDrawing);
    }
    // Every freshly generated palette invalidates any previous VR-only tag,
    // including native third-person draws that bypass handDrawing entirely.
    if(state && *static_cast<uintptr_t*>(state)==base+0xa97524-0x400000){
        HandOnlyGeometry::Invalidate(*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(state)+0x10));
#if defined(_M_IX86)
        BodyView::invalidate(*reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(state)+0x10));
#endif
    }
    if(takedownRideDrawing) {
        // Tags this palette as arms-only. The palette itself is left exactly as the game made it.
        if(state && *static_cast<uintptr_t*>(state)==base+0xa97524-0x400000) {
            if(auto data=*reinterpret_cast<unsigned char**>(static_cast<unsigned char*>(state)+0x10)) {
                const auto n=*reinterpret_cast<uint32_t*>(data);
                if(n&&n<=512&&n==count) {
                    auto m=reinterpret_cast<CameraMath::Matrix*>(data+0x10);
                    auto plan=HandOnlyGeometry::Prepare(model);
                    if(plan&&plan->boneCount==n) {
                        static bool noted{};
                        if(!noted){noted=true;TakedownNote(plan->armsReady?"arms ready":"arms unavailable, hands only",frameId.load());}
                        HandOnlyGeometry::Activate(uintptr_t(data),frameId.load(),plan,m[130].m,true,true);
                    } else {
                        uint32_t render{};
                        if(HandMeshDiagnostic::Read(uintptr_t(model)+0x64,&render,4)&&render)
                            HandOnlyGeometry::Hide(uintptr_t(data),frameId.load(),render,m[0].m);
                    }
                }
            }
        }
        return;
    }
    // ControllerHands: keep the hand bones, collapse the rest. Same validated
    // palette as the weapon path below, reached through the actor's own draw.
    if(handDrawing) {
        if(DiagnosticOptions::hands)HandMeshDiagnostic::Capture(model,count);
        bool ok=false;
        if(state) {
            auto s=static_cast<unsigned char*>(state);
            if(*reinterpret_cast<uintptr_t*>(s)==base+0xa97524-0x400000) {
                if(auto data=*reinterpret_cast<unsigned char**>(s+0x10)) {
                    auto n=*reinterpret_cast<uint32_t*>(data);
                    if(n && n<=512 && n==count) {
                        if(DiagnosticOptions::hands)HandDrawDiagnostic::MarkPose(uintptr_t(data),frameId.load());
                        handBoneCount=n;++handSkeletons;ok=true;
                        auto m=reinterpret_cast<CameraMath::Matrix*>(data+0x10);
                        // Separate experimental path: no handBind, no capture, no
                        // weapon grip learning, and no forearm collapse/weld.
                        if(controllerHandsModelAlignment.load() && controllerHandsMode==15){
                            if(controllerHandsForceFallback.load() || !TryModelHand(model,data,m,n)) {
                                uint32_t render{};
                                if(HandMeshDiagnostic::Read(uintptr_t(model)+0x64,&render,4) && render)
                                    HandOnlyGeometry::Hide(uintptr_t(data),frameId.load(),render,m[0].m);
                            }
                            return;
                        }
                        int first=controllerHandBone,second=controllerHandBone2;
                        if(first<0 || uint32_t(first)>=n)first=-1;
                        if(second<0 || uint32_t(second)>=n || second==first)second=-1;
                        if(controllerHandsMode>=12 && controllerHandsMode<=15 && handMuzzleValid) {
                            // Calibration: with the controller held on the
                            // visible hand, controllerPose = bindPose x
                            // paletteEntry, so bindPose follows directly - for
                            // every bone at once.
                            if(handCalibrateArmed.load() && !controllerHandsModelAlignment.load()) {
                                // Capture once the controller has stayed inside
                                // a small ball for long enough. Drifting out of
                                // it restarts the window, so a reach past the
                                // target cannot be mistaken for a hold.
                                auto now=GetTickCount64();
                                float tol=controllerHandsSteadyCm*worldScale/100.f;
                                float dist=0;
                                if(handSteadyValid) {
                                    float d2=0;
                                    for(int j=0;j<3;j++){float e=handMuzzle.m[12+j]-handSteadyRef[j];d2+=e*e;}
                                    dist=std::sqrt(d2);
                                }
                                if(!handSteadyValid || dist>tol || handSteadySince<handCalibrateArmTick.load()) {
                                    for(int j=0;j<3;j++)handSteadyRef[j]=handMuzzle.m[12+j];
                                    handSteadySince=now;handSteadyValid=true;handSteadyWorst=0;
                                    // Restart the average with the window.
                                    for(uint32_t i=0;i<n && i<512;i++)handBindAccum[i]=CameraMath::Matrix{};
                                    handBindSamples=0;
                                }
                                else {
                                    if(dist>handSteadyWorst)handSteadyWorst=dist;
                                    // Every frame of the hold contributes, so hand
                                    // tremor and tracking jitter cancel instead of
                                    // being rejected.
                                    for(uint32_t i=0;i<n && i<512;i++) {
                                        bool ok=false;
                                        auto inv=AffineInverse(SkinAffine(m[i]),&ok);
                                        if(ok) {
                                            auto b=CameraMath::Multiply(handMuzzle,inv);
                                            for(int k=0;k<16;k++)handBindAccum[i].m[k]+=b.m[k];
                                        }
                                    }
                                    ++handBindSamples;
                                    if(now-handSteadySince>=uint64_t(controllerHandsSteadyMs>0?controllerHandsSteadyMs:800)) {
                                        handBindCount=n;
                                        float inv=handBindSamples?1.f/float(handBindSamples):1.f;
                                        for(uint32_t i=0;i<n;i++) {
                                            auto b=handBindAccum[i];
                                            for(int k=0;k<16;k++)b.m[k]*=inv;
                                            Orthonormalize(b);
                                            handBind[i]=b;
                                        }
                                        handCalibrated=true;
                                        handCalibrateQuality=handSteadyWorst;
                                        handCalibrateArmed.store(0);
                                        handSteadyValid=false;
                                        LogHandCalibration(m,n);
                                        SaveHandCalibration();
                                        // A different tone from the arming beep, so
                                        // the two are distinguishable by ear alone.
                                        MessageBeep(MB_OK);
                                    }
                                }
                            }
                            if(controllerHandsMode==14) {
                                // Pure observation: nothing is moved, so the
                                // arms stay exactly as the game animates them.
                                IdentifyHandBone(m,n);
                            }
                            else {
                                int drive=controllerHandsDriveBone;
                                // Not while armed: the alignment needs a hand that
                                // STAYS PUT to aim at, and a driven hand follows the
                                // controller, so there would be no fixed reference.
                                // The arm snapping back to its animated pose is also
                                // the visual confirmation that the tap armed it.
                                if(!handCalibrateArmed.load() && handCalibrated
                                   && drive>=0 && uint32_t(drive)<n && uint32_t(drive)<handBindCount) {
                                    // Capture or replay BEFORE anything reads the
                                    // palette, so a replayed hand flows through the
                                    // existing drive math untouched: `world` below
                                    // is rebuilt from the substituted wrist entry
                                    // and the whole band moves as one piece.
                                    HandPoseStep(m,n);
                                    auto world=CameraMath::Multiply(handBind[drive],SkinAffine(m[drive]));
                                    auto target=handMuzzle;
                                    if(handTrim[0]||handTrim[1]||handTrim[2]||handTrimRot[0]||handTrimRot[1]||handTrimRot[2]) {
                                        // Offset and rotation in the controller's
                                        // own axes, so both ride with the hand.
                                        CameraMath::Matrix off{};
                                        off.m[0]=off.m[5]=off.m[10]=off.m[15]=1;
                                        const float d2r=.01745329252f;
                                        for(int axis=0;axis<3;axis++) {
                                            if(!handTrimRot[axis])continue;
                                            float c=std::cos(handTrimRot[axis]*d2r),sn=std::sin(handTrimRot[axis]*d2r);
                                            CameraMath::Matrix r{};
                                            r.m[0]=r.m[5]=r.m[10]=r.m[15]=1;
                                            int a=(axis+1)%3,b=(axis+2)%3;
                                            r.m[a*4+a]=c;r.m[a*4+b]=sn;r.m[b*4+a]=-sn;r.m[b*4+b]=c;
                                            off=CameraMath::Multiply(off,r);
                                        }
                                        for(int j=0;j<3;j++)off.m[12+j]=handTrim[j]*worldScale/100.f;
                                        target=CameraMath::Multiply(off,target);
                                    }
                                    bool ok=false;
                                    auto inv=AffineInverse(world,&ok);
                                    if(ok) {
                                        auto d=CameraMath::Multiply(inv,target);
                                        // THE PALETTE IS NEVER TOUCHED WITH A
                                        // TRANSFORM THAT COULD TEAR GEOMETRY.
                                        //
                                        // Mark, 2026-10-14: "the spike cannot be
                                        // there... if it can occur after a
                                        // calibration, then that's the wrong fix
                                        // for that problem. It should never
                                        // happen." He is right, and this is the
                                        // guard that makes it a property of the
                                        // code rather than of getting the
                                        // calibration right.
                                        //
                                        // The weld is supposed to make distance
                                        // irrelevant - a discarded bone gets the
                                        // kept wrist's FINAL matrix, so a vertex
                                        // weighted across the seam transforms
                                        // identically from both sides. A spike
                                        // means that guarantee broke somewhere.
                                        // Rather than guess where, this checks
                                        // the only thing that matters at the
                                        // output: is `d` a sane rigid move?
                                        //
                                        // THE FAILURE IS CORRECT BY DESIGN: when
                                        // it fires, nothing is written and the
                                        // game's own arm renders untouched. The
                                        // worst case becomes "no VR hand", never
                                        // "torn hand".
                                        bool sane=true;
                                        for(float v:d.m)if(!std::isfinite(v))sane=false;
                                        if(sane) {
                                            // Rigid: the 3x3 must still be a
                                            // rotation. Anything else scales or
                                            // shears the hand, which is exactly
                                            // what stretches a mesh.
                                            for(int r=0;r<3&&sane;r++)for(int c=r;c<3;c++) {
                                                float dot=0.f;
                                                for(int j=0;j<3;j++)dot+=d.m[r*4+j]*d.m[c*4+j];
                                                if(std::abs(dot-(r==c?1.f:0.f))>.02f){sane=false;break;}
                                            }
                                        }
                                        if(sane) {
                                            // HOW FAR THE HAND ACTUALLY MOVES:
                                            // the distance between the two world
                                            // positions, NOT the translation of
                                            // d.
                                            //
                                            // d = inverse(world) x target, and
                                            // for transforms sitting 48,000 units
                                            // from the world origin that
                                            // composition's translation is
                                            // dominated by the origin offsets. It
                                            // is not a displacement. Reading it
                                            // as inches reported 10,000 for a
                                            // hand that had moved 49 - and
                                            // refused every frame of a session,
                                            // which is how this guard came to
                                            // break the feature it was meant to
                                            // protect. The project's signature
                                            // mistake, committed inside the guard
                                            // against it.
                                            //
                                            // The limit is generous on purpose:
                                            // the job is catching a hand thrown
                                            // across the level, not policing a
                                            // long reach. 49 inches is normal -
                                            // Jensen's arm down, Mark's hand up.
                                            float moveSq=0.f;
                                            for(int j=0;j<3;j++) {
                                                float e=target.m[12+j]-world.m[12+j];
                                                moveSq+=e*e;
                                            }
                                            float lim=worldScale*120.f/39.3701f;   // 10 feet
                                            if(moveSq>lim*lim)sane=false;
                                        }
                                        if(!sane) {
                                            // WHICH SIDE IS WRONG. The move came out
                                            // at 6000 inches on 2026-10-14, which is
                                            // the distance from the world ORIGIN to
                                            // the player - so one of these two is at
                                            // the origin when it should be on Mark's
                                            // hand, and printing only the distance
                                            // cannot tell them apart. The palette
                                            // entry and the bind are printed too: a
                                            // near-zero palette would mean the model
                                            // is being drawn at the origin, which is
                                            // a different fault from a bad bind.
                                            if(handDriveRejected.fetch_add(1)<16) {
                                                FILE* sf{};
                                                if(!fopen_s(&sf,"DeusExHRVR-camera.log","a")) {
                                                    float mv=0.f;
                                                    for(int j=0;j<3;j++) {
                                                        float e=target.m[12+j]-world.m[12+j];
                                                        mv+=e*e;
                                                    }
                                                    fprintf(sf,"handDriveRejected moveIn=%.1f "
                                                        "world=%.0f,%.0f,%.0f target=%.0f,%.0f,%.0f "
                                                        "palette=%.0f,%.0f,%.0f bind=%.0f,%.0f,%.0f frame=%llu\n",
                                                        double(std::sqrt(mv)*39.3701f/worldScale),
                                                        double(world.m[12]),double(world.m[13]),double(world.m[14]),
                                                        double(target.m[12]),double(target.m[13]),double(target.m[14]),
                                                        double(m[drive].m[12]),double(m[drive].m[13]),double(m[drive].m[14]),
                                                        double(handBind[drive].m[12]),double(handBind[drive].m[13]),
                                                        double(handBind[drive].m[14]),frameId.load());
                                                    fclose(sf);
                                                }
                                            }
                                            ok=false;   // leave the palette exactly as the game built it
                                        }
                                    }
                                    if(ok) {
                                        auto d=CameraMath::Multiply(inv,target);
                                        // The gun's place in the hand, straight
                                        // from the animation. Accepted only when
                                        // it holds still across a real hand
                                        // movement, which a holstered gun cannot.
                                        // Keep measuring rather than latching: a
                                        // bad solve then self-corrects within a
                                        // second of ordinary play instead of
                                        // lasting the whole session.
                                        // A STORED GRIP IS FINAL. Measuring a
                                        // weapon whose answer is already known
                                        // can only replace a good value with a
                                        // worse one - which is exactly what the
                                        // pistol's 31.74 in did at the start of
                                        // three sessions. Unknown weapons still
                                        // solve themselves from the animation.
                                        // Delete DeusExHRVR-grips.cal to
                                        // re-measure everything.
                                        // OBSERVE ALWAYS, STORE ONLY WHEN UNKNOWN.
                                        // Measuring a weapon that already has a
                                        // grip cannot change anything now - the
                                        // result is logged and thrown away - so
                                        // this costs Mark nothing and nothing he
                                        // sees can move. It exists because the
                                        // seeded file means no weapon would ever
                                        // measure again, and the bad solve cannot
                                        // be explained without catching one.
                                        if(!controllerHandsModelAlignment.load() && handNativeMuzzleValid && handWeaponKey<0x18000
                                           && (FindHandGrip(handWeaponKey) || handGripCount<64)) {
                                            // A different weapon means a different
                                            // grip: start its measurement clean.
                                            if(handGripSolvingKey!=handWeaponKey) {
                                                handGripSolvingKey=handWeaponKey;
                                                handGripHavePrev=false;
                                                handGripSamples=0;
                                                handGripAccum=CameraMath::Matrix{};
                                                handGripWindowOpen=false;
                                            }
                                            auto cand=CameraMath::Multiply(handNativeMuzzle,inv);
                                            // THE HAND'S POSITION IN THE BODY'S
                                            // FRAME. Measuring it in world space
                                            // counts walking as hand movement,
                                            // and walking moves a body-mounted
                                            // weapon exactly as far as the wrist
                                            // - which is how 52 of 64 windows on
                                            // 2026-10-14 passed the test with the
                                            // gun nowhere near the hand.
                                            float body[3]{};
                                            const bool haveBody=handBodyOriginValid.load();
                                            if(haveBody)for(int j=0;j<3;j++)body[j]=handBodyOrigin[j].load();
                                            float rel[3];
                                            for(int j=0;j<3;j++)rel[j]=world.m[12+j]-body[j];
                                            float moved=0.f;
                                            for(int j=0;j<3;j++) {
                                                float e=rel[j]-handGripRef[j];
                                                moved+=e*e;
                                            }
                                            // THE REQUIREMENT THAT MAKES AGREEMENT
                                            // MEAN ANYTHING. Two stationary things
                                            // always agree, so consecutive frames
                                            // matching proves nothing on its own; it
                                            // is agreement ACROSS MOVEMENT that
                                            // separates "rigidly in the hand" from
                                            // "on the hip and neither moved".
                                            // Removing this on 2026-10-13 produced
                                            // 121 solves of one weapon with values
                                            // 31 inches apart; with it, four earlier
                                            // sessions solved every weapon once.
                                            float need=worldScale*.02f;   // ~0.8 inch
                                            if(moved>need*need) {
                                                bool agree=false;
                                                if(handGripHavePrev) {
                                                    float rot=0.f,pos=0.f;
                                                    for(int r=0;r<3;r++)for(int c=0;c<3;c++) {
                                                        float e=cand.m[r*4+c]-handGripPrev.m[r*4+c];
                                                        rot+=e*e;
                                                    }
                                                    for(int j=0;j<3;j++) {
                                                        float e=cand.m[12+j]-handGripPrev.m[12+j];
                                                        pos+=e*e;
                                                    }
                                                    float ptol=worldScale*.015f;
                                                    agree=rot<.02f && pos<ptol*ptol;
                                                }
                                                if(agree) {
                                                    // The window opens on the first
                                                    // accepted sample and records
                                                    // where both things started.
                                                    if(!handGripWindowOpen) {
                                                        handGripWindowOpen=true;
                                                        handGripWindowStart=frameId.load();
                                                        handGripWindowFlags=0;
                                                        handGripWindowMode=cameraModeIndex.load();
                                                        for(int j=0;j<3;j++) {
                                                            handGripWristStart[j]=world.m[12+j];
                                                            handGripMuzzleStart[j]=handNativeMuzzle.m[12+j];
                                                            handGripBodyStart[j]=body[j];
                                                        }
                                                    }
                                                    // Sticky: any suspension that was
                                                    // active at ANY point in the window.
                                                    if(handsSuspendedByMode.load()||handsAsideForScope.load())handGripWindowFlags|=1u;
                                                    if(handsFarFromBody.load())handGripWindowFlags|=2u;
                                                    if(!activeCameraIsPlayer.load())handGripWindowFlags|=4u;
                                                    for(int k=0;k<16;k++)handGripAccum.m[k]+=cand.m[k];
                                                    if(++handGripSamples>=8) {
                                                        auto avg=handGripAccum;
                                                        float f=1.f/float(handGripSamples);
                                                        for(int k=0;k<16;k++)avg.m[k]*=f;
                                                        Orthonormalize(avg);
                                                        auto* slot=FindHandGrip(handWeaponKey);
                                                        bool changed=true;
                                                        if(slot) {
                                                            float d=0.f;
                                                            for(int k=0;k<16;k++) {
                                                                float e=avg.m[k]-slot->m[k];
                                                                d+=e*e;
                                                            }
                                                            float tol=worldScale*.004f; // ~1/8 inch
                                                            changed=d>tol*tol;
                                                            // REFINEMENT, BOUNDED AGAINST THE
                                                            // ANCHOR. Mark recalibrated 39 times
                                                            // on 2026-10-14, and every
                                                            // recalibration changes what the
                                                            // correct grip is - so without this
                                                            // his guns stay wrong until the file
                                                            // is deleted. The first version of
                                                            // this bounded each step against the
                                                            // CURRENT value and a hundred small
                                                            // steps walked the launcher from
                                                            // 28.654 to 31.852. Measuring every
                                                            // step from the value this weapon had
                                                            // at load makes that impossible: the
                                                            // grip can move up to four inches
                                                            // from where it started and no
                                                            // further, ever.
                                                            {
                                                                auto* rec=FindHandGripRecord(handWeaponKey);
                                                                float live=0.f,anchor=0.f;
                                                                for(int j=0;j<3;j++) {
                                                                    live+=avg.m[12+j]*avg.m[12+j];
                                                                    if(rec)anchor+=rec->anchor.m[12+j]*rec->anchor.m[12+j];
                                                                }
                                                                float slack=worldScale*4.f/39.3701f;
                                                                bool plausible=
                                                                    std::abs(std::sqrt(live)-std::sqrt(anchor))<slack;
                                                                if(changed && plausible && rec) {
                                                                    rec->offset=avg;
                                                                    SaveHandGrips();
                                                                    FILE* rf{};
                                                                    if(!fopen_s(&rf,"DeusExHRVR-camera.log","a")) {
                                                                        fprintf(rf,"handGrip refined key=%08x anchor=%.3f now=%.3f inches\n",
                                                                            handWeaponKey,
                                                                            double(std::sqrt(anchor)*39.3701f/worldScale),
                                                                            double(std::sqrt(live)*39.3701f/worldScale));
                                                                        fclose(rf);
                                                                    }
                                                                }
                                                            }
                                                            // Earlier note kept for the record.
                                                            // Allowing a stored grip to be
                                                            // corrected let it RATCHET: each
                                                            // solve could move it up to four
                                                            // inches and a hundred small steps
                                                            // walked every weapon away from the
                                                            // truth - the launcher went
                                                            // 28.654 -> 31.852, which is the
                                                            // not-in-hand value. The bound
                                                            // guarded one bad jump and nothing
                                                            // guarded the walk. A stored grip
                                                            // is FINAL again; it is only
                                                            // observed and logged.
                                                        }
                                                        else {
                                                            handGrips[handGripCount].key=handWeaponKey;
                                                            handGrips[handGripCount].offset=avg;
                                                            handGrips[handGripCount].anchor=avg;
                                                            ++handGripCount;
                                                        }
                                                        // What the inputs were doing
                                                        // across the window. The
                                                        // decisive pair is wrist vs
                                                        // muzzle movement: a gun held
                                                        // in the hand moves with it.
                                                        {
                                                            float wm=0.f,mm=0.f,bm=0.f;
                                                            for(int j=0;j<3;j++) {
                                                                float a=world.m[12+j]-handGripWristStart[j];
                                                                float b=handNativeMuzzle.m[12+j]-handGripMuzzleStart[j];
                                                                float cb=body[j]-handGripBodyStart[j];
                                                                wm+=a*a;mm+=b*b;bm+=cb*cb;
                                                            }
                                                            float toIn=39.3701f/worldScale;
                                                            float got=0.f,had=0.f;
                                                            for(int j=0;j<3;j++) {
                                                                got+=avg.m[12+j]*avg.m[12+j];
                                                                if(slot)had+=slot->m[12+j]*slot->m[12+j];
                                                            }
                                                            if(!changed)++handGripAgreed;
                                                            if(changed && handGripLogged<64) {
                                                                ++handGripLogged;
                                                                FILE* df{};
                                                                if(!fopen_s(&df,"DeusExHRVR-camera.log","a")) {
                                                                    fprintf(df,"handGripWindow key=%08x %s inches=%.3f stored=%.3f "
                                                                        "frame=%llu span=%llu wristMoved=%.2f muzzleMoved=%.2f bodyMoved=%.2f "
                                                                        "suspendMode=%d distance=%d otherCam=%d mode=%s agreedSoFar=%u\n",
                                                                        handWeaponKey,slot?"OBSERVED":"STORED",
                                                                        double(sqrtf(got)*toIn),double(slot?sqrtf(had)*toIn:0.f),
                                                                        frameId.load(),frameId.load()-handGripWindowStart,
                                                                        double(sqrtf(wm)*toIn),double(sqrtf(mm)*toIn),double(sqrtf(bm)*toIn),
                                                                        int(handGripWindowFlags&1u),int((handGripWindowFlags>>1)&1u),
                                                                        int((handGripWindowFlags>>2)&1u),
                                                                        (handGripWindowMode>=0?cameraModes[handGripWindowMode].name:"unknown"),
                                                                        handGripAgreed);
                                                                    fclose(df);
                                                                }
                                                            }
                                                            handGripWindowOpen=false;
                                                        }
                                                        // The solve has completed:
                                                        // always reset. Only the LOG
                                                        // is conditional, which is
                                                        // what the throttle was for -
                                                        // `if(changed)` without braces
                                                        // governed one statement and
                                                        // threw both away.
                                                        handGripRemeasure=false;
                                                        handGripHavePrev=false;
                                                        handGripSamples=0;
                                                        handGripAccum=CameraMath::Matrix{};
                                                        // Only a newly STORED weapon
                                                        // changes the file. An
                                                        // observation never does.
                                                        if(!slot)SaveHandGrips();
                                                        FILE* gf{};
                                                        if(!slot && !fopen_s(&gf,"DeusExHRVR-camera.log","a")) {
                                                            fprintf(gf,"handGrip solved key=%08x weapons=%u Offset=",handWeaponKey,handGripCount);
                                                            for(int k=0;k<16;k++) {
                                                                float v=avg.m[k];
                                                                if(k==12||k==13||k==14)v/=worldScale;
                                                                fprintf(gf," %.9g",v);
                                                            }
                                                            fprintf(gf,"\n");
                                                            fclose(gf);
                                                        }
                                                    }
                                                }
                                                else {
                                                    handGripAccum=CameraMath::Matrix{};
                                                    handGripSamples=0;
                                                    handGripWindowOpen=false;
                                                }
                                                handGripPrev=cand;
                                                handGripHavePrev=true;
                                                for(int j=0;j<3;j++)handGripRef[j]=rel[j];
                                            }
                                        }
                                        auto handOnlyPlan=(controllerHandsMode==15 && drive==130 && n==223 &&
                                            HandDrawDiagnostic::hookStatus.load()==1)?HandOnlyGeometry::Prepare(model):nullptr;
                                        int lo=controllerHandsKeepFrom,hi=controllerHandsKeepTo;
                                        if(lo<0)lo=0;
                                        if(hi>int(n))hi=int(n);
                                        // The drive bone's matrix AFTER the move: the
                                        // weld copies this, so it has to be computed
                                        // before the loop overwrites anything.
                                        auto movedDrive=CameraMath::MoveSkinMatrix(m[drive],d);
                                        // THE APEX IS THE WRIST ITSELF, not a guess
                                        // at where the wrist is.
                                        //
                                        // Mark, 2026-10-14: "why not just collapse
                                        // at the wrist, like you planned?" No good
                                        // reason - it was built from handTarget,
                                        // the CONTROLLER's position, and then walked
                                        // back three inches to approximate the
                                        // wrist. That is two independently computed
                                        // quantities that are supposed to agree, and
                                        // the trim knobs exist only to paper over
                                        // the gap. Two quantities that must agree is
                                        // how a cone opens between them.
                                        //
                                        // movedDrive is the kept wrist AFTER the
                                        // move, and the drive bone is the one bone
                                        // whose bind pose is valid - that is what
                                        // this whole feature already rests on. So
                                        // its world transform is exact, and the
                                        // collapsed vertices land precisely on the
                                        // wrist they are supposed to hide behind.
                                        // One quantity, nothing to diverge.
                                        auto wristWorld=CameraMath::Multiply(handBind[drive],SkinAffine(movedDrive));
                                        // UNDO THE MUZZLE'S FORWARD PUSH, exactly as
                                        // handTarget does. wristWorld equals the
                                        // target, and the target is the MUZZLE frame
                                        // - whose origin sits ~10 inches ahead of the
                                        // visible hand, pushed along the hand's third
                                        // row by ControllerMuzzleForwardMetres. That
                                        // is dead-end #2 in this project's own notes,
                                        // and the first version of this change walked
                                        // straight into it: it put the apex 10 inches
                                        // off the hand while being described as
                                        // making it exact. The grip is what to use,
                                        // and this is the same arithmetic handTarget
                                        // uses - only derived from the hand's ACTUAL
                                        // final transform instead of from the
                                        // controller, which is the whole point.
                                        float apex[3];
                                        {
                                            const float forward=controllerMuzzleForward*worldScale;
                                            for(int j=0;j<3;j++)
                                                apex[j]=wristWorld.m[12+j]+wristWorld.m[4+j]*forward;
                                        }
                                        // The seam itself, rather than a guess
                                        // measured from the grip. Read before
                                        // the hide loop overwrites the palette.
                                        {
                                            int cb=controllerHandsCollapseBone;
                                            if(cb>=0 && uint32_t(cb)<n && uint32_t(cb)<handBindCount) {
                                                auto bw=CameraMath::Multiply(handBind[cb],SkinAffine(m[cb]));
                                                auto bm=CameraMath::Multiply(bw,d);
                                                for(int j=0;j<3;j++)apex[j]=bm.m[12+j];
                                            }
                                        }
                                        {
                                            // The trim rides the WRIST's own axes, not
                                            // the muzzle's. Offsetting along a second,
                                            // separately computed frame would undo the
                                            // whole point of the line above: whatever
                                            // these values are, the apex stays rigidly
                                            // attached to the wrist and cannot drift
                                            // away from it.
                                            const float inch=worldScale/39.37f;
                                            for(int j=0;j<3;j++)
                                                apex[j]+=wristWorld.m[4+j]*controllerHandsCollapseBackIn*inch
                                                        +wristWorld.m[j]*controllerHandsCollapseSideIn*inch
                                                        +wristWorld.m[8+j]*controllerHandsCollapseUpIn*inch;
                                        }
                                        // Work out the hide set before modifying
                                        // anything, because membership is decided by
                                        // comparing transforms and a modified slot
                                        // would no longer match.
                                        bool hide[512]{};
                                        uint32_t hidden=0;
                                        {
                                            int hlo=controllerHandsHideFrom,hhi=controllerHandsHideTo;
                                            if(hlo<0)hlo=0;
                                            if(hhi>int(n))hhi=int(n);
                                            if(hhi>hlo && hlo<512) {
                                                for(int i=hlo;i<hhi&&i<512;i++) {
                                                    // Never hide a kept bone.
                                                    if(i>=lo&&i<hi)continue;
                                                    hide[i]=true;++hidden;
                                                }
                                                // Slots duplicating a hidden transform -
                                                // 121 and 123 carry the left thumb and
                                                // index while sitting in the right arm's
                                                // range, and hardcoding them would miss
                                                // any others.
                                                for(uint32_t i=0;i<n&&i<512;i++) {
                                                    if(hide[i])continue;
                                                    if(int(i)>=lo&&int(i)<hi)continue;
                                                    for(int k=hlo;k<hhi&&k<512;k++) {
                                                        if(std::fabs(m[i].m[12]-m[k].m[12])<=.05f
                                                         &&std::fabs(m[i].m[13]-m[k].m[13])<=.05f
                                                         &&std::fabs(m[i].m[14]-m[k].m[14])<=.05f) {
                                                            hide[i]=true;++hidden;break;
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                        handHiddenSlots.store(hidden);
                                        int wlo=controllerHandsWeldFrom,whi=controllerHandsWeldTo;
                                        if(wlo<0)wlo=0;
                                        if(whi>int(n))whi=int(n);
                                        for(uint32_t i=0;i<n;i++) {
                                            if(handOnlyPlan) {
                                                // All influences of selected right-hand vertices
                                                // receive the same rigid delta. No collapse or weld.
                                                if(handOnlyPlan->bones[i])m[i]=CameraMath::MoveSkinMatrix(m[i],d);
                                                continue;
                                            }
                                            // Hidden first, so a hidden slot inside the
                                            // weld or kept range still disappears.
                                            if(i<512&&hide[i]) {
                                                float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                                                m[i]=CameraMath::Matrix{};
                                                for(int j=0;j<3;j++)m[i].m[12+j]=apex[j];
                                                m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                                                continue;
                                            }
                                            if(int(i)>=lo&&int(i)<hi){m[i]=CameraMath::MoveSkinMatrix(m[i],d);continue;}
                                            // 15 WELDS the forearm to the wrist
                                            // rather than collapsing it. A vertex
                                            // weighted across the wrist then gets
                                            // the same transform from both sides,
                                            // so there is nothing to drag and no
                                            // cone can form - which is the one
                                            // thing no collapse point can achieve.
                                            // The forearm stays full size and rides
                                            // the hand rigidly. Everything outside
                                            // both ranges is left animated, as in
                                            // mode 12, so the left arm is untouched.
                                            if(controllerHandsMode==15) {
                                                if(int(i)>=wlo&&int(i)<whi) {
                                                    float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                                                    m[i]=movedDrive;
                                                    m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                                                }
                                                continue;
                                            }
                                            // 12 collapses nothing, so no
                                            // collapse artifact can disguise
                                            // what the placement is doing.
                                            if(controllerHandsMode==12)continue;
                                            float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                                            // Collapse to the GRIP, which is the
                                            // controller's own hand position, NOT to
                                            // target. target is the MUZZLE, and
                                            // ControllerMuzzle pushes it forward from
                                            // the hand by ControllerMuzzleForwardMetres
                                            // (0.25 m, about 10 inches) along the hand's
                                            // third row, so after calibration the drive
                                            // bone's frame origin sits that far ahead of
                                            // the visible hand. Collapsing there hauled
                                            // every vertex shared across the wrist out
                                            // past the fingertips - a spike pointing at
                                            // the fingers, unaffected by the scale
                                            // because this point does not depend on it.
                                            float q[3]{apex[0],apex[1],apex[2]};
                                            // Shrink every discarded vertex TOWARD the
                                            // collapse point: v' = s*v + (1-s)*q, which
                                            // expands to new 3x3 = s*palette3x3 and
                                            // new t = s*p_t + (1-s)*q. It needs only the
                                            // palette's own translation.
                                            // NOT the bone's "own world position" from
                                            // handBind: those bind poses were solved
                                            // against one instant, so every bone's solved
                                            // world transform COINCIDES at that instant.
                                            // They measure a bone's motion since
                                            // calibration - which is what mode 14 used
                                            // them for - and are not world positions. A
                                            // barely-moved bone evaluates to wherever
                                            // Mark stood while calibrating, so pivoting
                                            // on it throws the nub s * that distance.
                                            float pt[3]{m[i].m[12],m[i].m[13],m[i].m[14]};
                                            float sc=controllerHandsCollapseScale;
                                            if(sc>0.f) {
                                                // A zeroed 3x3 leaves a shared vertex no
                                                // usable normal at all; a scaled one
                                                // keeps its direction and only shortens
                                                // it, so the geometry shrinks to a nub
                                                // instead of losing its lighting.
                                                for(int r=0;r<3;r++)for(int c=0;c<3;c++)
                                                    m[i].m[r*4+c]*=sc;
                                            }
                                            else {m[i]=CameraMath::Matrix{};sc=0.f;}
                                            for(int j=0;j<3;j++)
                                                m[i].m[12+j]=sc*pt[j]+(1.f-sc)*q[j];
                                            m[i].m[14]-=controllerHandsCollapseDrop*worldScale;
                                            m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                                        }
                                        if(handOnlyPlan)HandOnlyGeometry::Activate(uintptr_t(data),frameId.load(),handOnlyPlan,m[130].m);
                                    }
                                }
                            }
                        }
                        else if(controllerHandsMode>=8 && controllerHandsMode<12 && handDeltaValid) {
                            int lo=controllerHandsKeepFrom,hi=controllerHandsKeepTo;
                            if(lo<0)lo=0;
                            if(hi>int(n))hi=int(n);
                            for(uint32_t i=0;i<n;i++) {
                                bool keep=controllerHandsMode==8||(int(i)>=lo&&int(i)<hi);
                                if(keep){m[i]=CameraMath::MoveSkinMatrix(m[i],handDelta);continue;}
                                // 11 collapses nothing, so no collapse artifact can
                                // hide what the band actually owns.
                                if(controllerHandsMode==11)continue;
                                // Collapse to the grip, keeping the fourth column
                                // exactly as the engine wrote it. Zeroing it as well
                                // left the shader a zero w, which divides to
                                // infinity - the monstrosity Mark saw in mode 9.
                                float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                                m[i]=CameraMath::Matrix{};
                                for(int j=0;j<3;j++)m[i].m[12+j]=handTarget[j];
                                // The game is Z-up, so this drops them straight down.
                                m[i].m[14]-=controllerHandsCollapseDrop*worldScale;
                                m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                            }
                        }
                        else if(controllerHandsMode==7) {
                            // Collapse to the first kept bone's translation. That
                            // value is meaningless as a position, but it does not
                            // need to be meaningful - everything discarded just has
                            // to land on ONE point so its triangles have no area.
                            int lo=controllerHandsKeepFrom,hi=controllerHandsKeepTo;
                            if(lo<0)lo=0;
                            if(hi>int(n))hi=int(n);
                            if(lo<hi) {
                                const float ax=m[lo].m[12],ay=m[lo].m[13],az=m[lo].m[14];
                                for(uint32_t i=0;i<n;i++) {
                                    if(int(i)>=lo&&int(i)<hi)continue;
                                    float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                                    m[i]=CameraMath::Matrix{};
                                    m[i].m[12]=ax;m[i].m[13]=ay;m[i].m[14]=az;
                                    m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                                }
                            }
                        }
                        else if(controllerHandsMode==6) {
                            // Index bisection. Nothing here depends on a bone's
                            // translation meaning anything, which is why it works
                            // where the proximity modes could not.
                            const float d=controllerHandsRadius*worldScale/100.f;
                            for(uint32_t i=0;i<n;i++) {
                                float dz=0;
                                if(int(i)<controllerHandsSplitA)dz=d;
                                else if(int(i)<controllerHandsSplitB)dz=-d;
                                else continue;
                                CameraMath::Matrix move{};
                                move.m[0]=move.m[5]=move.m[10]=move.m[15]=1;
                                move.m[14]=dz;
                                m[i]=CameraMath::MoveSkinMatrix(m[i],move);
                            }
                        }
                        else if(controllerHandsMode>=4 && first>=0) {
                            // Anchor on the bone that marks the hand, keep whatever
                            // geometry sits near it, collapse everything else to it.
                            const float r=controllerHandsRadius*worldScale/100.f,r2=r*r;
                            const float ax=m[first].m[12],ay=m[first].m[13],az=m[first].m[14];
                            float dx=0,dy=0,dz=0;
                            if(controllerHandsMode==5) {
                                dx=handTarget[0]-ax;dy=handTarget[1]-ay;dz=handTarget[2]-az;
                            }
                            for(uint32_t i=0;i<n;i++) {
                                float ex=m[i].m[12]-ax,ey=m[i].m[13]-ay,ez=m[i].m[14]-az;
                                if(ex*ex+ey*ey+ez*ez<=r2) {
                                    if(controllerHandsMode==5) {
                                        CameraMath::Matrix move{};
                                        move.m[0]=move.m[5]=move.m[10]=move.m[15]=1;
                                        move.m[12]=dx;move.m[13]=dy;move.m[14]=dz;
                                        m[i]=CameraMath::MoveSkinMatrix(m[i],move);
                                    }
                                    continue;
                                }
                                float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                                m[i]=CameraMath::Matrix{};
                                m[i].m[12]=ax+dx;m[i].m[13]=ay+dy;m[i].m[14]=az+dz;
                                m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                            }
                        }
                        else if(controllerHandsMode==3) {
                            // Rigid translation of the whole palette: shape kept,
                            // so any geometry this palette skins visibly shifts.
                            int anchor=first>=0?first:0;
                            CameraMath::Matrix move{};
                            move.m[0]=move.m[5]=move.m[10]=move.m[15]=1;
                            for(int j=0;j<3;j++)move.m[12+j]=handTarget[j]-m[anchor].m[12+j];
                            for(uint32_t i=0;i<n;i++)m[i]=CameraMath::MoveSkinMatrix(m[i],move);
                        }
                        else if(controllerHandsMode>=12 && controllerHandsMode<=15) {
                            // The calibrated modes NEVER fall through to the
                            // branches below. The first-person gate shutting
                            // must leave the palette untouched so the arm
                            // animates normally - falling through to the
                            // pre-calibration collapse (keyed on bone 158, which
                            // skins nothing) erased Jensen entirely, which is the
                            // same failure as 2026-10-12.
                        }
                        else if(first>=0 && controllerHandsMode!=1) {
                            // Pure translation: the animation's own orientation is
                            // kept. Nothing here knows the bone's rotation
                            // convention, and a wrong rotation looks far worse than
                            // an animated one.
                            CameraMath::Matrix move{};
                            move.m[0]=move.m[5]=move.m[10]=move.m[15]=1;
                            for(int j=0;j<3;j++)move.m[12+j]=handTarget[j]-m[first].m[12+j];
                            m[first]=CameraMath::MoveSkinMatrix(m[first],move);
                        }
                        // Collapse everything else. A zeroed 3x3 sends every vertex
                        // of a bone to that bone's translation, so its triangles
                        // have no area. The target is the NEAREST KEPT hand's final
                        // position rather than a point far below the floor: a vertex
                        // weighted partly to the wrist then lands beside the hand
                        // instead of stretching a spike across the level.
                        if(controllerHandsMode<2 && (first>=0 || second>=0))for(uint32_t i=0;i<n;i++) {
                            if(int(i)==first || int(i)==second)continue;
                            const CameraMath::Matrix* to=&m[first>=0?first:second];
                            if(first>=0 && second>=0) {
                                float da=0,db=0;
                                for(int j=0;j<3;j++) {
                                    float a=m[i].m[12+j]-m[first].m[12+j];
                                    float b=m[i].m[12+j]-m[second].m[12+j];
                                    da+=a*a;db+=b*b;
                                }
                                to=db<da?&m[second]:&m[first];
                            }
                            // Keep the fourth column exactly as the engine wrote it;
                            // MoveSkinMatrix preserves the same four slots.
                            float k3=m[i].m[3],k7=m[i].m[7],k11=m[i].m[11],k15=m[i].m[15];
                            float t0=to->m[12],t1=to->m[13],t2=to->m[14];
                            m[i]=CameraMath::Matrix{};
                            m[i].m[12]=t0;m[i].m[13]=t1;m[i].m[14]=t2;
                            m[i].m[3]=k3;m[i].m[7]=k7;m[i].m[11]=k11;m[i].m[15]=k15;
                        }
                    }
                }
            }
        }
        if(!ok)++handSkeletonMiss;
    }
    if(!controllerDrawing || !state)return;
    // Verified native PCDX11MatrixState: poseData is +0x10, count at +0,
    // followed by aligned world-space matrices at +0x10. This is a render
    // allocation, not the simulation's animation/bone buffer.
    auto s=static_cast<unsigned char*>(state);
    if(*reinterpret_cast<uintptr_t*>(s)!=base+0xa97524-0x400000)return;
    auto data=*reinterpret_cast<unsigned char**>(s+0x10);if(!data)return;
    auto n=*reinterpret_cast<uint32_t*>(data);if(!n || n>512 || n!=count)return;
    auto matrices=reinterpret_cast<CameraMath::Matrix*>(data+0x10);
    bool capture=HandWeaponMotionDiagnostic::enabled && HandWeaponMotionDiagnostic::Wanted(1,frameId.load());
    HandWeaponMotionDiagnostic::Sample motion{};
    if(capture){MotionContext(motion,motionDrawPose,1);motion.delta=controllerDelta;motion.count=n;
        for(unsigned i=0;i<n && i<16;i++)motion.before[i]=matrices[i];}
    for(uint32_t i=0;i<n;i++)matrices[i]=CameraMath::MoveSkinMatrix(matrices[i],controllerDelta);
    // Only the controller weapon owns this palette. Tag it after the final transform.
    if(scopeBeamArmed.load(std::memory_order_relaxed))
        scopeBeamTracker.Remember(uintptr_t(motionDrawPose.instance),uintptr_t(data),frameId.load(),matrices[0].m);
    // Placement data for the lens: where this drawn gun puts its eyepiece glass, relative
    // to the muzzle it was drawn from. Reads the palette only; writes nothing to it.
    if(LensStyle()&&scopeLensEyepiece&&scopeLensPlacement&&motionDrawPose.weapon) {
        const uint32_t key=*reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(motionDrawPose.weapon)+0x58);
        if(const auto* e=ScopeLens::FindEyepiece(key); e&&e->bone>=0&&uint32_t(e->bone)<n) {
            float o[3];
            if(ScopeLens::GlassOffset(matrices[e->bone].m,e->glass,motionDrawPose.muzzle.m,o)&&o[0]*o[0]+o[1]*o[1]+o[2]*o[2]<600.f*600) {
                ScopeGlassCapture c{motionDrawPose.instance,key,{o[0],o[1],o[2]},GetTickCount64(),true};
                if(scopeLensLog) {
                    c.parts=n<8?n:8;
                    for(uint32_t i=0;i<c.parts;i++) {
                        float q[3];
                        if(!ScopeLens::GlassOffset(matrices[i].m,e->glass,motionDrawPose.muzzle.m,q))q[0]=q[1]=q[2]=NAN;
                        for(int j=0;j<3;j++)c.each[i][j]=q[j];
                        const float* r=matrices[i].m;c.size[i]=std::sqrt(r[0]*r[0]+r[1]*r[1]+r[2]*r[2]);
                    }
                }
                std::lock_guard<std::mutex> lock(scopeGlassMutex);
                scopeGlass=c;
            }
        }
    }
    if(capture){for(unsigned i=0;i<n && i<16;i++)motion.after[i]=matrices[i];HandWeaponMotionDiagnostic::Push(motion);}
    ++controllerDraws;
}
void __fastcall WeaponDrawHook(void* self,void*,void* matrix,void* args) {
    // Compare identities only. The gun can already be in the middle of being
    // replaced during close. Do not query its old muzzle or suppress other guns.
    bool wheel=false;
    if(wheelHandsPending||menuLivePending||DeviceScreen::session.live){
        std::lock_guard lock(stateMutex);
        wheel=PausedHandsLocked();
        const auto held=DeviceViewLocked()?deviceRender.weaponInstance:
            (weaponPose.owner==current.playerInstance?weaponPose.instance:nullptr);
        if(wheel && held && *reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8)==held){
            if(DiagnosticOptions::hands)++wheelGunHidden;
            if(DeviceTrace::live())++DeviceTrace::hidden;
            return;
        }
    }
    // Readables on the gun hand: the player's held weapon is not drawn while the reader is open.
    if(readerOpen.load(std::memory_order_relaxed) && readerInHand.load(std::memory_order_relaxed) &&
       readerHidesGun.load(std::memory_order_relaxed) && readerLeftHand.load(std::memory_order_relaxed)==leftHanded) {
        auto held=ReadWeaponPose(false);
        if(held.instance && *reinterpret_cast<void**>(static_cast<unsigned char*>(self)+8)==held.instance){++readerGunHidden;return;}
    }
    auto previous=controllerDrawing;auto savedDelta=controllerDelta;controllerDrawing=false;
    auto savedMotionPose=motionDrawPose;
    if(experimentalMotionControls && !wheel) {
        auto drawable=static_cast<unsigned char*>(self);
        auto pose=ReadWeaponPose(true,MuzzleQueryDiagnostic::Draw,*reinterpret_cast<void**>(drawable+8));
        if(pose.active && !pose.nativeCover && *reinterpret_cast<void**>(drawable+8)==pose.instance) {
            CameraMath::Matrix nativeMuzzle;
            NativeWeaponMuzzle(pose.weapon,&nativeMuzzle,0,true);
            if(RigidWeaponMatrix(nativeMuzzle)) {
                controllerDelta=pose.nativeValid?pose.delta:CameraMath::Multiply(CameraMath::InverseRigid(nativeMuzzle),pose.muzzle);
                controllerDrawing=true;
                motionDrawPose=pose;
            }
        }
    }
    originalWeaponDraw(self,matrix,args);
    controllerDrawing=previous;controllerDelta=savedDelta;
    motionDrawPose=savedMotionPose;
}
struct BillboardTint {float x,y,z,w;};
// Native stack: matrix +8, sprite-list +12, sprite-count +16, tint +20.
// Both call sites push count, then list, then matrix (right-to-left).
using Billboards=void(__cdecl*)(void*,void*,uint32_t,BillboardTint,void*,float);
Billboards originalBillboards{};
void __cdecl BillboardsHook(void* matrix,void* items,uint32_t count,BillboardTint tint,void* params,float z) {
    // Only LensFlareAndCoronaID's call site. Keep the native centre/depth
    // calculation (used by its remaining light meshes), but emit no sprites.
    if(reinterpret_cast<uintptr_t>(_ReturnAddress())==base+0x722708-0x400000) {
        removedFlareSprites+=count;count=0;
    }
    originalBillboards(matrix,items,count,tint,params,z);
}
using VideoCreate=void*(__thiscall*)(void*,void*);
VideoCreate originalVideoCreate{};
Update originalVideoDestroy{};
void* __fastcall VideoCreateHook(void* self,void*,void* heap) {
    auto result=originalVideoCreate(self,heap);if(result)screenMode.Add(result);return result;
}
void __fastcall VideoDestroyHook(void* self,void*) {screenMode.Remove(self);originalVideoDestroy(self);}
EffectShader effectShaders;
ShaderSwap shaderSwap; // Luma fix port: hash-keyed native shader swap (sidesteps ReShade)
LumaPasses lumaPasses; // Luma fix port: per-eye injected passes (XeGTAO/SMAA/ModulateLighting)
LumaSettingsCB::Manager lumaSettingsCB; // Luma fix port: LumaSettings cbuffer (b13)
uint64_t instanceCorrections{};
// The tabbed menu is submitted after the world and can use lastWorld even
// when drawing.active is false. Use the UI snapshot prepared by PrimitiveHook.
bool MenuBorderConstants(unsigned char* state,float* rows) {
    __try { return HudIsolationCheck::Shadow(state,4,rows,5)>=5; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void ApplyMenuBorder(unsigned char* state) {
    const bool device=uiSnapshot.deviceTag&&uiSnapshot.hideDeviceBorder;
    if(!uiDrawing || (!device&&(!gameMenuOpen||!hideMenuBorder)) || !uiSnapshot.active ||
       !uiSnapshot.tracking.valid || uiSnapshot.immersiveScoped || scopeLensPass ||
       uiWheel || uiHandTag || uiLensMarkings || uiReaderDraw) return;
    float rows[20];
    if(!MenuBorderConstants(state,rows) || !MenuBorder::Match(rows,5,[state] {
        return MenuBorder::Shaders{
            ShaderHash::ForEngineShader(*reinterpret_cast<uintptr_t*>(state+0x19c)),
            ShaderHash::ForEngineShader(*reinterpret_cast<uintptr_t*>(state+0x198))};
    })) return;
    const auto reasons=CurrentScreenReasons();
    if((device?reasons==1u:MenuBorder::Eligible(hideMenuBorder,reasons)) && menuBorderMask.Apply())
        ++menuBorderDraws[state[0x5ea]?0:1];
}
#if defined(_M_IX86)
void __fastcall InstanceFlushHook(void* self,void*){
    auto state=static_cast<unsigned char*>(self);
    DWORD frame=0,draw=0;
    if(BufferTrace::active.load(std::memory_order_relaxed)){
        frame=DWORD(frameId.load(std::memory_order_relaxed));
        draw=(state[0x5ea]?1u:0u)|(drawing.active?2u:0u)|(handDrawing?4u:0u)|
             (uiDrawing?8u:0u)|(drawing.deviceTag?16u:0u);
    }
    // Sample the existing seven-buffer upload path on every fourth frame.
    const auto token=SlowFrame::live();
    if(SlowFrame::Eyes::active){
        SlowFrame::Eyes::Scope timing(SlowFrame::Eyes::Upload);
        InstanceBuffer::flush(state,frame,draw);
    }else if(SlowFrame::Prep::active){
        SlowFrame::Prep::flush(state,[&]{InstanceBuffer::flush(state,frame,draw);});
    }else if(token&&!(SlowFrame::offered&3)&&!SlowFrame::targeted(token)){
        const unsigned before=SlowFrame::Detail::active?SlowFrame::Detail::dirty(state):0;
        const auto start=SlowFrame::now();
        InstanceBuffer::flush(state,frame,draw);
        const auto elapsed=SlowFrame::now()-start;
        SlowFrame::uploads.add(elapsed);
        if(SlowFrame::Detail::active)SlowFrame::Detail::flushed(before,SlowFrame::Detail::dirty(state),elapsed);
    }else InstanceBuffer::flush(state,frame,draw);
}
void InstallInstanceBuffer(const wchar_t* path){
    auto loop=reinterpret_cast<void*>(VA(0x54f850));
    auto upload=reinterpret_cast<void*>(VA(0x530910));
    if(!InstanceBuffer::supported(loop,upload))return;
    InstanceBuffer::expectedVtable=VA(0xa971e4);
    InstanceBuffer::nativeUpload=reinterpret_cast<InstanceBuffer::Upload>(upload);
    if(MH_CreateHook(loop,reinterpret_cast<void*>(&InstanceFlushHook),
        reinterpret_cast<void**>(&InstanceBuffer::nativeFlush))!=MH_OK)return;
    if(MH_EnableHook(loop)!=MH_OK){MH_RemoveHook(loop);return;}
    SlowFrame::Eyes::coverage.fetch_or(SlowFrame::Eyes::Flush);
    InstanceBuffer::start(path);
}
#endif
#if defined(_M_IX86)
// Reader draws can be submitted after DrawHook, using lastWorld. Match the
// actual render interval, eye pose and opening even across quick close/reopen.
DeviceBoardDepth::Key ReaderDepthKey(const Snapshot& s){
    if(!s.readerTag||s.readerTag!=ReaderSession::depthTag.load()||s.deviceTag||!s.active||!s.tracking.valid||
       s.menuAnchored||s.immersiveScoped||scopeLensPass||!readerOpen||
       !readerInHand||!readerPage||!readerOnly||gameMenuOpen||wheelOpen)return {};
    return {s.readerTag,frameId.load(),s.tracking.id};
}
#endif
void __fastcall RenderStateHook(void* self,void*) {
    SlowFrame::Eyes::Scope eyeState(SlowFrame::Eyes::StateHook);
    if(SlowFrame::Prep::active)SlowFrame::Prep::stateBegin(uintptr_t(_ReturnAddress())-base+0x400000);
    SlowFrame::Detail::State cost(static_cast<unsigned char*>(self));
#if defined(_M_IX86)
    if(DeviceBoardDepth::pendingReaderMask.key.tag)DeviceBoardDepth::pendingReaderMask={};
    if(DevicePass::category!=DevicePass::Board)DeviceBoardDepth::scene.boardEye=0;
    DeviceBoardDepth::renderer.restore();
#endif
    menuBorderMask.Restore(); // also handle multiple submissions within one primitive
    lumaPasses.RestoreDrawOverrides();
    shaderSwap.RestoreDrawOverrides();
    auto state=static_cast<unsigned char*>(self);
    if(DiagnosticOptions::hands){
        // Does a per-draw hook reach inside the actor's draw at all, and is its
        // pixel shader its own? PrimitiveHook never fired in there, which is
        // what makes this worth measuring rather than assuming either way.
        auto boundPS=*reinterpret_cast<uintptr_t*>(state+0x198);
        if(handDrawing) {
            handShaderCalls.fetch_add(1);
            bool known=false;
            for(uint32_t i=0;i<handShaderCount;i++)if(handShaders[i]==boundPS){known=true;break;}
            if(!known && handShaderCount<16)handShaders[handShaderCount++]=boundPS;
        }
        else if(otherShaderCount<512) {
            bool known=false;
            for(uint32_t i=0;i<otherShaderCount;i++)if(otherShaders[i]==boundPS){known=true;break;}
            if(!known)otherShaders[otherShaderCount++]=boundPS;
        }
    }
    float* instance{};CameraMath::Matrix saved;
    auto shader=effectShaders.Identify(*reinterpret_cast<uintptr_t*>(state+0x198));
    auto* const passSample=SlowFrame::World::active;
    const unsigned passEye=passSample?(state[0x5ea]?1u:2u):0u;
    const unsigned passPart=passSample?passSample->before(shader,passEye,
        !drawing.active||uiDrawing||handDrawing||scopeLensPass||uiReaderDraw||uiLensMarkings):0u;
    // Luma port: identify the bound pixel shader in ReShade's hash space so
    // the swap table can report (and later replace) Luma-targeted passes.
    // NoteBound returns the hash (0 if unreadable/not in table) for Phase 2's
    // TrySubstitutePS call below.
    uint32_t lumaHash=0;
    if(shaderSwap.Active())
        lumaHash=shaderSwap.NoteBound(static_cast<uint32_t>(frameId.load()),
                             ShaderSwap::Stage::Pixel,
                             *reinterpret_cast<uintptr_t*>(state+0x198));
    float* skyConstants{};CameraMath::Matrix savedSky;
    // Use the native sky-layer marker, shared by sky materials across levels.
    // Verified in this executable: model draws select +5a5 from depthLayer;
    // immediate sprites clear it at 0x532d86. Cached depth constants alone
    // can still describe the preceding sky draw, so require both live flags.
    if(drawing.active && skyFix && state[0x5a4] && state[0x5a5]) {
        auto sceneCB=*reinterpret_cast<unsigned char**>(state+0x5ac);
        auto worldCB=*reinterpret_cast<unsigned char**>(state+0x5a8);
        auto sceneData=sceneCB?*reinterpret_cast<float**>(sceneCB+8):nullptr;
        if(sceneData && *reinterpret_cast<unsigned*>(sceneCB+12)>22 && sceneData[22*4+1]>.95f &&
            worldCB && *reinterpret_cast<unsigned*>(worldCB+12)>=12) {
            skyConstants=*reinterpret_cast<float**>(worldCB+8);
            if(skyConstants) {
                savedSky=CameraMath::Load(skyConstants);
                auto centre=drawing.world;for(int i=4;i<7;i++)centre.m[i]=-centre.m[i];
                auto overrideP=*reinterpret_cast<float**>(state+0x540);
                auto projection=CameraMath::Load(overrideP?static_cast<void*>(overrideP):state+0x440);
                auto corrected=CameraMath::SkyProjection(CameraMath::Load(skyConstants+16),centre,
                    projection,drawing.tracking,state[0x5ea]?0:1);
                memcpy(skyConstants,corrected.m,64);state[0x5c4]=1;state[0x1c]=1;++skyCorrections;
            }
        }
    }
    if(drawing.active && effectsFix && instanceFix && EffectShader::UsesCentreViewMatrix(shader)) {
        auto cb=*reinterpret_cast<unsigned char**>(state+0x5b8);
        if(cb && *reinterpret_cast<unsigned*>(cb+12)>=4) {
            instance=*reinterpret_cast<float**>(cb+8);
            if(instance) {
                saved=CameraMath::Load(instance);
                auto eye=CameraMath::EyeWorld(drawing.tracking,state[0x5ea]?0:1,drawing.scale);
                auto corrected=CameraMath::Multiply(eye,saved);memcpy(instance,corrected.m,64);
                state[0x5c8]=1;state[0x1c]=1;++instanceCorrections;
            }
        }
    }
    if(SlowFrame::Eyes::active){
        SlowFrame::Eyes::Scope nativeState(SlowFrame::Eyes::NativeState);
        originalRenderState(self);
    }else cost.apply([&]{originalRenderState(self);});
#if defined(_M_IX86)
    if(DeviceTrace::currentProbe)DeviceTrace::currentProbe->bound(state,menuBorderMask.TraceContext());
#endif
    // Hand HUD band: the engine has bound its vertex shader for this draw.
    HandBand::renderer.Apply(*reinterpret_cast<uintptr_t*>(state+0x19c));
    if(effectsCapture && shaderSwap.Active())
        shaderSwap.CaptureDraw(static_cast<uint32_t>(frameId.load()), lumaHash, state[0x5ea]?0:1);
    // Luma port: the engine has just bound its pixel shader. If substitution
    // is enabled (F12 or [Luma] SubstituteShaders=1) and this draw's PS has a
    // Luma replacement, override it now so the imminent draw uses the fix.
    // Runs per-draw on the render thread; TrySubstitutePS is a no-op when
    // disabled or when no replacement exists for this hash.
    if(lumaHash && shaderSwap.SubstitutionEnabled())
        shaderSwap.TrySubstitutePS(lumaHash,
            EffectShader::UsesCentreViewMatrix(shader));
    // Luma port Phase 3: injected passes (XeGTAO/SMAA/ModulateLighting).
    // Evaluate triggers against the bound PS hash; OnDraw is a no-op unless a
    // trigger matches and the pass is enabled. Per-eye is automatic: the hook
    // fires per draw, and the engine renders each eye separately.
    if(lumaPasses.Loaded())
        lumaPasses.OnDraw(static_cast<uint32_t>(frameId.load()), lumaHash,
                          state[0x5ea]?0:1);
    if(effectsCapture)shaderTrace.Record(state,drawing.active);
    if(uiDrawing)ApplyMenuBorder(state);
#if defined(_M_IX86)
    auto boardResult=DeviceBoardDepth::Inactive;
    if(DeviceBoardDepth::scene.key.tag){
        const unsigned eye=state[0x5ea]?0:1;
        auto ctx=menuBorderMask.TraceContext();
        if(DevicePass::category==DevicePass::Hand||DevicePass::category==DevicePass::Body){
            const auto issue=DeviceBoardDepth::renderer.observe(ctx,eye);
            if(DevicePass::category==DevicePass::Hand&&DeviceBoardDepth::scene.key.tag==DeviceScreen::session.shopVisit)
                ShopDraw::frame().depth[eye].capture(ctx,eye,issue);
        }
        else if(uiDeviceBoard&&uiSnapshot.boardDepth&&DevicePass::category==DevicePass::Board&&
                DeviceScreen::session.pointer()==DeviceBoardDepth::scene.key.tag){
            auto& board=DeviceBoardDepth::scene;
            if(board.keep&&!board.boardEye&&!InterfaceRecorder::installClear(ctx))board.keep=false;
            const auto& p=DevicePass::layer;
            boardResult=p.type==2&&p.eye==eye+1?DeviceBoardDepth::renderer.apply(ctx,eye,{p.a,p.b}):
                DeviceBoardDepth::WrongProjection;
        }
    }
    if(uiDrawing&&uiSnapshot.panelDepth&&(DevicePass::category==DevicePass::Panel||DevicePass::category==DevicePass::Notice)&&
       uiSnapshot.deviceTag&&DeviceScreen::session.pointer()==uiSnapshot.deviceTag)
        boardResult=DeviceBoardDepth::renderer.applyPanel(menuBorderMask.TraceContext(),state[0x5ea]?0:1,DeviceBoardDepth::panel);
    else if(uiDrawing&&uiReaderDraw&&uiSnapshot.readerTag){
        const auto& page=DeviceBoardDepth::panel;
        const auto key=ReaderDepthKey(uiSnapshot);
        if(key.tag&&key==page.key){
            auto ctx=menuBorderMask.TraceContext();
            boardResult=DeviceBoardDepth::renderer.applyPanel(ctx,state[0x5ea]?0:1,page);
            if(boardResult==DeviceBoardDepth::Applied&&readerKind==1&&
               DeviceBoardDepth::renderer.needsReaderMask(page)&&InterfaceRecorder::installClear(ctx))
                DeviceBoardDepth::pendingReaderMask=page;
        }
    }
    InterfaceRecorder::label(state[0x5ea]?0:1,shader,
        (uiDrawing?1u:0u)|(uiWheel?2u:0u)|(uiReaderDraw?4u:0u)|(uiHandTag?8u:0u)|
        (scopeLensPass?16u:0u)|(drawing.active?32u:0u)|(uiLensMarkings?64u:0u)|
        (EffectShader::UsesCentreViewMatrix(shader)?128u:0u),boardResult);
    if(DevicePass::current)
        DevicePass::bound(menuBorderMask.TraceContext(),state[0x5ea]?0:1,shader,EffectShader::UsesCentreViewMatrix(shader),boardResult);
    if(cost.bucket)SlowFrame::Detail::prepared(base,uintptr_t(_ReturnAddress()),state,shader);
#endif
    // Upload copied the corrected constants. Restore the engine's centre-view
    // copy so subsequent draws/eyes cannot accumulate the eye transform.
    if(instance){memcpy(instance,saved.m,64);state[0x5c8]=1;state[0x1c]=1;}
    if(skyConstants){memcpy(skyConstants,savedSky.m,64);state[0x5c4]=1;state[0x1c]=1;}
    if(SlowFrame::Prep::active)SlowFrame::Prep::stateEnd();
    if(passPart&&passSample==SlowFrame::World::active)passSample->after(passPart,passEye);
}
void __fastcall UniformsHook(void* self,void*) {
    originalUniforms(self);
    if(!drawing.active)return;
    auto scene=static_cast<unsigned char*>(self);
    auto device=*reinterpret_cast<unsigned char**>(base+0x12ab940-0x400000);
    auto state=*reinterpret_cast<unsigned char**>(device+0x150);
    unsigned eye=state[0x5ea]?0:1;
    auto cb=*reinterpret_cast<unsigned char**>(state+0x5ac);
    auto data=*reinterpret_cast<float**>(cb+8);
    float before[20];memcpy(before,data+15*4,sizeof(before));
    if(effectsFix) {
        auto world=CameraMath::Load(scene+0x40);
        if(eyeViewFix) {
            // Keep V * eyeInverse * P unchanged for geometry, but expose the
            // actual eye view and camera position to all shared shader inputs.
            auto eyeWorld=CameraMath::EyeWorld(drawing.tracking,eye,drawing.scale);
            auto view=CameraMath::Multiply(CameraMath::Load(scene+0x2b0),CameraMath::InverseRigid(eyeWorld));
            memcpy(state+0x480,view.m,64);state[0x545]=1;
            auto eyeWorldAbsolute=CameraMath::Multiply(eyeWorld,world);
            for(int i=0;i<3;i++){data[10*4+i]=eyeWorldAbsolute.m[12+i];data[11*4+i]=eyeWorldAbsolute.m[8+i];}
        }
        auto depth=CameraMath::DepthToWorld(world,drawing.tracking,eye,drawing.scale);
        // SceneBuffer stores the three output components as transposed rows.
        for(int col=0;col<3;col++)for(int row=0;row<4;row++)data[(15+col)*4+row]=depth.m[row*4+col];
        const auto& e=drawing.tracking.eyes[eye];
        float l=std::tan(e.left),r=std::tan(e.right),u=std::tan(e.up),d=std::tan(e.down);
        float view[]={r-l,d-u,l,u,1/(r-l),1/(d-u),0,0};memcpy(data+18*4,view,sizeof(view));
        state[0x5c5]=1;state[0x1c]=1;
    }
    if(drawing.deviceTag&&DeviceTrace::live())
        DeviceTrace::eyeView(eye,unsigned(drawing.tracking.id),drawing.deviceTag,scene,state);
    if(effectsCapture) {
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")) {
            fprintf(f,"depth frame=%llu eye=%u fix=%d eyeView=%d scene=%p\n",frameId.load()+1,eye,effectsFix,eyeViewFix,self);
            fprintf(f,"before");for(float v:before)fprintf(f," %.8g",v);fprintf(f,"\nafter");
            for(int i=0;i<20;i++)fprintf(f," %.8g",data[15*4+i]);fprintf(f,"\n");fclose(f);
        }
    }
}
uintptr_t VA(uintptr_t preferred) { return base+preferred-0x400000; }
void Matrix(FILE* f,const char* name,const void* data) {
    const float* m=static_cast<const float*>(data);
    fprintf(f,"%s",name);
    for(int i=0;i<16;i++)fprintf(f," %.7g",m[i]);
    fputc('\n',f);
}
inline float HeadingDeg(const CameraMath::Matrix& m){const auto h=CameraMath::HorizontalDirection(m,m);return std::atan2(h.m[8],h.m[9])*57.2957795f;}
void LogMenuFacing(uint64_t now,const CameraMath::Matrix& base,const Transport::Tracking& t) { // stateMutex held, UpdateHook
    struct Row{uint64_t tick;unsigned menu;float game,body,view,head,aim;bool aimValid;uint32_t moves,path;POINT cursor;unsigned undone,menuCalls,viewHeld;float x,y,z,gx,gy,gz;};
    static Row last{};static bool haveLast{};static unsigned after{},lines{};
    if(lines>=800)return;
    const auto f=CameraMath::Rotate(t.head.orientation,{0,0,-1});
    Row r{now,screenReasons|(gameMenuOpen?32u:0u)|(wheelOpen?64u:0u),HeadingDeg(current.originalWorld),HeadingDeg(base),HeadingDeg(current.world),
        std::atan2(-f.x,-f.z)*57.2957795f,nativeHeadingSample.yaw*57.2957795f,nativeHeadingSample.valid,
        NativeMenuPointer::sentMoves.load(),NativeMenuPointer::sentPath.load(),{},menuTurnGuard.corrections,menuTurnGuard.menuCalls,menuTurnGuard.viewFrames,base.m[12],base.m[13],base.m[14],current.originalWorld.m[12],current.originalWorld.m[13],current.originalWorld.m[14]};
    if(!GetCursorPos(&r.cursor))r.cursor={-1,-1};
    FILE* file{};
    auto write=[&](const Row& x,const char* what){
        if(lines>=800)return;
        if(!file&&(fopen_s(&file,"DeusExHRVR-menu-facing.log",lines?"a":"w")||!file)){file=nullptr;return;}
        if(!lines)std::fprintf(file,"# MenuFacingLog=0 turns this off. Degrees. menu: bits 1 interaction screen, 2 game menu screen, 4 video, 8 game over, 16 flat scope, 32 in-game menu, 64 wheel. game: the game camera's heading; body: the VR body heading the view is built on; view: the final view; head: the headset's own yaw (tracking space); aim: the game's aiming yaw (valid=0: not read this frame). moves/path: totals since launch of mouse moves the VR menu pointer has sent and their path (1/100 screen width); cursor: the Windows cursor in pixels; undone/menuCalls: totals since launch of MenuTurnGuard yaw corrections and of look-hook calls it saw while the game menu was up; viewHeld: frames drawn from the kept facing; at: the view's base position, gameAt: the game camera's (game units)\n");
        std::fprintf(file,"%llu %s menu=%u game=%.2f body=%.2f view=%.2f head=%.2f aim=%.2f valid=%d moves=%u path=%u cursor=%ld,%ld undone=%u menuCalls=%u viewHeld=%u at=%.1f,%.1f,%.1f gameAt=%.1f,%.1f,%.1f\n",x.tick,what,x.menu,x.game,x.body,x.view,x.head,x.aim,int(x.aimValid),x.moves,x.path,x.cursor.x,x.cursor.y,x.undone,x.menuCalls,x.viewHeld,x.x,x.y,x.z,x.gx,x.gy,x.gz);++lines;
    };
    const bool changed=haveLast&&(r.menu!=last.menu||now-last.tick>200);
    if(changed){write(last,"before");after=12;}
    if(after){write(r,changed?(now-last.tick>200?"resumed":"changed"):"after");--after;}
    if(file)fclose(file);
    last=r;haveLast=true;
}
// Apply the verified snapshot between updates. Never change placement mid-read.
void ApplyPlayerPages(){
    if(readerOpen.load()||!PlayerPages::pending.load().present())return;
    const auto v=PlayerPages::pending.exchange(PlayerPages::Values{});
    if(!v.valid())return;
    using namespace PlayerPages;
    if(BodyView::mode.load()!=v.value(Avatar))BodyView::configure(v.value(Avatar),base);
    readerInHand=v.on(InHand);
    readerHidesGun=v.on(HideGun);
    readerHidesCrosshair=v.on(HideCrosshair);
    readerDeviceCm=v.device;
    readerNewsCm=v.news;
#if defined(_M_IX86)
    SecretaryExperiment::FunctionalRuntime::yellow=v.on(Gold);
    SecretaryExperiment::PickupRuntime::showPickups=v.on(InHand)&&v.on(Secretary);
    SecretaryExperiment::PickupRuntime::showLoot=v.on(Loot);
#endif
    const bool climb=ladderObserver&&v.on(Ladder);
    if(climb!=LadderGrip::gate.enabled.load()){
        LadderGrip::gate.reset();
        LadderGrip::gate.enabled.store(climb);
    }
    std::lock_guard lock(stateMutex);
    standingEyeCm=v.eyeCm;
    if(walkStabilize!=v.on(Stabilize)||walkPathFollow!=v.on(PathFollow)||physicalWalking!=v.on(Walking)||physicalRotation!=v.on(Rotation)||
       headCenteredTurning!=v.on(Pivot)||snapRealign!=v.on(Realign)){
        followBody.pause();
        turnPivot.pause();
    }
    physicalWalking=v.on(Walking);
    walkStabilize=v.on(Stabilize);
    walkPathFollow=v.on(PathFollow);
    independentTracking=v.on(Independent);
    if(!independentTracking)independentCamera.clear(channel?&channel->preview:nullptr);
    if(PhysicalCrouch::enabled.exchange(v.on(Crouch))!=v.on(Crouch)){
        PhysicalCrouch::owned=0;
        PhysicalCrouch::latest.store({});
    }
    physicalRotation=v.on(Rotation);
    headCenteredTurning=v.on(Pivot);
    snapRealign=v.on(Realign);
    const bool align=v.on(ThirdPerson)&&!(cold.load()&bit(ThirdPerson));
    if(alignThirdPerson!=align)roomEntry={};
    alignThirdPerson=align;
}
void __fastcall UpdateHook(void* self,void*) {
    SlowFrame::Loop::nextCamera();
    SlowFrame::Scene::reset();
    SlowFrame::reload();
#if defined(_M_IX86)
    SlowFrame::Scene::Native::ensure(base);
    SlowFrame::Loop::Native::ensure(base);
    SlowFrame::Eyes::Native::ensure(base);
#endif
    SlowFrame::Span cameraTime(SlowFrame::Camera);
    if(cameraTime.token){
        cameraTime.frame=frameId.load();
        cameraTime.seq=++SlowFrame::nextSequence;
    }
#if defined(_M_IX86)
    InstanceBuffer::reload();
#endif
    std::optional<FrameTiming::Row> timingCamera;
    const auto timingStart=FrameTiming::mark();
    ApplyPlayerPages();
    insideUpdate=true;
    SlowFrame::Span originalTime(SlowFrame::Original,cameraTime.frame,cameraTime.seq);
    originalUpdate(self);
    originalTime.end();
    insideUpdate=false;
    const auto timingOriginal=timingStart?FrameTiming::clockTicks():0;
    // Refresh the UI here, outside the camera lock and native movie callbacks.
    TerminalKeyboard::UpdateCursorOnGameThread();
    WaterEffects::sample();
    if((movementDirection!=DirectionConfig::Source::Mouse || movementResponse.load()) && (!walkAction.load() || !strafeAction.load())) {
        using FindAction=void*(__cdecl*)(const char*);
        auto find=reinterpret_cast<FindAction>(base+0x4ae340-0x400000);
        walkAction=find("locomotionwalk");strafeAction=find("locomotionstrafe");
    }
    {
        SlowFrame::Span cameraLock(SlowFrame::CameraLock,cameraTime.frame,cameraTime.seq);
        std::lock_guard lock(stateMutex);
        cameraLock.end();
        const auto timingLocked=timingStart?FrameTiming::clockTicks():0;
        current.slowSequence=0;
        bool calibrationUpdated=false;
        if(recenterRequested || !requested || screenReasons || gameMenuOpen)calibration.Cancel();
        const bool fromPlayer=!interactionScreen && !dialogueCamera && !recenterRequested &&
            !gameMenuOpen && !wheelOpen && PausedPlayerLocked();
        current.active=false;
        current.nativeHeading=false;
        current.heightOffset=0;
        current.bodyHeightOffset=0;
        current.leveled=false;
        current.inputIndex=~0u;
        BeginCameraPosesLocked();
        auto manager=static_cast<unsigned char*>(self);
        auto active=*reinterpret_cast<unsigned char**>(manager+0x30);
        const bool nativeScope=ScreenMode::Scope(base,manager);
        static PhysicalCrouch::Camera crouchCamera;
        const bool crouchEnabled=PhysicalCrouch::enabled.load();
        if(!crouchEnabled&&crouchCamera.actor)crouchCamera.publish(0,true,0,uint32_t(GetTickCount64()));
        Transport::Tracking scopeTracking{};
        const auto now=GetTickCount64();
        if(twoHandedWeapons||sprintDirectionReady) {
            static const bool sprintLayout=
                !memcmp(reinterpret_cast<void*>(base+0x788070-0x400000),"\x56\x8b\x74\x24\x08\x85\xf6",7)&&
                !memcmp(reinterpret_cast<void*>(base+0x7804e0-0x400000),"\x8b\x49\x44\x85\xc9",5)&&
                !memcmp(reinterpret_cast<void*>(base+0x7af3e0-0x400000),"\x8b\x8f\xb0\x00\x00\x00\x53\x03\xce",9)&&
                !memcmp(reinterpret_cast<void*>(base+0x6544a0-0x400000),"\x8b\x54\x24\x04\x0f\xbe\x42\x05",8);
            const auto entity=active==manager+0x6f0?*reinterpret_cast<uintptr_t*>(active+0xaa0):0;
            const auto sprint=sprintLayout?NativeSprint::Read(entity,ReadSprintMemory):NativeSprint::Status{};
            const bool blocked=!sprint.known||sprint.active;
            nativeSprintActive=sprint.known&&sprint.active;nativeSprintActiveTick=now;
            const bool was=nativeSprintBlocked.exchange(blocked);
            nativeSprintTick=now;
            if(blocked){
                if(!was||leftOnWeapon.load())CancelTwoHandForSprint();
                leftNearWeaponTick=0;leftSteerTick=0;
            }
        }
        bool scopeWeapon=false;
        unsigned char* equippedNow=nullptr;
        if(active==manager+0x6f0) {
            auto entity=*reinterpret_cast<void**>(active+0xaa0);
            using Equipped=unsigned char*(__cdecl*)(void*);
            auto holder=entity?reinterpret_cast<Equipped>(base+0x66af40-0x400000)(entity):nullptr;
            auto weapon=holder?*reinterpret_cast<unsigned char**>(holder+0x14):nullptr;
            equippedNow=weapon;
            auto data=weapon?*reinterpret_cast<unsigned char**>(weapon+0x7c):nullptr;
            scopeWeapon=data && data[0x425]!=0;
        }
        const auto scopeReuseBefore=trackingReader.reused;
        bool scopeRead=trackingReader.Read(channel,scopeTracking,now);
        // Left-handed mode: the gun is in the left hand, so the scope comes up with the left
        // controller. The gesture (ImmersiveScope::Gesture) reads rightController; give it
        // the left one in this local copy only. Its limits are symmetric left/right.
        if(scopeRead&&leftHanded)std::swap(scopeTracking.leftController,scopeTracking.rightController);
        const bool scopeEligible=immersiveScope && motionControls && experimentalMotionControls && requested &&
            scopeWeapon && !(screenReasons&~16u) && !gameMenuOpen;
        const bool scopeTracked=scopeRead && scopeTracking.valid && scopeTracking.rightController.valid &&
            now>=scopeTracking.tick && now-scopeTracking.tick<250;
        const bool calibrating=scopeTracking.controllerButtons==3 || calibration.Busy();
        if(calibrating)scopePulseUntil=0;
        const bool wasEngaged=scopeGesture.Engaged();
        const bool barrelKnown=scopeGestureBarrel&&gestureBarrelTick&&now>=gestureBarrelTick&&now-gestureBarrelTick<250;
        const CameraMath::Vector* barrel=barrelKnown?&gestureBarrel:nullptr;
        // The gesture runs only on tracked frames; through a held dropout it keeps its state.
        const bool gestureNear=scopeTracked&&scopeGesture.Update(scopeTracking,scopeEligible&&!calibrating,now,barrel);
        {
            const auto before=scopeFrame;
            scopeFrame=scopeControl.Update({scopeEligible,scopeTracked,nativeScope,scopeWeapon,LensStyle(),calibrating,gestureNear,now,scopeToggleAfter});
            if(ScopeLaserBeam::Scoped(scopeFrame.mode)&&before.mode!=scopeFrame.mode){
                wchar_t path[MAX_PATH]{};
                const auto length=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,path,nullptr);
                if(length&&length<MAX_PATH)
                    scopeLensHideLaserBeam=GetPrivateProfileIntW(L"VR",L"ScopeLensHideLaserBeam",1,path)==1;
            }
            if(!scopeTracked&&!scopeFrame.held)scopeGesture.Reset();
            if(scopeLensLog&&(before.held!=scopeFrame.held||before.mode!=scopeFrame.mode)) {
                static unsigned lines{};
                if(lines<200) {
                    FILE* f{};
                    if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"scope state %s -> %s held=%d untracked=%llums grace=%u\n",ScopeState::Name(before.mode),
                        ScopeState::Name(scopeFrame.mode),int(scopeFrame.held),scopeFrame.untracked,scopeControl.graceMs);fclose(f);++lines;}
                }
            }
        }
        const bool scopeAllowed=scopeFrame.allowed;
        const bool nearEye=scopeFrame.nearEye;
        if(scopeGestureLog && scopeRead && scopeTracking.valid && scopeTracking.rightController.valid) {
            static unsigned lines{};static uint64_t last{};
            const auto m=ImmersiveScope::Measured(scopeTracking,wasEngaged,barrel);
            const auto own=ImmersiveScope::Measured(scopeTracking,wasEngaged);
            if(lines<600 && m.distance<.6f && now>=last+200) {
                FILE* f{};
                if(!LogState::open(10,&f,"DeusExHRVR-scope-gesture.log",lines?"a":"w")&&f) {
                    if(!lines)fprintf(f,"# head space, metres: x right, y up, z back (in front is negative). Limits to enter: distance<0.28, z<0.08, |x|<0.22, |y|<0.25, forwardZ<-0.65 (pointing within about 49 deg of where the head looks). missed bits: 1 distance 2 notInFront 4 side 8 height 16 pointing 32 nan. barrel=1: pointing is the gun barrel's (ScopeGestureBarrel), controllerDeg the controller's own\n");
                    const float pointingDeg=std::acos(std::clamp(-m.f.z,-1.f,1.f))*57.29578f;
                    const float controllerDeg=std::acos(std::clamp(-own.f.z,-1.f,1.f))*57.29578f;
                    fprintf(f,"%llu distance=%.3f x=%.3f y=%.3f z=%.3f forwardZ=%.3f pointingDeg=%.1f barrel=%d controllerDeg=%.1f missed=%u engaged=%d nearEye=%d"
                        " allowed=%d immersive=%d motion=%d weaponMotion=%d fullVR=%d scopedWeapon=%d screens=%u menu=%d calibrating=%d nativeScope=%d leftHanded=%d\n",
                        now,m.distance,m.d.x,m.d.y,m.d.z,m.f.z,pointingDeg,int(barrel!=nullptr),controllerDeg,m.missed,int(wasEngaged),int(nearEye),
                        int(scopeAllowed),int(immersiveScope.load()),int(motionControls),int(experimentalMotionControls),int(requested),
                        int(scopeWeapon),screenReasons,int(gameMenuOpen.load()),int(calibrating),int(nativeScope),int(leftHanded));
                    LogState::close(10,f,lines+1>=600);++lines;last=now;
                }
            }
        }
        // Everything below reads the one result (scopeFrame).
        if(scopeFrame.pulse){scopePulseUntil=now+120;scopeToggleAfter=now+650;}
        if(!scopeWeapon)scopePulseUntil=0;
        autoScopeOwned=scopeControl.Owned();
        scopeBeamArmed.store(scopeLensHideLaserBeam&&ScopeLaserBeam::Scoped(scopeFrame.mode));
        immersiveScopeActive=scopeFrame.mode==ScopeState::FullView;
        handsAsideForScope.store(controllerHands && immersiveScopeActive);
        scopeScreen=scopeFrame.mode==ScopeState::Screen;
        // Supported build: PlayerCamera embeds CameraMode_Hacking at +0x430.
        // Its enter/leave methods (0x6a1c50 / 0x6a1dc0) set/clear +0x104.
        // Check the exact class before reading its active flag.
        auto hacking=manager+0x6f0+0x430;
        bool screen=*reinterpret_cast<uintptr_t*>(hacking)==base+0xaa774c-0x400000 && hacking[0x104]!=0;
        // THE GAME'S OWN ANSWER to "where is the camera". PlayerCamera keeps the
        // current mode in its blend stack at +0x770 (RTTI:
        // CameraOperation_MultiBlend<CameraOperation_CrossBlend>): a 16-bit index
        // at +0x774, then 19 entries of 0x24 bytes from +0x778, each holding its
        // CameraMode pointer at +0x08. Read at 0x6AA9F0, which fetches that exact
        // pointer to compare against a requested mode.
        {
            auto pc=manager+0x6f0;
            int found=-1;
            uint32_t idx=*reinterpret_cast<const uint16_t*>(pc+0x774);
            const unsigned char* modeObj=nullptr;
            if(idx<19) {
                modeObj=*reinterpret_cast<const unsigned char* const*>(pc+0x778+0x24*idx+8);
                // A mode is named only when the POINTER and the VTABLE agree.
                // Two independent values from the same analysis; one alone could
                // be a coincidence, both cannot.
                if(modeObj)for(int i=0;i<9;i++) {
                    if(modeObj!=pc+cameraModes[i].offset)continue;
                    if(*reinterpret_cast<const uintptr_t*>(modeObj)!=
                       base+cameraModes[i].vtable-0x400000)break;
                    found=i;break;
                }
            }
            cameraModeIndex.store(found);
            if(found!=cameraModeLast) {
                SaveNotices::mode(found,frameId.load());
                if(LadderGrip::gate.enabled.load())LadderGrip::gate.reset();
                if((found==2||cameraModeLast==2)&&LadderTrace::log.active.load())
                    LadderTrace::log.camera(GetTickCount64(),frameId.load(),found==2);
                if(found==2&&surfaceLogRequested)surfaceLadderTick.store(GetTickCount64());
                cameraModeLast=found;
                FILE* f{};
                if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                    if(found>=0)
                        fprintf(f,"cameraMode=%s index=%d suspendHands=%d frame=%llu\n",
                            cameraModes[found].name,found,
                            int((controllerHandsSuspendModes>>found)&1u),frameId.load());
                    else fprintf(f,"cameraMode=unknown frame=%llu\n",frameId.load());
                    fclose(f);
                }
            }
            // Never silent: if the layout is wrong this says so, a bounded number
            // of times, with the numbers needed to find out why.
            if(found<0 && cameraModeUnknownLogged<8) {
                ++cameraModeUnknownLogged;
                FILE* f{};
                if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                    fprintf(f,"cameraModeUnknown idx=%u mode=%p pcHacking=%d frame=%llu\n",
                        idx,static_cast<const void*>(modeObj),int(screen),frameId.load());
                    fclose(f);
                }
            }
            handsSuspendedByMode.store(found>=0 && ((controllerHandsSuspendModes>>found)&1u)!=0);
            // WHICH CAMERA, not just which mode. The Icarus landing left the
            // mode at Combat and still moved the camera off the body for ~10 s
            // (frames 12778-13419 of the 2026-10-13 evening session), because it
            // renders from a different camera OBJECT. If that object is not the
            // player's camera, the view is not at his eyes - no threshold
            // involved. A null active camera changes nothing.
            activeCameraIsPlayer.store(!active || active==pc);
            if(active!=activeCameraLast) {
                activeCameraLast=active;
                const char* name="unknown";
                for(int i=0;i<9;i++)
                    if(active==manager+cameraSlots[i].offset){name=cameraSlots[i].name;break;}
                FILE* f{};
                if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                    fprintf(f,"activeCamera=%s offset=%d vtable=%08x frame=%llu\n",
                        name,active?int(active-manager):-1,
                        active?unsigned(*reinterpret_cast<uintptr_t*>(active)-base+0x400000):0u,
                        frameId.load());
                    fclose(f);
                }
            }
        }
        const bool enteringDevice=screen&&!interactionScreen;
        if(screen!=interactionScreen) {
            interactionScreen=screen;
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                fprintf(f,"interactionScreen=%d requested=%d frame=%llu\n",screen,requested,frameId.load());fclose(f);
            }
        }
        const bool dialogue=conversationCamera.load()!=nullptr;
        if(dialogue!=dialogueCamera) {
            dialogueCamera=dialogue;
            GamepadBridge::NoteDialogue(dialogue);
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                fprintf(f,"dialogueCamera=%d frame=%llu\n",dialogue,frameId.load());fclose(f);
            }
        }
        Transport::Tracking t{};
        RefreshScreenMode();
        if(!screen||!requested||recenterRequested||!referenceValid||gameMenuOpen||readerOpen||wheelOpen){
            tradeOrigin=nullptr;tradeAttempted=false;
        }else if(enteringDevice){
            tradeOrigin=holdingPlayerBase&&current.playerInstance?conversationCamera.load():nullptr;
            tradeAttempted=false;
        }
        const bool trade=screen&&tradeOrigin&&tradeOrigin==conversationCamera.load()&&!tradeAttempted&&
            !DeviceScreen::session.live&&screenReasons==1u&&cameraModeIndex.load()==5&&DeviceScreen::session.shopOnly();
        if(ShopLog::live()&&screen&&!trade&&!tradeAttempted&&!DeviceScreen::session.live){
            static thread_local ShopLog::Change change;
            const auto serial=DeviceScreen::session.serial.load();
            const unsigned why=!tradeOrigin?1:tradeOrigin!=conversationCamera.load()?2:screenReasons!=1u?3:
                cameraModeIndex.load()!=5?4:5;
            if(change.take(serial,why,screenReasons))
                ShopLog::event("waiting-for-entry",serial,unsigned(frameId.load()),why,screenReasons);
        }
        if(trade)tradeAttempted=true;
        if(trade||(enteringDevice&&fromPlayer&&!dialogue)||DeviceScreen::session.live){
            const auto player=active==manager+0x6f0?*reinterpret_cast<void**>(active+0xaa0):nullptr;
            if(trade&&!player)ShopLog::event("no-player",DeviceScreen::session.serial.load(),unsigned(frameId.load()));
            if(!screen||!player||screenReasons!=1u)EndDeviceViewLocked(!screen?"interaction-ended":
                !player?"no-player":"other-screen");
            else{
                // Resolve the current held instance from this update only. No
                // old gun pose or muzzle query is valid through a device visit.
                void* held=nullptr;
                if(PausedHandModels()&&equippedNow&&*reinterpret_cast<uintptr_t*>(equippedNow)==VA(0xab1944)){
                    const auto handle=*reinterpret_cast<uint32_t*>(equippedNow+0x6c);
                    if(handle!=0x7fffffffu)
                        held=reinterpret_cast<void*(__cdecl*)(uint32_t)>(VA(0x6082a0))(handle);
                }
                UpdateDeviceViewLocked(enteringDevice||trade,fromPlayer,dialogue,self,player,
                    CameraMath::Load(originalWorld(self)),held);
            }
        }
        const auto reusedBefore=trackingReader.reused;
        bool acceptPreview=false;
        if(requested && !screenReasons && active &&
           FrameTiming::cameraRead(timingCamera,trackingReader,channel,t,frameId,current.timingSequence,
               timingStart,timingOriginal,timingLocked,scopeTracking.id,
               trackingReader.reused!=scopeReuseBefore,
               unsigned(bool(wheelOpen))|(unsigned(bool(gameMenuOpen))<<1)|(unsigned(bool(dialogue))<<2))) {
            if(independentTracking&&channel){
                acceptPreview=active==manager+0x6f0&&cameraModeIndex.load()==0&&
                    referenceValid&&!recenterRequested&&!wheelOpen&&!gameMenuOpen&&!dialogue&&!DeviceScreen::session.live&&
                    !calibrating&&!nativeScope&&scopeFrame.mode==ScopeState::None&&!coverCamera.held&&!coverCamera.restore&&
                    !holdingPlayerBase&&!readerOpen.load();
                const auto pick=acceptPreview?independentCamera.choose(channel->preview,channel->generation,t,
                    GetTickCount64(),trackingReader.reused==reusedBefore):IndependentTracking::Pick::Normal;
                if(timingCamera){
                    auto& v=timingCamera->value;
                    v[3]=t.id;v[4]=t.displayTime;v[5]=FrameTiming::clockTicks();
                    v[14]|=2048u|(unsigned(pick)<<9);
                }
            }
            const float previousScale=liveWorldScale.Active();
            const float worldScale=liveWorldScale.BeginCamera();
            current.scale=worldScale;
            if(previousScale!=worldScale){
                calibration.Cancel();handCalibrateArmed.store(0);handArmGestureSince=0;
                FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){
                    fprintf(f,"WorldScale applied previous=%g active=%g frame=%llu\n",previousScale,worldScale,frameId.load());fclose(f);
                }
            }
            if(previousScale!=worldScale || !referenceValid || recenterRequested){dialogueState.Reset(dialogue);holdingPlayerBase=false;}
            if(active!=manager+0x6f0){dialogueState.Reset(dialogue);holdingPlayerBase=false;}
            const int roomReset=recenterRequested?2:!referenceValid?1:0;
            int roomRide=-1;
            bool resumedShop=false,alignedEntry=false;
            const auto conversation=uintptr_t(conversationCamera.load());
            if(roomReset||previousScale!=worldScale||active!=manager+0x6f0){
                shopView={};roomEntry={};
            }
            if(!referenceValid || recenterRequested){
                reference=recenterPose=LevelReference(t.head);turnPivot.reset(reference);followBody.pause();
                referenceValid=true;recenterRequested=false;referenceTick=now;
            }
            PhysicalFollow::Feedback feedback{};
            if(followBody.applied&&active==manager+0x6f0&&followBody.manager==uintptr_t(manager)&&
               followBody.actor==*reinterpret_cast<uintptr_t*>(active+0xaa0))
                feedback.turned=followBody.settle(reference,turnPivot);
            uintptr_t turnActor{};
            const auto priorView=current.world;
            // Interaction cameras implement the same virtual getters as the
            // player camera; use that interface instead of its private layout.
            current.originalWorld=CameraMath::Load(originalWorld(self));
            // Keep native aiming/input intact. Level only the VR rendering
            // base, then add the headset's complete orientation and position.
            auto renderBase=RenderBase(current.originalWorld);
            if(nativeLookHeading && yawOnlyCamera && motionControls && t.rightController.valid &&
               !gameMenuOpen && !wheelOpen && !dialogue && !immersiveScopeActive &&
               active==manager+0x6f0) {
                auto instance=*reinterpret_cast<void**>(active+0xaa0);
                const auto engineFrame=*reinterpret_cast<const uint32_t*>(base+0x1c7bfc8-0x400000);
                float keptYaw{};
                if(menuTurnGuardOn && menuTurnGuard.Holding(instance,now,menuTurnGuardMs,keptYaw) &&
                   NativeCombatCamera(instance,reinterpret_cast<uintptr_t>(manager))) {
                    // Just after the game menu: draw from the kept facing, not the game's turned camera.
                    renderBase=NativeHeading::Base(keptYaw,renderBase);current.nativeHeading=true;++menuTurnGuard.viewFrames;
                } else if(NativeCombatCamera(instance,reinterpret_cast<uintptr_t>(manager)) &&
                   nativeHeadingSample.Matches(reinterpret_cast<uintptr_t>(manager),
                       reinterpret_cast<uintptr_t>(instance),engineFrame)) {
                    auto clean=NativeHeading::Base(nativeHeadingSample.yaw,renderBase);
                    const float delta=std::abs(CameraMath::HeadingDelta(renderBase,clean))*57.2957795f;
                    bool reject=false;
                    if(nativeHeadingMaxDeg>0.f) {
                        if(!std::isfinite(delta))reject=true;
                        else if(nativeHeadingLatched) {
                            // Hold out through the camera's return sweep.
                            if(delta<=nativeHeadingCalmDeg) {
                                if(!nativeHeadingCalmSince)nativeHeadingCalmSince=now;
                                if(now-nativeHeadingCalmSince>=nativeHeadingCalmMs) {
                                    nativeHeadingLatched=false;nativeHeadingCalmSince=0;
                                }
                            } else nativeHeadingCalmSince=0;
                            reject=nativeHeadingLatched;
                        } else if(delta>nativeHeadingMaxDeg) {
                            nativeHeadingLatched=true;nativeHeadingCalmSince=0;reject=true;
                        }
                    }
                    if(reject) {
                        // The camera is somewhere the aim does not explain: leave
                        // it alone. NativeCameraPosition keys off
                        // current.nativeHeading, so it stands down with us.
                        if(DiagnosticOptions::runtime && std::isfinite(delta))
                            nativeHeadingRejectedPeak=std::max(nativeHeadingRejectedPeak,delta);
                        if(DiagnosticOptions::runtime)++nativeHeadingRejected;
                    } else {
                        if(DiagnosticOptions::runtime)nativeHeadingPeakDelta=std::max(nativeHeadingPeakDelta,delta);
                        renderBase=clean;current.nativeHeading=true;if(DiagnosticOptions::runtime)++nativeHeadingUsed;
                        if((headCenteredTurning||physicalRotation||physicalWalking||snapRealign||bodyDirectionArrow)&&levelRecenter&&instance&&cameraModeIndex.load()==0&&
                           !nativeScope&&!coverCamera.held&&!coverCamera.restore){
                            // Some scripted cameras keep Combat mode while moving off the player.
                            auto* playerPos=reinterpret_cast<const float*>(uintptr_t(instance)+0x20);
                            auto check=clean;
                            if(CameraPosition::UseBodyXY(check,playerPos[0],playerPos[1]))turnActor=uintptr_t(instance);
                        }
                    }
                } else if(DiagnosticOptions::runtime)++nativeHeadingFallback;
                if(DiagnosticOptions::runtime && now-nativeHeadingLogTick>=2000) {
                    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                        fprintf(f,"nativeLookHeading used=%llu fallback=%llu active=%d engineFrame=%u sampleFrame=%u maxRemovedDeg=%g rejected=%llu maxRejectedDeg=%g limitDeg=%g latched=%d\n",
                            nativeHeadingUsed,nativeHeadingFallback,int(current.nativeHeading),engineFrame,
                            nativeHeadingSample.engineFrame,nativeHeadingPeakDelta,
                            nativeHeadingRejected,nativeHeadingRejectedPeak,nativeHeadingMaxDeg,
                            int(nativeHeadingLatched));fclose(f);
                    }
                    nativeHeadingLogTick=now;nativeHeadingPeakDelta=0;nativeHeadingRejectedPeak=0;
                }
            }
            // Do not feed an intentional input heading through animation filters.
            // Drop old history when changing source, including returning from cover.
            if(current.nativeHeading!=nativeHeadingWasUsed)yawSwing.Reset();
            nativeHeadingWasUsed=current.nativeHeading;
            // Other camera modes skip the filter; its jump/gap checks reset it when gameplay resumes.
            if(active==manager+0x6f0) {
                double ms=PreciseMs();
                // Sprinting = LB reaching the game. README line 92: "Left grip |
                // LB / sprint". Mark's layout sends it from the left stick click
                // (LeftStickClick=LB), but reading the PAD bit rather than the
                // physical click means any binding works and nothing breaks
                // silently if he moves it.
                if(controllerHands)
                    handPoseSprinting.store(t.gamepad.valid &&
                        (uint32_t(t.gamepad.buttons)&controllerHandsSprintMask)!=0);
                // Publish the body origin for the grip test on the render thread.
                if(auto pb=*reinterpret_cast<const unsigned char* const*>(active+0xaa0)) {
                    float bx=*reinterpret_cast<const float*>(pb+0x20);
                    float by=*reinterpret_cast<const float*>(pb+0x24);
                    float bz=*reinterpret_cast<const float*>(pb+0x28);
                    bool ok=std::isfinite(bx)&&std::isfinite(by)&&std::isfinite(bz);
                    if(ok) {
                        handBodyOrigin[0].store(bx);
                        handBodyOrigin[1].store(by);
                        handBodyOrigin[2].store(bz);
                    }
                    handBodyOriginValid.store(ok);
                }
                else handBodyOriginValid.store(false);
                if(stanceHold.enabled) {
                    // Player entity origin: three floats at +0x20 (measured on the supported
                    // build; the camera's X/Y match it exactly, its Z sits an eye height below).
                    auto entity=*reinterpret_cast<const unsigned char* const*>(active+0xaa0);
                    float entZ=entity?*reinterpret_cast<const float*>(entity+0x28):0.f;
                    float eye=entity?renderBase.m[14]-entZ:0.f;
                    if(entity && std::isfinite(eye) && eye>1.f && eye<900.f)
                        renderBase.m[14]=entZ+stanceHold.Apply(eye,ms);
                    else stanceHold.Reset(); // no player (menus, cutscenes): leave the camera alone
                }
                if(swayHold.windowMs>0 || nativeCameraPosition) {
                    auto entity=*reinterpret_cast<const unsigned char* const*>(active+0xaa0);
                    float entX=entity?*reinterpret_cast<const float*>(entity+0x20):0.f;
                    float entY=entity?*reinterpret_cast<const float*>(entity+0x24):0.f;
                    bool anchored=false;
                    if(nativeCameraPosition && current.nativeHeading && entity) {
                        const float distance=DiagnosticOptions::runtime?std::hypot(renderBase.m[12]-entX,renderBase.m[13]-entY):0.f;
                        anchored=CameraPosition::UseBodyXY(renderBase,entX,entY);
                        if(DiagnosticOptions::runtime){
                        if(anchored) {
                            ++nativePositionUsed;
                            nativePositionPeak=std::max(nativePositionPeak,distance);
                            const bool sprint=t.gamepad.valid && (uint32_t(t.gamepad.buttons)&controllerHandsSprintMask)!=0;
                            if(sprint)nativePositionSprintPeak=std::max(nativePositionSprintPeak,distance);
                        } else ++nativePositionFallback;
                        }
                    }
                    if(anchored)swayHold.Reset();
                    else if(swayHold.windowMs>0 && entity && std::isfinite(entX) && std::isfinite(entY))
                        swayHold.Apply(renderBase.m[12],renderBase.m[13],entX,entY,ms);
                    else swayHold.Reset();
                    if(DiagnosticOptions::runtime && nativeCameraPosition && now-nativePositionLogTick>=2000) {
                        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                            fprintf(f,"nativeCameraPosition used=%llu rejected=%llu active=%d maxOffsetIn=%g sprintMaxOffsetIn=%g\n",
                                nativePositionUsed,nativePositionFallback,int(anchored),
                                nativePositionPeak*39.37f/worldScale,nativePositionSprintPeak*39.37f/worldScale);
                            fclose(f);
                        }
                        nativePositionLogTick=now;nativePositionPeak=nativePositionSprintPeak=0;
                    }
                }
                if(controllerHands) {
                    // Interact held, from the pad state the companion already
                    // sends. Reading it changes nothing - the button reaches the
                    // game exactly as before.
                    handPoseInteract.store((t.gamepad.valid &&
                        (uint32_t(t.gamepad.buttons)&controllerHandsPoseMask))!=0);
                }
                if(controllerHands) {
                    // First person only. In normal gameplay the camera's X/Y
                    // match the entity origin to 0.2 units (2026-09-17 trace);
                    // in cover the 2026-09-21 trace caught it 1.5 m away.
                    auto pe=*reinterpret_cast<const unsigned char* const*>(active+0xaa0);
                    bool allow=false;
                    if(pe) {
                        float ex=*reinterpret_cast<const float*>(pe+0x20);
                        float ey=*reinterpret_cast<const float*>(pe+0x24);
                        if(std::isfinite(ex)&&std::isfinite(ey)) {
                            float dx=renderBase.m[12]-ex,dy=renderBase.m[13]-ey;
                            float lim=controllerHandsMaxOffsetIn*worldScale/39.37f;
                            allow=dx*dx+dy*dy<=lim*lim;
                        }
                    }
                    // A BACKSTOP, not the old gate. `far` is true only on
                    // positive evidence: a live entity pointer, finite
                    // coordinates, and a distance past the limit. A null pointer
                    // or a bad number leaves it false and the hands running -
                    // the opposite of the 2026-10-13 gate, which defaulted to
                    // OFF and disabled the feature whenever the pointer was
                    // missing. ControllerHandsMaxOffsetIn=0 turns it back into a
                    // log and nothing else.
                    // NOT `far`: windef.h defines that away as a legacy
                    // segment keyword, so `bool far=x` compiles to `bool =x`.
                    bool awayFromBody=false;
                    if(pe && controllerHandsMaxOffsetIn>0.f) {
                        float ex=*reinterpret_cast<const float*>(pe+0x20);
                        float ey=*reinterpret_cast<const float*>(pe+0x24);
                        if(std::isfinite(ex)&&std::isfinite(ey)) {
                            float dx=renderBase.m[12]-ex,dy=renderBase.m[13]-ey;
                            float lim=controllerHandsMaxOffsetIn*worldScale/39.37f;
                            awayFromBody=dx*dx+dy*dy>lim*lim;
                        }
                    }
                    handsFarFromBody.store(awayFromBody);
                    if(awayFromBody!=handsFarLast) {
                        handsFarLast=awayFromBody;
                        // Never silent, and it says what the OTHER two
                        // instruments thought at the same moment - which is the
                        // whole question for the Icarus landing.
                        int md=cameraModeIndex.load();
                        FILE* f{};
                        if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                            fprintf(f,"handsDistance=%d mode=%s activeCameraIsPlayer=%d frame=%llu\n",
                                int(awayFromBody),(md>=0?cameraModes[md].name:"unknown"),
                                int(activeCameraIsPlayer.load()),frameId.load());
                            fclose(f);
                        }
                    }
                    handDriveAllowed.store(allow);
                    if(allow!=handDriveAllowedLast) {
                        handDriveAllowedLast=allow;
                        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                            fprintf(f,"handsFirstPerson=%d frame=%llu\n",int(allow),frameId.load());fclose(f);
                        }
                    }
                }
                if(!current.nativeHeading && yawOnlyCamera && (yawSwing.a.enabled||yawSwing.b.enabled)) {
                    // renderBase is pure heading here: rebuild it from the filtered yaw.
                    double yaw=std::atan2(renderBase.m[9],renderBase.m[8])*180/3.14159265358979;
                    double f=yawSwing.Apply(yaw,ms)*3.14159265358979/180;
                    float x=float(std::cos(f)),y=float(std::sin(f));
                    renderBase.m[0]=y;renderBase.m[1]=-x;renderBase.m[2]=0;
                    renderBase.m[8]=x;renderBase.m[9]=y;renderBase.m[10]=0;
                }
                {
                    auto coverInstance=*reinterpret_cast<void**>(active+0xaa0);
                    auto& cc=coverCamera;
                    const bool gate=coverCameraFollow && motionControls && GunController(t).valid &&
                        !gameMenuOpen && !wheelOpen && !dialogue;
                    const auto mgr=reinterpret_cast<uintptr_t>(manager);const auto who=reinterpret_cast<uintptr_t>(coverInstance);
                    const bool coverMode=gate && NativeCover::Mode(base,mgr,who,HandMeshDiagnostic::Read);
                    const bool scopeMode=gate && cc.held && NativeCover::IronSight(base,mgr,who,HandMeshDiagnostic::Read);
                    // Entering the scope from cover keeps the stay; a scope
                    // that was not entered from cover never starts one.
                    const bool cover=coverMode ? (!immersiveScopeActive || cc.held) : scopeMode;
                    const bool scoped=cover && (scopeMode || immersiveScopeActive);
                    if(cc.held && scoped!=cc.scoped) {
                        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"cover camera follow scoped=%d immersive=%d frame=%llu\n",int(scoped),int(immersiveScopeActive),frameId.load());fclose(f);}
                    }
                    if(cc.held){cc.scoped=scoped;if(scoped)++cc.scopedFrames;}
                    if(cover && (!cc.held || cc.restore)) {
                        if(!cc.held){cc={};cc.held=true;cc.heading=renderBase;
                            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"cover camera follow hold frame=%llu\n",frameId.load());fclose(f);}}
                        cc.restore=false;
                    }
                    if(cc.held && !cover && !cc.restore && cc.releaseAt==0) {
                        cc.restore=cc.entryYawValid;cc.releaseAt=now+500;
                    }
                    if(cc.held && !cover && (!cc.restore || now>=cc.releaseAt)) {
                        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
                            fprintf(f,"cover camera follow release lookCalls=%llu sets=%llu maxFollowDeg=%.1f maxCameraTurnDeg=%.1f pitchSets=%llu cameraPitchDeg=%.1f..%.1f pitchSign=%d scopedFrames=%llu restored=%d frame=%llu\n",
                                cc.lookCalls,cc.sets,cc.maxFollowDeg,cc.maxCameraTurnDeg,cc.pitchSets,cc.minCameraPitchDeg,cc.maxCameraPitchDeg,1,cc.scopedFrames,
                                int(cc.entryYawValid&&!cc.restore),frameId.load());fclose(f);
                        }
                        cc={};
                    }
                    if(cc.held) {
                        if(cover)cc.releaseAt=0;
                        cc.maxCameraTurnDeg=std::max(cc.maxCameraTurnDeg,std::abs(CameraMath::HeadingDelta(cc.heading,current.originalWorld))*57.2957795f);
                        for(int i=0;i<12;i++)renderBase.m[i]=cc.heading.m[i];
                    }
                }
                {
                    // Keep the view, including the player's real head height, below a low ceiling.
                    static CeilingGuard::State ceiling;
                    auto guardEntity=*reinterpret_cast<const unsigned char* const*>(active+0xaa0);
                    if(AugView::enabled.load()){
                        const bool usable=guardEntity&&!coverCamera.held&&!dialogue&&!handsSuspendedByMode.load()&&
                            referenceValid&&t.valid&&!gameMenuOpen&&!wheelOpen&&!immersiveScopeActive;
                        AugView::sample(usable?renderBase.m[14]-*reinterpret_cast<const float*>(guardEntity+0x28):0.f,GetTickCount());
                    }
                    // Read native stance before either vertical correction. The shared
                    // base moves the hands and eyes together, never the game actor.
                    float crouchLift=0;
                    if(crouchEnabled){
                        const bool normal=guardEntity&&active==manager+0x6f0&&levelRecenter&&
                            cameraModeIndex.load()==0&&!dialogue&&!coverCamera.held&&!coverCamera.restore&&
                            !handsSuspendedByMode.load()&&!holdingPlayerBase&&!roomEntry.sequenceUntil&&
                            referenceValid&&t.valid&&NativeCombatCamera(const_cast<unsigned char*>(guardEntity),uintptr_t(manager));
                        const float drop=reference.position.y-t.head.position.y;
                        const float eye=normal?renderBase.m[14]-*reinterpret_cast<const float*>(guardEntity+0x28):0.f;
                        const bool play=normal&&!gameMenuOpen&&!wheelOpen&&!nativeScope&&!immersiveScopeActive&&
                            !calibrating&&!readerOpen.load()&&t.tick&&now>=t.tick&&now-t.tick<150;
                        crouchCamera.publish(uintptr_t(guardEntity),roomReset!=0,
                            play?PhysicalCrouch::sense(drop,eye,ceilingRoom.load()):0,uint32_t(now));
                        if(normal)crouchLift=crouchCamera.height.update(eye,
                            PhysicalCrouch::owned.load()==1u+crouchCamera.generation,uint32_t(now));
                        if(normal&&!crouchCamera.height.following)
                            crouchLift=PhysicalCrouch::manualLift(drop,eye,worldScale);
                    }
                    // Keep native stance for controls. Move the shared base once,
                    // including during a physical squat while the game lowers.
                    if(standingEyeCm&&guardEntity&&active==manager+0x6f0&&cameraModeIndex.load()==0&&
                       !dialogue&&!roomEntry.sequenceUntil&&referenceValid&&t.valid){
                        const float nativeEye=renderBase.m[14]-*reinterpret_cast<const float*>(guardEntity+0x28);
                        const float lift=crouchEnabled&&crouchCamera.height.following?crouchLift:0.f;
                        current.heightOffset=StandingEye::offset(standingEyeCm,worldScale,nativeEye+lift,crouchLift-lift);
                    }
                    if(!ceilingGuardOn.load()||!guardEntity){ceiling.Reset();ceilingCrouched=false;}
                    else if(coverCamera.held||dialogue||handsSuspendedByMode.load())renderBase.m[14]-=ceiling.Release(ms);
                    else if(!referenceValid||!t.valid||gameMenuOpen||wheelOpen||immersiveScopeActive)renderBase.m[14]-=ceiling.Hold(ms);
                    else {
                        const float bodyZ=*reinterpret_cast<const float*>(guardEntity+0x28);
                        const bool crouched=CeilingGuard::Crouched(renderBase.m[14]-bodyZ);
                        ceilingCrouched=crouched;
                        const float eye=CameraMath::HeadWorld(renderBase,reference,t.head,worldScale).m[14]-bodyZ+crouchLift+current.heightOffset;
                        if(!crouched)renderBase.m[14]-=ceiling.Release(ms);
                        else if(std::isfinite(eye))renderBase.m[14]-=ceiling.Update(eye,ceilingRoom.load(),ceilingMarginMetres*worldScale,.5f*worldScale+crouchLift,ms);
                        else renderBase.m[14]-=ceiling.Hold(ms);
                    }
                    current.bodyHeightOffset=StandingEye::bodyOffset(current.heightOffset,ceiling.drop);
                    renderBase.m[14]+=crouchLift+current.heightOffset;
                }
                {
                    // First-person takedown: the animation runs; the view stays at the eyes.
                    static TakedownView::State takedown;
                    static CameraMath::Matrix takedownView;static uint64_t takedownViewAt{};
                    const bool started=takedownStarted.exchange(false),ended=takedownEnded.exchange(false);
                    roomEntry.sequence(started,ended,now);
                    const bool bone=cameraModeIndex.load()==4;
                    auto viewEntity=*reinterpret_cast<const unsigned char* const*>(active+0xaa0);
                    bool viewGood=false,offBody=false;
                    if(firstPersonTakedowns.load()&&viewEntity) {
                        const float bx=*reinterpret_cast<const float*>(viewEntity+0x20),by=*reinterpret_cast<const float*>(viewEntity+0x24),bz=*reinterpret_cast<const float*>(viewEntity+0x28);
                        const float eye=renderBase.m[14]-bz,side=std::hypot(renderBase.m[12]-bx,renderBase.m[13]-by);
                        bool finite=std::isfinite(eye)&&std::isfinite(side);for(float v:renderBase.m)finite=finite&&std::isfinite(v);
                        // These takedowns stay in camera mode Combat; the camera leaving the body is the sign.
                        offBody=finite&&side>TakedownView::BodyLimit;
                        viewGood=finite&&!offBody&&!bone&&!dialogue&&!gameMenuOpen&&!wheelOpen&&!immersiveScopeActive&&eye>1.f&&eye<900.f&&
                            NativeCombatCamera(const_cast<unsigned char*>(viewEntity),reinterpret_cast<uintptr_t>(manager));
                    }
                    if(viewGood&&takedown.phase==TakedownView::Phase::Idle){takedownView=renderBase;takedownViewAt=now;}
                    const bool canHold=takedownViewAt&&now>=takedownViewAt&&now-takedownViewAt<1000;
                    const auto before=takedown.phase;
                    if(started)TakedownNote("sequence start",frameId.load());
                    if(ended)TakedownNote("sequence end",frameId.load());
                    const auto view=takedown.Update(double(now),firstPersonTakedowns.load(),started,ended,bone||offBody,dialogue,canHold,viewGood);
                    roomRide=int(takedown.phase);
                    if(takedown.phase!=before) {
                        static const char* const names[]{"normal view","waiting for takedown camera","holding first person","fading out","dark, view moved","fading in"};
                        TakedownNote(names[int(takedown.phase)],frameId.load());
                    }
                    if(view.hold)renderBase=takedownView;
                    {
                        // Ride along once the takedown camera has left the body.
                        static TakedownRide::Ride ride;
                        const bool riding=takedown.phase==TakedownView::Phase::Hold||takedown.phase==TakedownView::Phase::Out;
                        if(riding) {
                            float eyeNow[3]{},chestYaw{};uint32_t rideModel{},rideBones{};
                            CameraMath::Matrix eyeA,eyeB,chest;
                            const bool read=viewEntity&&NativeHandWeapon::OwnerModel(uintptr_t(viewEntity),HandMeshDiagnostic::Read,rideModel,rideBones)&&
                                HandMeshDiagnostic::Read(rideBones+TakedownRide::EyeA*sizeof(eyeA),&eyeA,sizeof(eyeA))&&
                                HandMeshDiagnostic::Read(rideBones+TakedownRide::EyeB*sizeof(eyeB),&eyeB,sizeof(eyeB))&&
                                HandMeshDiagnostic::Read(rideBones+TakedownRide::Chest*sizeof(chest),&chest,sizeof(chest))&&
                                TakedownRide::FromBones(eyeA,eyeB,chest,eyeNow,chestYaw);
                            if(read) {
                                if(!ride.have)ride.Begin(eyeNow,chestYaw,double(now));
                                else ride.Update(eyeNow,chestYaw,double(now));
                            }
                            if(view.hold)ride.Apply(renderBase);
                        } else if(ride.have) {
                            char note[96];
                            snprintf(note,sizeof(note),"ride finished: head moved %.0f units, turned %.0f degrees",ride.maxTravel,ride.maxYaw*57.29578f);
                            TakedownNote(note,frameId.load());
                            ride.Reset();
                        }
                    }
                    takedownHoldTick.store(view.hide?now:0,std::memory_order_relaxed);
                    takedownDarkness.store(uint32_t(std::clamp(view.darkness,0.f,1.f)*255.f+.5f),std::memory_order_relaxed);
                    takedownDarkTick.store(view.darkness>0?now:0,std::memory_order_relaxed);
                }
                if(bobTrace)BobTrace(ms,current.originalWorld,renderBase.m+12,t);
                if(fixedDialogueCamera.load()){
                auto entity=*reinterpret_cast<const unsigned char* const*>(active+0xaa0);
                const auto player=reinterpret_cast<uintptr_t>(entity);
                Transport::Vector body{};
                if(entity){body={*reinterpret_cast<const float*>(entity+0x20),*reinterpret_cast<const float*>(entity+0x24),*reinterpret_cast<const float*>(entity+0x28)};}
                const bool entering=dialogue&&!dialogueState.wasDialogue;
                const bool wasHeld=holdingPlayerBase;
                const bool gameplay=!gameMenuOpen&&!wheelOpen&&!immersiveScopeActive&&
                    NativeCombatCamera(const_cast<unsigned char*>(entity),reinterpret_cast<uintptr_t>(manager));
                if(dialogueContinuity)resumedShop=shopView.resume(dialogueState,conversation,player,uintptr_t(manager),worldScale,body,now);
                holdingPlayerBase=dialogueState.Update(fixedDialogueCamera.load(),dialogue,
                    gameplay,player,body,worldScale,now,renderBase);
                if(dialogueContinuity&&conversation&&holdingPlayerBase)
                    shopView.remember(conversation,player,uintptr_t(manager),worldScale,body,renderBase);
                if((entering&&!holdingPlayerBase)||wasHeld!=holdingPlayerBase){
                    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){
                        fprintf(f,"dialogueHold=%d frame=%llu fallback=%d\n",int(holdingPlayerBase),frameId.load(),int(entering&&!holdingPlayerBase));fclose(f);
                    }
                }
                }else{dialogueState.Reset(dialogue);holdingPlayerBase=false;}
            }
            // Change the shared origin before deriving the hand, eye or interaction poses.
            // Leave the real recenter pose intact for diagnostics and hand-motion reset detection.
            HeadCenteredTurning::Change pivotChange{};
            const auto entryActor=active==manager+0x6f0?*reinterpret_cast<uintptr_t*>(active+0xaa0):0;
            const bool thirdSequence=roomEntry.sequenceUntil&&!firstPersonTakedowns.load();
            const int entryKind=alignThirdPerson&&levelRecenter&&motionControls&&!dialogue&&!holdingPlayerBase&&
                !gameMenuOpen&&!wheelOpen&&!calibrating?(cameraModeIndex.load()==2?1:thirdSequence?2:0):0;
            alignedEntry=roomEntry.update(entryKind,entryActor,LevelReference(t.head),reference,turnPivot);
            if(turnActor&&!entryKind&&!holdingPlayerBase&&roomRide<=0&&!calibrating){
                HeadCenteredTurning::Sample sample{turnActor,uintptr_t(manager),now,nativeHeadingSample.yaw,worldScale,
                    {renderBase.m[12],renderBase.m[13],renderBase.m[14]}};
                if((physicalRotation||physicalWalking||snapRealign)&&!screenReasons&&!readerOpen.load()&&SnapForeground()){
                    const auto pos=reinterpret_cast<const float*>(turnActor+0x20);
                    auto body=sample;body.base={pos[0],pos[1],pos[2]};
                    const bool neutral=t.gamepad.valid&&GamepadBridge::MovementStick(t.gamepad).neutral()&&!NativeSprinting();
                    followBody.update(body,t.id,t.tick,t.head,reference,turnPivot,
                        physicalRotation,physicalWalking&&neutral,feedback,snapRealign,walkSlideCredit,walkRecovery&&physicalWalking,
                        walkPathFollow,(walkPathFollow||walkStabilize)?std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count():0.,walkStabilize);
                }else followBody.pause();
                if(headCenteredTurning)pivotChange=turnPivot.update(sample,t.head,reference);
                else turnPivot.pause();
                followBody.finishSnap(sample,reference,feedback);
            }else {turnPivot.pause();followBody.pause();}
            // Re-arm calibration by holding the RIGHT controller above the head.
            // Positions only, so no axis convention can invert it, and raising a
            // hand overhead and keeping it there does not happen in normal play -
            // unlike pointing down, which is just an arm at rest. No button, so
            // it cannot collide with [Buttons] or fubar's weapon calibration.
            // It exists because the INI trigger needs a message from me, and my
            // reply time is the one thing Mark cannot plan around.
            if(controllerHands && controllerHandsArmGestureMs>0 && t.rightController.valid) {
                auto gnow=GetTickCount64();
                if(t.rightController.aim.position.y<=t.head.position.y+controllerHandsArmGestureCm*.01f)
                    handArmGestureSince=0;
                else if(!handArmGestureSince)handArmGestureSince=gnow;
                else if(gnow-handArmGestureSince>=uint64_t(controllerHandsArmGestureMs>0?controllerHandsArmGestureMs:1500)) {
                    handArmGestureSince=0;
                    if(!handCalibrateArmed.exchange(1)) {
                        handCalibrateArmTick.store(gnow);
                        handArmGestures.fetch_add(1);
                        // Audible: he can neither read a log nor press a key in
                        // the headset. Same mechanism the weapon calibration uses.
                        MessageBeep(MB_ICONASTERISK);
                    }
                }
            }
            if(experimentalMotionControls && GunController(t).valid && active==manager+0x6f0) {
                auto entity=*reinterpret_cast<void**>(active+0xaa0);
                using Equipped=unsigned char*(__cdecl*)(void*);
                auto holder=entity?reinterpret_cast<Equipped>(base+0x66af40-0x400000)(entity):nullptr;
                auto weapon=holder?*reinterpret_cast<unsigned char**>(holder+0x14):nullptr;
                {
                    // Lets the hand close before any weapon has been drawn since loading.
                    const bool gun=weapon&&*reinterpret_cast<uintptr_t*>(weapon)==base+0xab1944-0x400000;
                    void* heldInstance{};
                    if(gun) {
                        using FindHeld=void*(__cdecl*)(uint32_t);
                        const auto heldHandle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
                        if(heldHandle!=0x7fffffffu)heldInstance=reinterpret_cast<FindHeld>(base+0x6082a0-0x400000)(heldHandle);
                    }
                    const bool empty=InteractionCurl::HolderEmpty(holder!=nullptr,weapon!=nullptr,gun,heldInstance!=nullptr,
                        gun?*reinterpret_cast<uint32_t*>(weapon+0x50):0u,holder?*reinterpret_cast<uint32_t*>(holder+0x1c):1u);
                    rightHandEmptyTick.store(empty?now:0,std::memory_order_relaxed);
                }
                if(weapon && *reinterpret_cast<uintptr_t*>(weapon)==base+0xab1944-0x400000) {
                    using FindInstance=void*(__cdecl*)(uint32_t);
                    auto handle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
                    auto instance=handle!=0x7fffffffu?reinterpret_cast<FindInstance>(base+0x6082a0-0x400000)(handle):nullptr;
                    if(instance) {
                        auto raw=CameraMath::ControllerMuzzle(renderBase,reference,GunController(t).aim,worldScale,controllerMuzzleForward);
                        // Before any per-weapon offset: this is the controller and
                        // nothing else, which is what the hand must follow.
                        auto rawController=raw;
                        // Native weapon constructor 0x761130 stores the asset-table ID at +0x58.
                        // 0x777040 resolves its model through that ID, independent of instance handles.
                        auto key=*reinterpret_cast<uint32_t*>(weapon+0x58);
                        CameraMath::Matrix modelTarget{};
                        bool nativeRequested=controllerHandsModelAlignment.load() && controllerHands && controllerHandsWeapon &&
                            controllerHandsMode==15 && !handsSuspendedByMode.load() && !handsAsideForScope.load() && activeCameraIsPlayer.load() && !handsFarFromBody.load();
                        bool targetValid=nativeRequested && ModelHandAlignment::GripTarget(t,now,renderBase,reference,worldScale,modelTarget);
                        // Left-handed mode: the gun is mirrored across the controller as it is,
                        // not as two-handed steering turns it, the same plane the hands use.
                        // Read on its own, so it is there while scoped too (hands aside).
                        CameraMath::Matrix mirrorTarget=modelTarget;
                        if(leftHanded&&leftHandedScopeMirror)ModelHandAlignment::GripTarget(t,now,renderBase,reference,worldScale,mirrorTarget);
                        const auto unsteeredController=rawController;
                        if(twoHandedAim) {
                            // The hand, barrel, shots and crosshair all derive from these.
                            static TwoHandSteer::Steer steer;
                            CameraMath::Matrix steerRight{},steerLeft{};
                            const bool poses=ModelHandAlignment::GripTarget(t,now,renderBase,reference,worldScale,steerRight)&&
                                ModelHandAlignment::GripTarget(t,now,renderBase,reference,worldScale,steerLeft,true);
                            const auto steerTick=leftSteerTick.load(std::memory_order_relaxed);
                            const bool steering=steerTick&&now>=steerTick&&now-steerTick<250;
                            static TwoHandSteer::ScopeHold scopeHold;
                            static uint64_t cancelled{};
                            const auto generation=twoHandCancelGeneration.load();
                            const bool sprintBlocked=SprintBlocksTwoHand()||generation!=cancelled;
                            cancelled=generation;
                            if(sprintBlocked){scopeHold={};steer.Reset();}
                            const bool throughScope=!sprintBlocked&&scopeHold.Update(immersiveScopeActive,steering,leftOnWeapon.load(),now);
                            const bool show=!sprintBlocked&&poses&&((nativeRequested&&steering)||throughScope);
                            bool turned=false;
                            if(!poses)steer.Reset();
                            else if(steer.Update(double(now),show,steerRight,steerLeft,worldScale)) {
                                steer.Apply(raw,steerRight);steer.Apply(rawController,steerRight);
                                if(targetValid) {
                                    steer.Apply(modelTarget,steerRight);
                                    TwoHandSteer::HudShift hud;
                                    CameraMath::Matrix mirror{};
                                    turned=!leftHanded?TwoHandSteer::MakeShift(modelTarget,steerRight,worldScale,1.f,hud):
                                        ModelHandAlignment::MirrorAcross(steerRight,mirror)&&
                                        TwoHandSteer::MakeShift(ModelHandAlignment::MirrorWorld(modelTarget,mirror),steerRight,worldScale,1.f,hud);
                                    if(turned)PublishTwoHandHud(1,&hud);
                                }
                            }
                            if(!turned)PublishTwoHandHud(1,nullptr);
                        }
                        // Raise-to-eye tests this barrel (ScopeGestureBarrel), not the controller alone.
                        if(ImmersiveScope::BarrelInAim(unsteeredController,rawController,gestureBarrel))gestureBarrelTick=now;
                        const CameraMath::Matrix* grip=
                            (controllerHandsWeapon && controllerHands)?FindHandGrip(key):nullptr;
                        if(nativeRequested){
                            // Deliberately bypass BOTH learned-grip files and manual
                            // weapon calibration. Resolve from the native pose below.
                        }
                        else if(grip) {
                            // THIS weapon's own grip, from its own animation.
                            // Replaces the per-weapon calibration rather than
                            // adding to it, so nothing downstream changes.
                            raw=CameraMath::Multiply(*grip,raw);
                        }
                        else if(key<0x18000 && !weaponCalibrationEnabled) {
                            // Apply the stored offset and never capture. Same
                            // composition the save-failure path uses below.
                            raw=WeaponCalibration::Units(
                                CameraMath::Multiply(calibrationStore.Get(key),
                                    WeaponCalibration::Metres(raw,worldScale)),
                                worldScale);
                        }
                        else if(key<0x18000) {
                            auto offset=calibrationStore.Get(key);
                            auto result=calibration.Update(WeaponCalibration::Metres(raw,worldScale),offset,key,
                                reinterpret_cast<uintptr_t>(instance),t.controllerButtons,
                                t.gamepad.valid && !nativeScope && !gameMenuOpen,now);
                            calibrationUpdated=true;
                            if(result.event==WeaponCalibration::Event::Frozen)MessageBeep(MB_OK);
                            if(result.event==WeaponCalibration::Event::Save) {
                                bool saved=calibrationStore.Save(key,result.offset);
                                FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"weaponCalibration key=%08x saved=%d\n",key,saved);fclose(f);}
                                MessageBeep(saved?MB_OK:MB_ICONERROR);
                                if(!saved)result.muzzle=CameraMath::Multiply(offset,WeaponCalibration::Metres(raw,worldScale));
                            }
                            raw=WeaponCalibration::Units(result.muzzle,worldScale);
                        }
                        {   // The scope keeps the hand's last hold (ScopeKeepsAim).
                            static bool wasScoped{};
                            const bool keep=scopeKeepsAim&&immersiveScopeActive&&!nativeRequested&&!weaponCalibrationEnabled;
                            const bool known=scopeAimKnown&&scopeAimKey==key&&scopeAimInstance==instance;
                            if(keep&&known) {
                                const auto kept=CameraMath::Multiply(scopeAimOffset,rawController);
                                if(!wasScoped) {
                                    const CameraMath::Vector oldBarrel{-raw.m[4],-raw.m[5],-raw.m[6]},newBarrel{-kept.m[4],-kept.m[5],-kept.m[6]};
                                    const CameraMath::Vector oldSide{raw.m[0],raw.m[1],raw.m[2]},newSide{kept.m[0],kept.m[1],kept.m[2]};
                                    ScopeAimLine("scope entry weapon=%08x kept=1 storedSource=%s barrelDeg=%.2f sideAxisDeg=%.2f moved=%.1f units leftHanded=%d",
                                        key,grip?"learnedGrip":key<0x18000?"weaponsIni":"none",AngleDegrees(oldBarrel,newBarrel),AngleDegrees(oldSide,newSide),
                                        std::sqrt((raw.m[12]-kept.m[12])*(raw.m[12]-kept.m[12])+(raw.m[13]-kept.m[13])*(raw.m[13]-kept.m[13])+(raw.m[14]-kept.m[14])*(raw.m[14]-kept.m[14])),
                                        int(leftHanded));
                                }
                                raw=kept;
                            } else if(keep&&!wasScoped)ScopeAimLine("scope entry weapon=%08x kept=0 (no hand hold seen for this weapon)",key);
                            wasScoped=immersiveScopeActive;
                        }
                        weaponPose={weapon,instance,raw,t.tick,true,*reinterpret_cast<void**>(weapon+0x64),rawController};
                        weaponPose.scale=worldScale;weaponPose.holder=holder;
                        weaponPose.nativeRequested=nativeRequested;weaponPose.gripTarget=modelTarget;weaponPose.mirrorTarget=mirrorTarget;
                        if(diagnosticWeapon!=weapon || diagnosticInstance!=instance){
                            diagnosticWeapon=weapon;diagnosticInstance=instance;diagnosticEquippedTick=now;
                        }
                        weaponPose.equippedTick=diagnosticEquippedTick;
                        weaponPose.buttons=t.controllerButtons;weaponPose.diagnosticPad=t.gamepad;
                        if(nativeRequested){
                            weaponPose.active=targetValid;
                            if(targetValid&&ResolveNativePair(weaponPose)&&scopeKeepsAim&&!immersiveScopeActive) {
                                // The hold to keep through the scope: the gun relative to the controller.
                                scopeAimOffset=CameraMath::Multiply(weaponPose.muzzle,CameraMath::InverseRigid(weaponPose.controllerRaw));
                                scopeAimKey=key;scopeAimInstance=instance;scopeAimKnown=true;
                            }
                        }
                    }
                }
                // No weapon pose this frame (no weapon at all, or not a gun): the hands
                // still follow the controllers. Jensen's body is the player entity,
                // the same match the crosshair and takedown code already rely on.
                if(controllerHands && controllerHandsUnarmed && !weaponPose.weapon && entity) {
                    auto raw=CameraMath::ControllerMuzzle(renderBase,reference,GunController(t).aim,worldScale,controllerMuzzleForward);
                    unarmedHandPose={nullptr,nullptr,raw,t.tick,true,entity,raw};
                    unarmedHandPose.scale=worldScale;unarmedHandPose.holder=holder;
                    unarmedHandPose.buttons=t.controllerButtons;unarmedHandPose.diagnosticPad=t.gamepad;
                    if(DiagnosticOptions::runtime)++handsUnarmedFrames;
                }
            }
            current.controllerBase=renderBase;
            current.world=CameraMath::HeadWorld(renderBase,reference,t.head,worldScale);
            if(menuFacingLog)LogMenuFacing(now,renderBase,t);
            current.scopeValid=false;
            const bool lensWanted=scopeFrame.mode==ScopeState::Lens; // plan step 5: the one scope result
            // Tracking-loss rule (ScopeState.h): while a dropout is held the gun controller has no pose, so
            // the lens and the full view keep the gun pose of the last tracked frame (scopePoseKept).
            static WeaponPose scopePoseKept{};
            const WeaponPose& scopePose=scopeFrame.held&&!weaponPose.active&&scopePoseKept.active?scopePoseKept:weaponPose;
            if(!scopeFrame.held)scopePoseKept=weaponPose.active&&scopeFrame.mode!=ScopeState::None?weaponPose:WeaponPose{};
            current.scopeBeamOwner=scopeLensHideLaserBeam&&ScopeLaserBeam::Scoped(scopeFrame.mode)&&
                scopePose.active&&(!scopePose.nativeRequested||scopePose.nativeValid)?uintptr_t(scopePose.instance):0;
            if((scopeLensProbeMode==2 || lensWanted) && scopeWeapon && !immersiveScopeActive && scopePose.active && (!scopePose.nativeRequested || scopePose.nativeValid)) {
                // The same firing line and left-handed mirror as the immersive scope below.
                auto muzzle=scopePose.muzzle;CameraMath::Matrix c{};
                if(leftHanded&&leftHandedScopeMirror&&!scopePose.nativeCover&&ModelHandAlignment::MirrorGun(muzzle,scopePose.mirrorTarget,c))
                    muzzle=CameraMath::Multiply(muzzle,c);
                const auto relative=ScopeLens::Relative(WeaponCalibration::Camera(muzzle),current.world);
                current.scopeEye=ScopeLens::Eye(t,relative,worldScale,ScopeLens::TanHalf(scopeLensDegrees,scopeMagnification.load()));
                current.scopeValid=true;
                // Steadying: filter the picture's direction (the lens only, not the shots).
                // The eyepiece circle is placed from the gun's own direction (gunEye), so it
                // stays on the gun; only the picture inside it is steadied.
                const auto gunEye=current.scopeEye;
                float steadied=NAN;
                if(scopeLensSteady&&lensWanted) {
                    static std::chrono::steady_clock::time_point last{};static void* lastInstance{};
                    const auto now=std::chrono::steady_clock::now();
                    const float dt=last.time_since_epoch().count()?std::chrono::duration<float>(now-last).count():0;
                    last=now;
                    if(scopePose.instance!=lastInstance){scopeSteady.Reset();lastInstance=scopePose.instance;}
                    scopeSteady.minHz=1.5f/std::max(.01f,scopeLensSteadyStrength.load());
                    const auto raw=current.scopeEye.pose.orientation;
                    current.scopeEye.pose.orientation=scopeSteady.Update(raw,dt);
                    steadied=ScopeLens::AngleDegrees(raw,current.scopeEye.pose.orientation);
                }
                current.scopeWindow={};current.scopeDegrees=scopeLensDegrees;
                scopeEyeOff[0]=scopeEyeOff[1]=scopeEyeDist[0]=scopeEyeDist[1]=NAN;
                current.scopeMarkTan=std::tan(scopeLensDegrees*.5f*3.14159265f/180.f)/std::max(1.f,scopeMagnification.load());
                // Step 2c: put the lens in the held gun's eyepiece, if it was measured.
                const uint32_t key=scopePose.weapon?*reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(scopePose.weapon)+0x58):~0u;
                const auto* eyepiece=scopeLensEyepiece&&lensWanted?ScopeLens::FindEyepiece(key):nullptr;
                if(scopeLensScreen&&lensWanted&&ScopeLens::IsRocketLauncher(key)) {
                    // The rocket launcher: the floating lens as a rectangle shaped like the game's
                    // targeting frame, ScopeLensScreenDegrees wide (it has no eyepiece).
                    current.scopeDegrees=scopeLensScreenDegrees;
                    current.scopeWindow.rect=rocketFrameRatio;
                    current.scopeMarkTan=std::tan(scopeLensScreenDegrees*.5f*3.14159265f/180.f)/std::max(1.f,scopeMagnification.load());
                    const auto kept=current.scopeEye.pose.orientation;
                    current.scopeEye=ScopeLens::Eye(t,relative,worldScale,ScopeLens::TanHalf(current.scopeDegrees,scopeMagnification.load()));
                    current.scopeEye.pose.orientation=kept;
                    eyepiece=nullptr;
                }
                float distance=NAN,enlarge=1;Transport::Vector rel{};
                const char* place="table";ScopeLens::Eyepiece placed{};ScopeGlassCapture seen{};
                if(eyepiece) {
                    placed=*eyepiece;
                    if(scopeLensPlacement) {
                        std::lock_guard<std::mutex> lock(scopeGlassMutex);
                        if(scopeGlass.valid&&scopeGlass.key==key&&scopeGlass.instance==scopePose.instance&&GetTickCount64()<scopeGlass.tick+1000) {
                            for(int j=0;j<3;j++)placed.offset[j]=scopeGlass.offset[j];
                            seen=scopeGlass;
                            place="drawn";
                        }
                    }
                    const auto centre=ScopeLens::EyepieceCentre(gunEye,placed,worldScale);
                    for(int j=0;j<2;j++) {
                        const auto& q=t.eyes[j].pose.position;
                        const auto r=CameraMath::Rotate(CameraMath::Inverse(current.scopeEye.pose.orientation),{centre.x-q.x,centre.y-q.y,centre.z-q.z});
                        scopeEyeOff[j]=std::sqrt(r.x*r.x+r.y*r.y);scopeEyeDist[j]=std::sqrt(r.x*r.x+r.y*r.y+r.z*r.z);
                    }
                    const auto& a=t.eyes[0].pose.position;const auto& b=t.eyes[1].pose.position;
                    const Transport::Vector middle{(a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f};
                    rel=CameraMath::Rotate(CameraMath::Inverse(current.scopeEye.pose.orientation),{centre.x-middle.x,centre.y-middle.y,centre.z-middle.z});
                    distance=std::sqrt(rel.x*rel.x+rel.y*rel.y+rel.z*rel.z);
                    enlarge=ScopeLens::Enlargement(distance,scopeLensEnlarge);
                    current.scopeWindow={centre,eyepiece->radius/worldScale*enlarge};
                    current.scopeDegrees=ScopeLens::CoverDegrees(rel,current.scopeWindow.radius);
                    if(distance>1e-4f)current.scopeMarkTan=current.scopeWindow.radius/distance/std::max(1.f,scopeMagnification.load());
                    const auto kept=current.scopeEye.pose.orientation;
                    current.scopeEye=ScopeLens::Eye(t,relative,worldScale,ScopeLens::TanHalf(current.scopeDegrees,scopeMagnification.load()));
                    current.scopeEye.pose.orientation=kept;
                }
                if(scopeLensLog&&lensWanted)LogScopeLens(true,key,eyepiece,distance,rel,enlarge,current.scopeWindow.radius,current.scopeDegrees,worldScale,place,eyepiece?placed.offset:nullptr,&seen,steadied);
                if(lensWanted&&scopeLensSteadyShots&&scopeLensSteady) {
                    // Both through the same reverse of Eye(), so with no steadying they are equal.
                    const auto a=ScopeLens::CameraRows(t.head.orientation,current.world,gunEye.pose.orientation);
                    const auto b=ScopeLens::CameraRows(t.head.orientation,current.world,current.scopeEye.pose.orientation);
                    std::lock_guard lock(shotAimMutex);
                    for(int i=0;i<3;i++)for(int j=0;j<3;j++){shotSteadyRaw[i*3+j]=a.m[i*4+j];shotSteadyHeld[i*3+j]=b.m[i*4+j];}
                    shotSteadyTick=GetTickCount64();
                }
            }
            if(scopeLensLog&&!(current.scopeValid&&lensWanted))LogScopeLens(false,0,nullptr,NAN,{},1,0,0,worldScale);
            if(immersiveScopeActive) {
                // Use the same calibrated firing line as the rendered rifle and shots.
                if(scopePose.active && (!scopePose.nativeRequested || scopePose.nativeValid)) {
                    // Left-handed mode: the scope looks along the mirrored gun, like the shots
                    // (ReadWeaponPose), so two-handed steering turns the view the right way.
                    auto muzzle=scopePose.muzzle;CameraMath::Matrix c{};
                    if(leftHanded&&leftHandedScopeMirror&&!scopePose.nativeCover&&ModelHandAlignment::MirrorGun(muzzle,scopePose.mirrorTarget,c))
                        muzzle=CameraMath::Multiply(muzzle,c);
                    const auto scope=WeaponCalibration::Camera(muzzle);
                    // current.world is still the head's camera here.
                    current.world=scopeLevelWithHead?WeaponCalibration::RollFrom(scope,current.world):scope;
                }
            }
            current.view=CameraMath::InverseRigid(current.world);
            current.manager=CameraMath::Load(manager+0x13b0);
            auto oldView=CameraMath::Load(originalView(self));
            lastRenderBase=renderBase;lastManagerRaw=current.manager;lastOldView=oldView;
            updatedSincePresent=true;
            // The camera never runs while the in-game menu is open (it stops before the
            // menu's open call). If it keeps running, the close call was missed.
            if(!gameMenuOpen)menuUpdates=0;
            else if(++menuUpdates==30) {
                gameMenuOpen=false;
                menuOwner=nullptr;
                if(menuLivePending.exchange(false))wheelSample={};
                FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"gameMenu flag cleared: camera running frame=%llu\n",frameId.load());fclose(f);}
            }
            for(int col=0;col<3;col++) {
                float scale=0;for(int row=0;row<3;row++)scale+=current.manager.m[row*4+col]*oldView.m[row*4+col];
                for(int row=0;row<3;row++)current.manager.m[row*4+col]=current.view.m[row*4+col]*scale;
                current.manager.m[12+col]+=(current.view.m[12+col]-oldView.m[12+col])*scale;
            }
            current.presentationTracking=t;
            current.immersiveScoped=immersiveScopeActive;
            current.tracking=immersiveScopeActive?ImmersiveScope::Zoom(t,scopeMagnification.load()):t;
            current.active=true;current.managerAddress=reinterpret_cast<uintptr_t>(self);
            current.playerInstance=active==manager+0x6f0?*reinterpret_cast<void**>(active+0xaa0):nullptr;
            if(cameraTime.token){
                current.slowSequence=cameraTime.seq;
                const auto mode=cameraModeIndex.load();
                const bool play=!mode&&activeCameraIsPlayer.load()&&current.playerInstance&&
                    !gameMenuOpen&&!wheelOpen&&!screenReasons&&!dialogue&&!DeviceScreen::session.live&&
                    !calibrating&&!roomReset&&roomRide<=0&&!entryKind&&!holdingPlayerBase;
                cameraTime.flags=unsigned(play)|(unsigned(immersiveScopeActive)<<1)|(unsigned(mode)<<8);
            }
#if defined(_M_IX86)
            // Keep the feet and torso on the camera update used for the
            // hands. Presentation may repeat its frame number or skip one.
            current.bodySeconds=0;
            if(current.playerInstance&&BodyView::mode.load(std::memory_order_relaxed)&&
               HandMeshDiagnostic::Read(uintptr_t(current.playerInstance)+0x20,&current.bodyPlayer,sizeof(current.bodyPlayer)))
                current.bodySeconds=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
            if(FullBodyTrace::enabled.load(std::memory_order_relaxed)&&current.playerInstance&&!gameMenuOpen){
                FullBodyTrace::start(now,frameId.load(),[&](FullBodyTrace::Camera& r){
                    r.actor=uintptr_t(current.playerInstance);r.tracking=t.id;r.mode=cameraModeIndex.load();
                    r.ride=roomRide;r.dialogue=dialogue;r.scope=immersiveScopeActive;r.scale=worldScale;
                    r.sprint=handPoseSprinting.load();r.nativeSprint=NativeSprinting();r.pad=t.gamepad.valid!=0;
                    r.stickX=t.gamepad.leftX;r.stickY=t.gamepad.leftY;
                    r.nativeHeading=current.nativeHeading;r.heading=RoomscaleTrace::pose(renderBase).yaw;
                    float yaw{};
                    if(turnActor&&ReadSprintMemory(turnActor+0x38,&yaw,4))r.bodyYaw=yaw*RoomscaleTrace::Degrees;
                    r.eye=FullBodyTrace::row(current.world,3);r.back=FullBodyTrace::row(current.world,2);
                    r.headValid=t.valid!=0;r.head=t.head;r.left=t.leftGrip;r.right=t.rightGrip;
                });
            }
            current.facingArrow=0;
            acceptPreview=acceptPreview&&current.playerInstance&&!roomReset&&!entryKind&&roomRide<=0&&!holdingPlayerBase;
            if(bodyDirectionArrow&&turnActor&&!entryKind&&!holdingPlayerBase&&roomRide<=0&&!calibrating&&
               !readerOpen.load()&&!current.immersiveScoped&&now>=t.tick&&now-t.tick<100){
                float measured{};
                if(ReadSprintMemory(turnActor+0x38,&measured,4))
                    current.facingArrow=RoomOrientation::arrow(measured,current.world);
            }
            if(timingCamera){
                auto& v=timingCamera->value;
                const auto axes=GamepadBridge::MovementStick(t.gamepad);
                v[14]|=(uint64_t(bool(feedback.issued))<<3)|(uint64_t(bool(feedback.blocked))<<4)|
                       (uint64_t(t.gamepad.valid&&!axes.x&&!axes.y)<<5)|
                       (uint64_t(immersiveScopeActive)<<6)|(uint64_t(roomRide!=0)<<7)|(uint64_t(roomReset!=0)<<8);
                v[18]=uint32_t(cameraModeIndex.load());v[19]=1;
            }
            auto& room=RoomscaleTrace::log;
            if(room.active.load()&&(feedback.snapStart||alignedEntry||resumedShop||feedback.turned||feedback.speed||feedback.issued||feedback.blocked||std::abs(pivotChange.radians)>.00001f||room.due(now,cameraModeIndex.load(),roomRide,roomReset))){
                RoomscaleTrace::Row r{};
                r.tick=now;r.frame=frameId.load();r.tracking=t.id;r.scale=worldScale;
                r.mode=cameraModeIndex.load();r.reset=roomReset;r.ride=roomRide;
                r.dialogue=dialogue;r.scope=immersiveScopeActive;r.heading=current.nativeHeading;
                r.native=RoomscaleTrace::pose(current.originalWorld);r.render=RoomscaleTrace::pose(renderBase);
                r.view=RoomscaleTrace::pose(current.world);r.relative=RoomscaleTrace::offset(recenterPose,t.head);
                r.slides=walkSlideCredit;r.snapPosition=snapPositionFollow;r.slide=feedback.slide;
                r.snapStart=feedback.snapStart;r.catching=feedback.catching;
                r.requestX=feedback.request.x;r.requestY=feedback.request.y;
                r.movedX=100*feedback.measured.x;r.movedY=100*feedback.measured.y;
                r.progressCm=100*feedback.progress;
                r.entry=alignedEntry;r.shop=resumedShop;r.snapAlign=snapRealign;
                if(current.facingArrow)r.arrowDeg=RoomOrientation::angle(current.facingArrow)*.01f;
                r.rotate=physicalRotation;r.walk=physicalWalking;r.follow=followBody.actor!=0;
                r.turnDeg=feedback.turned*RoomscaleTrace::Degrees;r.speed=feedback.speed;
                r.calls=feedback.calls;r.issued=feedback.issued;r.travelCm=feedback.travel*100;
                r.path=walkPathFollow;r.paced=feedback.paced;r.corner=feedback.corner;r.retreat=feedback.retreat;
                r.stabilize=walkStabilize;r.continued=feedback.continued;r.continuationMs=feedback.continuationMs;
                r.elapsedMs=feedback.elapsedMs;r.overBound=feedback.overBound;r.gap=feedback.gap;
                const auto movementStick=GamepadBridge::MovementStick(t.gamepad);
                r.blocked=feedback.blocked;r.stickX=movementStick.x;r.stickY=movementStick.y;
                r.pad=t.gamepad.valid!=0;r.age=now>=t.tick?unsigned(now-t.tick):999;
                float actorYaw{};
                if(turnActor&&ReadSprintMemory(turnActor+0x38,&actorYaw,4))r.bodyYaw=actorYaw*RoomscaleTrace::Degrees;
                r.pivotOn=headCenteredTurning;r.pivotReady=pivotChange.eligible;
                r.pivotDeg=pivotChange.radians*RoomscaleTrace::Degrees;r.savedCm=pivotChange.savedCm;
                r.adjusted=RoomscaleTrace::offset(reference,t.head);
                if(pivotChange.eligible)r.viewStepCm=100.f*std::hypot(current.world.m[12]-priorView.m[12],
                    current.world.m[13]-priorView.m[13])/worldScale;
                const auto actor=reinterpret_cast<uintptr_t>(current.playerInstance);
                if(actor){
                    LadderTrace::Point p{};
                    r.actor=HandMeshDiagnostic::Read(actor+0x20,&p,sizeof(p))&&LadderTrace::finitePoint(p);
                    const auto stamp=*reinterpret_cast<const uint32_t*>(base+0x1c7bfc8-0x400000);
                    r.aim=nativeHeadingSample.Matches(uintptr_t(manager),actor,stamp);
                    r.player={p.x,p.y,p.z,r.aim?nativeHeadingSample.yaw*RoomscaleTrace::Degrees:0.f};
                }
                room.record(r);
            }
            if(current.playerInstance && movementDirection!=DirectionConfig::Source::Mouse) {
                using FindPlayer=unsigned char*(__cdecl*)(void*);
                auto player=reinterpret_cast<FindPlayer>(base+0x6032c0-0x400000)(current.playerInstance);
                if(player)current.inputIndex=*reinterpret_cast<uint32_t*>(player+0x1c);
            }

        }
        if(independentTracking&&channel){
            if(acceptPreview&&current.active)independentCamera.used(channel->preview,channel->generation,t);
            else independentCamera.clear(&channel->preview);
        }
        if(!current.active){
            if(!requested||recenterRequested)shopView={};
            else shopView.screen(screenReasons,uintptr_t(conversationCamera.load()));
            turnPivot.pause();followBody.pause();dialogueState.Reset(dialogue);holdingPlayerBase=false;}
        PublishDialogueDof(fixedDialogueCamera.load() && holdingPlayerBase && current.active &&
            requested && !screenReasons && !gameMenuOpen && !wheelOpen);
        if(!calibrationUpdated)calibration.Cancel();
    }
    if(timingCamera)timingCamera->value[15]=FrameTiming::clockTicks();
    SlowFrame::Span tailTime(SlowFrame::CameraTail,cameraTime.frame,cameraTime.seq);
    if(RoomscaleTrace::log.active.load())RoomscaleTrace::log.drain(GetTickCount64());
    UpdateCoverTarget();
    UpdateHandPointers();
    UpdateCeilingRoom();
    UpdateThrowMarker();
    tailTime.end();
    const unsigned sceneToken=cameraTime.token;
    cameraTime.end(cameraTime.flags);
    SlowFrame::Scene::arm(sceneToken,cameraTime.frame,cameraTime.seq,cameraTime.flags);
    SlowFrame::Loop::arm(sceneToken,cameraTime.seq,cameraTime.frame,cameraTime.flags);
    if(timingCamera){
        timingCamera->value[16]=FrameTiming::clockTicks();
        timingCamera->value[17]=frameId.load();
        FrameTiming::push(*timingCamera);
    }
    if(budget.load()<=0)return;
    std::lock_guard lock(output);
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-camera.log","a"))return;
    auto manager=static_cast<unsigned char*>(self);
    auto active=*reinterpret_cast<unsigned char**>(manager+0x30);
    fprintf(f,"camera frame=%llu manager=%p active=%p typeVtable=%08x player=%d\n",frameId.load(),self,active,
        active?unsigned(*reinterpret_cast<uintptr_t*>(active)-base+0x400000):0,active==manager+0x6f0);
    Matrix(f,"manager",manager+0x13b0);
    if(active==manager+0x6f0) {Matrix(f,"playerWorld",active+0x40);Matrix(f,"playerView",active+0x80);}
    fclose(f);
}
void* Get(void* self,Getter original,int kind,uintptr_t caller) {
    // Count only the ladder candidate query, without fetching another transform.
    const bool roomQuery=kind==0&&caller==base+0x67920d-0x400000&&RoomscaleTrace::log.active.load();
    if(senseQueries && kind<2) {
        CameraMath::Matrix target;
        thread_local CameraMath::Matrix targetMatrices[2];
        if(InteractionWorld(target,reinterpret_cast<uintptr_t>(self))) {
            RecordInteractionTransform(target);
            targetMatrices[kind]=kind?CameraMath::InverseRigid(target):target;
            if(roomQuery)++RoomscaleTrace::log.queries[1];
            ++interactionQueries;return targetMatrices[kind].m;
        }
        if(roomQuery)++RoomscaleTrace::log.queries[0];
        return original(self);
    }
    // Locomotion already receives reoriented axes; its secondary camera
    // consumers must keep the native basis to avoid applying head yaw twice.
    if(kind<2 && caller>=base+0x77a930-0x400000 && caller<base+0x77bd80-0x400000)return original(self);
    if(insideUpdate){if(roomQuery)++RoomscaleTrace::log.queries[0];return original(self);}
    thread_local CameraMath::Matrix values[3];
    {
        std::lock_guard lock(stateMutex);
        const bool device=DeviceViewLocked();
        if((current.active||device) && current.managerAddress==reinterpret_cast<uintptr_t>(self)) {
            const bool wheel=device||MenuViewLocked()||(wheelHeadPending&&WheelHandsLocked());
            if(wheel)WheelSampleLocked();
            const auto& view=wheel?WheelViewLocked():current;
            if(view.active){
                values[kind]=kind==0?view.world:kind==1?view.view:view.manager;
                if(roomQuery)++RoomscaleTrace::log.queries[2];
                return values[kind].m;
            }
        }
    }
    if(roomQuery)++RoomscaleTrace::log.queries[0];
    return original(self);
}
void* __fastcall WorldHook(void* self,void*){
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    auto* answer=Get(self,originalWorld,0,caller);
#if defined(_M_IX86)
    if(DeviceTrace::live())DeviceTrace::rayCamera(caller,answer);
#endif
    if(caller==base+0x67920d-0x400000&&RoomscaleTrace::log.active.load()&&answer){
        float xy[2]{};
        if(HandMeshDiagnostic::Read(uintptr_t(answer)+0x20,xy,sizeof(xy)))
            RoomscaleTrace::log.direction(xy[0],xy[1]);
    }
    return answer;
}
void* __fastcall ViewHook(void* self,void*){return Get(self,originalView,1,reinterpret_cast<uintptr_t>(_ReturnAddress()));}
void* __fastcall ManagerHook(void* self,void*){return Get(self,originalManager,2,reinterpret_cast<uintptr_t>(_ReturnAddress()));}
bool Match(const CameraMath::Matrix& viewport,const CameraMath::Matrix& player) {
    for(int i=0;i<16;i++) {
        float value=(i>=4&&i<7)?-player.m[i]:player.m[i];
        if(std::abs(viewport.m[i]-value)>(i>=12?2.f:0.02f))return false;
    }
    return true;
}
#if defined(_M_IX86)
#include "DeviceHands.inl"
#endif
void* __fastcall CreateHook(void* self,void*,void* viewport,void* target,void* depth,void* source,void* sourceDepth,uint32_t flags) {
    Snapshot snapshot;
    bool pausedMatch=false;
    {
        std::lock_guard lock(stateMutex);snapshot=current;
        const bool device=DeviceViewLocked();
        if(device||MenuViewLocked()||WheelHandsLocked()){
            const auto& live=WheelSampleLocked().grips;
            snapshot=WheelViewLocked();
            snapshot.timingSequence=0; // Live paused poses do not come from a gameplay camera read.
            snapshot.slowSequence=0;
            if(device)snapshot.originalWorld=deviceRender.native;
            if(viewport&&(device||wheelHeadPending||menuLivePending)){
                // A viewport may already hold the opening or previous
                // managed camera. Replace it with this frame's view too.
                const auto matrix=CameraMath::Load(static_cast<float*>(viewport)+12);
                pausedMatch=Match(matrix,current.world)||(wheelSample.havePrior&&Match(matrix,wheelSample.priorWorld));
            }
            snapshot.tracking.leftGrip=live.leftGrip;
            snapshot.tracking.rightGrip=live.rightGrip;
        }else snapshot.readerTag=ReaderSession::depthTag.load();
    }
    alignas(16) unsigned char adjusted[0xf0];
    SceneTrace trace{};trace.event=1;trace.reason=1;
    if(viewport){auto v=static_cast<float*>(viewport);trace.fov=v[8];trace.nearZ=v[6];trace.farZ=v[7];trace.viewport=CameraMath::Load(v+12);}
    trace.original=snapshot.originalWorld;trace.tracked=snapshot.world;trace.pose=snapshot.tracking.id;
    if(viewport && snapshot.active) {
        auto p=static_cast<float*>(viewport);auto matrix=CameraMath::Load(p+12);
        if(p[8]>0 && p[7]>1000 && (pausedMatch||Match(matrix,snapshot.originalWorld)||Match(matrix,snapshot.world)||
            (snapshot.leveled && Match(matrix,snapshot.tiltedWorld)))) {
            trace.reason=Match(matrix,snapshot.originalWorld)?5:6;
            memcpy(adjusted,viewport,sizeof(adjusted));auto v=reinterpret_cast<float*>(adjusted);
            memcpy(v+12,snapshot.world.m,64);for(int i=4;i<7;i++)v[12+i]=-v[12+i];
            float maxX=0,maxY=0;
            for(const auto& eye:snapshot.tracking.eyes) {
                maxX=std::max(maxX,std::max(std::abs(std::tan(eye.left)),std::abs(std::tan(eye.right))));
                maxY=std::max(maxY,std::max(std::abs(std::tan(eye.up)),std::abs(std::tan(eye.down))));
            }
            v[8]=2*std::atan(maxY);v[9]=maxX/maxY;viewport=adjusted;
        } else {trace.reason=(p[8]>0 && p[7]>1000)?2:3;snapshot.active=false;}
    }
    SlowFrame::Scene::Clock gapEnd{};
    const bool reportGap=SlowFrame::Scene::matched(snapshot.active,snapshot.slowSequence,gapEnd);
    SlowFrame::Span createTime(SlowFrame::SceneCreate,0,snapshot.slowSequence,snapshot.active);
    if(createTime.token)createTime.frame=frameId.load();
    void* result=originalCreate(self,viewport,target,depth,source,sourceDepth,flags);
    const auto createToken=createTime.token;
    createTime.end();
    SlowFrame::Loop::created(createToken,snapshot.slowSequence);
    if(reportGap)SlowFrame::Scene::publish(snapshot.slowSequence,gapEnd);
    {
        std::lock_guard lock(stateMutex);
        if(snapshot.deviceTag&&snapshot.active&&result&&viewport)
            snapshot.deviceScene=++deviceRender.sceneCount;
        if(snapshot.active && result) {scenes.Store(result,snapshot,frameId.load()+1);++taggedScenes;}
        else scenes.Erase(result);
        if(trace.fov>0 && trace.farZ>1000){trace.frame=frameId.load()+1;trace.tick=GetTickCount64();trace.scene=reinterpret_cast<uintptr_t>(result);trace.cached=uint32_t(scenes.Size());Trace(trace);}
    }
    if(budget.load()>0 && budget.fetch_sub(1)>0 && viewport && result) {
        std::lock_guard lock(output);
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
            auto vp=static_cast<unsigned char*>(viewport);auto s=static_cast<unsigned char*>(result);
            auto v=reinterpret_cast<float*>(vp);
            fprintf(f,"scene frame=%llu scene=%p target=%p depth=%p flags=%08x parent=%p near=%g far=%g fov=%g aspect=%g width=%g height=%g\n",
                frameId.load(),result,target,depth,flags,*reinterpret_cast<void**>(s+0x404),v[6],v[7],v[8],v[9],v[10],v[11]);
            Matrix(f,"viewport",vp+0x30);Matrix(f,"view",s+0x2b0);Matrix(f,"projection",s+0x2f0);
            fclose(f);
        }
    }
    return result;
}
using ModelDraw=void(__thiscall*)(void*,void*,void*,void*,bool);
ModelDraw originalModelDraw{};
void __fastcall ModelDrawHook(void* self,void*,void* device,void* state,void* stream,bool twice) {
    SlowFrame::Eyes::Scope eyeSubmit(SlowFrame::Eyes::ModelSubmit,self,unsigned(uintptr_t(_ReturnAddress())-base+0x400000));
    SlowFrame::Detail::Model cost(twice);
    auto frame=frameId.load();
#if defined(_M_IX86)
    // The material has selected the shaders in the render state passed to
    // 0x540150 before its uploads and indexed draws. Keep both ordinary eyes.
    if(drawing.scopeBeamOwner&&drawing.active&&stream&&
       ScopeLaserBeam::Magnified(scopeLensPass,scopeLensGun,drawing.scopeValid,drawing.immersiveScoped)&&
       scopeBeamTracker.Hide(drawing.scopeBeamOwner,static_cast<const uint32_t*>(self),uintptr_t(state),frame,
           HandMeshDiagnostic::Read,[](uintptr_t program){return effectShaders.Identify(program);}))return;
    if(SlowFrame::Prep::active)
        SlowFrame::Prep::model(uintptr_t(_ReturnAddress())-base+0x400000,stream&&!twice);
    if(ModelFilter::unrelated(self,DiagnosticOptions::hands||FullBodyTrace::sampling(frame))){
        if(cost.bucket&&stream)++cost.bucket->n[SlowFrame::Detail::Misses];
        cost.emit(0,[&]{originalModelDraw(self,device,state,stream,twice);});
        if(SlowFrame::Prep::active)SlowFrame::Prep::forwarded(true);
        return;
    }
    // Count only selected draws actually forwarded. Extra body geometry
    // has a private render descriptor, hand runs retain the original.
    const auto emit=[&](void* item,void* dev,void* st,void* data,bool both){
        if(!DevicePass::current&&!DeviceStatus::drawing&&!DeviceBoardDepth::scene.key.tag&&!InterfaceRecorder::live()){
            unsigned kind=0;
            if(cost.bucket&&data&&item!=self)
                kind=static_cast<unsigned*>(item)[3]==static_cast<unsigned*>(self)[3]?1u:2u;
            cost.emit(kind,[&]{originalModelDraw(item,dev,st,data,both);});return;
        }
        const bool selected=data&&item!=self;
        const bool hand=selected&&static_cast<unsigned*>(item)[3]==static_cast<unsigned*>(self)[3];
        DevicePass::Mark mark(selected?(hand?DevicePass::Hand:DevicePass::Body):DevicePass::Kind{},
            selected&&DevicePass::current?static_cast<void**>(self)[6]:nullptr);
        cost.emit(selected?(hand?1u:2u):0u,[&]{originalModelDraw(item,dev,st,data,both);});
        auto result=DeviceStatus::drawing;
        if(!result||!selected)return;
        const auto graphics=DeviceTrace::link(reinterpret_cast<void*>(VA(0x12ab940)),0);
        unsigned char eye{};
        const unsigned bit=DeviceTrace::read(DeviceTrace::link(graphics,0x150),0x5ea,&eye,1)?(eye?1u:2u):4u;
        if(hand)result->hands|=bit;
        else result->body|=bit;
    };
    if(BodyView::draw(self,device,state,stream,twice,frame,emit,
                      drawing.active&&!scopeLensPass?drawing.tracking.id:0))return;
#else
    const auto emit=originalModelDraw;
#endif
    bool missed=false;
    if(!FullBodyTrace::select(self,device,state,stream,twice,frame,emit,false,cost.bucket?&missed:nullptr)) {
        if(missed)++cost.bucket->n[SlowFrame::Detail::Misses];
        cost.emit(0,[&]{originalModelDraw(self,device,state,stream,twice);});
        if(SlowFrame::Prep::active)SlowFrame::Prep::forwarded(false);
        if(DiagnosticOptions::hands)HandDrawDiagnostic::Observe(self,stream,twice,frame);
    }
}
void InstallHandDrawDiagnostic() {
    // DXHRDC 2.0.66.0: validated 0x540150..0x540264. thiscall, four stack
    // arguments, ret 0x10. Non-null stream reaches DrawIndexed at 0x540228
    // (and 0x54025e for two-sided rendering). Install independently so a probe
    // failure never disables the existing camera/hand hooks.
    auto address=base+0x540150-0x400000;
    const unsigned char signature[]={0x53,0x8b,0x5c,0x24,0x10,0x56,0x8b,0xf1,0x85,0xdb,0x0f,0x84,0x02,0x01,0x00,0x00};
    if(memcmp(reinterpret_cast<void*>(address),signature,sizeof(signature))) {
        HandDrawDiagnostic::hookStatus=-1;return;
    }
    if(MH_CreateHook(reinterpret_cast<void*>(address),reinterpret_cast<void*>(&ModelDrawHook),
        reinterpret_cast<void**>(&originalModelDraw))!=MH_OK) {HandDrawDiagnostic::hookStatus=-2;return;}
    if(MH_EnableHook(reinterpret_cast<void*>(address))!=MH_OK) {
        MH_RemoveHook(reinterpret_cast<void*>(address));HandDrawDiagnostic::hookStatus=-3;return;
    }
    HandDrawDiagnostic::hookStatus=1;
    SlowFrame::Eyes::coverage.fetch_or(SlowFrame::Eyes::Model);
}
// Hand the landing point to the companion with this frame, in the OpenXR
// space of the frame's own tracking (see ThrowAim::WorldToTracking). Not in
// the immersive scope, where the frame is drawn from the rifle.

void ExportCoverTarget(Transport::RenderInfo& info,const Snapshot& frame) {
    info.coverState=0;
    // Called with stateMutex held. A cached scene must not keep the crosshair
    // alive after cover, tracking, a menu or a scope transition.
    const auto mode=crosshairMode.load();
    const bool wanted=NativeCoverActiveLocked()?CoverCrosshair::ShowsThird(mode):(CoverCrosshair::ShowsFirst(mode)&&FirstPersonAimLocked()&&!CrosshairPausedForLens()&&!CrosshairPausedForReader());
    if(!wanted || !frame.coverTargetValid || frame.immersiveScoped ||
       frame.playerInstance!=current.playerInstance || !frame.tracking.valid || !(frame.scale>0))return;
    const auto& h=frame.tracking.head;
    auto x=ThrowAim::WorldToTracking(frame.coverTarget,frame.world.m,{h.position.x,h.position.y,h.position.z},
        {h.orientation.x,h.orientation.y,h.orientation.z,h.orientation.w},frame.scale);
    float point[3]={x.x,x.y,x.z};
    if(!CoverCrosshair::Valid(point))return;
    memcpy(info.coverPosition,point,sizeof(point));info.coverState=1;
}

void ExportHandPointers(Transport::RenderInfo& info,const Snapshot& frame) {
    info.handPointerState=0;
    // Called with stateMutex held, after ExportCoverTarget.
    if(handPointerMode.load()==HandPointer::Off||NativeCoverActiveLocked()||!FirstPersonAimLocked(false)||frame.immersiveScoped||
       frame.playerInstance!=current.playerInstance||!frame.tracking.valid||!(frame.scale>0))return;
    const auto& h=frame.tracking.head;
    for(int hand=0;hand<2;hand++) {
        if(!frame.handPointerValid[hand])continue;
        if(hand==0&&(info.coverState&1))continue; // the gun's crosshair already marks this spot
        auto x=ThrowAim::WorldToTracking(frame.handPointer[hand],frame.world.m,{h.position.x,h.position.y,h.position.z},
            {h.orientation.x,h.orientation.y,h.orientation.z,h.orientation.w},frame.scale);
        const float point[3]={x.x,x.y,x.z};
        if(!CoverCrosshair::Valid(point))continue;
        memcpy(info.handPointer[hand],point,sizeof(point));info.handPointerState|=1u<<hand;
    }
}

void ExportThrowMarker(Transport::RenderInfo& info,const Snapshot& frame) {
    info.markerState=0;
    if(frame.immersiveScoped || !frame.tracking.valid || !(frame.scale>0))return;
    float point[3],normal[3];bool normalValid;
    {
        std::lock_guard lock(throwMarkerMutex);
        auto now=GetTickCount64();
        if(!throwMarker.valid || now<throwMarker.tick || now-throwMarker.tick>200)return;
        memcpy(point,throwMarker.point,sizeof(point));memcpy(normal,throwMarker.normal,sizeof(normal));
        normalValid=throwMarker.normalValid;
    }
    const auto& h=frame.tracking.head;
    auto x=ThrowAim::WorldToTracking(point,frame.world.m,{h.position.x,h.position.y,h.position.z},
        {h.orientation.x,h.orientation.y,h.orientation.z,h.orientation.w},frame.scale);
    if(!std::isfinite(x.x)||!std::isfinite(x.y)||!std::isfinite(x.z))return;
    info.markerPosition[0]=x.x;info.markerPosition[1]=x.y;info.markerPosition[2]=x.z;info.markerState=1;
    if(normalValid) {
        auto n=ThrowAim::DirectionToTracking(normal,frame.world.m,{h.orientation.x,h.orientation.y,h.orientation.z,h.orientation.w});
        if(std::isfinite(n.x)&&std::isfinite(n.y)&&std::isfinite(n.z)){info.markerNormal[0]=n.x;info.markerNormal[1]=n.y;info.markerNormal[2]=n.z;info.markerState|=2;}
    }
}
void __fastcall DrawHook(void* self,void*,uint32_t pass,void* other) {
    if(auto* nested=SlowFrame::World::active)nested->status|=SlowFrame::World::Nested;
    FullBodyTrace::SceneScope traceScene;
    auto previous=drawing;auto previousEyes=drawnEyes;
    {
        SlowFrame::Span sceneLock(SlowFrame::SceneLock);
        std::lock_guard lock(stateMutex);auto scene=static_cast<unsigned char*>(self)-4;drawing=scenes.Find(scene);
        if(sceneLock.token&&drawing.active){
            sceneLock.frame=frameId.load()+1;sceneLock.seq=drawing.slowSequence;
            sceneLock.end(unsigned(scopeLensPass&&(SlowFrame::sceneMode(sceneLock.token)||SlowFrame::loopMode(sceneLock.token))));
        }else sceneLock.token=0;
        // Probe mode 2: every per-eye calculation (projection, lighting, sky, HUD) reads
        // eye 0 of drawing.tracking during the extra replay; make that eye the gun's scope.
        if(scopeLensPass && scopeLensGun && drawing.scopeValid) {
            lensPending={{drawing.tracking.eyes[0],drawing.tracking.eyes[1]},drawing.scopeEye,drawing.scopeWindow,drawing.scopeDegrees,true};
            drawing.tracking.eyes[0]=drawing.scopeEye;
        }
        auto v=reinterpret_cast<float*>(scene+0x10);
        if(drawing.active&&drawing.deviceTag&&DeviceTrace::live())
            DeviceTrace::scene(drawing,v,scene,unsigned(pass));
        if(FullBodyTrace::enabled.load(std::memory_order_relaxed))
            FullBodyTrace::scene(frameId.load(),uintptr_t(scene),pass,drawing.tracking.id,drawing.active,
                                 scopeLensPass,v[6],VA(0x12ab940));
        if(v[8]>0 && v[7]>1000 && !scopeLensPass)scopeSceneNear.store(v[6],std::memory_order_relaxed);
        if(v[8]>0 && v[7]>1000){
            SceneTrace trace{};trace.frame=frameId.load()+1;trace.tick=GetTickCount64();trace.pose=drawing.tracking.id;trace.scene=reinterpret_cast<uintptr_t>(scene);
            trace.event=2;trace.reason=drawing.active?5:1;trace.cached=uint32_t(scenes.Size());trace.fov=v[8];trace.nearZ=v[6];trace.farZ=v[7];
            trace.viewport=CameraMath::Load(v+12);trace.original=drawing.originalWorld;trace.tracked=drawing.world;Trace(trace);
        }
    }
    drawnEyes=0;
    DeviceStatus::Scope status(drawing.active&&drawing.deviceTag&&!scopeLensPass&&DeviceStatus::live());
#if defined(_M_IX86)
    DevicePass::SceneScope passLog(drawing.active&&!scopeLensPass,drawing,static_cast<unsigned char*>(self)-4,pass);
    DeviceBoardDepth::pendingReaderMask={};
    InterfaceRecorder::Scene interfaceScene(drawing.deviceScene,pass);
    DeviceBoardDepth::Key boardKey{};
    if(drawing.active&&!scopeLensPass&&(drawing.boardDepth||drawing.panelDepth)&&drawing.deviceTag&&drawing.tracking.valid&&
       drawing.deviceTag==DeviceScreen::session.pointer()&&
       (drawing.panelDepth||DeviceScreen::session.boardPages(DeviceStatus::owners())))
        boardKey={drawing.deviceTag,drawing.deviceFrame,drawing.tracking.id};
    else if(drawing.readerTag)boardKey=ReaderDepthKey(drawing);
    DeviceBoardDepth::Scope boardScope(boardKey,boardKey.tag&&drawing.deviceTag&&drawing.boardDepth&&
        DeviceBoardDepth::keepRequested.load(std::memory_order_relaxed));
#endif
    SlowFrame::Span drawTime(SlowFrame::SceneDraw,0,drawing.slowSequence,drawing.active&&!scopeLensPass);
    if(drawTime.token)drawTime.frame=frameId.load()+1;
    const bool gpuDraw=drawTime.token&&SlowFrame::gpu.beginDraw(drawTime.frame-1,drawTime.seq,scopeLensProbe);
    if(gpuDraw&&SlowFrame::World::active&&(drawing.immersiveScoped||drawing.menuAnchored||effectsCapture))
        SlowFrame::World::active->status|=SlowFrame::World::Special;
    SlowFrame::Detail::Scene costScene(scopeLensPass);
    SlowFrame::Prep::startScene(drawing.active,scopeLensPass);
#if defined(_M_IX86)
    SlowFrame::Loop::Eye resources(drawTime);
    SlowFrame::Eyes::Eye stages(drawTime);
#endif
    originalDraw(self,pass,other);
#if defined(_M_IX86)
    stages.stop();
#endif
    SlowFrame::Prep::endScene(drawing.active?drawnEyes&3:0);
    costScene.end(drawing.active?drawnEyes&3:0);
    if(gpuDraw)SlowFrame::gpu.endDraw(drawnEyes);
    drawTime.end((pass<<8)|(drawnEyes&3));
#if defined(_M_IX86)
    resources.finish(drawnEyes&3);
    stages.finish(drawnEyes&3);
#endif
    if(DeviceStatus::drawing){
        const auto& result=status.value;
        DeviceStatus::event(DeviceStatus::Draw,unsigned(drawing.deviceFrame),drawing.deviceScene,
            result.hands,result.body,drawnEyes|(drawing.handsQueued?8u:0u)|(pass<<8));
        if(result.surface)DeviceStatus::event(DeviceStatus::Surface,unsigned(drawing.deviceFrame),
            drawing.deviceScene,result.surface,drawnEyes,drawing.deviceTag);
    }
    if(drawing.active && drawnEyes) {
        lastWorld=drawing;
#if defined(_M_IX86)
        if(drawing.deviceTag&&drawing.deviceTag==DeviceScreen::session.shopVisit&&!scopeLensPass)
            ShopDraw::frame().remember({drawing.deviceTag,drawing.deviceFrame,drawing.tracking.id},
                drawing.world,drawing.tracking,drawing.scale);
#endif
        // The lens scope probe's extra replay records the view for its own HUD pieces
        // (PrimitiveHook) but is not an eye of the pair.
        if(scopeLensPass){drawing=previous;drawnEyes=previousEyes;return;}
        std::lock_guard lock(stateMutex);
        if(pairInfo.mode==0){
            SlowFrame::pairCamera=drawing.slowSequence;
            if(FrameTiming::live())FrameTiming::pairCamera=drawing.timingSequence;
            pairInfo.mode=1;pairInfo.tracking=drawing.immersiveScoped?drawing.presentationTracking:drawing.tracking;
            // GameMenuPointer::Plane uses head. OpenXR uses the two live eye poses.
            if(drawing.menuAnchored)pairInfo.tracking.head=drawing.menuAnchor;
            menuPairAnchored=drawing.menuAnchored;
            ExportThrowMarker(pairInfo,drawing);ExportCoverTarget(pairInfo,drawing);
            ExportHandPointers(pairInfo,drawing);pairInfo.handPointerState|=drawing.facingArrow;
            pairInfo.coverState|=drawing.deviceTag;
        }
        if(pairInfo.tracking.id!=drawing.tracking.id)pairInfo.mode=2;
        if(SlowFrame::pairCamera!=drawing.slowSequence)SlowFrame::pairCamera=0;
        if(FrameTiming::live()&&FrameTiming::pairCamera!=drawing.timingSequence)
            FrameTiming::pairCamera=0;
        pairInfo.eyeMask|=drawnEyes;
    }
    drawing=previous;drawnEyes=previousEyes;
}
void __fastcall MatricesHook(void* self,void*) {
    if(!uiDrawing){
        if(SlowFrame::Prep::active&&SlowFrame::Prep::chain.last){
            SlowFrame::Prep::matrixBegin(uintptr_t(_ReturnAddress())-base+0x400000);
            originalMatrices(self);
            SlowFrame::Prep::matrixEnd();
        }else originalMatrices(self);
        return;
    }
    if(SlowFrame::Prep::active)SlowFrame::Prep::chain={};
    auto state=static_cast<unsigned char*>(self);
    auto& overrideMatrix=*reinterpret_cast<float**>(state+0x540);
    auto saved=overrideMatrix;
    auto source=CameraMath::Load(saved?saved:reinterpret_cast<float*>(state+0x440));
    // Scaleform uses a perspective override here too. The correction operates
    // on its resulting clip coordinates, so the source projection may be either.
    unsigned eye=state[0x5ea]?0:1;
    if(uiDeviceBoard&&source.m[11]==1&&source.m[15]==0){
        auto p=DeviceSurface::boardProjection(source,uiSnapshot.tracking,eye,uiSnapshot.scale,effectsFix&&eyeViewFix);
#if defined(_M_IX86)
        DevicePass::projected(eye,p.m,true);
        if(DeviceTrace::currentProbe){
            const CameraMath::Matrix noPanel{};
            DeviceTrace::currentProbe->matrices(source.m,p.m,noPanel.m,state);
        }
#endif
        const auto stereo=state[0x5e9];
        overrideMatrix=p.m;state[0x5e9]=0;state[0x546]=1;
        originalMatrices(self);
        overrideMatrix=saved;state[0x5e9]=stereo;
        return;
    }
    const bool fullHud=uiSnapshot.menuAnchored||uiSnapshot.immersiveScoped||gameMenuOpen.load(std::memory_order_relaxed)||wheelOpen.load(std::memory_order_relaxed);
    Transport::Tracking anchored;
    const auto* hudTracking=&uiSnapshot.tracking;
    if(uiSnapshot.menuAnchored){
        anchored=uiSnapshot.tracking;anchored.head=uiSnapshot.menuAnchor;hudTracking=&anchored;
    }
    auto clipTransform=CameraMath::HudClipTransform(*hudTracking,eye,fullHud?1.f:hudSizePercent.load(std::memory_order_relaxed)/100.f);
    bool devicePlane=false,readerPlane=false;
    if(uiWheel){
        auto vp=CameraMath::Multiply(CameraMath::Load(state+0x480),source);
        CameraMath::Matrix plane{};
        bool ok=HandWheel::Clip(*uiWheel,uiSnapshot.tracking,eye,vp,plane);
        if(ok)clipTransform=plane;
        HandWheel::Placed(*uiWheel,eye,ok);
    }
    else if(uiLensMarkings)clipTransform=MarkingsLensTransform(uiSnapshot);
    else if(uiSnapshot.deviceTag&&DeviceSurface::enabled&&!uiHandTag&&!uiReaderDraw&&!scopeLensPass&&
            (uiDeviceNotice||uiDeviceCode||DeviceSurface::stage(source,CameraMath::Load(state+0x480),CameraMath::Load(state+0x500)))){
        const auto page=DeviceSurface::current(uiSnapshot.deviceTag,GetTickCount64());
        devicePlane=DeviceSurface::overlay(page,uiSnapshot.world,uiSnapshot.tracking,eye,uiSnapshot.scale,clipTransform);
        if(devicePlane&&uiDeviceNotice)
            clipTransform=DeviceSurface::above(clipTransform);
        if(devicePlane&&uiDeviceCode&&DeviceSurface::codeDisplay(page.resource))
            clipTransform=DeviceSurface::beside(clipTransform,page.resource==9622);
    }
    else if(!uiHandTag && !fullHud && readerOpen.load(std::memory_order_relaxed) && readerInHand.load(std::memory_order_relaxed)) {
        // ReaderOnly: once the moved reader's draws are being recognised, only they go to the hand
        // (uiReaderDraw); everything else stays on the HUD plane. Until then, or if that gave up,
        // every untagged draw goes to the hand as before.
        const bool isolated=readerParked.load(std::memory_order_relaxed)&&readerSeen.load(std::memory_order_relaxed)>0&&
            !readerGaveUp.load(std::memory_order_relaxed);
        const auto& t=uiSnapshot.tracking;
        const bool left=readerLeftHand.load(std::memory_order_relaxed);
        const auto& grip=left?t.leftGrip:t.rightGrip;
        CameraMath::Matrix sheet;
        if(!(uiReaderDraw||!isolated)||!t.valid||!grip.valid){}
        else if(readerPage.load(std::memory_order_relaxed)) {
            // Held by the page's lower corner at the closed fist's thumb tip (readerHold), or between the
            // pinch's thumb and index tips (readerPinchHold).
            const bool pinchHold=readerFist.load(std::memory_order_relaxed)&&readerPinch.load(std::memory_order_relaxed);
            const float cm=float(readerKind.load(std::memory_order_relaxed)==1?readerDeviceCm.load(std::memory_order_relaxed):
                                                                               readerNewsCm.load(std::memory_order_relaxed));
            float rect[4]={readerRect[0].load(std::memory_order_relaxed),readerRect[1].load(std::memory_order_relaxed),
                           readerRect[2].load(std::memory_order_relaxed),readerRect[3].load(std::memory_order_relaxed)};
            // The page's corners through the game's own View and projection for this draw, at this draw's
            // own depth (December 8 analysis, placement-analysis/report.md: the game draws parts of its
            // interface through projections at one third of the full-screen scale, and with depth; the
            // e-book was drawn at 0.31-0.33 of its size). Not a reader draw (isolation not yet running): depth 0.
            const auto vp=CameraMath::Multiply(CameraMath::Load(state+0x480),source);
            const float Z=uiReaderDraw?uiReaderDepth[3]:0.f;
            float lo[2]{1e9f,1e9f},hi[2]{-1e9f,-1e9f};bool mapped=true;
            for(int c=0;c<4&&mapped;c++) {
                const float X=20*readerRectPx[c&1?2:0].load(std::memory_order_relaxed),Y=20*readerRectPx[c&2?3:1].load(std::memory_order_relaxed);
                const float x=X*vp.m[0]+Y*vp.m[4]+Z*vp.m[8]+vp.m[12],y=X*vp.m[1]+Y*vp.m[5]+Z*vp.m[9]+vp.m[13],
                            w=X*vp.m[3]+Y*vp.m[7]+Z*vp.m[11]+vp.m[15];
                mapped=std::isfinite(x)&&std::isfinite(y)&&std::isfinite(w)&&std::abs(w)>1e-6f;
                if(mapped){const float p[2]={x/w,y/w};for(int i=0;i<2;i++){lo[i]=std::min(lo[i],p[i]);hi[i]=std::max(hi[i],p[i]);}}
            }
            mapped=mapped&&hi[0]-lo[0]>.01f&&hi[1]-lo[1]>.01f&&lo[0]>-20&&hi[0]<20&&lo[1]>-20&&hi[1]<20;
            const uint64_t open=readerOpenTick.load(std::memory_order_relaxed);
            if(uiReaderDraw&&readerMapLogged.exchange(open)!=open)
                ReaderLogf("page on screen %s: game mapping x %.3f to %.3f, y %.3f to %.3f; assumed x %.3f to %.3f, y %.3f to %.3f "
                    "(View*projection rows %.5f %.5f %.5f %.5f / %.5f %.5f %.5f %.5f / %.5f %.5f %.5f %.5f; projection m0 %.4f m5 %.4f m8 %.4f m9 %.4f; "
                    "reader draw %d, depth row %.4f %.4f %.4f %.2f)\n",
                    mapped?"from the game's mapping":"ASSUMED (game mapping unusable)",lo[0],hi[0],lo[1],hi[1],rect[0],rect[2],rect[1],rect[3],
                    vp.m[0],vp.m[1],vp.m[3],vp.m[4],vp.m[5],vp.m[7],vp.m[12],vp.m[13],vp.m[15],vp.m[8],vp.m[9],vp.m[11],
                    source.m[0],source.m[5],source.m[8],source.m[9],int(uiReaderDraw),uiReaderDepth[0],uiReaderDepth[1],uiReaderDepth[2],uiReaderDepth[3]);
            if(mapped){rect[0]=lo[0];rect[1]=lo[1];rect[2]=hi[0];rect[3]=hi[1];}
            const float overlap=pinchHold?std::clamp(readerPinchOverlapMm.load(std::memory_order_relaxed),0,60)/1000.f:0.f;
            CameraMath::Vector hold=pinchHold?readerPinchHold:readerHold;hold.z+=overlap; // +Z: toward the little finger, down the page
            if(CameraMath::HandPageClipTransform(t,eye,grip.pose,left,rect[0],rect[1],rect[2],rect[3],
                    cm/100.f,hold,readerHoldInset+overlap,sheet)){
                clipTransform=sheet;
                readerPlane=uiReaderDraw&&isolated&&uiSnapshot.readerTag;
            }
        }
        // Held up in the fist: bottom edge 6 cm from the grip on the thumb's side (just above the
        // closed thumb), level with the grip front to back.
        else if(CameraMath::HandSheetClipTransform(t,eye,grip.pose,
                readerInHandCm.load(std::memory_order_relaxed)/100.f,.06f,0.f,sheet))clipTransform=sheet;
    }
    if(uiHandTag) {
        // Carry this element on a tracked hand. Without a usable pose, hide
        // the block rather than jumping it back to the original screen corner.
        const auto& t=uiSnapshot.tracking;
        // 3 ammo, 4 consumable, 6 aug cross: right wrist; 1 health, 2 energy,
        // 5 radar, 7 Mark & Track: left.
        // pieceRight: the piece's own wrist in right-handed play (which piece it is);
        // right: the wrist it is drawn on, the other one in left-handed mode.
        const bool pieceRight=uiHandTag==3 || uiHandTag==4 || uiHandTag==6;
        const bool right=pieceRight!=leftHanded;
        const bool radar=uiHandTag==5;
        const auto& grip=right?t.rightGrip:t.leftGrip;
        const auto& controller=right?t.rightController:t.leftController;
        CameraMath::Matrix panel;
        bool placed=false;
        // On the back of the wrist: position and orientation from the grip
        // pose, which the game's hand model is aligned to. Without it the
        // block hides.
        (void)controller;
        if(grip.valid) {
            // This piece's own position in the HUD's clip rectangle: its origin
            // through World (which holds the restore translation), View and
            // the HUD's projection.
            // The band works in the HUD's flat layout units (before the game
            // tilts its HUD panels). This piece's home layout position, and how
            // far one layout unit moves on the normal HUD (its clip units),
            // measured at the piece through World (restore translation), View
            // and the HUD's projection, with depth following X by the region's
            // ratio as the game's shader computes it.
            // Measured middles: 0 health/energy, 1 ammo, 2 radar, 3 consumable,
            // 4 aug cross, 5 Mark & Track.
            const int band=uiHandTag==6?4:uiHandTag==7?5:radar?2:pieceRight?(uiHandTag==4?3:1):0;
            const auto piece=uiHandTag==6?ModelWristHud::Piece::AugCross:uiHandTag==7?ModelWristHud::Piece::MarkTrack:
                             radar?ModelWristHud::Piece::Radar:!pieceRight?ModelWristHud::Piece::HealthEnergy:
                             uiHandTag==4?ModelWristHud::Piece::Consumable:ModelWristHud::Piece::Ammo;
            bool layout=false;float homeX=0,homeY=0;
            if(uiHandOriginValid) {
                homeX=uiHandOrigin[0]+uiHandShift;homeY=uiHandOrigin[1];
                float ratio=uiHandRatio;
                if(!(std::abs(ratio)>0)) {
                    const auto& known=HudIsolationCheck::ratios[HudIsolationCheck::Region(source.m)];
                    ratio=known.known?known.value:0.f;
                }
                auto wvp=CameraMath::Multiply(CameraMath::Multiply(CameraMath::Load(state+0x500),CameraMath::Load(state+0x480)),source);
                auto ndc=[&](float x,float y,float z,float& u,float& v) {
                    float o[4];
                    for(int j=0;j<4;++j)o[j]=x*wvp.m[j]+y*wvp.m[4+j]+z*wvp.m[8+j]+wvp.m[12+j];
                    if(!(std::isfinite(o[0]) && std::isfinite(o[1]) && std::isfinite(o[3]) && o[3]>1e-6f))return false;
                    u=o[0]/o[3];v=o[1]/o[3];return true;
                };
                float u0,v0,ux,vx,uy,vy;
                const float x=uiHandOrigin[0],y=uiHandOrigin[1],z=uiHandOrigin[2];
                if(ndc(x,y,z,u0,v0) && ndc(x+100,y,z+(std::abs(ratio)>0?100/ratio:0),ux,vx) && ndc(x,y+100,z,uy,vy)) {
                    const float perX=(ux-u0)/100,perY=(vy-v0)/100;
                    if(std::isfinite(perX) && std::isfinite(perY) && std::abs(perX)>0 && std::abs(perY)>0) {
                        auto& k=bandPerUnit[band];
                        if(!bandPerUnitSet[band]){k[0]=perX;k[1]=perY;bandPerUnitSet[band]=true;}
                        else {k[0]+=.01f*(perX-k[0]);k[1]+=.01f*(perY-k[1]);}
                        layout=std::isfinite(homeX) && std::isfinite(homeY);
                    }
                }
            }
            float centreX=homeX,centreY=homeY;
            // Not while the piece plays an animation (reload, empty): see BandSteady.
            if(layout && HudIsolationCheck::BandSteady(band))HudIsolationCheck::BandSample(band,homeX,homeY);
            // The same artwork centres apply on both wrist ends and bands
            // (ModelWristHud: offsets from the game file).
            if(piece==ModelWristHud::Piece::Radar) {
                if(HudIsolationCheck::BandMinOf(band,centreX,centreY)){centreX+=ModelWristHud::kRadarFromMin[0];centreY+=ModelWristHud::kRadarFromMin[1];}
            } else if(piece==ModelWristHud::Piece::MarkTrack) {
                if(HudIsolationCheck::BandMaxOf(band,centreX,centreY)){centreX+=ModelWristHud::kMarkTrackFromMax[0];centreY+=ModelWristHud::kMarkTrackFromMax[1];}
            } else {
                HudIsolationCheck::BandMiddleOf(band,centreX,centreY);
                if(piece==ModelWristHud::Piece::Ammo){centreX+=ModelWristHud::kAmmoFromMiddle[0];centreY+=ModelWristHud::kAmmoFromMiddle[1];}
                if(piece==ModelWristHud::Piece::Consumable){centreX+=ModelWristHud::kConsumableFromMiddle[0];centreY+=ModelWristHud::kConsumableFromMiddle[1];}
                if(piece==ModelWristHud::Piece::AugCross){centreX+=ModelWristHud::kAugFromMiddle[0];centreY+=ModelWristHud::kAugFromMiddle[1];}
            }
            if(HandBand::renderer.Ready() && layout) {
                // Smooth band: the replacement vertex shader (HandBand.h) bends
                // every vertex round the wrist from its flat layout position.
                CameraMath::BandFrame frame;
                ModelWristHud::Cuff cuff{};
                const auto wrist=WristLayout::Selected();
                const auto fit=WristLayout::Current(wrist,t.id,uiSnapshot.world,uiSnapshot.scale,right,cuff);
                // A drawn cuff already includes two-handed aiming and the support pose.
                const bool attached=fit==WristLayout::Fit::ShirtBand||fit==WristLayout::Fit::CoatBand;
                const auto pose=attached?grip.pose:TwoHandHudPose(right,grip.pose);
                if(ModelWristHud::Frame(t,eye,pose,piece,uiSnapshot.scale,centreX,centreY,frame,
                        bandPerUnit[band][0],bandPerUnit[band][1],uiHandShift,attached?&cuff:nullptr,wrist)) {
                    HandBand::renderer.Prepare(HandBand::Pack(frame));
                    // Fail-safe: the game's own shader is given the hiding
                    // transform. Only the band shader, which places vertices
                    // from its own constants (b11) and ignores this matrix,
                    // makes the piece visible, on the wrist. If the swap does
                    // not happen the piece is hidden, never drawn at its
                    // normal screen corner (Mark, November 13: the HUD
                    // "reverted to defaults after hacking", twice). The
                    // engine's X and Y rows (b5), which the band shader reads,
                    // come from the piece's own parameters, not this matrix.
                    panel=CameraMath::HiddenHudTransform();
                    placed=true;
                } else ++HudIsolationCheck::pieceNoFrame[uiHandTag-1];
                if(DiagnosticOptions::hands)WristLayout::Note(fit,piece,eye,placed);
            } else {
                if(!layout)++HudIsolationCheck::pieceNoLayout[uiHandTag-1];
                else ++HudIsolationCheck::pieceNoRenderer[uiHandTag-1];
                ++HudIsolationCheck::flatPieces;
                // No old guessed placement when the replacement shaders or the
                // piece's layout position are unavailable: hidden.
                placed=false;
            }
            if(layout)++HudIsolationCheck::curvedPieces;
        } else ++HudIsolationCheck::pieceNoGrip[uiHandTag-1];
        if(placed){clipTransform=panel;++HudIsolationCheck::handPanels[right?1:0];++HudIsolationCheck::placedTags[uiHandTag-1];}
        else {clipTransform=CameraMath::HiddenHudTransform();++HudIsolationCheck::handFallbacks[right?1:0];++HudIsolationCheck::hiddenTags[uiHandTag-1];}
    }
    auto projected=CameraMath::Multiply(source,clipTransform);
#if defined(_M_IX86)
    if(uiReaderDraw&&uiSnapshot.readerTag){
        const auto key=ReaderDepthKey(uiSnapshot);
        DeviceBoardDepth::panel={key,eye,DeviceBoardDepth::NoPlane};
        if(readerPlane&&key.tag)
            DeviceBoardDepth::panel=DeviceBoardDepth::renderer.prepare(key,eye,uiSnapshot.scale,source.m,projected.m);
    }else if(uiSnapshot.panelDepth&&(DevicePass::category==DevicePass::Panel||DevicePass::category==DevicePass::Notice)){
        DeviceBoardDepth::panel={{},eye,DeviceBoardDepth::NoPlane};
        if(devicePlane&&uiSnapshot.deviceTag==DeviceScreen::session.pointer())
            DeviceBoardDepth::panel=DeviceBoardDepth::renderer.prepare(
                {uiSnapshot.deviceTag,uiSnapshot.deviceFrame,uiSnapshot.tracking.id},eye,uiSnapshot.scale,source.m,projected.m);
    }
    DevicePass::projected(eye,projected.m,false);
    if(DeviceTrace::currentProbe)DeviceTrace::currentProbe->matrices(source.m,projected.m,clipTransform.m,state);
#endif
    auto stereoEnabled=state[0x5e9];
    overrideMatrix=projected.m;state[0x5e9]=0;state[0x546]=1;
    originalMatrices(self);
    overrideMatrix=saved;state[0x5e9]=stereoEnabled;
    ++hudMatrices;
}
void __fastcall PrimitiveHook(void* self,void*,void* stream,bool backBeforeFront,uint32_t flags) {
    auto primitive=static_cast<unsigned char*>(self);
    auto primitiveState=*reinterpret_cast<unsigned char**>(primitive+0x10);
    // Inside the player's own actor draw, each submitted piece gets an index.
    if(handDrawing) {
        auto idx=handPrimIndex++;
        if(DiagnosticOptions::hands && handPrimLogged<3 && handPrimTraceCount<64) {
            auto& t=handPrimTrace[handPrimTraceCount++];
            t.index=idx;t.primitive=reinterpret_cast<uintptr_t>(self);
            t.material=primitiveState?*reinterpret_cast<uintptr_t*>(primitiveState+0xc):0;
            t.flags=primitiveState?*reinterpret_cast<uint32_t*>(primitiveState):0;
        }
        // Simply do not submit it. Nothing is moved, so nothing can smear.
        if(idx<32 && (controllerHandsSkipPrimMask&(1u<<idx)))return;
    }
    auto snapshot=drawing.active?drawing:lastWorld;
    // scaleformData is consumed only by the engine's UI shader path at 0x532d3c.
    bool isUI=stream && snapshot.active && primitiveState && *reinterpret_cast<void**>(primitiveState+0x20);
#if defined(_M_IX86)
    DeviceTrace::Probe probe(primitiveState,isUI,unsigned(snapshot.tracking.id),snapshot.deviceTag,stream!=nullptr);
    InterfaceRecorder::Primitive interfacePrimitive(self,stream?primitiveState:nullptr,isUI);
    // Device texture primitives can precede the first player scene. Match
    // the actual producer and bound render target even on that early pass.
    if(stream&&primitiveState&&DeviceScreen::session.shopVisit&&!scopeLensPass&&
       (!ShopDraw::watching||!ShopDraw::watching->movie)){
        if(auto rows=DeviceTrace::link(primitiveState,0x20)){
            const auto owner=DeviceTrace::lookup(rows,DeviceTrace::active.load()).o;
            if(owner.resource==ShopPanel::movie&&owner.call==0x701fda){
                const auto page=DeviceSurface::current(DeviceScreen::session.pointer(),GetTickCount64());
                ID3D11Texture2D* movie{};
                if(ShopLog::live()&&(!page.tag||page.wrapper!=owner.wrapper||page.resource!=owner.resource))
                    ShopDraw::frame().source=!page.tag?"no-current-shop":page.wrapper!=owner.wrapper?
                        "movie-wrapper-mismatch":"movie-resource-mismatch";
                if(page.tag&&page.wrapper==owner.wrapper&&page.resource==owner.resource&&
                   DeviceTrace::monitorTarget(menuBorderMask.TraceContext(),page.resource,&movie,ShopLog::live()?&ShopDraw::frame().source:nullptr)&&movie){
                    ShopDraw::frame().target(page,movie);
                }
            }
        }
    }
#endif
    if(effectsCapture && stream && primitiveState && !*reinterpret_cast<void**>(primitiveState+0x20) && effectCount<effectTrace.size()) {
        auto device=*reinterpret_cast<unsigned char**>(VA(0x12ab940));auto state=*reinterpret_cast<unsigned char**>(device+0x150);
        auto& t=effectTrace[effectCount++];t={};t.primitive=reinterpret_cast<uintptr_t>(self);t.material=*reinterpret_cast<uintptr_t*>(primitiveState+0xc);
        t.flags=*reinterpret_cast<uint32_t*>(primitiveState);t.eye=state[0x5ea]?0:1;t.active=snapshot.active;t.stereo=state[0x5e9];t.overrideStereo=state[0x5e8];
        auto params=*reinterpret_cast<float**>(primitiveState+0x1c);if(params)memcpy(t.params,params,sizeof(t.params));
        auto projection=*reinterpret_cast<float**>(state+0x540);t.projection=CameraMath::Load(projection?projection:reinterpret_cast<float*>(state+0x440));
        t.view=CameraMath::Load(state+0x480);t.world=CameraMath::Load(state+0x500);
    }
    // Hand HUD test: health, energy and ammo are parked far off screen by
    // HudIsolationCheck. A parked draw is recognised here and given a World
    // translation that puts it back at its home position (measured exact on
    // the desktop, November 12). Everything else is untouched.
    HudIsolationCheck::Fix handFix;handFix.state=nullptr;handFix.tag=0;handFix.applied=false;handFix.ratio=0;
    const bool handHud=stream && HudIsolationCheck::handHudActive.load(std::memory_order_relaxed);
    if(!isUI) {
        // The moved reader movie likewise (ReaderOnly).
        if(stream && ReaderRecognise(primitiveState))return;
        // Step 4: the moved reticle movie is never drawn without a view to place it in.
        if(stream && primitiveState && *reinterpret_cast<void**>(primitiveState+0x20) && markingsParked.load(std::memory_order_relaxed)) {
            auto device=*reinterpret_cast<unsigned char**>(VA(0x12ab940));auto state=*reinterpret_cast<unsigned char**>(device+0x150);
            auto projection=*reinterpret_cast<float**>(state+0x540);
            if(MarkingsRecognise(primitiveState,projection?projection:reinterpret_cast<float*>(state+0x440))){++markingsEyeDropped;return;}
        }
        // No tracking snapshot: owned blocks stay hidden, not on a flat HUD.
        if(handHud)HudIsolationCheck::PrepareFix(self,handFix);
        if(handFix.tag) {
            ++HudIsolationCheck::hiddenTags[handFix.tag-1];
            if(handFix.applied){HudIsolationCheck::RestoreWorld(handFix);originalMatrices(handFix.state);}
            return;
        }
        if(handFix.applied)originalMatrices(handFix.state);
        originalPrimitive(self,stream,backBeforeFront,flags);
        if(handHud)HudIsolationCheck::Learn(self);
        if(handFix.applied){HudIsolationCheck::RestoreWorld(handFix);originalMatrices(handFix.state);}
        return;
    }
    auto device=*reinterpret_cast<unsigned char**>(VA(0x12ab940));
    auto state=*reinterpret_cast<unsigned char**>(device+0x150);
#if defined(_M_IX86)
    // Once the camera releases the terminal, its surviving 3D board would
    // otherwise be transformed a second time as a flat part of Inventory.
    if(drawing.active&&!snapshot.deviceTag&&!scopeLensPass&&gameMenuOpen&&menuLivePending&&
       DeviceSurface::pendingBoard.load(std::memory_order_relaxed)){
        float rows[8]{};
        if(DeviceTrace::read(DeviceTrace::link(primitiveState,0x20),0,rows,sizeof rows)&&
           DeviceSurface::hideOutgoing(rows,GetTickCount64())){
            InterfaceRecorder::hiddenBoard(state[0x5ea]?0:1);
            return;
        }
    }
    if(snapshot.deviceTag&&DeviceSurface::enabled&&!scopeLensPass&&snapshot.tracking.valid){
        const auto now=GetTickCount64();
        const auto projection=*reinterpret_cast<float**>(state+0x540);
        const auto matrix=projection?projection:reinterpret_cast<float*>(state+0x440);
        const bool texturePass=DeviceScreen::session.alarmVisit&&matrix[15]==1.f;
        const auto page=DeviceSurface::current(snapshot.deviceTag,now,texturePass);
        float rows[8]{};
        auto status=DeviceStatus::drawing;
        if(page.tag&&DeviceTrace::read(DeviceTrace::link(primitiveState,0x20),0,rows,sizeof rows)){
            const auto kind=DeviceSurface::classify(page,snapshot.deviceTag,now,rows,
                CameraMath::Load(matrix),
                CameraMath::Load(state+0x480),CameraMath::Load(state+0x500));
            // 0x532c70 uses the active target. Confirm the actual viewport
            // and texture before bypassing the HUD transform on the late pass.
            const bool board=kind==DeviceSurface::Kind::Board;
            // Some movie primitives do not upload a second transform row.
            // Use the regular device match on the later stereo pass too.
            ID3D11Texture2D* texture{};
            const bool needShop=page.resource==ShopPanel::movie&&(!ShopDraw::watching||!ShopDraw::watching->movie);
            if(needShop&&kind!=DeviceSurface::Kind::Monitor&&ShopLog::live()){
                auto& shop=ShopDraw::frame();
                if(!strcmp(shop.source,"no-shop-texture"))shop.source="movie-matrix-rejected";
            }
            const bool monitor=kind==DeviceSurface::Kind::Monitor&&
                DeviceTrace::monitorTarget(menuBorderMask.TraceContext(),page.resource,needShop?&texture:nullptr,
                    needShop&&ShopLog::live()?&ShopDraw::frame().source:nullptr);
            if(texture)ShopDraw::frame().target(page,texture);
            if(status)status->surface|=board?DeviceStatus::Results::Board:monitor?DeviceStatus::Results::Direct:
                kind==DeviceSurface::Kind::Monitor?DeviceStatus::Results::WrongTarget:DeviceStatus::Results::OtherMatrix;
            if(board||monitor){
                if(board)DeviceSurface::confirmedBoard=page.tag;
                const auto prior=uiDrawing,priorBoard=uiDeviceBoard;
                const auto saved=uiSnapshot;
                uiDrawing=uiDeviceBoard=board;
                DevicePass::Late late(snapshot);
                DevicePass::Mark mark(board?DevicePass::Board:DevicePass::Monitor);
                if(board){uiSnapshot=snapshot;MatricesHook(state,nullptr);}
                originalPrimitive(self,stream,backBeforeFront,flags);
                DeviceBoardDepth::renderer.restore();
                menuBorderMask.Restore();
                uiDrawing=prior;uiDeviceBoard=priorBoard;uiSnapshot=saved;
                if(board){state[0x546]=1;originalMatrices(state);}
                return;
            }
        }else if(status)status->surface|=page.tag?DeviceStatus::Results::NoRows:DeviceStatus::Results::OldOrMissing;
    }
#endif
    // ReaderOnly: a draw of the moved reader movie is put back by a World translation that undoes
    // the move, then placed in the hand (uiReaderDraw in MatricesHook). Never a hand HUD piece.
    bool readerDraw=false,wheelDraw=false;float readerSaved[16];
    HandWheel::Draw ring{};
    if(HandWheel::tagged.load(std::memory_order_relaxed)&&!scopeLensPass){
        const auto params=*reinterpret_cast<const float* const*>(primitiveState+0x1c);
        const auto depth=*reinterpret_cast<const float* const*>(primitiveState+0x20);
        if(params&&params[7]<-60000&&HandWheel::Recognise(params[7],depth[3],GetTickCount64(),ring)){
            if(ring.part==HandWheel::Part::Backdrop)return;
            auto world=reinterpret_cast<float*>(state+0x500);
            if(!HudIsolationCheck::Identity(world)){HandWheel::Placed(ring,0,false);return;}
            memcpy(readerSaved,world,64);
            world[13]=HandWheel::undoTwips*int(ring.part);state[0x544]=1;
            wheelDraw=true;
        }
    }
    if(!wheelDraw&&ReaderRecognise(primitiveState)) {
        if(scopeLensPass)return;

        auto world=reinterpret_cast<float*>(state+0x500);
        if(!HudIsolationCheck::Identity(world)){++readerNotIdentity;return;}
        memcpy(readerSaved,world,64);
        world[13]=-readerUnitsPerMove*float(readerPark);state[0x544]=1;
        readerDraw=true;
        const auto depthRow=*reinterpret_cast<const float* const*>(primitiveState+0x20);
        for(int i=0;i<4;i++)uiReaderDepth[i]=depthRow&&std::isfinite(depthRow[i])?depthRow[i]:0.f;
    }
    bool noticeDraw=false,codeDraw=false;
#if defined(_M_IX86)
    if(!readerDraw&&!wheelDraw&&!scopeLensPass&&
       (DeviceLogger::taggedUntil.load(std::memory_order_relaxed)||DeviceCard::taggedUntil.load(std::memory_order_relaxed))){
        auto rows=*reinterpret_cast<const float* const*>(primitiveState+0x1c);
        auto projection=*reinterpret_cast<float**>(state+0x540);
        auto world=reinterpret_cast<float*>(state+0x500);
        const bool code=rows&&DeviceSurface::codeRow(rows[7])&&GetTickCount64()<=DeviceCard::taggedUntil;
        const bool notice=rows&&DeviceSurface::noticeRow(rows[7])&&GetTickCount64()<=DeviceLogger::taggedUntil;
        if((code||notice)&&
           DeviceSurface::stage(CameraMath::Load(projection?projection:reinterpret_cast<float*>(state+0x440)),
                                CameraMath::Load(state+0x480),CameraMath::Load(world))){
            if(code&&(!snapshot.deviceTag||snapshot.deviceTag!=DeviceCard::taggedPage||
                      snapshot.deviceTag!=DeviceScreen::session.pointer()))return;
            memcpy(readerSaved,world,64);
            world[13]=code?-DeviceSurface::codeUnits:-DeviceSurface::noticeUnits;state[0x544]=1;
            noticeDraw=notice;codeDraw=code;
        }
    }
#endif
    const bool movedMovie=readerDraw||wheelDraw||noticeDraw||codeDraw;
    if(handHud && !movedMovie)HudIsolationCheck::PrepareFix(self,handFix);
    if(handHud && !handFix.tag && !movedMovie && HudIsolationCheck::verbose)HudIsolationCheck::RadarAreaSample(self);
    // Step 4: the moved reticle movie. Dropped in the eyes; in the lens's view put back and placed
    // on the scope's axis (MarkingsLensTransform), once the move has been learned.
    bool markingsDraw=false;float markingsSaved[16];
    if(!handFix.tag && !movedMovie && scopeLensMarkingsLensOnly) {
        auto projection=*reinterpret_cast<float**>(state+0x540);
        if(MarkingsRecognise(primitiveState,projection?projection:reinterpret_cast<float*>(state+0x440))) {
            if(!scopeLensPass){++markingsEyeDropped;return;}
            if(!markingsLearned.load(std::memory_order_relaxed)){++markingsLensWaiting;return;}
            auto world=reinterpret_cast<float*>(state+0x500);
            if(!HudIsolationCheck::Identity(world)){++markingsNotIdentity;return;}
            memcpy(markingsSaved,world,64);
            world[12]=markingsShift[0];world[13]=markingsShift[1];world[14]=markingsShift[2];state[0x544]=1;
            markingsDraw=true;
        }
    }
    auto previousUI=uiDrawing;auto previousSnapshot=uiSnapshot;auto previousHand=uiHandTag;
    const bool previousOriginValid=uiHandOriginValid;
    float previousOrigin[3];memcpy(previousOrigin,uiHandOrigin,sizeof(previousOrigin));
    const float previousShift=uiHandShift,previousRatio=uiHandRatio;
    uiHandShift=handFix.applied?handFix.d[0]:0;uiHandRatio=handFix.applied?handFix.ratio:0;
    uiDrawing=true;uiSnapshot=snapshot;uiHandTag=handFix.applied?handFix.tag:0;
    uiHandOriginValid=handFix.applied && HudIsolationCheck::DrawOrigin(self,uiHandOrigin,handFix.tag>=5 || handFix.backup)!=0;
    uiLensMarkings=markingsDraw;uiReaderDraw=readerDraw;
    const auto priorNotice=uiDeviceNotice;uiDeviceNotice=noticeDraw;
    const auto priorCode=uiDeviceCode;uiDeviceCode=codeDraw;
    auto previousWheel=uiWheel;uiWheel=wheelDraw?&ring:nullptr;
#if defined(_M_IX86)
    DevicePass::Late late(snapshot);
    DevicePass::Mark mark(snapshot.deviceTag&&!scopeLensPass&&!uiHandTag&&!uiReaderDraw&&!uiWheel&&!uiLensMarkings?
        (noticeDraw?DevicePass::Notice:DevicePass::Panel):DevicePass::Kind{});
    DeviceBoardDepth::PanelScope panelScope;
#endif
    MatricesHook(state,nullptr);
    originalPrimitive(self,stream,backBeforeFront,flags);
#if defined(_M_IX86)
    DeviceBoardDepth::renderer.restore();
#endif
    menuBorderMask.Restore();
    uiWheel=previousWheel;
    uiDeviceNotice=priorNotice;
    uiDeviceCode=priorCode;
    uiLensMarkings=false;uiReaderDraw=false;
    if(movedMovie){memcpy(state+0x500,readerSaved,64);state[0x544]=1;}
    if(markingsDraw){memcpy(state+0x500,markingsSaved,64);state[0x544]=1;++markingsLensDrawn;}
    HandBand::renderer.Restore();
    if(handHud) {
        // The engine's buffer now holds this draw's X row: learn the region's
        // ratio from it, then put World back before the matrices are rebuilt.
        // Not from a reader draw (its X row is the reader's, not a HUD piece's).
        if(!movedMovie)HudIsolationCheck::Learn(self);
        HudIsolationCheck::RestoreWorld(handFix);
        HudIsolationCheck::HandStatus();
    }
    uiDrawing=previousUI;uiSnapshot=previousSnapshot;uiHandTag=previousHand;
    uiHandOriginValid=previousOriginValid;memcpy(uiHandOrigin,previousOrigin,sizeof(previousOrigin));
    uiHandShift=previousShift;uiHandRatio=previousRatio;
    state[0x546]=1;originalMatrices(state);
    ++hudDraws;
}
void __cdecl StereoHook(float* projection,bool firstEye,float width,float plane) {
    if(drawing.active && std::abs(projection[11]-1.f)<0.001f && std::abs(projection[15])<0.001f) {
        unsigned eye=firstEye?0:1;
        auto source=CameraMath::Load(projection);
        auto p=effectsFix&&eyeViewFix?CameraMath::EyeFrustum(source,drawing.tracking,eye):CameraMath::EyeProjection(source,drawing.tracking,eye,drawing.scale);
#if defined(_M_IX86)
        DevicePass::stereo(eye,p.m);
        if(DeviceBoardDepth::scene.key.tag)DeviceBoardDepth::scene.player[eye]={p.m[10],p.m[14]};
#endif
        if(DeviceTrace::live())DeviceTrace::projection(eye,unsigned(drawing.tracking.id),drawing.deviceTag,
            effectsFix&&eyeViewFix,source.m,p.m);
        memcpy(projection,p.m,64);drawnEyes|=1u<<eye;
        if(!scopeLensPass){std::lock_guard lock(stateMutex);++stereoCalls;}
    } else originalStereo(projection,firstEye,width,plane);
}
// Lens scope probe. Before the left eye's replay of each scene, while the immersive
// scope is up: replay the scene once more (the left eye's projection, so with
// today's scope camera it is the view along the gun), keep what it drew, then let
// the game's own left-eye replay run as usual. The game already replays a scene
// over whatever the previous replay left in the eye target (the right eye of the
// scene before), so an extra replay ahead of it leaves the same kind of leftovers.
// The game copies the eye from the texture behind [renderer+0x10cec]+0x14
// (0x54cb20: CopySubresourceRegion's source), read here the same way.
void __fastcall ReplayHook(void* self,void*,void* target,uint32_t flags) {
    if(reinterpret_cast<uintptr_t>(_ReturnAddress())!=VA(0x53a4ad)){originalReplay(self,target,flags);return;}
    // Mode 1: while the immersive scope is up. Mode 2: while a scoped gun is held outside
    // the scope, the extra replay is drawn from the gun's scope (ScopeLens.h).
    const bool gun=scopeLensOn||scopeLensProbeMode==2;const bool probe=scopeLensProbe;
    bool scoped;float turnedDegrees{},offsetMetres{};
    {
        std::lock_guard lock(stateMutex);
        scoped=gun?(current.scopeValid&&!PausedHandsLocked()):immersiveScopeActive;
        if(gun&&scoped) {
            const auto& h=current.tracking.head;const auto& s=current.scopeEye.pose;
            const auto r=CameraMath::Multiply(CameraMath::Inverse(h.orientation),s.orientation);
            turnedDegrees=2*std::acos(std::min(1.f,std::abs(r.w)))*57.29578f;
            const float dx=s.position.x-h.position.x,dy=s.position.y-h.position.y,dz=s.position.z-h.position.z;
            offsetMetres=std::sqrt(dx*dx+dy*dy+dz*dz);
        }
    }
    static auto& runtime=*new ScopeLensProbe::Runtime; // never destroyed: the device may be gone at exit
    static uint64_t lastFrame=~0ull;static unsigned scene{},scopedFrames{},captures{},captureScenes{};
    static bool wasScoped{},capturing{};static unsigned lines{};
    if(!scoped){wasScoped=false;originalReplay(self,target,flags);return;}
    // 0x54cb20 runs on this object (ecx=[renderer+0x10cec]) and uses the context at [[object+0x68]+0x111580].
    auto object=*reinterpret_cast<unsigned char**>(static_cast<unsigned char*>(target)-0xc14+0x10cec);
    auto owner=object?*reinterpret_cast<unsigned char**>(object+0x68):nullptr;
    auto ctx=owner?*reinterpret_cast<ID3D11DeviceContext**>(owner+0x111580):nullptr;
    auto device=*reinterpret_cast<unsigned char**>(VA(0x12ab940));
    auto state=device?*reinterpret_cast<unsigned char**>(device+0x150):nullptr;
    if(!ctx||!state){originalReplay(self,target,flags);return;}
    FILE* log{};
    if(scopeLensProbeLog && lines<1500 && !fopen_s(&log,"DeusExHRVR-scope-lens-probe.log",lines?"a":"w") && log && !lines)
        fprintf(log,"# lens scope probe mode %d: one extra replay of each scene before the left eye %s. Times are GPU milliseconds per frame, summed over the scenes.\n",
            scopeLensProbeMode,gun?"from the gun's scope while a scoped gun is held outside the scope":"while the immersive scope is up");
    const uint64_t frame=frameId.load();
    if(frame!=lastFrame) {
        if(!wasScoped){scopedFrames=0;if(log){fprintf(log,"scope entered frame=%llu\n",frame);++lines;}}
        wasScoped=true;lastFrame=frame;scene=0;++scopedFrames;
        if(capturing&&log){fprintf(log,"capture %u done: %u scenes\n",captures,captureScenes);++lines;}
        // Mode 2 takes its second picture about four seconds into the same hold.
        capturing=scopeLensProbeImages && captures<2 && (scopedFrames==45 || (gun && scopedFrames==405));
        if(capturing){
            ++captures;captureScenes=0;
            if(log&&gun){fprintf(log,"capture %u gun view turned %.1f deg from the head's, scope %.2f m from the head\n",captures,turnedDegrees,offsetMetres);++lines;}
        }
        if(probe){runtime.BeginFrame(ctx,frame,log);if(log)++lines;}
    }
    const unsigned index=scene++;
    // The eye flag is already 1 (the game set it just before this call).
    if(probe)runtime.Mark(true,index,false);
    lensPending.ready=false;
    LARGE_INTEGER replayStart{},replayEnd{};QueryPerformanceCounter(&replayStart);
    scopeLensPass=true;scopeLensGun=gun;originalReplay(self,target,flags);scopeLensPass=false;scopeLensGun=false;
    QueryPerformanceCounter(&replayEnd);scopeReplayTicks.fetch_add(uint64_t(replayEnd.QuadPart-replayStart.QuadPart));scopeReplays.fetch_add(1);
    if(probe)runtime.Mark(true,index,true);
    ID3D11Resource* drawn{};
    using Get=void*(__thiscall*)(void*);
    if(auto eyeTarget=*reinterpret_cast<void**>(object+0x14)) {
        auto wrapper=static_cast<unsigned char*>(reinterpret_cast<Get>((*reinterpret_cast<void***>(eyeTarget))[0])(eyeTarget));
        if(wrapper)drawn=static_cast<ID3D11Resource*>(reinterpret_cast<Get>((*reinterpret_cast<void***>(wrapper+4))[0])(wrapper+4));
    }
    if(scopeLensOn && drawn && lensPending.ready && lensDraw.Keep(ctx,drawn)) {
        std::lock_guard lock(lensMutex);lensFrame=lensPending;
    }
    // Step 4: one picture of the lens view per gun, 2.5 s after its scope markings were first
    // given while the lens showed (after the move is learned; at most 8 a launch).
    if(scopeLensMarkings && scopeLensMarkingsImages && drawn) {
        static unsigned saved{};static uint32_t savedKeys[8]{};
        const uint32_t k=markingsKey.load();bool seen=false;
        for(unsigned i=0;i<saved;i++)seen=seen||savedKeys[i]==k;
        if(k && !seen && saved<8 && GetTickCount64()>markingsSince.load()+2500) {
            savedKeys[saved++]=k;runtime.Attach(ctx);
            char path[96];snprintf(path,sizeof(path),"DeusExHRVR-scope-markings-%04x.bmp",k);
            const bool ok=runtime.Save(drawn,path,nullptr);
            MarkingsLog("%llu picture %s ok=%d\n",GetTickCount64(),path,int(ok));
        }
    }
    if(capturing && drawn) {
        if(log && index==0) {
            ID3D11RenderTargetView* rtv{};ctx->OMGetRenderTargets(1,&rtv,nullptr);
            ID3D11Resource* bound{};if(rtv){rtv->GetResource(&bound);rtv->Release();}
            fprintf(log,"capture %u frame=%llu eyeSource=%p boundTarget0=%p same=%d\n",captures,frame,(void*)drawn,(void*)bound,int(drawn==bound));++lines;
            if(bound)bound->Release();
        }
        char path[96];snprintf(path,sizeof(path),"DeusExHRVR-scope-lens-probe-%u-%02u.bmp",captures,index);
        runtime.Save(drawn,path,log);if(log)++lines;
        ++captureScenes;
    }
    // Make the game rebuild the left eye's projection, as its own SetEye(1) did.
    using SetEye=void(__thiscall*)(void*,uint32_t);
    reinterpret_cast<SetEye>(VA(0x5507a0))(state,1);
    if(probe)runtime.Mark(false,index,false);
    originalReplay(self,target,flags);
    if(probe)runtime.Mark(false,index,true);
    if(capturing && drawn && captures==1) {
        // The first capture also keeps each scene's own left eye, to compare with the extra replay.
        char path[96];snprintf(path,sizeof(path),"DeusExHRVR-scope-lens-probe-%u-%02u-eye.bmp",captures,index);
        runtime.Save(drawn,path,nullptr);
    }
    if(log)fclose(log);
}
// Local patch (level in-game menu): while the in-game menu or a loading/briefing
// screen is up the game stops updating its camera, so every frame reuses the last
// head pose, pitch and roll included, and the screen (a head-relative plane) is
// pinned at that tilt. Once the pose is frozen, turn it about the head to heading
// only, the same as LevelReference, and rebuild the camera from the last update's
// inputs. The eyes keep their offsets from the head, the game world stays where it
// is and the screen comes out level. Runs under stateMutex, once per frozen pose.
void LevelFrozenView(uint64_t frame) {
    if(MenuViewLocked()){updatedSincePresent=false;presentsWithoutUpdate=0;return;}
    // Time spent choosing a weapon must not trigger loading-screen leveling
    // on the first present after release, before the camera has resumed.
    if(updatedSincePresent || !current.active || (wheelOpen&&wheelHandsPending))presentsWithoutUpdate=0;
    else ++presentsWithoutUpdate;
    updatedSincePresent=false;
    if(!levelMenu || !current.active || current.leveled)return;
    if(wheelOpen)return; // the wheel pauses gameplay; leave the view as it is
    bool menu=gameMenuOpen;
    // The in-game menu is known to be open: level at once. Anything else must stay
    // frozen for a while first, so a brief stall in gameplay is left alone.
    if(presentsWithoutUpdate<(menu?1u:frozenLevelFrames))return;
    uint64_t id=current.tracking.id;
    auto& t=current.tracking;
    auto fwd=CameraMath::Rotate(t.head.orientation,{0,0,-1}),right=CameraMath::Rotate(t.head.orientation,{1,0,0});
    double pitch=std::asin(std::clamp(double(fwd.y),-1.,1.))*180/3.14159265358979;
    double roll=std::asin(std::clamp(double(right.y),-1.,1.))*180/3.14159265358979;
    auto level=LevelHeading(t.head.orientation);
    auto turn=CameraMath::Multiply(level,CameraMath::Inverse(t.head.orientation));
    const auto head=t.head.position;
    for(auto& e:t.eyes) {
        auto offset=CameraMath::Rotate(turn,{e.pose.position.x-head.x,e.pose.position.y-head.y,e.pose.position.z-head.z});
        e.pose.position={head.x+offset.x,head.y+offset.y,head.z+offset.z};
        e.pose.orientation=CameraMath::Multiply(turn,e.pose.orientation);
    }
    t.head.orientation=level;
    current.tiltedWorld=current.world;
    current.world=CameraMath::HeadWorld(lastRenderBase,reference,t.head,current.scale);
    current.view=CameraMath::InverseRigid(current.world);
    current.manager=lastManagerRaw;
    for(int col=0;col<3;col++) {
        float scale=0;for(int row=0;row<3;row++)scale+=current.manager.m[row*4+col]*lastOldView.m[row*4+col];
        for(int row=0;row<3;row++)current.manager.m[row*4+col]=current.view.m[row*4+col]*scale;
        current.manager.m[12+col]+=(current.view.m[12+col]-lastOldView.m[12+col])*scale;
    }
    current.leveled=true;
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
        fprintf(f,"levelMenu frame=%llu pose=%llu reason=%s removedPitch=%.1f removedRoll=%.1f\n",frame,id,menu?"menu":"frozen",pitch,roll);fclose(f);
    }
}
#if defined(_M_IX86)
// Local patch (level in-game menu, reader buttons): the in-game menu
// (map/objectives/inventory), the e-reader and the news reader are the game's
// NsGameMenu, NsIReader and NsNewsReader movie controllers: Scaleform screens, not
// IMenu classes (title, pause, ending, making-of) that ScreenMode can see. Hook
// their activate/deactivate (vtable slots 4/5, found through the game's RTTI) to
// know when they are open. Each hook is a pass-through: it saves every register
// and flag, notes the event, restores them and jumps into the original function,
// so it cannot disturb the function's arguments or calling convention. Every
// target is verified and hooked on its own: a mismatch skips only that hook and
// never affects the camera hooks. Verification bytes stop before any absolute
// address, which ASLR relocates.
struct ScreenHook {uintptr_t address;const char* name;const char* event;const char* bytes;size_t length;};
const ScreenHook screenHooks[]={
    {0x7e8630,"GameMenu","open","\x53\x56\xbb\x01\x00\x00\x00",7},{0x7e8be0,"GameMenu","close","\x53\x56\x8b\xf1\x8b\x4e\x30",7},
    {0x7f08c0,"IReader","open","\x83\xec\x30\x53\x56\x8b\xf1",7},{0x7f0530,"IReader","close","\x83\xec\x30\x53\x56\x8b\xf1\x57",8},
    {0x7f7e70,"NewsReader","open","\x83\xec\x20\x53\x56\x8b\xf1",7},{0x7f76c0,"NewsReader","close","\x83\xec\x20\x53\x56\x8b\xf1\x33",8},
    // The weapon wheel (hold Y for the quick inventory) is NsQuickSelector. It pauses
    // the game with the camera stopped, which otherwise looks exactly like a loading
    // screen: the view would be leveled and the buttons would switch layout, so the
    // held button that opened the wheel would stop being held and the wheel would
    // close. While it is open the view and the gameplay layout are kept.
    // Measured 2026-09-19: NsMenuWheel never opens on this build, and
    // NsAugmentationWheel opens once at startup and never closes (it is a permanent
    // HUD element), so neither may be treated as a pause.
    {0x7fe860,"QuickSelector","open","\x83\xec\x24\x56\x57\x8b\xf1\xe8",8},{0x7fe670,"QuickSelector","close","\xe8\x2b\x29\xfc\xff\x6a\x00\x68",8},
    // DeviceScreen::Page order. Observe entry/exit only, never replace a movie command.
    {0x7f0b50,"Keypad","open","\x83\xec\x10\x56\x8b\xf1\xe8\xc5",8},{0x7f0a40,"Keypad","close","\x56\x8b\xf1\x56\xe8\x37\x82\xfe",8},
    {0x7f1ee0,"Login","open","\x56\x8b\xf1\xe8\x38\xe7\xfc\xff",8},{0x7f1610,"Login","close","\x56\x8b\xf1\x56\xe8\x67\x76\xfe",8},
    {0x7e4790,"Terminal","open","\x83\xec\x10\x56\x57",5},{0x7e4140,"Terminal","close","\x56\x8b\xf1\x56\xe8\x37\x4b\xff",8},
    {0x7e5730,"Emails","open","\x83\xec\x10\x56\x8b\xf1\xe8\xe5",8},{0x7e5070,"Emails","close","\x83\xec\x10\x56\x8b\xf1\x57\x8d",8},
    {0x7ea010,"Hacking","open","\x53\x56\x57\x8b\xf1\xe8\x06\x66",8},{0x7ea2d0,"Hacking","close","\x56\x8b\xf1\x57\x8b\xbe\x94\x00",8},
    {0x80bb50,"SecurityHub","open","\x83\xec\x40\x56\x8b\xf1\xe8\xc5",8},{0x80aa80,"SecurityHub","close","\x56\x8b\xf1\xc7\x46\x30\x00\x00",8},
    {0x80dbf0,"Shop","open","\x56\x8b\xf1\xe8\x28\x2a\xfb\xff",8},{0x80dc80,"Shop","close","\x56\x8b\xf1\x57\x56\xe8\xf6\xaf",8},
    {0x7d9160,"AlarmPanel","open","\x83\xec\x10\x56\x57\x6a\x00\x8b",8},{0x7d8d60,"AlarmPanel","close","\x56\x8b\xf1\x56\xe8\x17\xff\xff",8},
};
constexpr int screenHookCount=int(sizeof(screenHooks)/sizeof(screenHooks[0]));
static_assert(screenHookCount==8+2*int(DeviceScreen::Page::Count));
void* screenOriginals[screenHookCount]{};
void __cdecl NoteScreen(int index,void* self) {
    bool open=index%2==0;
    if(index>=8){
        const auto page=DeviceScreen::Page((index-8)/2);
        DeviceScreen::session.movie(page,open,self);
        if(page==DeviceScreen::Page::Shop&&self){
            const auto serial=DeviceScreen::session.serial.load();
            if(open)ShopLog::open(serial);
            else if(!DeviceScreen::session.owners[unsigned(page)])ShopLog::close(serial);
        }
        DeviceStatus::event(DeviceStatus::Page,unsigned(frameId.load()),0,unsigned((index-8)/2),open);
        if(DeviceTrace::live())DeviceTrace::page(DeviceScreen::session.serial.load(),(index-8)/2,open,self,DeviceTrace::owners());
        return;
    }
    if(index<2) {
        if(open) {
            wchar_t config[MAX_PATH]{};
            const DWORD length=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
            hideMenuBorder=length && length<MAX_PATH && GetPrivateProfileIntW(L"VR",L"GameMenuHideBorder",1,config)!=0;
            menuBorderDraws[0]=0;menuBorderDraws[1]=0;
            const bool live=self && length && length<MAX_PATH && !wheelOpen &&
                GetPrivateProfileIntW(L"VR",L"GameMenuLiveView",1,config)!=0;
            if(!wheelOpen)wheelHandsPending=wheelHeadPending=false;
            if(live)BeginTrackedPause();
            menuLiveFrames=0;menuBlurSkipped=0;
            menuLivePending=live;
            menuNoBlur=live&&GetPrivateProfileIntW(L"VR",L"GameMenuNoBlur",1,config)!=0;
            menuOwner=self;
        }else{
            if(menuOwner&&menuOwner!=self)return;
            menuOwner=nullptr;
            DeviceSurface::forgetBoard();
        }
        gameMenuOpen=open;
    }
    else if(index<6) {
        if(open) {
            const bool left=GamepadBridge::LastInteractWasLeft();
            const int kind=index<4?1:2;
            const auto now=GetTickCount64();
            const auto generation=readerSession.open(ReaderSession::Source::Controller,self,kind,left,now);
            if(generation){
                BeginReaderDepth(generation,kind);
                readerLeftHand=left;readerKind=kind;readerOpenTick=now;readerController=self;
                readerOpen=true;
                if(kind==1)SecretaryExperiment::BoundaryRuntime::OrdinaryBook(true,self,generation,left);
            }
        } else {
            const auto closing=readerSession.state();
            if(ReaderClosed(self)){
                ReaderSession::depthTag=0;
                readerOpen=false;
                if(closing.kind==1)SecretaryExperiment::BoundaryRuntime::OrdinaryBook(false,self,closing.generation,closing.left);
            }
        }
    }
    else NoteWheel(open,self);
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
        fprintf(f,"screen %s %s self=%p frame=%llu",screenHooks[index].name,screenHooks[index].event,self,frameId.load());
        if(index==1 && DiagnosticOptions::hands)
            fprintf(f," hideBorder=%d borderDraws=%u,%u",int(hideMenuBorder.load()),menuBorderDraws[0].load(),menuBorderDraws[1].load());
        if(index==1 && menuLivePending && DiagnosticOptions::hands)
            fprintf(f," liveViews=%u sceneFrames=%u mixedPoses=%u missingEye=%u handPoses=%u gunDrawsHidden=%u blurSkipped=%u",
                menuLiveFrames.load(),wheelSceneFrames.load(),wheelMixedPoses.load(),wheelMissingEye.load(),
                wheelHandPoses.load(),wheelGunHidden.load(),menuBlurSkipped.load());
        if(open && index>=2 && index<6)fprintf(f," leftHand=%d",int(readerLeftHand.load()));
        if(!open && index>=2 && index<6)fprintf(f," gunDrawsHidden=%llu",(unsigned long long)readerGunHidden.exchange(0));
        if(index==7 && wheelHandsPending && DiagnosticOptions::hands){
            fprintf(f," wheelSamples=%u handPoses=%u gunDrawsHidden=%u",wheelSamples.load(),wheelHandPoses.load(),wheelGunHidden.load());
            const auto& s=wheelMovie.stats;
            fprintf(f," handWheel=%s left=%d cm=%.0f updates=%u stage=%.1f,%.1f,%.1f,%.1f eyes=%u,%u failed=%u weapons=%d/%d peakCm=%.1f polls=%u stick=%d movie=%d axes=%.2f,%.2f",
                wheelMovie.mode,int(wheelMovie.left),100*s.draw.anchor.diameter,wheelMovie.updates,
                s.draw.stage.x,s.draw.stage.y,s.draw.stage.width,s.draw.stage.height,s.placed[0],s.placed[1],s.failed,
                s.layout.weapons,s.layout.total,100*s.reach.peak,s.reach.sent,int(s.reach.stick),wheelMovie.selected,wheelMovie.axisX,wheelMovie.axisY);
            fprintf(f," initial=%s views=%u legend=%u,%u backgroundSkipped=%u anchorMs=%llu path=%d",
                s.initial,s.views,s.labels[0],s.labels[1],s.backgrounds,s.started-s.opened,int(wheelMovie.pathSeen));
            fprintf(f," blurSkipped=%u sceneFrames=%u mixedPoses=%u missingEye=%u",wheelMovie.blurSkipped,
                wheelSceneFrames.load(),wheelMixedPoses.load(),wheelMissingEye.load());
        }
        fprintf(f,"\n");fclose(f);
    }
}
#define SCREEN_STUB(n) __declspec(naked) void ScreenStub##n() { \
    __asm pushad __asm pushfd __asm push ecx __asm push n __asm call NoteScreen __asm add esp,8 \
    __asm popfd __asm popad __asm jmp dword ptr [screenOriginals+n*4] }
SCREEN_STUB(0) SCREEN_STUB(1) SCREEN_STUB(2) SCREEN_STUB(3) SCREEN_STUB(4) SCREEN_STUB(5)
SCREEN_STUB(6) SCREEN_STUB(7)
SCREEN_STUB(8) SCREEN_STUB(9) SCREEN_STUB(10) SCREEN_STUB(11) SCREEN_STUB(12) SCREEN_STUB(13) SCREEN_STUB(14) SCREEN_STUB(15)
SCREEN_STUB(16) SCREEN_STUB(17) SCREEN_STUB(18) SCREEN_STUB(19) SCREEN_STUB(20) SCREEN_STUB(21) SCREEN_STUB(22) SCREEN_STUB(23)
#undef SCREEN_STUB

// Only the QuickSelector update loads gamemenu here. Do not intercept
// the shared effect manager or change the effect used by other screens.
void* originalWheelEffectLoad{};
uintptr_t wheelEffectTest{};
bool __cdecl SkipWheelBlur(void* self){
    if(!wheelMovie.SkipBlur(self,wheelOpen&&wheelHeadPending&&!gameMenuOpen&&!readerOpen))return false;
    if(DiagnosticOptions::hands)++wheelMovie.blurSkipped;
    return true;
}
// ESI is the opening controller. Replace just MOV EAX,[EAX+19Ch] with
// a null result. The original TEST/JZ continues to the normal movie and
// selection update, with no change to the stack or floating-point state.
__declspec(naked) void WheelEffectLoadStub(){
    __asm {
        pushad
        pushfd
        push esi
        call SkipWheelBlur
        add esp,4
        test al,al
        jnz clearEffect
        popfd
        popad
        jmp dword ptr [originalWheelEffectLoad]
    clearEffect:
        popfd
        popad
        xor eax,eax
        jmp dword ptr [wheelEffectTest]
    }
}
bool InstallWheelEffectLoad(){
    // Check both sides of the loader-relocated manager address, including
    // the null branch destination, effect call and following movie update.
    const uintptr_t manager=VA(0x1c90258);
    if(memcmp((void*)VA(0x7fe910),"\x56\x6a\x01\x8b\xf1\xe8\x46\x02\x02\x00\x83\xc4\x04\x85\xc0\x74\x1c\x8b\x80\x9c\x01\x00\x00\x85\xc0\x74\x12\xd9\xe8\x51\x8b\x0d",32)||
       memcmp((void*)VA(0x7fe930),&manager,sizeof(manager))||
       memcmp((void*)VA(0x7fe934),"\xd9\x1c\x24\x50\xe8\x33\x70\xf2\xff\xd9\x44\x24\x08\x51\x8b\xce\xd9\x1c\x24\xe8\x74\x1d\xfc\xff",24))return false;
    auto wheelLoad=reinterpret_cast<void*>(VA(0x7fe921));
    wheelEffectTest=VA(0x7fe927);
    if(MH_CreateHook(wheelLoad,(void*)&WheelEffectLoadStub,&originalWheelEffectLoad)!=MH_OK)return false;
    if(MH_EnableHook(wheelLoad)==MH_OK)return true;
    MH_RemoveHook(wheelLoad);
    return false;
}
// NsGameMenu has its own update and fade weight. Use its no-effect path
// only for the open tabbed controller. Keep its fade and movie update intact.
void* originalMenuEffectLoad{};
uintptr_t menuEffectTest{};
bool __cdecl SkipMenuBlur(void* self){
    if(!self||self!=menuOwner||!gameMenuOpen||!menuLivePending||!menuNoBlur||wheelOpen||readerOpen)return false;
    ++menuBlurSkipped;
    return true;
}
__declspec(naked) void MenuEffectLoadStub(){
    __asm {
        pushad
        pushfd
        push esi
        call SkipMenuBlur
        add esp,4
        test al,al
        jnz noMenuEffect
        popfd
        popad
        jmp dword ptr [originalMenuEffectLoad]
    noMenuEffect:
        popfd
        popad
        xor eax,eax
        jmp dword ptr [menuEffectTest]
    }
}
bool InstallMenuEffectLoad(){
    // Verify ESI=self, the resource lookup, relocated manager and both
    // original branches to the movie update before touching the six-byte load.
    const uintptr_t manager=VA(0x1c90258);
    if(memcmp((void*)VA(0x7e84f0),"\x51\x53\x56\x8b\xf1\x80\x7e\x41\x00",9)||
       memcmp((void*)VA(0x7e858d),"\x6a\x01\xe8\xcc\x65\x03\x00\x83\xc4\x04\x85\xc0\x74\x1d\x8b\x80\x9c\x01\x00\x00\x85\xc0\x74\x13\xd9\x46\x44\x51\x8b\x0d",30)||
       memcmp((void*)VA(0x7e85ab),&manager,sizeof(manager))||
       memcmp((void*)VA(0x7e85af),"\xd9\x1c\x24\x50\xe8\xb8\xd3\xf3\xff\xd9\x44\x24\x10\x51\x8b\xce\xd9\x1c\x24\xe8\xf9\x80\xfd\xff",24))return false;
    auto load=reinterpret_cast<void*>(VA(0x7e859b));
    menuEffectTest=VA(0x7e85a1);
    if(MH_CreateHook(load,(void*)&MenuEffectLoadStub,&originalMenuEffectLoad)!=MH_OK)return false;
    if(MH_EnableHook(load)==MH_OK)return true;
    MH_RemoveHook(load);
    return false;
}
void InstallScreenHooks() {
    void* stubs[]={(void*)&ScreenStub0,(void*)&ScreenStub1,(void*)&ScreenStub2,(void*)&ScreenStub3,
                   (void*)&ScreenStub4,(void*)&ScreenStub5,(void*)&ScreenStub6,(void*)&ScreenStub7,
                   (void*)&ScreenStub8,(void*)&ScreenStub9,(void*)&ScreenStub10,(void*)&ScreenStub11,
                   (void*)&ScreenStub12,(void*)&ScreenStub13,(void*)&ScreenStub14,(void*)&ScreenStub15,
                   (void*)&ScreenStub16,(void*)&ScreenStub17,(void*)&ScreenStub18,(void*)&ScreenStub19,
                   (void*)&ScreenStub20,(void*)&ScreenStub21,(void*)&ScreenStub22,(void*)&ScreenStub23};
    static_assert(sizeof(stubs)/sizeof(stubs[0])==screenHookCount,"one stub per screen hook");
    FILE* f{};if(fopen_s(&f,"DeusExHRVR-camera.log","a"))f=nullptr;
    for(int i=0;i<screenHookCount;i++) {
        auto& h=screenHooks[i];auto target=reinterpret_cast<void*>(VA(h.address));
        const char* result="hooked";
        if(memcmp(target,h.bytes,h.length))result="skipped: unexpected bytes";
        else if(MH_CreateHook(target,stubs[i],&screenOriginals[i])!=MH_OK)result="skipped: create failed";
        else if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);screenOriginals[i]=nullptr;result="skipped: enable failed";}
        if(f)fprintf(f,"screen hook %s %s at 0x%x: %s\n",h.name,h.event,unsigned(h.address),result);
    }
    deviceHooksReady=std::all_of(screenOriginals+8,screenOriginals+screenHookCount,[](void* target){return target!=nullptr;});
    const bool wheelEffect=screenOriginals[6]&&screenOriginals[7]&&InstallWheelEffectLoad();
    if(f&&DiagnosticOptions::hands)fprintf(f,"QuickSelector blur hook: %s\n",wheelEffect?"hooked":"skipped");
    const bool menuEffect=screenOriginals[0]&&screenOriginals[1]&&InstallMenuEffectLoad();
    if(f&&DiagnosticOptions::hands)fprintf(f,"GameMenu blur hook: %s\n",menuEffect?"hooked":"skipped");
    if(f)fclose(f);
}
#endif
// The launch-frame hook (0x763D90) serves both the throw log and player
// projectiles; installed once, by whichever needs it first.
bool InstallLaunchFrameHook() {
    static bool hooked{},tried{};
    if(tried)return hooked;
    tried=true;
    auto target=reinterpret_cast<void*>(VA(ThrowAim::launchFrame));
    hooked=!memcmp(target,ThrowAim::launchFrameBytes,sizeof(ThrowAim::launchFrameBytes)) &&
        MH_CreateHook(target,reinterpret_cast<void*>(&LaunchFrameHook),reinterpret_cast<void**>(&originalLaunchFrame))==MH_OK;
    if(hooked && MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);hooked=false;}
    return hooked;
}
void Install() {
    const auto image=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if(!image)return;
    auto candidate=[image](uintptr_t preferred){return reinterpret_cast<const void*>(image+preferred-0x400000);};
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(image+dos->e_lfanew);
    const unsigned char updateBytes[]={0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x34};
    const unsigned char sceneBytes[]={0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x64};
    bool supported=nt->FileHeader.TimeDateStamp==0x52840914 && nt->OptionalHeader.SizeOfImage==0x1c54000;
    supported=supported&&!memcmp(candidate(0x6a15c0),updateBytes,sizeof(updateBytes))&&
        !memcmp(candidate(0x53a5b0),sceneBytes,sizeof(sceneBytes));
    if(!supported)return; // Probe and other executable versions are never patched.
    auto init=MH_Initialize();if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return;
    struct Hook {uintptr_t address;void* hook;void** original;const char* bytes;size_t length;};
    Hook hooks[]={
        {0x6a15c0,(void*)&UpdateHook,(void**)&originalUpdate,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x34",9},
        {0x53a5b0,(void*)&CreateHook,(void**)&originalCreate,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x64",9},
        {0x6a00f0,(void*)&WorldHook,(void**)&originalWorld,"\x8b\x49\x30\x8b\x01",5},
        {0x6a0100,(void*)&ViewHook,(void**)&originalView,"\x8b\x49\x30\x8b\x01",5},
        {0x6a0110,(void*)&ManagerHook,(void**)&originalManager,"\x8d\x81\xb0\x13\x00\x00\xc3",7},
        {0x546520,(void*)&DrawHook,(void**)&originalDraw,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x34",9},
        {0x51ebf0,(void*)&StereoHook,(void**)&originalStereo,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x1c\x01\x00\x00",12},
        {0x532c70,(void*)&PrimitiveHook,(void**)&originalPrimitive,"\x83\xec\x20\x53\x8b\x5c\x24\x28",8},
        {0x550930,(void*)&MatricesHook,(void**)&originalMatrices,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x84\x00\x00\x00",12}
        ,{0x545cf0,(void*)&UniformsHook,(void**)&originalUniforms,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x04\x02\x00\x00",12}
        ,{0x552130,(void*)&RenderStateHook,(void**)&originalRenderState,"\x56\x8b\xf1\x80\x7e\x19\x00",7}
        ,{0x986cd0,(void*)&VideoCreateHook,(void**)&originalVideoCreate,"\x33\xc0\x56\x8b\xf1",5}
        ,{0x986b40,(void*)&VideoDestroyHook,(void**)&originalVideoDestroy,"\x56\x8b\xf1\x57",4}
        ,{0x71bb20,(void*)&BillboardsHook,(void**)&originalBillboards,"\x55\x8b\xec\x83\xe4\xf0",6}
        ,{0x74f3e0,(void*)&WeaponMuzzleHook,(void**)&originalWeaponMuzzle,"\x53\x56\x8b\xf1\x8b\x46\x78",7}
        ,{0x804a30,(void*)&ReticleTypeHook,(void**)&originalReticleType,"\x8b\x44\x24\x04\x85\xc0",6}
        ,{0x750dc0,(void*)&WeaponAimHook,(void**)&originalWeaponAim,"\x55\x8b\xec\x83\xe4\xf0",6}
        ,{0x720930,(void*)&ActorDrawHook,(void**)&originalActorDraw,"\x56\x8b\xf1\x8b\x46\x08",6}
        ,{0x723190,(void*)&WeaponDrawHook,(void**)&originalWeaponDraw,"\x8b\x44\x24\x08\x56",5}
        ,{0x60c200,(void*)&SkeletonHook,(void**)&originalSkeleton,"\x55\x8b\xec\x83\xe4\xf0",6}
        ,{0x4899d0,(void*)&AttachmentHook,(void**)&originalAttachment,"\x55\x8b\xec\x83\xe4\xf0",6}
        ,{0x5b1a70,(void*)&BoundsHook,(void**)&originalBounds,"\x55\x8b\xec\x83\xe4\xf0",6}
        ,{0x689b40,(void*)&SenseUpdateHook,(void**)&originalSenseUpdate,"\x55\x8b\xec\x83\xe4\xf0",6}
        ,{0x69fc90,(void*)&PlayerWorldHook,(void**)&originalPlayerWorld,"\x8d\x41\x40\xc3",4}
        ,{0x4aeae0,(void*)&InputAxisHook,(void**)&originalInputAxis,"\x80\x7c\x24\x08\x00",5}
    };
    for(auto& h:hooks)if(memcmp(candidate(h.address),h.bytes,h.length))return;
    // Present still runs after rejection. Publish the image only after all layout checks pass.
    base=image;
    bool enabled=true;
    for(auto& h:hooks)if(MH_CreateHook((void*)VA(h.address),h.hook,h.original)!=MH_OK){enabled=false;break;}
    if(enabled) {
        for(auto& h:hooks)MH_QueueEnableHook((void*)VA(h.address));enabled=MH_ApplyQueued()==MH_OK;
    }
    if(!enabled)for(auto& h:hooks){MH_DisableHook((void*)VA(h.address));MH_RemoveHook((void*)VA(h.address));}
#if defined(_M_IX86)
    if(enabled)InstallInteractionProbes();
    if(enabled)InstallQuickBarHooks();
    if(enabled)InstallTakedownHooks();
    if(enabled)InstallScreenHooks(); // after, and independent of, the camera hooks
    if(enabled) {
        // HandHud in [VR] (default 1): HUD on the hands (1) or the game's own (0).
        // The hooks are installed either way; the VR settings menu switches it live.
        wchar_t hudConfig[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,hudConfig,nullptr);
        TerminalKeyboard::Install(base,hudConfig);
        DeviceTrace::moveLogger=&DeviceLogger::move;
        DeviceTrace::restoreLogger=&DeviceLogger::restore;
        DeviceTrace::beforeCard=&DeviceCard::before;
        DeviceTrace::restoreCard=&DeviceCard::restore;
        InstallInstanceBuffer(hudConfig);
        if(DeviceTrace::enabled(hudConfig)||GetPrivateProfileIntW(L"VR",L"DeviceSurface",1,hudConfig))
            DeviceTrace::install(base);
        handHudSetting=GetPrivateProfileIntW(L"VR",L"HandHud",1,hudConfig)!=0;
        WristLayout::Read(hudConfig);
        HudIsolationCheck::Install(base,true,handHudSetting.load());
        HudIsolationCheck::afterUpdate=&MovieAfterUpdate;
    }
#endif
    wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    wchar_t scaleText[32];
    liveWorldScale.Request(WorldScaleConfig::Read(config));
    const float worldScale=liveWorldScale.BeginCamera();
    lockVerticalCamera=GetPrivateProfileIntW(L"VR",L"LockVerticalCamera",0,config)!=0;
    snapRealign=GetPrivateProfileIntW(L"VR",L"SnapRealign",1,config)!=0;
    dialogueContinuity=GetPrivateProfileIntW(L"VR",L"DialogueContinuity",1,config)!=0;
    bodyDirectionArrow=GetPrivateProfileIntW(L"VR",L"BodyDirectionArrow",0,config)!=0;
    physicalRotation=GetPrivateProfileIntW(L"VR",L"PhysicalRotation",1,config)!=0;
    standingEyeCm=PlayerPages::Read(config).eyeCm;
    walkStabilize=GetPrivateProfileIntW(L"VR",L"WalkStabilize",1,config)==1;
    walkPathFollow=PlayerPages::ReadPathFollow(config);
    independentTracking=GetPrivateProfileIntW(L"VR",L"IndependentTracking",0,config)==1;
    walkRecovery=GetPrivateProfileIntW(L"VR",L"WalkRecovery",1,config)!=0;
    walkSlideCredit=GetPrivateProfileIntW(L"VR",L"WalkSlideCredit",1,config)!=0;
    snapPositionFollow=GetPrivateProfileIntW(L"VR",L"SnapPositionFollow",1,config)!=0;
    physicalWalking=GetPrivateProfileIntW(L"VR",L"PhysicalWalking",1,config)!=0;
    PhysicalCrouch::enabled=GetPrivateProfileIntW(L"VR",L"PhysicalCrouch",0,config)==1;
    headCenteredTurning=GetPrivateProfileIntW(L"VR",L"HeadCenteredTurning",1,config)!=0;
    levelRecenter=GetPrivateProfileIntW(L"VR",L"LevelRecenter",1,config)!=0;
    levelMenu=GetPrivateProfileIntW(L"VR",L"LevelMenu",1,config)!=0;
    yawOnlyCamera=GetPrivateProfileIntW(L"VR",L"YawOnlyCamera",0,config)!=0;
    controllerHandsForceFallback=GetPrivateProfileIntW(L"VR",L"ControllerHandsForceFallback",0,config)!=0;
    fixedDialogueCamera=GetPrivateProfileIntW(L"VR",L"FixedDialogueCamera",0,config)!=0;
    if(enabled) {
        // Hooked on their own, like the screen hooks: a mismatch or failure only
        // turns this option off and never affects the camera hooks.
        const Hook conversation[]={
            {0x6bddb0,(void*)&ConversationTrackHook,(void**)&originalConversationTrack,"\x66\x8b\x44\x24\x04\xba\xff\xff\x00\x00",10},
            {0x6bed40,(void*)&ConversationExitHook0,(void**)&originalConversationExit[0],"\x83\xec\x08\x56\x8b\xf1\x80\x7e\x50\x00",10},
            {0x6bf3e0,(void*)&ConversationExitHook1,(void**)&originalConversationExit[1],"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x74\x53\x56\x8b\xf1\x80\x7e\x50\x00",17}};
        bool ok=true;
        for(auto& h:conversation)if(memcmp((void*)VA(h.address),h.bytes,h.length))ok=false;
        int created=0;
        if(ok)for(auto& h:conversation){if(MH_CreateHook((void*)VA(h.address),h.hook,h.original)!=MH_OK){ok=false;break;}++created;}
        if(ok)for(auto& h:conversation)if(MH_EnableHook((void*)VA(h.address))!=MH_OK)ok=false;
        if(!ok){for(int i=0;i<created;i++){MH_DisableHook((void*)VA(conversation[i].address));MH_RemoveHook((void*)VA(conversation[i].address));}fixedDialogueCamera=false;}
        dialogueHooksReady.store(ok);
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"conversation hooks: %s\n",ok?"hooked":"skipped");fclose(f);}
        // Optional and independent: a mismatch leaves normal DOF and the
        // existing conversation camera intact. Installed even if option is off
        // at startup, so the menu can enable it without a restart.
        auto dof=reinterpret_cast<void*>(VA(0x6a4a10));
        bool dofOk=false;
        if(ok && !memcmp(dof,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x38\x01\x00\x00",12) &&
            MH_CreateHook(dof,(void*)&AnimationDofHook,(void**)&originalAnimationDof)==MH_OK) {
            dofOk=MH_EnableHook(dof)==MH_OK;
            if(!dofOk)MH_RemoveHook(dof);
        }
        if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"dialogue DOF hook: %s\n",dofOk?"hooked":"skipped");fclose(f);}
    }
    // [VR] ScopeLensProbe=1 (default 0, DEV only): lens scope step 1 probe (ScopeLensProbe.h).
    // Off: the replay hook is not installed at all. Its own checks: the left-eye call
    // site, the set-eye function and the eye copy's object layout it relies on.
    scopeLensProbeMode=enabled?GetPrivateProfileIntW(L"VR",L"ScopeLensProbe",0,config):0;
    if(scopeLensProbeMode!=1&&scopeLensProbeMode!=2)scopeLensProbeMode=0;
    scopeLensProbe=scopeLensProbeMode!=0;
    scopeLensProbeLog=scopeLensProbe && GetPrivateProfileIntW(L"VR",L"ScopeLensProbeLog",1,config)!=0;
    scopeLensProbeImages=scopeLensProbe && GetPrivateProfileIntW(L"VR",L"ScopeLensProbeImages",1,config)!=0;
    // [VR] ScopeLens=1 (default 0): lens scope step 2b (ScopeLensDraw.h), on the same hook.
    scopeLensOn=enabled && GetPrivateProfileIntW(L"VR",L"ScopeLens",1,config)!=0;
    {const int ms=GetPrivateProfileIntW(L"VR",L"ScopeTrackingGrace",250,config);scopeControl.graceMs=uint32_t(ms>=0&&ms<=1000?ms:250);}
    {wchar_t text[32]{};GetPrivateProfileStringW(L"VR",L"ScopeStyle",L"Lens",text,32,config);scopeLensStyle=_wcsicmp(text,L"FullView")!=0;}
    scopeLensEyepiece=GetPrivateProfileIntW(L"VR",L"ScopeLensEyepiece",1,config)!=0;
    scopeLensPlacement=GetPrivateProfileIntW(L"VR",L"ScopeLensPlacement",1,config)!=0;
    scopeLensSteadyIni=GetPrivateProfileIntW(L"VR",L"ScopeLensSteady",1,config)!=0;
    {const int percent=GetPrivateProfileIntW(L"VR",L"ScopeLensSteadyStrength",200,config);scopeLensSteadyStrength=(percent>=0&&percent<=400?percent:200)/100.f;}
    scopeLensSteady=scopeLensSteadyIni&&scopeLensSteadyStrength.load()>0;
    scopeLensSteadyShots=GetPrivateProfileIntW(L"VR",L"ScopeLensSteadyShots",1,config)!=0;
    scopeLensMarkings=GetPrivateProfileIntW(L"VR",L"ScopeLensMarkings",1,config)!=0;
    scopeLensMarkingsImages=GetPrivateProfileIntW(L"VR",L"ScopeLensMarkingsImages",0,config)!=0;
    scopeLensMarkingsLensOnly=GetPrivateProfileIntW(L"VR",L"ScopeLensMarkingsLensOnly",1,config)!=0;
    scopeLensScreen=GetPrivateProfileIntW(L"VR",L"ScopeLensScreen",1,config)!=0;
    {const int degrees=GetPrivateProfileIntW(L"VR",L"ScopeLensScreenDegrees",30,config);scopeLensScreenDegrees=float(degrees>=10&&degrees<=60?degrees:30);}
    scopeLensNoSpread=scopeLensOn&&GetPrivateProfileIntW(L"VR",L"ScopeLensNoSpread",1,config)!=0;
    scopeLensHideObjectives=scopeLensOn&&GetPrivateProfileIntW(L"VR",L"ScopeLensHideObjectives",1,config)!=0;
    scopeLensKeepMarkings=GetPrivateProfileIntW(L"VR",L"ScopeLensKeepMarkings",1,config)!=0;
    scopeLensHideCrosshair=GetPrivateProfileIntW(L"VR",L"ScopeLensHideCrosshair",1,config)!=0;
    menuFacingLog=GetPrivateProfileIntW(L"VR",L"MenuFacingLog",0,config)!=0; // off by default since December 7
    throwLog=GetPrivateProfileIntW(L"VR",L"ThrowLog",0,config)!=0;
    projectileLog=GetPrivateProfileIntW(L"VR",L"ProjectileLog",0,config)!=0;
    menuTurnGuardOn=GetPrivateProfileIntW(L"VR",L"MenuTurnGuard",1,config)!=0;
    menuTurnGuardMs=std::min(1000u,unsigned(std::max(0,int(GetPrivateProfileIntW(L"VR",L"MenuTurnGuardMs",300,config)))));
    {const int percent=GetPrivateProfileIntW(L"VR",L"ScopeLensShadow",0,config);scopeLensShadow=(percent>=0&&percent<=100?percent:0)/100.f;}
    {const int percent=GetPrivateProfileIntW(L"VR",L"ScopeLensMarkingsScale",100,config);scopeLensMarkingsScale=(percent>=10&&percent<=400?percent:100)/100.f;}
    scopeLensLog=scopeLensOn && GetPrivateProfileIntW(L"VR",L"ScopeLensLog",0,config)!=0; // off by default since December 7
    {wchar_t text[32]{};GetPrivateProfileStringW(L"VR",L"ScopeLensEnlarge",L"2.5",text,32,config);
     const float value=static_cast<float>(_wtof(text));scopeLensEnlarge=std::isfinite(value)&&value>=1&&value<=6?value:2.5f;}
    if(scopeLensProbe||scopeLensOn) {
        const Hook replay[]={{0x521a90,(void*)&ReplayHook,(void**)&originalReplay,"\x56\x8b\x71\x04\x33\xc0\x85\xf6",8}};
        bool ok=!memcmp(reinterpret_cast<void*>(VA(0x53a4a5)),"\x83\xc1\x18\xe8\xe3\x75\xfe\xff\x8b\x8e\xec\x0c\x01\x00",14) &&
            !memcmp(reinterpret_cast<void*>(VA(0x5507a0)),"\x8a\x44\x24\x04\x56\x8b\xf1\x88\x86\xea\x05\x00\x00",13) &&
            !memcmp(reinterpret_cast<void*>(VA(0x54cb47)),"\x8b\x46\x68\x8b\x4e\x14\x8b\x11\x8b\xb8\x80\x15\x11\x00",14) &&
            !memcmp(reinterpret_cast<void*>(VA(replay[0].address)),replay[0].bytes,replay[0].length);
        if(ok)ok=MH_CreateHook((void*)VA(replay[0].address),replay[0].hook,replay[0].original)==MH_OK;
        if(ok && MH_EnableHook((void*)VA(replay[0].address))!=MH_OK){MH_RemoveHook((void*)VA(replay[0].address));ok=false;}
        if(!ok){scopeLensProbe=scopeLensProbeLog=scopeLensProbeImages=scopeLensOn=false;scopeLensProbeMode=0;}
        // Step 4 test: the reticle selector, only with the lens. Its own first bytes and the
        // reticle controller's call to it (0x805294, returning to 0x805299) must match.
        bool markingsHooked=false;
        if(scopeLensMarkings && scopeLensOn) {
            markingsHooked=!memcmp(reinterpret_cast<void*>(VA(0x761940)),"\x51\x8b\x01\x8b\x50\x20",6) &&
                !memcmp(reinterpret_cast<void*>(VA(0x805294)),"\xe8\xa7\xc6\xf5\xff\x89\x44\x24\x24",9) &&
                MH_CreateHook((void*)VA(0x761940),(void*)&ReticleSelectHook,(void**)&originalReticleSelect)==MH_OK;
            if(markingsHooked && MH_EnableHook((void*)VA(0x761940))!=MH_OK){MH_RemoveHook((void*)VA(0x761940));markingsHooked=false;}
        }
        if(!markingsHooked)scopeLensMarkings=false;
        // Step 4: the reticle controller's update (0x805230, ret 4), to move its movie off screen.
        bool lensOnlyHooked=false;
        if(markingsHooked && scopeLensMarkingsLensOnly) {
            lensOnlyHooked=!memcmp(reinterpret_cast<void*>(VA(0x805230)),"\x55\x8b\xec\x83\xe4\xf0\xd9\x45\x08",9) &&
                MH_CreateHook((void*)VA(0x805230),(void*)&ReticleUpdateHook,(void**)&originalReticleUpdate)==MH_OK;
            if(lensOnlyHooked && MH_EnableHook((void*)VA(0x805230))!=MH_OK){MH_RemoveHook((void*)VA(0x805230));lensOnlyHooked=false;}
        }
        if(!lensOnlyHooked)scopeLensMarkingsLensOnly=false;
        // Objective markers hidden while the lens shows: their controller's update 0x7FA730 (its
        // first bytes and its place in the controller's table must match).
        if(scopeLensOn&&scopeLensHideObjectives) {
            bool objectivesHooked=*reinterpret_cast<uint32_t*>(VA(0xabd25c+6*4))==VA(0x7fa730)&&
                !memcmp(reinterpret_cast<void*>(VA(0x7fa730)),"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x44\x03\x00\x00",12)&&
                MH_CreateHook((void*)VA(0x7fa730),(void*)&ObjectivesUpdateHook,(void**)&originalObjectivesUpdate)==MH_OK;
            if(objectivesHooked&&MH_EnableHook((void*)VA(0x7fa730))!=MH_OK){MH_RemoveHook((void*)VA(0x7fa730));objectivesHooked=false;}
            if(!objectivesHooked)scopeLensHideObjectives=false;
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"scope hide objectives: %s\n",objectivesHooked?"hooked":"not hooked");fclose(f);}
        }
        // Shot log and straight lens shots: the shot direction function 0x762E80 (cdecl; its first
        // bytes must match).
        if(scopeLensLog||scopeLensNoSpread) {
            bool shotHooked=!memcmp(reinterpret_cast<void*>(VA(0x762e80)),"\x53\x8b\xdc\x51\x83\xe4\xf0",7) &&
                !memcmp(reinterpret_cast<void*>(VA(0x7633de)),"\xe8\x9d\xfa\xff\xff",5) &&
                MH_CreateHook((void*)VA(0x762e80),(void*)&ShotSpreadHook,(void**)&originalShotSpread)==MH_OK;
            if(shotHooked && MH_EnableHook((void*)VA(0x762e80))!=MH_OK){MH_RemoveHook((void*)VA(0x762e80));shotHooked=false;}
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"scope shot hook: %s (log=%d noSpread=%d)\n",shotHooked?"hooked":"not hooked",int(scopeLensLog),int(scopeLensNoSpread));fclose(f);}
        }
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"scope lens probe: %s mode=%d log=%d images=%d lens=%d eyepiece=%d placement=%d steady=%d markings=%d lensOnly=%d markingsScale=%g screen=%d screenDegrees=%g noSpread=%d shadow=%g steadyStrength=%g steadyShots=%d keepMarkings=%d style=%s trackingGrace=%u hideCrosshair=%d menuFacingLog=%d menuTurnGuard=%d/%u enlarge=%g lensLog=%d\n",ok?"hooked":"skipped",scopeLensProbeMode,int(scopeLensProbeLog),int(scopeLensProbeImages),int(scopeLensOn),int(scopeLensEyepiece),int(scopeLensPlacement),int(scopeLensSteady),int(scopeLensMarkings),int(scopeLensMarkingsLensOnly),scopeLensMarkingsScale,int(scopeLensScreen),scopeLensScreenDegrees,int(scopeLensNoSpread),double(scopeLensShadow.load()),double(scopeLensSteadyStrength.load()),int(scopeLensSteadyShots),int(scopeLensKeepMarkings),scopeLensStyle.load()?"lens":"fullView",scopeControl.graceMs,int(scopeLensHideCrosshair),int(menuFacingLog),int(menuTurnGuardOn),menuTurnGuardMs,scopeLensEnlarge,int(scopeLensLog));fclose(f);}
    }
    bobTrace=GetPrivateProfileIntW(L"VR",L"BobTrace",0,config)!=0;
    // Optional stutter fix from HRDCfix (github.com/imring/HRDCfix, MIT).
    // 0x54c800 spin-waits on Sleep(1) while a busy flag is set. The game never
    // calls timeBeginPeriod, so each Sleep(1) can last a whole timer tick
    // (~15.6 ms, nearly two frames at 120 Hz); Sleep(0) only yields. Bytes
    // 13-16 hold Sleep's import address, relocated each launch, so they are
    // not compared. An already-patched byte simply doesn't match.
    if(GetPrivateProfileIntW(L"VR",L"SleepFix",0,config)!=0) {
        static const unsigned char spin[]={0x56,0x8b,0xf1,0x8a,0x46,0x08,0x84,0xc0,0x74,0x13,0x57,0x8b,0x3d,0,0,0,0,0x6a,0x01};
        auto code=reinterpret_cast<unsigned char*>(VA(0x54c800));
        bool match=true;
        for(size_t i=0;i<sizeof(spin);i++)if((i<13||i>16)&&code[i]!=spin[i]){match=false;break;}
        DWORD old{};
        if(match&&VirtualProtect(code+0x12,1,PAGE_EXECUTE_READWRITE,&old)) {
            code[0x12]=0x00; // push 1 -> push 0
            VirtualProtect(code+0x12,1,old,&old);
            FlushInstructionCache(GetCurrentProcess(),code+0x12,1);
            sleepFix=true;
        }
    }
    auto readInt=[&](const wchar_t* key,int fallback,int hi){return std::clamp(static_cast<int>(GetPrivateProfileIntW(L"VR",key,fallback,config)),0,hi);};
    auto readFloat=[&](const wchar_t* key,const wchar_t* fallback,float lo,float hi,float& target) {
        wchar_t text[32]{};GetPrivateProfileStringW(L"VR",key,fallback,text,32,config);
        float v=static_cast<float>(_wtof(text));if(std::isfinite(v)&&v>=lo&&v<=hi)target=v;
    };
    yawSwing.a.windowMs[0]=readInt(L"HeadSwayYawMs",0,2000);
    yawSwing.b.windowMs[0]=readInt(L"HeadSwayYawMs2",0,2000);
    readFloat(L"HeadSwayYawLimit",L"1.5",0,20,yawSwing.a.limit[0]);
    yawSwing.b.limit[0]=yawSwing.a.limit[0];
    yawSwing.a.enabled=yawSwing.a.windowMs[0]>0;yawSwing.b.enabled=yawSwing.b.windowMs[0]>0;
    stanceHold.enabled=GetPrivateProfileIntW(L"VR",L"StanceHold",0,config)!=0;
    readFloat(L"StanceHoldTrigger",L"60",5,400,stanceHold.trigger);
    swayHold.windowMs=readInt(L"SideSwayHoldMs",0,2000);
    stanceHold.Reset();
    motionControls=DirectionConfig::MotionEnabled(config);
    nativeLookPitchLock=GetPrivateProfileIntW(L"VR",L"NativeLookPitchLock",0,config)!=0;
    nativeLookHeading=GetPrivateProfileIntW(L"VR",L"NativeLookHeading",0,config)!=0;
    nativeCameraPosition=GetPrivateProfileIntW(L"VR",L"NativeCameraPosition",0,config)!=0;
    {
        wchar_t headingLimit[32];
        wchar_t fallback[32];swprintf_s(fallback,L"%g",double(nativeHeadingMaxDegDefault));
        GetPrivateProfileStringW(L"VR",L"NativeLookHeadingMaxDeg",fallback,headingLimit,32,config);
        float value=static_cast<float>(_wtof(headingLimit));
        if(std::isfinite(value) && value>=0 && value<=180)nativeHeadingMaxDeg=value;
    }
    DiagnosticOptions::hands=GetPrivateProfileIntW(L"VR",L"HandDiagnosticLog",0,config)!=0;
    DiagnosticOptions::runtime=GetPrivateProfileIntW(L"VR",L"RuntimeDiagnosticLog",0,config)!=0;
    DiagnosticOptions::failures=GetPrivateProfileIntW(L"VR",L"FeatureFailureLog",1,config)!=0;
    FailureLog::prepare();
    static_assert(DeveloperSettings::FrameTimingLog==FrameTiming::Index);
    FrameTiming::configure(GetPrivateProfileIntW(L"VR",L"FrameTimingLog",0,config)!=0);
    SlowFrame::init(config);
    DiagnosticOptions::liveHandConfig=GetPrivateProfileIntW(L"VR",L"HandConfigLiveReload",0,config)!=0;
    HandWeaponMotionDiagnostic::enabled=GetPrivateProfileIntW(L"VR",L"HandWeaponMotionLog",0,config)!=0;
    coverCameraFollow=false;
    if(enabled && (motionControls || nativeLookPitchLock || nativeLookHeading)) {
        auto target=reinterpret_cast<void*>(VA(0x7ac8c0));
        const char inputBytes[]="\x55\x8b\xec\x83\xe4\xf0\x81\xec\x74\x01\x00\x00";
        const char setterBytes[]="\x55\x8b\xec\x83\xe4\xf0\x83\xec\x28\x56\x8b\xf1";
        bool ok=!memcmp(target,inputBytes,sizeof(inputBytes)-1) &&
            !memcmp(reinterpret_cast<void*>(VA(0x7a90a0)),setterBytes,sizeof(setterBytes)-1);
        if(ok) {
            ok=MH_CreateHook(target,reinterpret_cast<void*>(&NativeLookInputHook),
                reinterpret_cast<void**>(&originalNativeLookInput))==MH_OK;
            if(ok && MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);ok=false;}
        }
        directSnapReady=ok;
        nativeLookPitchLock=nativeLookPitchLock && ok;
        nativeLookHeading=nativeLookHeading && ok;
        coverFollowWanted=GetPrivateProfileIntW(L"VR",L"CoverCameraFollow",1,config)!=0;
        coverFollowReady=ok;
        coverCameraFollow=coverFollowWanted.load() && ok;
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
            fprintf(f,"nativeLookPitchLock hook=%s controllerOnly=1 combatOnly=1\n",ok?"ready":"failed");fclose(f);
        }
        FILE* headingLog{};if(!fopen_s(&headingLog,"DeusExHRVR-camera.log","a")) {
            fprintf(headingLog,"nativeLookHeading enabled=%d sameEngineFrame=1 combatOnly=1 coverCameraFollow=%d\n",nativeLookHeading,int(coverCameraFollow.load()));
            fclose(headingLog);
        }
    }
    experimentalMotionControls=motionControls && GetPrivateProfileIntW(L"VR",L"ExperimentalMotionControls",0,config)!=0;
    weaponCalibrationEnabled=GetPrivateProfileIntW(L"VR",L"WeaponCalibration",1,config)!=0;
    controllerHideArms=GetPrivateProfileIntW(L"VR",L"ControllerHideArms",1,config)!=0;
    controllerHands=GetPrivateProfileIntW(L"VR",L"ControllerHands",0,config)!=0;
    controllerHandBone=int(GetPrivateProfileIntW(L"VR",L"ControllerHandBone",158,config));
    controllerHandBone2=int(GetPrivateProfileIntW(L"VR",L"ControllerHandBone2",999,config));
    controllerHandsMode=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsMode",0,config));
    controllerHandsModelAlignment=GetPrivateProfileIntW(L"VR",L"ControllerHandsModelAlignment",0,config)!=0;
    controllerHandsLeft=GetPrivateProfileIntW(L"VR",L"ControllerHandsLeft",1,config)!=0;
    controllerHandsNeutralWrist=GetPrivateProfileIntW(L"VR",L"ControllerHandsNeutralWrist",1,config)!=0;
    controllerHandsInteractCurl=GetPrivateProfileIntW(L"VR",L"ControllerHandsInteractCurl",1,config)!=0;
    controllerHandsUnarmed=GetPrivateProfileIntW(L"VR",L"ControllerHandsUnarmed",1,config)!=0;
    HandOnlyGeometry::humanEnabled=GetPrivateProfileIntW(L"VR",L"ControllerHandsHuman",1,config)!=0;
    BodyView::humanEnabled=GetPrivateProfileIntW(L"VR",L"BodyViewHuman",1,config)!=0;
    handGripClose=GetPrivateProfileIntW(L"VR",L"HandGripClose",1,config)!=0;
    {wchar_t crosshairText[32]{};GetPrivateProfileStringW(L"VR",L"Crosshair",L"ThirdPerson",crosshairText,32,config);crosshairMode=CoverCrosshair::Parse(crosshairText);}
    keepScopeReticle=GetPrivateProfileIntW(L"VR",L"KeepScopeReticle",1,config)!=0;
    {wchar_t pointerText[32]{};GetPrivateProfileStringW(L"VR",L"HandPointers",L"Off",pointerText,32,config);handPointerMode=HandPointer::Parse(pointerText);}
    ceilingGuardOn=GetPrivateProfileIntW(L"VR",L"CeilingGuard",1,config)!=0;
    ceilingLookAhead=GetPrivateProfileIntW(L"VR",L"CeilingGuardLookAhead",1,config)!=0;
    {
        wchar_t gapText[32]{};GetPrivateProfileStringW(L"VR",L"CeilingGuardCm",L"20",gapText,32,config);
        const float cm=float(_wtof(gapText));
        if(std::isfinite(cm)&&cm>=3.f&&cm<=40.f)ceilingMarginMetres=cm*.01f;
    }
    GamepadBridge::EnableInteractionVisual(controllerHandsInteractCurl);
    controllerHandsRadius=float(GetPrivateProfileIntW(L"VR",L"ControllerHandsRadiusCm",15,config));
    controllerHandsSplitA=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSplitA",74,config));
    controllerHandsSplitB=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSplitB",148,config));
    controllerHandsWeapon=GetPrivateProfileIntW(L"VR",L"ControllerHandsWeapon",0,config)!=0;
    controllerHandsCollapseBone=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsCollapseBone",-1,config));
    {
        int mo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsMaxOffsetIn",12,config));
        if(mo>0&&mo<=400)controllerHandsMaxOffsetIn=float(mo);
        int sm=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSuspendModes",342,config));
        if(sm>=0&&sm<512)controllerHandsSuspendModes=uint32_t(sm);
        controllerHandsPose=GetPrivateProfileIntW(L"VR",L"ControllerHandsPose",0,config)!=0;
        int pm=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsPoseButton",0x4000,config));
        if(pm>0&&pm<=0xffff)controllerHandsPoseMask=uint32_t(pm);
        int sb=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSprintButton",0x0100,config));
        if(sb>0&&sb<=0xffff)controllerHandsSprintMask=uint32_t(sb);
    }
    controllerHandsKeepFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsKeepFrom",74,config));
    controllerHandsKeepTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsKeepTo",82,config));
    {
        int drop=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsCollapseDropM",0,config));
        if(drop>=0&&drop<=10000)controllerHandsCollapseDrop=float(drop);
    }
    controllerHandsProbe=GetPrivateProfileIntW(L"VR",L"ControllerHandsProbe",0,config)!=0;
    controllerHandsProbeFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsProbeFrom",100,config));
    controllerHandsProbeTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsProbeTo",160,config));
    controllerHandsDriveBone=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsDriveBone",152,config));
    readFloat(L"ControllerHandsTrimXCm",L"0",-200,200,handTrim[0]);
    readFloat(L"ControllerHandsTrimYCm",L"0",-200,200,handTrim[1]);
    readFloat(L"ControllerHandsTrimZCm",L"0",-200,200,handTrim[2]);
    controllerHandsSteadyMs=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsSteadyMs",800,config));
    readFloat(L"ControllerHandsSteadyCm",L"5",.1f,100,controllerHandsSteadyCm);
    readFloat(L"ControllerHandsTrimPitchDeg",L"0",-180,180,handTrimRot[0]);
    readFloat(L"ControllerHandsTrimYawDeg",L"0",-180,180,handTrimRot[1]);
    readFloat(L"ControllerHandsTrimRollDeg",L"0",-180,180,handTrimRot[2]);
    readFloat(L"ControllerHandsIdGateDeg",L"0.5",.01f,90,controllerHandsIdGateDeg);
    controllerHandsSkipPrimMask=uint32_t(GetPrivateProfileIntW(L"VR",L"ControllerHandsSkipPrimMask",0,config));
    readFloat(L"ControllerHandsCollapseBackIn",L"0",-24,24,controllerHandsCollapseBackIn);
    readFloat(L"ControllerHandsCollapseSideIn",L"0",-24,24,controllerHandsCollapseSideIn);
    readFloat(L"ControllerHandsCollapseUpIn",L"0",-24,24,controllerHandsCollapseUpIn);
    controllerHandsHideFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsHideFrom",0,config));
    controllerHandsHideTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsHideTo",0,config));
    controllerHandsWeldFrom=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsWeldFrom",112,config));
    controllerHandsWeldTo=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsWeldTo",130,config));
    readFloat(L"ControllerHandsCollapseScale",L"0",0,1,controllerHandsCollapseScale);
    controllerHandsArmGestureMs=int(GetPrivateProfileIntW(L"VR",L"ControllerHandsArmGestureMs",1500,config));
    readFloat(L"ControllerHandsArmGestureCm",L"20",1,200,controllerHandsArmGestureCm);
    if(controllerHands) {
        LoadHandCalibration();
        LoadHandGrips();

        LoadHandPose();
        // Armed from the start when asked for and nothing is saved yet, so the
        // capture never has to wait on a message from me. Not armed when a
        // calibration already loaded, or a later launch could overwrite a good
        // one with whatever pose happened to be still first.
        if(!handCalibrated && GetPrivateProfileIntW(L"VR",L"ControllerHandsCalibrate",0,config)!=0)
            handCalibrateArmed.store(1);
    }
    // Both scope styles also need model draws when the controller gun has no visible hands.
    if(enabled&&(controllerHands||experimentalMotionControls))InstallHandDrawDiagnostic();
    // Only while the feature is on, so fubar's default build starts no thread.
    if(controllerHands){
        if(HandDrawDiagnostic::hookStatus.load()==1)
            BodyView::configure(GetPrivateProfileIntW(L"VR",L"BodyView",0,config),base);
        FullBodyTrace::configure(HandDrawDiagnostic::hookStatus.load()==1 &&
            GetPrivateProfileIntW(L"VR",L"FullBodyLog",0,config)!=0);
        handsConfigPath=config;StartHandsConfigWatcher();
    }
    if(!(controllerHandsRadius>0)||controllerHandsRadius>500)controllerHandsRadius=15.f;
    interactionMethod=DirectionConfig::Interaction::ReadMethod(config);
    carryHandPreference=GetPrivateProfileIntW(L"VR",L"LeftHandInteract",1,config)!=0;
    movementDirection=DirectionConfig::Read(config,L"MovementDirection");
    {
        sprintMode=DirectionConfig::ReadSprint(config);
        sprintDirectionLog=GetPrivateProfileIntW(L"VR",L"SprintDirectionLog",0,config)!=0;
        // Hooked on their own: a mismatch or failure only leaves sprinting the game's way. Hooked for
        // Mouse too, doing nothing, so the VR menu can change it while playing.
        if(enabled) {
            const Hook sprint[]={
                {0x7b89c0,(void*)&PlayerVelocityHook,(void**)&originalPlayerVelocity,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x74",9},
                {0x7b6e80,(void*)&PlayerLocalVelocityHook,(void**)&originalPlayerLocalVelocity,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x1c",9}};
            const auto differs=SprintDirection::Differs(base);
            bool ok=!differs;int created=0;
            for(auto& h:sprint)if(memcmp((void*)VA(h.address),h.bytes,h.length))ok=false;
            if(ok)for(auto& h:sprint){if(MH_CreateHook((void*)VA(h.address),h.hook,h.original)!=MH_OK){ok=false;break;}++created;}
            if(ok)for(auto& h:sprint)if(MH_EnableHook((void*)VA(h.address))!=MH_OK)ok=false;
            if(!ok)for(int i=0;i<created;i++){MH_DisableHook((void*)VA(sprint[i].address));MH_RemoveHook((void*)VA(sprint[i].address));}
            sprintDirectionReady=ok;
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"sprint direction: %s source=%s differs=%06X\n",ok?"hooked":"off",DirectionConfig::Name(SprintSource()),unsigned(differs));fclose(f);}
        }
    }
    // Grenades follow the right hand unless ThrowAim says otherwise. The hook
    // is installed whatever ThrowAim says so the VR settings menu can change it
    // live (transport 24); with Mouse its camera answer is the game's own
    // (DirectionWorld refuses Mouse), so throws stay exactly native. Hooked on
    // its own: a mismatch or failure only turns this option off.
    throwAim=DirectionConfig::Read(config,L"ThrowAim",DirectionConfig::Source::Controller);
    throwMarkerWanted=GetPrivateProfileIntW(L"VR",L"ThrowMarker",1,config)!=0;
    if(enabled) {
        auto target=reinterpret_cast<void*>(VA(ThrowAim::throwAddress));
        bool ok=!memcmp(target,ThrowAim::throwBytes,sizeof(ThrowAim::throwBytes));
        const char* result=ok?"hooked":"skipped: unexpected bytes";
        if(ok && MH_CreateHook(target,reinterpret_cast<void*>(&ThrowHook),reinterpret_cast<void**>(&originalThrow))!=MH_OK){ok=false;result="skipped: create failed";}
        else if(ok && MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);ok=false;result="skipped: enable failed";}
        if(!ok)throwAim=DirectionConfig::Source::Mouse;
        throwAimReady=ok;
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-throw.log","a")){fprintf(f,"startup throw hook %s aim=%s\n",result,DirectionConfig::Name(throwAim));fclose(f);}
        // Landing marker: needs the throw hook (for the aim) and the launch
        // setup the prediction calls. The launch-frame hook only feeds the log.
        // Checked whatever ThrowMarker says, so the menu can turn it on.
        if(ok) {
            bool setup=!memcmp(reinterpret_cast<void*>(VA(ThrowAim::launchSetup)),ThrowAim::launchSetupBytes,sizeof(ThrowAim::launchSetupBytes));
            bool frameHook=InstallLaunchFrameHook();
            throwMarkerReady=setup;
            FILE* m{};if(!fopen_s(&m,"DeusExHRVR-throw.log","a")){fprintf(m,"startup marker %s wanted=%d launchFrameLog=%s\n",setup?"ready":"skipped: unexpected launch setup bytes",int(throwMarkerWanted.load()),frameHook?"hooked":"skipped");fclose(m);}
        }
    }
    // Player rockets (and other flying shots) follow the gun barrel unless
    // ProjectileAim=0, which installs nothing for them. Shares the launch-frame
    // hook with the throw log; a mismatch or failure only turns this off.
    projectileAim=GetPrivateProfileIntW(L"VR",L"ProjectileAim",1,config)!=0;
    if(projectileAim.load()) {
        const char* result="hooked";
        bool ok=enabled;
        if(!ok)result="skipped: mod disabled";
        auto fire=reinterpret_cast<void*>(VA(ProjectileAim::fireAddress));
        if(ok && memcmp(fire,ProjectileAim::fireBytes,sizeof(ProjectileAim::fireBytes))){ok=false;result="skipped: unexpected fire bytes";}
        if(ok && MH_CreateHook(fire,reinterpret_cast<void*>(&GunFireHook),reinterpret_cast<void**>(&originalGunFire))!=MH_OK){ok=false;result="skipped: fire hook create failed";}
        else if(ok && MH_EnableHook(fire)!=MH_OK){MH_RemoveHook(fire);ok=false;result="skipped: fire hook enable failed";}
        // Without the fire hook gunFiring stays null and no shot is changed.
        if(ok && !InstallLaunchFrameHook()){ok=false;result="skipped: launch frame not hooked";}
        if(!ok)projectileAim=false;
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-projectile.log","a")){fprintf(f,"startup projectile hook %s\n",result);fclose(f);}
    }
    const unsigned configuredResponse=GetPrivateProfileIntW(L"VR",L"MovementResponse",0,config);
    movementResponse=configuredResponse<=2?configuredResponse:0;
    immersiveScope=GetPrivateProfileIntW(L"VR",L"ImmersiveScope",1,config)!=0;
    // The immersive scope needs the right-hand weapon pose (as scopeAllowed checks).
    immersiveScopeReady=motionControls && experimentalMotionControls;
    GetPrivateProfileStringW(L"VR",L"ScopeMagnification",L"4",scaleText,32,config);
    {float value=static_cast<float>(_wtof(scaleText));if(std::isfinite(value)&&value>=1&&value<=12)scopeMagnification=value;}
    {const unsigned size=GetPrivateProfileIntW(L"VR",L"HudSize",100,config);hudSizePercent=size>=50&&size<=100?size:100;}
    readerInHand=GetPrivateProfileIntW(L"VR",L"ReaderInHand",1,config)!=0;
    readerHidesGun=GetPrivateProfileIntW(L"VR",L"ReaderHidesGun",1,config)!=0;
    readerHidesCrosshair=GetPrivateProfileIntW(L"VR",L"ReaderHidesCrosshair",1,config)!=0;
    readerFist=GetPrivateProfileIntW(L"VR",L"ReaderFist",1,config)!=0;
    readerPinch=GetPrivateProfileIntW(L"VR",L"ReaderPinch",1,config)!=0;
    readerPinchOverlapMm=int(GetPrivateProfileIntW(L"VR",L"ReaderPinchOverlapMm",defaultPinchOverlapMm,config));
    readerControlsOnBorder=GetPrivateProfileIntW(L"VR",L"ReaderControlsOnBorder",1,config)!=0;
    readerOnly=GetPrivateProfileIntW(L"VR",L"ReaderOnly",1,config)!=0;
    readerPage=GetPrivateProfileIntW(L"VR",L"ReaderPage",1,config)!=0;
    readerNoScroll=GetPrivateProfileIntW(L"VR",L"ReaderNoScroll",1,config)!=0;
    readerNoIntro=GetPrivateProfileIntW(L"VR",L"ReaderNoIntro",1,config)!=0;
    readerLog=GetPrivateProfileIntW(L"VR",L"ReaderLog",0,config)!=0;
#if defined(_M_IX86)
    auto secretaryFunctions=SecretaryExperiment::FunctionalRuntime::Prepare(base,config,{
        SecretaryExperiment::BoundaryRuntime::MutationWindow,IndependentEligible,
        GamepadBridge::RequestIndependentPageInput,GamepadBridge::IndependentPageInputStatus,
        GamepadBridge::ReleaseIndependentPageInput,GamepadBridge::TakeIndependentPageCommand,
        IndependentPlace,IndependentPlacementUpdate,IndependentRemove,IndependentVisible,IndependentStyle,nullptr,
        nullptr,nullptr,IndependentPresented,nullptr});
    if(enabled)SecretaryExperiment::PickupRuntime::PrepareSearch(secretaryFunctions,base);
    SecretaryExperiment::BoundaryRuntime::Install(base,config,secretaryFunctions);
    if(enabled){
        if(PocketSecretaryNativeHooks::active.load()){
            SlowFrame::Scene::available(SlowFrame::Scene::UI);
            SlowFrame::Scene::available(SlowFrame::Scene::Assembly);
            SlowFrame::Loop::available(SlowFrame::Loop::Submit);
        }
        SlowFrame::Eyes::image=base;
        SlowFrame::Scene::Native::initialized=true;
        SlowFrame::Scene::Native::ensure(base);
        SlowFrame::Loop::Native::ensure(base);
        SlowFrame::Eyes::Native::ensure(base);
    }
    if(!secretaryFunctions.pickups)PlayerPages::cold.fetch_or(PlayerPages::bit(PlayerPages::Secretary));
    else if(!SecretaryExperiment::PickupRuntime::lootEnabledAtStartup)PlayerPages::cold.fetch_or(PlayerPages::bit(PlayerPages::Loot));
    if(SecretaryExperiment::BoundaryRuntime::report){
        fprintf(SecretaryExperiment::BoundaryRuntime::report,"preparation=%s\n",SecretaryExperiment::FunctionalRuntime::preparation);
        fflush(SecretaryExperiment::BoundaryRuntime::report);
    }
#else
    SecretaryExperiment::BoundaryRuntime::Install(base,config);
#endif
    {const unsigned cm=GetPrivateProfileIntW(L"VR",L"ReaderNewsWidthCm",42,config);readerNewsCm=cm>=20&&cm<=150?cm:42;}
    {const unsigned cm=GetPrivateProfileIntW(L"VR",L"ReaderDeviceWidthCm",30,config);readerDeviceCm=cm>=20&&cm<=150?cm:30;}
    {const unsigned cm=GetPrivateProfileIntW(L"VR",L"ReaderInHandCm",60,config);readerInHandCm=cm>=20&&cm<=150?cm:60;}
    GetPrivateProfileStringW(L"VR",L"ControllerMuzzleForwardMetres",L"0.25",scaleText,32,config);
    float muzzleForward=static_cast<float>(_wtof(scaleText));
    if(std::isfinite(muzzleForward) && muzzleForward>=0 && muzzleForward<=1)controllerMuzzleForward=muzzleForward;
    // Luma port: load the native shader-swap table from beside the companion.
    // Gated by [Luma] Enable (default on) so the feature is opt-out. The
    // table lives at <game>/DeusExHRVR/shaders/dxhr/table.csv; a missing or
    // empty table leaves the swap inactive and NoteBound is a no-op.
    bool lumaEnable=GetPrivateProfileIntW(L"Luma",L"Enable",1,config)!=0;
    if(lumaEnable) {
        // config holds the absolute path to DeusExHRVR.ini in the game folder;
        // its directory is the game root the shader table is relative to.
        std::filesystem::path configPath=config;
        shaderSwap.Load(configPath.parent_path());
        // Phase 2: substitution defaults off; opt in via ini. F12 can toggle
        // it live regardless of this starting state.
        bool sub=GetPrivateProfileIntW(L"Luma",L"SubstituteShaders",0,config)!=0;
        shaderSwap.SetSubstitutionEnabled(sub);
        // Phase 3: injected-pass enables. All default off until tested.
        // XeGTAO experiment withdrawn: retain the game's native AO.
        lumaPasses.SetXeGTAOEnabled(false);
        lumaPasses.SetSMAAEnabled(GetPrivateProfileIntW(L"Luma",L"SMAAEnable",0,config)!=0);
        lumaPasses.SetModulateLightingEnabled(GetPrivateProfileIntW(L"Luma",L"ModulateLightingEnable",0,config)!=0);
        // LumaSettings cbuffer values. Defaults match Luma's DXHR main.cpp
        // (lines 1589-1599): "not vanilla like" tuned values. Override via ini.
        // These take effect on the next Bind() (lumaSettingsCB is init'd later
        // in SetShaderSwapDevice, but setting values now is fine — SetDefaults
        // runs first, then these override before any bind happens).
        auto readFloat=[&](const wchar_t* key,float def)->float{
            wchar_t buf[32]{};
            if (!GetPrivateProfileStringW(L"Luma",key,L"",buf,32,config)) return def;
            wchar_t* end{};
            float v=wcstof(buf,&end);
            while (end && (*end==L' ' || *end==L'\t')) ++end;
            return end!=buf && end && !*end && std::isfinite(v) && v>=0.0f && v<=10.0f ? v : def;
        };
        auto& gs=lumaSettingsCB.Get().GameSettings;
        gs.BloomIntensity=readFloat(L"BloomIntensity",0.8f);
        gs.FogIntensity=readFloat(L"FogIntensity",0.0f);
        gs.ColorGradingIntensity=readFloat(L"ColorGradingIntensity",1.0f);
        gs.DesaturationIntensity=readFloat(L"DesaturationIntensity",0.333f);
        gs.AmbientLightingIntensity=readFloat(L"AmbientLightingIntensity",0.8f);
        gs.EmissiveIntensity=readFloat(L"EmissiveIntensity",0.667f);
        gs.HDRBoostIntensity=readFloat(L"HDRBoostIntensity",1.0f);
        gs.LightingColor[0]=readFloat(L"LightingRed",1.0f);
        gs.LightingColor[1]=readFloat(L"LightingGreen",1.0f);
        gs.LightingColor[2]=readFloat(L"LightingBlue",1.0f);
        gs.AmbientLightColor[0]=readFloat(L"AmbientRed",1.0f);
        gs.AmbientLightColor[1]=readFloat(L"AmbientGreen",1.0f);
        gs.AmbientLightColor[2]=readFloat(L"AmbientBlue",1.0f);
        lumaSettingsCB.MarkDirty();
        // Phase 4: overlap dedup. Default on — skip Luma substitution for
        // shaders DXHRVR already corrects per-eye (projected light/shadow via
        // F3, identified by EffectShader::UsesCentreViewMatrix).
        shaderSwap.SetDedupWithDXHRVR(GetPrivateProfileIntW(L"Luma",L"DedupWithDXHRVR",1,config)!=0);
        // Always retain native ambient occlusion.
        {
            shaderSwap.AddSkipHash(0xD44718C4u); // GenerateAmbientOcclusion (DC)
            shaderSwap.AddSkipHash(0x7A054979u); // GenerateAmbientOcclusion (OG)
        }
    }
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
        fprintf(f,"Camera hooks base=%p enabled=%d unitsPerMetre=%g lockVerticalCamera=%d levelRecenter=%d levelMenu=%d yawOnlyCamera=%d stanceHold=%d/%g/%g yawMs=%d/%d yawLimit=%g sideSwayHold=%d sleepFix=%d weaponCalibration=%d handsWeapon=%d controllerHideArms=%d controllerHands=%d/%d/%d/%d/%gcm split=%d/%d keep=%d-%d drive=%d calibrated=%d trim=%g/%g/%g fixedDialogueCamera=%d nativeLook=%d/%d/%d headingMaxDeg=%g F6=toggle F9=recenter\n",reinterpret_cast<void*>(base),enabled,worldScale,lockVerticalCamera,levelRecenter,levelMenu,yawOnlyCamera,stanceHold.enabled,stanceHold.trigger,stanceHold.rate,yawSwing.a.windowMs[0],yawSwing.b.windowMs[0],yawSwing.a.limit[0],swayHold.windowMs,int(sleepFix),int(weaponCalibrationEnabled),int(controllerHandsWeapon),int(controllerHideArms),int(controllerHands),controllerHandBone,controllerHandBone2,controllerHandsMode,controllerHandsRadius,controllerHandsSplitA,controllerHandsSplitB,controllerHandsKeepFrom,controllerHandsKeepTo,
            controllerHandsDriveBone,int(handCalibrated),handTrim[0],handTrim[1],handTrim[2],int(fixedDialogueCamera),
            int(nativeLookPitchLock),int(nativeLookHeading),int(nativeCameraPosition),nativeHeadingMaxDeg);fclose(f);
    }
}
}
// Lens scope step 2b: called at Present with the copy of the pair that goes to the headset.
// Half k of it is shown as eye (swap ? 1-k : k), with that eye's pose (the companion).
void DrawScopeLens(ID3D11DeviceContext* ctx,ID3D11Texture2D* target,unsigned eyeHeight,bool swap) {
    if(!scopeLensOn||!ctx||!target)return;
    if(scopeLensLog) {
        static LARGE_INTEGER last{};LARGE_INTEGER now{};QueryPerformanceCounter(&now);
        if(last.QuadPart&&now.QuadPart-last.QuadPart>0){scopeFrameTicks.fetch_add(uint64_t(now.QuadPart-last.QuadPart));scopeFrames.fetch_add(1);}
        last=now;
    }
    LensFrame f;{std::lock_guard lock(lensMutex);f=lensFrame;lensFrame.ready=false;}
    if(!f.ready)return;
    const float tanHalf=std::tan(f.scope.right),magnification=scopeMagnification.load();
    bool drawn=true;
    for(unsigned half=0;half<2;half++)
        drawn=lensDraw.Draw(ctx,target,eyeHeight,half,ScopeLens::Map(f.eyes[swap?1-half:half],f.scope,f.degrees>0?f.degrees:scopeLensDegrees,magnification,tanHalf,f.window,scopeLensShadow))&&drawn;
    if(drawn)scopeLensDrawn.fetch_add(1);
    // Rocket launcher rectangle: one picture of the image sent to the headset (both eyes), 2.5 s
    // after it first shows (ScopeLensMarkingsImages; once a launch).
    if(drawn&&scopeLensMarkingsImages&&f.window.rect>0) {
        static uint64_t since{};static bool saved{};const uint64_t now=GetTickCount64();
        if(!since)since=now;
        if(!saved&&now>since+2500) {
            saved=true;static auto& shot=*new ScopeLensProbe::Runtime;shot.Attach(ctx);
            const bool ok=shot.Save(target,"DeusExHRVR-scope-screen.bmp",nullptr);
            MarkingsLog("%llu picture DeusExHRVR-scope-screen.bmp (headset image) ok=%d\n",now,int(ok));
        }
    }
    static bool reported{};
    if(!reported&&lensDraw.Failure()){reported=true;FILE* l{};if(!fopen_s(&l,"DeusExHRVR-camera.log","a")){fprintf(l,"scope lens: not drawn (%s)\n",lensDraw.Failure());fclose(l);}}
}
bool GameLayoutAccepted(){return base!=0;}
Transport::RenderInfo OnPresent(uint64_t frame,bool capture) {
    static std::once_flag once;std::call_once(once,Install);
    frameId=frame;
    if(FrameTiming::live())FrameTiming::presentStamp=FrameTiming::clockTicks();
    DeviceTrace::flush();
    if(DeviceTrace::live())DeviceTrace::frame=unsigned(frame);
    // Luma port: reset per-frame scheduling flags at frame start (mirrors
    // Luma resetting game_device_data on frame boundary).
    if(lumaPasses.Loaded()) lumaPasses.OnFrameStart();
    // Luma port: update LumaSettings per-frame (frame index + resolution).
    // Resolution comes from HeadsetDisplay (queried at startup). Luma's
    // main.cpp does this at line 528-529.
    if(lumaSettingsCB.Initialized()) {
        lumaSettingsCB.SetFrameIndex(static_cast<uint32_t>(frame));
        // Use headset eye resolution as the output resolution (each eye is
        // rendered at this size). HeadsetDisplay::Active() + Settings hold it.
        if(HeadsetDisplay::Active()) {
            auto s=HeadsetDisplay::GetSettings();
            lumaSettingsCB.SetOutputResolution(static_cast<float>(s.width),
                                               static_cast<float>(s.height));
        }
    }
    // Detailed camera dumps perform synchronous file IO. Never schedule them
    // periodically on the render thread; F8 is the explicit diagnostic request.
    budget=capture?32:0;
    std::lock_guard lock(stateMutex);
    // Menus/videos can keep presenting while simulation (and camera updates)
    // is paused. Refresh here as well, before the following frame is built.
    RefreshScreenMode();if(screenReasons)current.active=false;
    // Never strand the player looking at the merchant without a usable
    // screen if this store does not supply a compatible texture or stereo.
    if(DeviceScreen::session.live){
        if(!DeviceViewLocked())EndDeviceViewLocked("camera-invalid");
        else if(deviceRender.shopConversation&&DeviceSurface::missingShop(deviceRender.shopStart,GetTickCount64()))
            EndDeviceViewLocked("fallback-timeout");
    }
    if(!requested||recenterRequested)shopView={};
    else shopView.screen(screenReasons,uintptr_t(conversationCamera.load()));
    if(screenReasons || !requested || recenterRequested){dialogueState.Reset(conversationCamera.load()!=nullptr);holdingPlayerBase=false;}
    if(screenReasons || gameMenuOpen || wheelOpen || !requested || recenterRequested || !fixedDialogueCamera.load())PublishDialogueDof(false);
    if(screenReasons || gameMenuOpen || !requested || recenterRequested)calibration.Cancel();
    LevelFrozenView(frame);
    if(effectsCapture){SaveEffects(frame);effectCount=0;shaderTrace.End();}effectsCapture=capture;
    if(capture)shaderTrace.Begin(frame+1);
    auto completed=pairInfo;pairInfo={};
    completed.coverState|=Transport::ApartmentPicture(titleMenuActive,screenReasons,completed.mode,
        completed.eyeMask,gameMenuOpen||wheelOpen||readerOpen);
    if(SlowFrame::live())SlowFrame::sourceCamera=completed.mode==1&&completed.eyeMask==3?SlowFrame::pairCamera:0;
    SlowFrame::pairCamera=0;
    if(FrameTiming::live()){
        FrameTiming::presentCamera=completed.mode==1&&completed.eyeMask==3?FrameTiming::pairCamera:0;
        FrameTiming::pairCamera=0;
    }
    {
        // Only while the camera code keeps asking, so a menu or stall can never leave it dark.
        const auto tick=takedownDarkTick.load(std::memory_order_relaxed);const auto nowMs=GetTickCount64();
        completed.markerReserved=tick&&nowMs>=tick&&nowMs-tick<300?takedownDarkness.load(std::memory_order_relaxed):0u;
    }
    if(auto taps=KeypadTouch::pulses.exchange(0,std::memory_order_relaxed)){
        for(int i=0;i<2;i++)if(taps&(1u<<i))HitHapticPulse(i,.16f);
    }
    completed.hitHaptics=hitHapticWord.load(std::memory_order_relaxed);
    scenes.Complete(frame);
    lastWorld={};
#if defined(_M_IX86)
    DeviceBoardDepth::pendingReaderMask={};
#endif
    // Before the eye mask check, mode 2 means DrawHook saw different poses.
    if(DiagnosticOptions::hands&&(wheelOpen||(gameMenuOpen&&menuLivePending))&&completed.mode){
        if(completed.mode==2)++wheelMixedPoses;
        if(completed.eyeMask!=3)++wheelMissingEye;
    }
    const bool mixedMenuPose=completed.mode==2;
    if(completed.mode==1 && completed.eyeMask!=3)completed.mode=2;
    MenuSampleLocked(unsigned(frame),completed,menuPairAnchored,mixedMenuPose);
    menuPairAnchored=false;
    if(DeviceTrace::live())DeviceTrace::pair(unsigned(frame),completed,screenReasons);
    if(DiagnosticOptions::hands&&DeviceScreen::session.live){
        if(completed.mode==1&&DeviceScreen::tag(completed.coverState))++deviceRender.pairs;
        else ++deviceRender.incomplete;
    }
    if(DiagnosticOptions::hands)
        completed.coverState|=Transport::WheelFrameLog|(wheelOpen?Transport::WheelFrameOpen:0u);
    static uint32_t lastMode=99;
    if((DiagnosticOptions::runtime && completed.mode!=lastMode) || capture) {
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")) {
            fprintf(f,"nativePair frame=%llu mode=%u eyeMask=%u pose=%llu active=%d taggedScenes=%llu stereoCalls=%llu\n",frame,completed.mode,completed.eyeMask,completed.tracking.id,current.active,taggedScenes,stereoCalls);fclose(f);
        }
        lastMode=completed.mode;
    }
    if(capture) {
        SaveTrace(frame);
        FILE* motion{};if(!fopen_s(&motion,"DeusExHRVR-camera.log","a")) {
            fprintf(motion,"controller enabled=%d valid=%u active=%d weapon=%p instance=%p modelDraws=%llu muzzleQueries=%llu aimQueries=%llu hiddenArms=%llu owner=%p attachments=%llu bounds=%llu\n",
                experimentalMotionControls,current.tracking.rightController.valid,weaponPose.active,weaponPose.weapon,weaponPose.instance,
                controllerDraws.load(),controllerMuzzles.load(),controllerAimQueries.load(),controllerHiddenArms.load(),weaponPose.owner,
                controllerAttachments.load(),controllerBounds.load());
            Matrix(motion,"controllerMuzzle",weaponPose.muzzle.m);
            fprintf(motion,"immersiveScope enabled=%d active=%d owned=%d zoom=%g\n",int(immersiveScope.load()),immersiveScopeActive,autoScopeOwned,scopeMagnification.load());
            fprintf(motion,"nativeLookPitchLock enabled=%d calls=%llu applied=%llu pitchBefore=%g pitchAfter=%g yaw=%g\n",
                nativeLookPitchLock,nativeLookCalls.load(),nativeLookApplied.load(),nativeLookBefore.load(),nativeLookAfter.load(),nativeLookYaw.load());
            fprintf(motion,"directions interaction=%s movement=%s interactionQueries=%llu movementAxes=%llu motionControls=%d inputIndex=%u actions=%p/%p lastInput=%g,%g lastOutput=%g,%g heading=%g\n",
                DirectionConfig::Name(InteractionSource()),DirectionConfig::Name(movementDirection),
                interactionQueries.load(),movementAxes.load(),motionControls,current.inputIndex,walkAction.load(),strafeAction.load(),
                lastMoveInput[0],lastMoveInput[1],lastMoveOutput[0],lastMoveOutput[1],lastMoveHeading);
            fprintf(motion,"controllerHands enabled=%d mode=%d bone=%d bone2=%d draws=%llu skeletons=%llu miss=%llu bones=%u unarmed=%d unarmedFrames=%llu\n",
                int(controllerHands),controllerHandsMode,controllerHandBone,controllerHandBone2,
                handDraws.load(),handSkeletons.load(),handSkeletonMiss.load(),handBoneCount.load(),
                int(controllerHandsUnarmed),handsUnarmedFrames.load());
            fprintf(motion,"controllerHandsDrive calibrated=%d bindBones=%u drive=%d trim=%g/%g/%g armed=%d holdUnits=%.1f\n",
                int(handCalibrated),handBindCount,controllerHandsDriveBone,
                handTrim[0],handTrim[1],handTrim[2],handCalibrateArmed.load(),handCalibrateQuality);
            fprintf(motion,"controllerHandsIdentify samples=%u reported=%d enters=%llu noWeapon=%llu belowGate=%llu maxDeg=%.2f\n",
                handIdSamples,int(handIdReported),handIdEnters.load(),handIdNoWeapon.load(),
                handIdBelowGate.load(),handIdMaxDeg);
            {std::lock_guard lock(attachmentTraceMutex);for(const auto& t:attachmentTrace)if(t.queries)
                fprintf(motion,"attachment caller=%08x bone=%d owner=%d queries=%llu corrected=%llu\n",
                    unsigned(t.caller),t.bone,t.owner,t.queries,t.corrected);}
            fclose(motion);
        }
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"HUD plane draws=%llu matrices=%llu frame=%llu trackingReadContentions=%llu rejectedSamples=%llu\n",hudDraws,hudMatrices,frame,trackingReader.reused,trackingReader.rejected);fclose(f);}
        // Luma port: fold shader-swap match stats into the capture log so the
        // dry run can be confirmed without a separate file read.
        if(shaderSwap.Active()) {
            auto ss=shaderSwap.GetStats();
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"shaderSwap notes=%llu matches=%llu unique=%llu substitutions=%llu enabled=%d frame=%llu\n",ss.notes,ss.matches,ss.uniqueMatches,ss.substitutions,int(shaderSwap.SubstitutionEnabled()),frame);fclose(f);}
        }
        // Phase 3: injected-pass counts.
        if(lumaPasses.Loaded()) {
            auto ps=lumaPasses.GetStats();
            FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"lumaPasses xegtao=%llu smaa=%llu modulate=%llu enabled=xg%d/smaa%d/mod%d frame=%llu\n",ps.xegtaoRuns,ps.smaaRuns,ps.modulateRuns,int(lumaPasses.XeGTAOEnabled()),int(lumaPasses.SMAAEnabled()),int(lumaPasses.ModulateLightingEnabled()),frame);fclose(f);}
        }
    }
    bool f6=(GetAsyncKeyState(VK_F6)&0x8000)!=0,f9=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
    if(capture) {
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")) {
            fprintf(f,"sprites frame=%llu flaresRemoved=%llu skyFix=%d skyCorrections=%llu renderPitchLock=%d screenReasons=%u\n",frame,removedFlareSprites,skyFix,skyCorrections,lockVerticalCamera,screenReasons);fclose(f);
        }
    }
    bool f7=(GetAsyncKeyState(VK_F7)&0x8000)!=0;
    if(f7&&!f7Down){effectsFix=!effectsFix;FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")){fprintf(f,"effectsFix=%d frame=%llu\n",effectsFix,frame);fclose(f);}}f7Down=f7;
    bool f4=(GetAsyncKeyState(VK_F4)&0x8000)!=0;
    if(f4&&!f4Down){eyeViewFix=!eyeViewFix;FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")){fprintf(f,"eyeViewFix=%d frame=%llu\n",eyeViewFix,frame);fclose(f);}}f4Down=f4;
    bool f3=(GetAsyncKeyState(VK_F3)&0x8000)!=0;
    bool f11=(GetAsyncKeyState(VK_F11)&0x8000)!=0;
    if(f11&&!f11Down){skyFix=!skyFix;FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")){fprintf(f,"skyFix=%d frame=%llu\n",skyFix,frame);fclose(f);}}f11Down=f11;
    if(f3&&!f3Down){instanceFix=!instanceFix;FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")){fprintf(f,"instanceFix=%d frame=%llu\n",instanceFix,frame);fclose(f);}}f3Down=f3;
    if(capture){FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")){fprintf(f,"instanceFix=%d correctedDraws=%llu frame=%llu\n",instanceFix,instanceCorrections,frame);fclose(f);}}
    // Luma port: F12 toggles live shader substitution (off by default; opt in
    // via [Luma] SubstituteShaders=1). Lets you A/B the swap in-headset without
    // restarting. Matches the existing F3/F4/F7 toggle pattern.
    bool f12=(GetAsyncKeyState(VK_F12)&0x8000)!=0;
    if(f12&&!f12Down && !(GetAsyncKeyState(VK_CONTROL)&0x8000)){
        bool on=ToggleShaderSubstitution();
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-effects.log","a")){fprintf(f,"lumaSubstitute=%d frame=%llu\n",on,frame);fclose(f);}
    }f12Down=f12;
    if(f6&&!f6Down){requested=!requested;referenceValid=false;current.active=false;}
    if(f9&&!f9Down)Recenter();
    const auto resetShop=shopRecenterRequest.exchange(0);
    if(resetShop&&resetShop==DeviceScreen::session.shopVisit)RecenterShopLocked();
    if(HandWheel::active&&(!requested||recenterRequested||!WheelHandsLocked()))HandWheel::Close(GetTickCount64());
    if(HandWheel::tagged&&!HandWheel::active)HandWheel::Expire(GetTickCount64());
    if((f6&&!f6Down)||(f9&&!f9Down)) {
        FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"tracking requested=%d recenter=%d frame=%llu\n",requested,recenterRequested,frame);fclose(f);}
    }
    f6Down=f6;f9Down=f9;return completed;
}
void SetChannel(Transport::Header* header){
    std::lock_guard lock(stateMutex);
    independentCamera.clear(channel?&channel->preview:nullptr);
    channel=header;trackingReader={};wheelSample={};
    if(!header){
        DeviceTrace::end(screenReasons,cameraModeIndex.load(),menuBorderDraws[0],menuBorderDraws[1],1);
        DeviceTrace::flush();
#if defined(_M_IX86)
        DeviceBoardDepth::keepRequested=false;
#endif
        DeviceSurface::reset(false);DeviceScreen::session.reset();deviceRender={};tradeOrigin=nullptr;tradeAttempted=false;
        DeviceStatus::follow={};menuPairAnchored=false;
        current.active=false;referenceValid=false;wheelHandsPending=false;wheelHeadPending=false;
        menuLivePending=false;menuOwner=nullptr;HandWheel::Close(GetTickCount64());
    }
}
// Local patch (snap turn): the game's own camera heading while full tracked VR
// is showing gameplay. False in menus, terminals, scope and other screen modes.
// Bits 32 (in-game menu) and 64 (e-reader, news reader) select [ScreenButtons] only;
// the display stays tracked. Bit 128 is the opposite: a wheel screen pausing
// gameplay, where [Buttons] must be kept.
float ConfiguredWorldScale(){return liveWorldScale.Configured();}
float ScopeMagnification(){return scopeMagnification.load();}
bool SetScopeMagnification(float value){if(!std::isfinite(value)||value<1||value>12)return false;scopeMagnification.store(value);return true;}
unsigned HudSize(){return hudSizePercent.load();}
unsigned SprintMode(){return sprintDirectionReady?sprintMode.load():0;}
void SetSprintMode(unsigned mode){if(sprintDirectionReady&&mode>=1&&mode<=DirectionConfig::SprintWalking)sprintMode=mode;}
unsigned HandHitSetting(){return handPunchReady?handPunch?2u:1u:0u;}
void RefreshStoryProtection(const wchar_t* path) {
    protectStoryCharacters=GetPrivateProfileIntW(L"VR",L"ProtectStoryCharacters",1,path)!=0;
}
void SetHandHit(unsigned value){if(handPunchReady&&(value==1||value==2))handPunch=value==2;}
unsigned WeaponHitSetting(){return handPunchReady?weaponHit?weaponHitLethal?3u:2u:1u:0u;}
void SetWeaponHit(unsigned value) {
    if(!handPunchReady||value<1||value>3)return;
    if(value>1)weaponHitLethal=value==3;
    weaponHit=value>1;
}
unsigned HitSpeed(){return handPunchReady?HandPunch::SpeedTenths(handPunchSpeed):0u;}
void SetHitSpeed(unsigned tenths){if(handPunchReady&&HandPunch::ValidTenths(tenths))handPunchSpeed=float(tenths)*.1f;}
unsigned ObjectSoundSetting(){return handPushReady&&objectHitSoundReady?ObjectHitSound::Wire(objectHitSound,objectHitSoundStrength):0u;}
void SetObjectSound(unsigned wire) {
    if(!handPushReady||!objectHitSoundReady||!ObjectHitSound::ValidWire(wire))return;
    if(wire!=ObjectHitSound::WireOff)objectHitSoundStrength=int(wire)*10;
    objectHitSound=wire!=ObjectHitSound::WireOff;
}
unsigned HitSoundSetting(){return handPunchReady&&handHitSoundReady?HandHitSound::Wire(handHitSoundEnabled,handHitSoundPercent):0u;}
void SetHitSound(unsigned wire) {
    if(!handPunchReady||!handHitSoundReady||!HandHitSound::ValidWire(wire))return;
    if(wire!=HandHitSound::WireOff){handHitSoundPercent=int(wire)*10;handHitSoundGain=HandHitSound::Gain(handHitSoundPercent);}
    handHitSoundEnabled=wire!=HandHitSound::WireOff;
}
bool SetHudSize(unsigned percent){if(percent<50||percent>100)return false;hudSizePercent.store(percent);return true;}
float ActiveWorldScale(){return liveWorldScale.Active();}
void SetConfiguredWorldScale(float value){liveWorldScale.Request(value);}
unsigned InteractionAim(){return interactionMethod.load();}
bool DialogueEnabled(){return fixedDialogueCamera.load();}
bool DialogueAvailable(){return dialogueHooksReady.load();}
void SetDialogueEnabled(bool value){fixedDialogueCamera.store(value&&dialogueHooksReady.load());}
bool HandHudConfigured(){return handHudSetting.load();}
bool HandHudActive(){return HudIsolationCheck::handHudActive.load();}
void SetHandHudConfigured(bool value){
    if(value&&!handsConfigPath.empty())WristLayout::Read(handsConfigPath.c_str());
    handHudSetting.store(value);HudIsolationCheck::SetHandHudShown(value);
}
void SetInteractionAim(unsigned value){
    const auto old=interactionMethod.load();
    if(value==old||!DirectionConfig::Interaction::Allowed(old,value))return;
    if(value==DirectionConfig::Interaction::Right||value==DirectionConfig::Interaction::Both)
        carryHandPreference.store(value==DirectionConfig::Interaction::Both);
    interactionMethod.store(value);
    leftPromptTick.store(0);
    LadderGrip::gate.reset();
}
unsigned MovementResponse(){return movementResponse.load();}
void SetMovementResponse(unsigned value){if(value<=2)movementResponse.store(value);}

void SetDirectSnapEnabled(bool value){std::lock_guard lock(stateMutex);directSnapEnabled=value;directSnapRequest.Clear();}
void CancelDirectSnap(){std::lock_guard lock(stateMutex);directSnapRequest.Clear();}
bool RequestDirectSnap(float degrees){
    if(!SnapForeground())return false;
    std::lock_guard lock(stateMutex);auto now=GetTickCount64();
    if(!DirectSnapEligible(now)){directSnapRequest.Clear();return false;}
    return directSnapRequest.Queue(degrees,now,reinterpret_cast<uintptr_t>(current.playerInstance),current.managerAddress);
}
unsigned MovementDirection(){return unsigned(movementDirection.load());}
void Recenter(){
    const auto visit=DeviceScreen::session.shopVisit.load();
    if(visit&&DeviceScreen::session.pointer()==visit){shopRecenterRequest=visit;return;}
    recenterRequested=true;conversationCamera=nullptr;
}
bool ThrowMarkerEnabled(){return MarkerOn();}
unsigned ThrowAimSetting(){return throwAimReady.load()?unsigned(throwAim.load())+1:0;}
void SetThrowAim(unsigned source){if(throwAimReady.load()&&source<=3)throwAim.store(static_cast<DirectionConfig::Source>(source));}
unsigned ThrowMarkerSetting(){return throwMarkerReady.load()?(throwMarkerWanted.load()?2:1):0;}
void SetThrowMarker(bool value){if(throwMarkerReady.load())throwMarkerWanted.store(value);}
unsigned CrosshairSetting(){return crosshairMode.load();}
void SetCrosshair(unsigned value){if(value>=CoverCrosshair::Off&&value<=CoverCrosshair::Both)crosshairMode.store(value);}
unsigned HandPointerSetting(){return handPointerMode.load();}
void SetHandPointers(unsigned value){if(value>=HandPointer::Off&&value<=HandPointer::Both)handPointerMode.store(value);}
unsigned CoverFollowSetting(){return coverFollowReady.load()?(coverFollowWanted.load()?2:1):0;}
void SetCoverFollow(bool value){if(coverFollowReady.load()){coverFollowWanted.store(value);coverCameraFollow.store(value);}}
unsigned ImmersiveScopeSetting(){return immersiveScopeReady.load()?(immersiveScope.load()?2:1):0;}
void SetImmersiveScope(bool value){if(immersiveScopeReady.load())immersiveScope.store(value);}
unsigned ScopeStyleSetting(){return scopeLensOn?(scopeLensStyle.load()?2:1):0;}
void SetScopeStyle(bool lens){if(scopeLensOn)scopeLensStyle.store(lens);}
unsigned ScopeSteadySetting(){
    if(!scopeLensOn||!scopeLensSteadyIni)return 0;
    const float percent=scopeLensSteady.load()?scopeLensSteadyStrength.load()*100.f:0.f;
    return unsigned(std::clamp(percent,0.f,400.f)/5.f+.5f)+1;
}
void SetScopeSteady(unsigned percent){
    if(!scopeLensOn||!scopeLensSteadyIni||percent>400)return;
    scopeLensSteadyStrength.store(percent/100.f);scopeLensSteady.store(percent>0);
}
unsigned ScopeShadowSetting(){return scopeLensOn?unsigned(std::clamp(scopeLensShadow.load(),0.f,1.f)*100.f+.5f)+1:0;}
void SetScopeShadow(unsigned percent){if(scopeLensOn&&percent<=100)scopeLensShadow.store(percent/100.f);}
void SetThrowAiming(bool aiming){throwAiming=aiming;}
void NoteThrowRelease(uint64_t heldMs){throwHeldMs=heldMs;}
bool DetonateReady(){return detonateReady.load();}
CarryState CurrentCarry(){
    if(!grabActive.load())return {};
    return {true,grabLeft.load(),carryUsesHandControls.load()};
}
bool LeftHandNearWeapon(){const auto tick=leftNearWeaponTick.load(std::memory_order_relaxed);const auto now=GetTickCount64();return twoHandedWeapons&&!SprintBlocksTwoHand()&&tick&&now>=tick&&now-tick<250;}
void SetLeftHandOnWeapon(bool on){leftOnWeapon=on;}
bool LeftHanded(){return leftHanded;}
void SetLeftHanded(bool on){
    if(on==leftHanded)return;
    leftHandedLog=on&&wantLeftLog;
    leftHanded=on;ModelHandAlignment::swapHands=on;ModelWristHud::swapWrists=on;
    leftOnWeapon=false;++twoHandCancelGeneration;
    PublishTwoHandHud(0,nullptr);PublishTwoHandHud(1,nullptr);
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-camera.log","a")){fprintf(f,"leftHanded set=%d (menu)\n",int(on));fclose(f);}
}
void SetGameSprintHeld(bool on){const bool was=gameSprintHeld.exchange(on);if(on&&!was)CancelTwoHandForSprint();}
bool TwoHandSprintBlocked(){return twoHandedWeapons&&SprintBlocksTwoHand();}
bool LeftHandOwnsPrompt(){const auto tick=leftPromptTick.load(std::memory_order_relaxed);const auto now=GetTickCount64();return forgivingAimEnabled&&BothHandsInteract()&&tick&&now>=tick&&now-tick<250;}
void NoteDetonatePress(uint64_t heldMs){NoteDetonate("press passed through as RB",heldMs);}
void SetMovementDirection(unsigned value){if(value<=3)movementDirection.store(static_cast<DirectionConfig::Source>(value));}
unsigned CurrentScreenReasons(){std::lock_guard lock(stateMutex);return screenReasons|(gameMenuOpen?32u:0u)|(readerOpen?64u:0u)|(wheelOpen?128u:0u);}
unsigned InterfaceReasons(){
    unsigned reasons=CurrentScreenReasons()|(conversationCamera.load()?256u:0u);
#if defined(_M_IX86)
    if((reasons&64)&&readerKind==2)reasons|=InterfaceCapture::newspaper;
#endif
    return reasons;
}
bool NativeCoverControls(){return NativeCoverActive();}
const char* AugGestureBlock(uint64_t sampleTick){
    std::lock_guard lock(stateMutex);
    const auto now=GetTickCount64();
    if(screenReasons||gameMenuOpen||wheelOpen||readerOpen||conversationCamera.load())return "screen";
    if(!requested||!referenceValid||recenterRequested||sampleTick<=referenceTick)return "reference";
    if(!current.active||!current.playerInstance||cameraModeIndex.load()!=0)return "camera";
    if(!current.tracking.valid||now<current.tracking.tick||now-current.tracking.tick>=150)return "stale-view";
    if(handCalibrateArmed.load()||calibration.Busy())return "calibration";
    if(scopeFrame.mode!=ScopeState::None||scopeFrame.nearEye||ImmersiveScopeButton())return "scope";
    return nullptr;
}
bool SnapTurnView(float& yaw) {
    std::lock_guard lock(stateMutex);
    auto now=GetTickCount64();
    if(!current.active || screenReasons || gameMenuOpen || wheelOpen || !current.playerInstance || now<current.tracking.tick || now-current.tracking.tick>=250)return false;
    const auto& turnBase=current.nativeHeading?current.controllerBase:current.originalWorld;
    yaw=std::atan2(turnBase.m[9],turnBase.m[8]);
    return std::isfinite(yaw);
}
// Local patch (snap turn): the game's own quickbar auto-hide, g_quickBarAutoHide,
// the setting the tilde key toggles. The registration at 0xa68190 passes the
// value's address (0x01c79eb8) to the setting's constructor, which keeps it at
// +0x104 of the setting object (0x01c7bb60) and writes the default there; the
// game's own setter writes that one byte. All of it is checked before touching
// anything. Returns the value found (before setting it, if asked), or -1 when
// the layout doesn't match.
int QuickBarAutoHide(bool set) {
    if(!base)return -1;
    auto code=reinterpret_cast<const unsigned char*>(VA(0xa68190));
    auto dword=[&](size_t at){uint32_t v;memcpy(&v,code+at,4);return uintptr_t(v);};
    static const unsigned char pushes[]={0x6a,0x01,0x6a,0x00,0x6a,0x00,0x68}; // push 1; push 0; push 0; push value
    auto value=VA(0x01c79eb8),object=VA(0x01c7bb60),name=VA(0xaa4004);
    if(memcmp(code,pushes,sizeof(pushes)) || dword(7)!=value || code[11]!=0x68 || dword(12)!=name ||
        code[16]!=0xb9 || dword(17)!=object || strcmp(reinterpret_cast<const char*>(name),"g_quickBarAutoHide") ||
        *reinterpret_cast<const uintptr_t*>(object+0x104)!=value)return -1;
    auto flag=reinterpret_cast<volatile unsigned char*>(value);
    int found=*flag;
    if(set && !found)*flag=1;
    return found;
}
// VR menu quickbar option. The HUD reads the value when it starts (slot 4, 0x7FE2A0)
// and is told of a change through its own InitAutoHide message, sent from inside its
// per-frame update (slot 6, 0x7FE370) so the object is known to be alive.
// [VR] QuickBarAutoHide absent: the mod never changes the game's value.
bool quickBarHooks{};
std::atomic<int> quickBarPreference{-1};
std::atomic<bool> quickBarRefresh{};
QuickBarRule::Tilde quickBarTilde;
bool QuickBarWrite(bool on) {
    if(QuickBarAutoHide(false)<0)return false;
    __try {
        const bool value=on;
        reinterpret_cast<void(__thiscall*)(void*,const bool*)>(VA(0x5ad290))(reinterpret_cast<void*>(VA(0x01c7bb60)),&value);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
unsigned char QuickBarInputByte(){return *reinterpret_cast<const unsigned char*>(VA(0x00b23e54));} // 0 = controller
struct QuickBarValue {void* object;uint32_t type;uint32_t data;uint32_t padding;};
void QuickBarNotifyRaw(void* self,bool autoHide) {
    __try {
        QuickBarValue result{},argument{};argument.type=2;argument.data=autoHide?1:0;
        using Call=bool(__thiscall*)(void*,const char*,QuickBarValue*,QuickBarValue*,unsigned);
        reinterpret_cast<Call>(VA(0x7c07b0))(self,reinterpret_cast<const char*>(VA(0xabd8e8)),&result,&argument,1);
        if((result.type>>6)&1) {
            using Release=void(__thiscall*)(void*,QuickBarValue*,uint32_t);
            reinterpret_cast<Release>(VA(0x858ab0))(result.object,&result,result.data);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
using QuickBarStart=void(__thiscall*)(void*);
using QuickBarFrame=void(__thiscall*)(void*,float);
QuickBarStart originalQuickBarStart{};
QuickBarFrame originalQuickBarFrame{};
void __fastcall QuickBarStartHook(void* self,void*) {
    const int preference=quickBarTilde.visible(quickBarPreference.load());
    if(preference>=0)QuickBarWrite(preference!=0);
    originalQuickBarStart(self);
    // The game just applied its controller rule; a saved choice replaces it.
    quickBarRefresh=false;
    const int chosen=quickBarTilde.visible(quickBarPreference.load());
    if(chosen>=0)QuickBarNotifyRaw(self,chosen!=0);
}
void __fastcall QuickBarFrameHook(void* self,void*,float dt) {
    const bool refresh=quickBarRefresh.exchange(false);
    const int preference=quickBarPreference.load(),live=QuickBarAutoHide(false);
    static int lastInput=-1;
    const int input=QuickBarInputByte();
    const bool inputChanged=lastInput>=0&&input!=lastInput;
    lastInput=input;
    if(refresh||(preference>=0&&inputChanged)) {
        if(refresh)quickBarTilde.cancel();
        if(preference>=0)QuickBarNotifyRaw(self,quickBarTilde.visible(preference)!=0);
    } else if(preference>=0&&live>=0&&(live!=preference||quickBarTilde.pending>=0)) {
        quickBarTilde.update(quickBarPreference,preference,live,GetTickCount64(),[](bool hide){
            wchar_t config[MAX_PATH]{};
            const auto n=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
            return n&&n<MAX_PATH&&QuickBarRule::Save(config,hide);
        });
    }
    originalQuickBarFrame(self,dt);
}
using TakedownCall=void(__thiscall*)(void*);
TakedownCall originalTakedownStart{},originalTakedownEnd{};
// NsTakeDownScriptedSequence: start (vtable slot 13) and ending routine. Each only notes the
// event and runs the game's own code unchanged.
void __fastcall TakedownStartHook(void* self,void*){takedownStarted=true;originalTakedownStart(self);}
void __fastcall TakedownEndHook(void* self,void*){takedownEnded=true;originalTakedownEnd(self);}
void InstallTakedownHooks() {
    wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    alignThirdPerson=GetPrivateProfileIntW(L"VR",L"AlignThirdPerson",1,config)!=0;
    const bool first=GetPrivateProfileIntW(L"VR",L"FirstPersonTakedowns",0,config)!=0;
    if(!first&&!alignThirdPerson){
        PlayerPages::cold.fetch_or(PlayerPages::bit(PlayerPages::ThirdPerson));
        return;
    }
    takedownLog=GetPrivateProfileIntW(L"VR",L"FirstPersonTakedownsLog",0,config)!=0;
    HandOnlyGeometry::rideArmsEnabled=first;
    auto start=reinterpret_cast<void*>(VA(0x7c83c0)),end=reinterpret_cast<void*>(VA(0x7c8890));
    const auto slot=reinterpret_cast<const uintptr_t*>(VA(0xab7cbc))[13];
    if(slot!=uintptr_t(start)||memcmp(start,"\x56\x8b\xf1\xe8",4)||memcmp(end,"\x55\x8b\xec\x83\xe4\xf0\x81\xec",8)) {
        TakedownNote("not installed: game code differs",0);return;
    }
    const bool madeStart=MH_CreateHook(start,(void*)&TakedownStartHook,(void**)&originalTakedownStart)==MH_OK;
    const bool madeEnd=madeStart&&MH_CreateHook(end,(void*)&TakedownEndHook,(void**)&originalTakedownEnd)==MH_OK;
    if(madeEnd&&MH_EnableHook(start)==MH_OK&&MH_EnableHook(end)==MH_OK){takedownObserver=true;firstPersonTakedowns=first;TakedownNote(first?"installed":"entry only",0);return;}
    if(madeStart){MH_DisableHook(start);MH_RemoveHook(start);}
    if(madeEnd){MH_DisableHook(end);MH_RemoveHook(end);}
    TakedownNote("not installed: hook failed",0);
}
void InstallQuickBarHooks() {
    auto start=reinterpret_cast<void*>(VA(0x7fe2a0)),frame=reinterpret_cast<void*>(VA(0x7fe370));
    if(QuickBarAutoHide(false)<0 || memcmp(start,"\x83\xec\x20\x53\x55\x56\x57",7) || memcmp(frame,"\x53\x57\x8b\xf9\x8b\x47\x20",7) ||
       memcmp(reinterpret_cast<void*>(VA(0x5ad290)),"\x80\xb9\x08\x01\x00\x00\x00",7) ||
       strcmp(reinterpret_cast<const char*>(VA(0xabd8e8)),"InitAutoHide"))return;
    {   // cmp byte ptr [input byte],bl in the HUD's start: confirms what the byte is used for.
        auto rule=reinterpret_cast<const unsigned char*>(VA(0x7fe2da));uint32_t address;memcpy(&address,rule+2,4);
        if(rule[0]!=0x38||rule[1]!=0x1d||uintptr_t(address)!=VA(0x00b23e54))return;
    }
    bool madeStart=MH_CreateHook(start,(void*)&QuickBarStartHook,(void**)&originalQuickBarStart)==MH_OK;
    bool madeFrame=madeStart&&MH_CreateHook(frame,(void*)&QuickBarFrameHook,(void**)&originalQuickBarFrame)==MH_OK;
    quickBarHooks=madeFrame&&MH_EnableHook(start)==MH_OK&&MH_EnableHook(frame)==MH_OK;
    if(!quickBarHooks) {
        if(madeStart){MH_DisableHook(start);MH_RemoveHook(start);}
        if(madeFrame){MH_DisableHook(frame);MH_RemoveHook(frame);}
        return;
    }
    wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    const UINT saved=GetPrivateProfileIntW(L"VR",L"QuickBarAutoHide",2,config);
    if(saved<=1){quickBarPreference=int(saved);QuickBarWrite(saved==1);}
}
unsigned QuickBarSetting() {
    if(!quickBarHooks)return 0;
    const int value=QuickBarAutoHide(false);
    return value<0?0u:QuickBarRule::MenuValue(quickBarTilde.visible(quickBarPreference.load()),value!=0,QuickBarInputByte());
}
// Called on Present only after the writer verified the requested INI values.
// No hook installation/removal while the player is in the menu.
void ApplyDiagnostics(unsigned changed,unsigned saved){
    LogState::clear(changed);
    if(changed&FrameTiming::Bit)FrameTiming::configure((saved&FrameTiming::Bit)!=0);
    SaveNotices::configureLogs(changed,saved);
    WaterEffects::configure(changed,saved);
    auto set=[&](unsigned i,std::atomic<bool>& flag,bool ready=true){
        if(changed&(1u<<i))flag.store(ready&&(saved&(1u<<i)));
    };
    const bool handsReady=!handsConfigPath.empty();
    if(changed&FullBodyTrace::Bit)
        FullBodyTrace::configure(handsReady&&HandDrawDiagnostic::hookStatus.load()==1&&(saved&FullBodyTrace::Bit));
    set(0,DiagnosticOptions::hands,handsReady);
    set(1,HandWeaponMotionDiagnostic::enabled,handsReady);
    if((changed&2)&&!HandWeaponMotionDiagnostic::enabled)HandWeaponMotionDiagnostic::Flush(true);
    if((changed&(3u|FullBodyTrace::Bit))&&handsReady&&(DiagnosticOptions::hands||HandWeaponMotionDiagnostic::enabled||FullBodyTrace::enabled)){
        try{StartHandsConfigWatcher();}
        catch(...){
            if(changed&FullBodyTrace::Bit)FullBodyTrace::configure(false);
            LogState::errors.fetch_or(changed&(3u|FullBodyTrace::Bit));
        }
    }
    set(2,handPunchLog);set(3,handTakedownLog);set(4,handPushLog);
    set(5,bodyPushLog,bodyPushReady);
    set(6,forgivingAimLog,forgivingAimEnabled);set(7,interactionDiagLog,interactionProbesReady);
    if(changed&(1u<<8))restartTiming=true;
    set(8,interactionTimingLog,timingMicros>0);
    set(9,scopeKeepsAimLog);set(10,scopeGestureLog);set(11,twoHandedLog,twoHandedWeapons);
    set(12,wantLeftLog);
    if(changed&(1u<<12))leftHandedLog=wantLeftLog&&leftHanded;
    set(13,sprintDirectionLog,sprintDirectionReady);
    set(14,takedownLog,takedownObserver);
    if(changed&(1u<<15)){
        std::lock_guard lock(bobMutex);
        set(15,bobTrace);
        if(!bobTrace&&bobFile){if(fclose(bobFile))LogState::error(15);bobFile=nullptr;}
    }
    set(16,DiagnosticOptions::runtime);
    set(DeveloperSettings::FeatureFailureLog,DiagnosticOptions::failures);
    if(changed&((1u<<16)|DeveloperSettings::FailureBit))FailureLog::prepare();
    if(changed&(1u<<17))LogState::displayOverride=(saved&(1u<<17))!=0;
    set(18,SoundTraceRuntime::on,SoundTraceRuntime::ready);
    constexpr unsigned room=1u<<20,ladder=1u<<21;
    if(changed&(room|ladder)){
        // Roomscale needs the ladder stream even when standalone ladder logging is off.
        if(!(saved&room))RoomscaleTrace::log.stop();
        if(!(saved&(room|ladder)))LadderTrace::log.stop();
        else if(!LadderTrace::log.active&&ladderObserver){
            LogState::clear(ladder);
            LadderTrace::log.start(true);
        }
        if((saved&room)&&!RoomscaleTrace::log.active)
            RoomscaleTrace::log.start(LadderTrace::log.active.load());
    }
}
unsigned ActiveDiagnostics(){
    const bool enabled[]={
        DiagnosticOptions::hands&&!handsConfigPath.empty(),HandWeaponMotionDiagnostic::enabled&&!handsConfigPath.empty(),
        handPunchLog&&PunchOn(),handTakedownLog&&PunchOn(),handPushLog&&handPushReady&&handPush,
        bodyPushLog&&bodyPushReady,forgivingAimLog&&forgivingAimEnabled,interactionDiagLog&&interactionProbesReady,
        interactionTimingLog.load(),scopeKeepsAimLog.load(),scopeGestureLog.load(),twoHandedLog.load(),
        leftHandedLog.load(),sprintDirectionLog&&sprintDirectionReady,takedownLog&&takedownObserver,
        bobTrace.load(),DiagnosticOptions::runtime.load(),LogState::displayOverride.load()==1,
        SoundTraceRuntime::on&&SoundTraceRuntime::ready,bodyDirectionArrow.load(),
        RoomscaleTrace::log.active.load(),LadderTrace::log.active.load()
    };
    unsigned mask=0;
    for(unsigned i=0;i<sizeof(enabled)/sizeof(enabled[0]);++i)if(enabled[i])mask|=1u<<i;
    return mask|SaveNotices::active()|WaterEffects::active()|(FullBodyTrace::enabled?FullBodyTrace::Bit:0u)|
        (FrameTiming::requested.load()?FrameTiming::Bit:0u)|
        (DiagnosticOptions::failures&&FailureLog::worker.load()?DeveloperSettings::FailureBit:0u);
}
void SetBodyDirectionArrow(bool enabled) { bodyDirectionArrow=enabled; }
void SetQuickBar(bool autoHide) {
    if(!quickBarHooks)return;
    // The choice is stored first so the frame hook cannot mistake this for the tilde key.
    const int previous=quickBarPreference.exchange(autoHide?1:0);
    if(QuickBarWrite(autoHide)){quickBarTilde.cancel();quickBarRefresh=true;}
    else quickBarPreference=previous;
}

void SetShaderSwapDevice(ID3D11Device* device){
    BodyView::setDevice(device);
    shaderSwap.SetDevice(device);
    HandBand::renderer.SetDevice(device); // used only by the hand HUD test
#if defined(_M_IX86)
    DeviceBoardDepth::renderer.reset();
#endif
    menuBorderMask.SetDevice(device);
    // Phase 3: also init the injected-pass subsystem now that the device is
    // available. Loads the injected-pass .cso blobs from the same compiled/
    // dir the shader swap uses. Missing blobs leave the corresponding pass
    // disabled; the first call to OnDraw is a no-op until enabled via ini.
    if(device) {
        // The compiled/ dir is <game>/DeusExHRVR/shaders/dxhr/compiled/, which
        // is shaderSwap's shaderDir + "compiled". We reconstruct it from the
        // exe path (same logic NativeTransport uses for the host exe).
        wchar_t module[MAX_PATH]{};HMODULE self{};
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&SetShaderSwapDevice),&self);
        GetModuleFileNameW(self,module,MAX_PATH);
        wchar_t* slash=wcsrchr(module,L'\\');
        if(slash) {
            slash[1]=0;
            std::filesystem::path compiled=std::filesystem::path(module)/L"DeusExHRVR"/L"shaders"/L"dxhr"/L"compiled";
            lumaPasses.Load(compiled, device);
        }
        // LumaSettings cbuffer: init + set defaults + cross-link so both
        // ShaderSwap (Phase 2) and LumaPasses (Phase 3) can bind it at b13
        // before their shaders run.
        lumaSettingsCB.Init(device);
        shaderSwap.SetLumaSettingsCB(&lumaSettingsCB);
        lumaPasses.SetLumaSettingsCB(&lumaSettingsCB);
    }
}
bool ImmersiveScopeButton(){return GetTickCount64()<scopePulseUntil.load();}
bool IndependentPageCalibrationBusy(){
    std::lock_guard lock(stateMutex);
    return handCalibrateArmed.load()!=0||calibration.Busy();
}
// Arms hands calibration from a bindable [Buttons] target. Out here with the
// other exported entry points: inside the anonymous namespace above it had
// internal linkage and GamepadBridge could not see it.
void ArmHandCalibration() {
    if(!controllerHands)return;
    // GAMEPLAY ONLY. This had exactly one check - controllerHands - and nothing
    // else, which made a destructive action reachable from a menu.
    //
    // Mark worked this out on 2026-10-14: the game needs A in the opening menus
    // to reach the loading screen, and his RightATap is HandCalibrate. So A
    // armed it, and then it captured the moment he held still - which is what
    // anyone does during a loading screen. That is almost certainly the source
    // of the calibrations that wrecked his hand placement, and the file it
    // overwrote had stood since 10/11 with no backup.
    //
    // Same three flags the weapon pose already gates on, so this adds no new
    // notion of "in gameplay" - it uses the one the mod already trusts.
    if(!requested || screenReasons || gameMenuOpen) {
        FILE* f{};
        if(!fopen_s(&f,"DeusExHRVR-camera.log","a") && f) {
            fprintf(f,"handCalibrate REFUSED (not in gameplay) requested=%d screens=%u menu=%d\n",
                int(requested),screenReasons,int(gameMenuOpen));
            fclose(f);
        }
        return;
    }
    // exchange, so a held button cannot keep pushing the arming time forward
    // and starve the steady hold that has to follow it.
    if(handCalibrateArmed.exchange(1))return;
    handCalibrateArmTick.store(GetTickCount64());
    handArmGestures.fetch_add(1);
    MessageBeep(MB_ICONASTERISK);
    FILE* f{};
    if(!fopen_s(&f,"DeusExHRVR-camera.log","a") && f) {
        fprintf(f,"handCalibrate armed by button\n");fclose(f);
    }
}
bool ToggleShaderSubstitution(){bool on=!shaderSwap.SubstitutionEnabled();shaderSwap.SetSubstitutionEnabled(on);return on;}
}
