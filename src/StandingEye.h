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
inline float offset(unsigned cm,float scale,float stance){
    if(!cm||!supported(cm,scale)||!std::isfinite(stance)||stance>710)return 0;
    const float t=std::clamp((stance-350.f)/190.f,0.f,1.f);
    return delta(cm,scale)*t*t*(3-2*t);
}
}
