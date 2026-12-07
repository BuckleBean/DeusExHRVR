#pragma once
#include <cstdint>
// Lens scope plan step 5 (December 7): one per-frame scope result. Before this, the camera
// update worked out "is the scope up, and how is it shown" in several separate statements
// (immersiveScopeActive, scopeScreen, scopeLensNearEye, the gesture's own toggles); the rest of
// the mod reads flags derived from this one result. Pure logic, no game memory: checked
// offline in tools/ScopeLensChecks.cpp.
//
// Tracking-loss rule ([VR] ScopeTrackingGrace, ms, default 250; 0 = as before): when the gun
// controller's tracking drops while the lens or the full-view scope is showing, the scope is
// kept as it was (the gesture neither enters nor leaves) for up to that long. Before, one
// untracked frame dropped the lens at once (it came back only after another 150 ms at the eye)
// and turned the full-view scope into the flat screen picture. A longer loss still falls back
// as before. Menus, the wheel, a weapon change or anything else that makes the scope
// ineligible end the hold at once.
namespace ScopeState {
enum Mode : uint8_t {
    None=0,     // no scope
    Lens=1,     // the lens on the gun (the game's own scope stays off)
    FullView=2, // the game's scope, shown by the mod in the headset (the immersive scope)
    Screen=3    // the game's scope is on but the mod is not showing it in VR (the flat picture)
};
struct Input {
    bool eligible{};    // everything the scope needs except the gun controller's tracking
    bool tracked{};     // the gun controller's tracking was read, valid and fresh this frame
    bool nativeScope{}; // the game's own scope is on
    bool scopeWeapon{}; // the held weapon has a scope
    bool lensStyle{};   // the lens is available and chosen (ScopeLens=1, ScopeStyle=Lens)
    bool calibrating{};
    bool gestureNear{}; // the raise-to-eye gesture's answer this frame (only used when tracked)
    uint64_t now{},toggleAfter{};
};
struct Result {
    Mode mode{None};
    bool allowed{};       // the scope may be shown this frame (tracked, or held through a dropout)
    bool held{};          // a tracking dropout is being ridden through
    bool nearEye{};       // the gun is at the eye, as used this frame
    bool pulse{};         // press the game's scope button now (gesture entry or exit, full view only)
    uint64_t untracked{}; // ms the gun controller has been untracked (0 = tracked)
};
class Controller {
    Result last{};uint64_t lostSince{};bool owned{};
public:
    uint32_t graceMs{250};
    bool Owned() const {return owned;}   // the game's scope was opened by the gesture
    const Result& Last() const {return last;}
    void Reset(){last={};lostSince=0;owned=false;}
    Result Update(const Input& in) {
        Result r;
        if(in.tracked)lostSince=0;
        else if(!lostSince)lostSince=in.now?in.now:1;
        r.untracked=in.tracked?0:in.now-lostSince;
        r.held=!in.tracked&&in.eligible&&!in.calibrating&&graceMs>0&&r.untracked<graceMs&&
            (last.mode==Lens||last.mode==FullView);
        r.allowed=in.eligible&&(in.tracked||r.held);
        r.nearEye=r.held?last.nearEye:(in.tracked&&in.eligible&&!in.calibrating&&in.gestureNear);
        // The gesture presses the game's scope button only from tracked frames, never during a hold:
        // entry for the full view (the lens never opens the game's scope), exit only for a scope it opened.
        if(r.allowed&&!r.held&&!in.calibrating&&in.now>=in.toggleAfter&&
           ((r.nearEye&&!in.nativeScope&&!in.lensStyle)||(!r.nearEye&&in.nativeScope&&owned))) {
            r.pulse=true;owned=r.nearEye;
        }
        if(!in.scopeWeapon){owned=false;r.pulse=false;}
        if(in.nativeScope)r.mode=r.allowed?FullView:Screen;
        else if(in.lensStyle&&r.allowed&&!in.calibrating&&r.nearEye)r.mode=Lens;
        last=r;
        return r;
    }
};
inline const char* Name(Mode m){return m==Lens?"lens":m==FullView?"fullView":m==Screen?"screen":"none";}
}
