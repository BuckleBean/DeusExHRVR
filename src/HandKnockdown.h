#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace HandKnockdown {
// A shove is below the user's takedown threshold, including at its lowest setting.
inline float ShoveSpeed(float hitSpeed) { return std::min(2.5f, hitSpeed * .7f); }
inline bool LightShove(bool enabled, bool weapon, float speed, float hitSpeed) {
    return enabled && !weapon && std::isfinite(speed) && speed >= ShoveSpeed(hitSpeed) && speed < hitSpeed;
}
// How the game first set up each person's occupation (routine): the arguments it gave
// 0x6526E0, kept per occupation component so the routine can be built again the same way.
struct Setup {
    uintptr_t component{};const void* data{};uint32_t a2{},a5{};
    float a[4]{},b[4]{};bool hasA{},hasB{};
};
struct Setups {
    static constexpr int Size=64;
    Setup slot[Size]{};int next{};
    void Save(const Setup& s) {
        for(auto& e:slot)if(e.component==s.component){e=s;return;}
        slot[next]=s;next=(next+1)%Size;
    }
    const Setup* Find(uintptr_t component) const {
        for(const auto& e:slot)if(e.component&&e.component==component)return &e;
        return nullptr;
    }
};
// Standing still near the end of the get-up: at least MinHeight of the height before the
// shove, within Band for HoldSeconds. On d3def65 every get-up ended this way: up to its own
// standing height (70-97% of the earlier one, as routines stand taller), held about 0.4 s,
// then the get-up ended and the body dropped (54% then 17% within 0.2 s) before the routine
// lifted it: the pop. Handing over while it holds avoids the drop.
struct Standing {
    static constexpr float MinHeight=.65f,Band=.03f,HoldSeconds=.3f,MinRising=2.f;
    float since{},low{},high{};bool started{};
    bool Update(float age,float risingAge,float height,bool valid) {
        if(!valid||!std::isfinite(height)||risingAge<MinRising||height<MinHeight){started=false;return false;}
        if(!started||height<high-Band||height>low+Band){started=true;since=age;low=high=height;return false;}
        low=std::min(low,height);high=std::max(high,height);
        return age-since>=HoldSeconds;
    }
};
enum class Step { Wait, Restore, Recovered, Failed };
// Game time only. No guessed clip duration: restore on an observed end, an upright
// pose, or the documented collapse AFTER the get-up has visibly progressed.
struct Recovery {
    static constexpr float LongGetUp=10.f;
    float age{}, risingAge{}, peak{}, upright{}, confirmed{};
    bool sawRising{}, requested{};
    Step Update(float dt, bool falling, bool rising, bool activity, bool poseValid, float height) {
        if(!std::isfinite(dt)||dt<=0)return Step::Wait;
        dt=std::min(dt,.1f);age+=dt;
        if(rising) {sawRising=true;risingAge+=dt;}
        if(sawRising&&poseValid&&std::isfinite(height))peak=std::max(peak,height);
        if(requested) {
            confirmed=activity&&!falling&&!rising&&poseValid&&height>=.75f?confirmed+dt:0.f;
            if(confirmed>=.5f)return Step::Recovered;
        } else if(sawRising&&!falling) {
            upright=poseValid&&height>=.85f?upright+dt:0.f;
            const bool collapsed=risingAge>=.5f&&peak>=.4f&&poseValid&&height<.1f;
            // The game ignores the routine being asked for while the get-up still plays
            // (fa0c290 log: 11 of 11 asked early failed, 8 of 8 asked after it ended worked),
            // so standing upright alone waits, unless the get-up runs far longer than any seen.
            if(!rising||collapsed||(upright>=.25f&&risingAge>=LongGetUp)) {requested=true;return Step::Restore;}
        }
        // This is an abandonment bound, never a timed command to end an animation.
        return age>=15.f?Step::Failed:Step::Wait;
    }
};
}
