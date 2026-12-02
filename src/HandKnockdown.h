#pragma once
#include <algorithm>
#include <cmath>

namespace HandKnockdown {
// A shove is below the user's takedown threshold, including at its lowest setting.
inline float ShoveSpeed(float hitSpeed) { return std::min(2.5f, hitSpeed * .7f); }
inline bool LightShove(bool enabled, bool weapon, float speed, float hitSpeed) {
    return enabled && !weapon && std::isfinite(speed) && speed >= ShoveSpeed(hitSpeed) && speed < hitSpeed;
}
enum class Step { Wait, Restore, Recovered, Failed };
// Game time only. No guessed clip duration: restore on an observed end, an upright
// pose, or the documented collapse AFTER the get-up has visibly progressed.
struct Recovery {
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
            if(!rising||upright>=.25f||collapsed) {requested=true;return Step::Restore;}
        }
        // This is an abandonment bound, never a timed command to end an animation.
        return age>=15.f?Step::Failed:Step::Wait;
    }
};
}
