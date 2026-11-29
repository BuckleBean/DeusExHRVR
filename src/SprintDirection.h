#pragma once
#include <algorithm>
#include <cmath>
// Sprint direction ([VR] SprintDirection). Sprinting goes where the game's look faces, whatever
// the stick's direction, so while sprinting the look is turned by an offset toward the headset or
// a hand and the VR view takes the same offset back out. Angles are radians, as the game's look yaw.
namespace SprintDirection {
constexpr float Pi=3.14159265358979f;
constexpr float RateDegrees=540.f;      // how fast the body turns to and from the direction
constexpr float StickNeeded=.3f;        // of full: a held sprint button alone does not turn him
inline float Wrap(float a){return std::remainder(a,2*Pi);}
// The next offset: toward target, at most maxStep, the short way round. Never leaves a
// non-finite value behind.
inline float Step(float offset,float target,float maxStep) {
    if(!std::isfinite(offset))offset=0;
    if(!std::isfinite(target)||!(maxStep>0))return offset;
    return Wrap(offset+std::clamp(Wrap(target-offset),-maxStep,maxStep));
}
inline bool Wanted(bool sprinting,bool held,float stick){return sprinting||(held&&std::isfinite(stick)&&stick>=StickNeeded);}
// Turns a camera's axes (rows 0 to 2, world X and Y) by angle about the vertical.
inline void Turn(float* m,float angle) {
    const float c=std::cos(angle),s=std::sin(angle);
    for(int row=0;row<3;row++){const float x=m[4*row],y=m[4*row+1];m[4*row]=c*x-s*y;m[4*row+1]=s*x+c*y;}
}
}
