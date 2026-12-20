#pragma once
#include <cmath>
#include <algorithm>

namespace StandingEye {
// Modal camera distance from the actor origin on level ground, in game units.
constexpr float native=566.5f;
// The settings packet retains the previous absolute choices (140..200)
// until the player edits height. New offsets use 0..85, zero stays neutral.
constexpr bool legacy(unsigned code){return code>=140&&code<=200;}
constexpr bool valid(unsigned code){return code<=85||legacy(code);}
constexpr int encode(int cm){return cm<=0?-cm:50+cm;}
constexpr int decode(int code){return code<=50?-code:code-50;}
inline float delta(unsigned code,float scale){
    return legacy(code)?code*(scale*.01f)-native:decode(int(code))*(scale*.01f);
}
inline bool supported(unsigned code,float scale){
    if(!valid(code)||!std::isfinite(scale)||scale<10.f||scale>1000.f)return false;
    const float h=native+delta(code,scale);
    return h>=400.f&&h<=680.f;
}
inline int display(unsigned code,float scale){
    if(!supported(code,scale))return 0;
    return legacy(code)?int(std::round(delta(code,scale)*100.f/scale)):decode(int(code));
}
inline int adjust(int code,float scale,int step){
    if(!std::isfinite(scale)||scale<10.f||scale>1000.f)return code;
    const int lo=std::max(-50,int(std::ceil((400.f-native)*100.f/scale)));
    const int hi=std::min(35,int(std::floor((680.f-native)*100.f/scale)));
    return encode(std::clamp(display(code,scale)+step,lo,hi));
}
// Use the game's stance after physical crouch cancellation but before
// adding HMD motion. A button crouch returns to the native low viewpoint.
inline float offset(unsigned cm,float scale,float stance,float leanLift=0){
    if(!cm||!supported(cm,scale)||!std::isfinite(stance)||stance>710)return 0;
    const float d=delta(cm,scale);
    // A button crouch while leaning already slows the descent. Fade a
    // reduction against that slower motion. Still finish by the native
    // crouched stance (253-268), even during a very deep bend.
    if(d<0)stance+=std::min(leanLift,350.f-270.f);
    const float t=std::clamp((stance-350.f)/190.f,0.f,1.f);
    const float ordinary=d*t*t*(3-2*t);
    if(d>=-90.f||t<=0||t>=1)return ordinary;

    // Large reductions can fade faster than the native camera descends.
    // Ramp the fade speed up, hold it, then ramp down symmetrically.
    // Each ramp takes width w, so peak speed is |d| / (190 * (1-w)).
    const float w=std::clamp(1.f+d/(.95f*190.f),.001f,1.f/3.f);
    const float q=std::min(t,1.f-t);
    const float half=(q<w?q*q/(2*w):q-.5f*w)/(1-w);
    const float limited=d*(t>.5f?1-half:half);
    // Finish blending before the ordinary curve reaches the speed limit.
    const float blend=std::clamp((-d-90.f)/28.f,0.f,1.f);
    return ordinary+(limited-ordinary)*blend*blend*(3-2*blend);
}
// Fit only the remaining lift. The ceiling guard already lowered the view
// and both hands, so undoing the full lift again can invalidate the pose.
inline float bodyOffset(float offset,float ceilingDrop){
    return offset>0?std::max(0.f,offset-std::max(0.f,ceilingDrop)):offset;
}
}
