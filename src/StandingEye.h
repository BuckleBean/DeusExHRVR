#pragma once
#include <cmath>
#include <algorithm>

namespace StandingEye {
// Modal camera distance from the actor origin on level ground, in game units.
constexpr float native=566.5f;
constexpr int minimum=140,maximum=200;
constexpr bool valid(unsigned cm){return !cm||(cm>=minimum&&cm<=maximum);}
inline int adjust(int cm,float scale,int step){
    if(!std::isfinite(scale)||scale<10.f||scale>1000.f)return cm;
    if(!cm)cm=int(std::round(native*100.f/scale));
    return std::clamp(cm+step,minimum,maximum);
}
inline float target(int cm,float scale){return cm*(scale*.01f);}
inline bool supported(int cm,float scale){
    const float h=target(cm,scale);
    return valid(cm)&&h>=400.f&&h<=680.f;
}
// Use the game's stance after physical crouch cancellation but before
// adding HMD motion. A button crouch returns to the native low viewpoint.
inline float offset(unsigned cm,float scale,float stance){
    if(!cm||!supported(cm,scale)||!std::isfinite(stance)||stance>710)return 0;
    const float t=std::clamp((stance-350.f)/190.f,0.f,1.f);
    return (target(cm,scale)-native)*t*t*(3-2*t);
}
}
