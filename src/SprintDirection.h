#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
// Sprint direction ([VR] SprintDirection). Traced in DXHRDC 2.0.66.0 (preferred addresses):
// The player's velocity (0x7B89C0) is worked out along Jensen's own axes and turned into the world
// by the way he faces (instance yaw, +0x38). Walking has the same limits all round, so turning the
// stick is enough to steer it. Sprinting is always full speed ahead with little to the side, and
// starts and ends by his speed straight ahead (0x69D150, 0x69D230), so it is not.
// While sprinting the direction wanted stands in for the way he faces: the stick is given as it
// is, the velocity is turned from his facing to the direction, and his present speed is told along
// the direction (0x7B6E80). Nothing about where he faces or looks is changed.
namespace SprintDirection {
constexpr float Pi=3.14159265358979f;
// The way a direction points along the ground; false for straight up or down.
inline bool Heading(const float* forward,float (&out)[2]) {
    const float length=std::hypot(forward[0],forward[1]);
    if(!std::isfinite(length)||length<.1f)return false;
    out[0]=forward[0]/length;out[1]=forward[1]/length;return true;
}
// How far the direction is turned from the way he faces, about the vertical.
inline bool Angle(float yaw,const float* to,float& out) {
    if(!std::isfinite(yaw)||!std::isfinite(to[0])||!std::isfinite(to[1]))return false;
    const float x=std::sin(yaw),y=-std::cos(yaw); // straight ahead is the matrix's row 1 backwards
    out=std::atan2(x*to[1]-y*to[0],x*to[0]+y*to[1]);
    return std::isfinite(out);
}
inline void Turn(float* v,float angle) {
    const float c=std::cos(angle),s=std::sin(angle),x=v[0],y=v[1];
    v[0]=c*x-s*y;v[1]=s*x+c*y;
}
constexpr uintptr_t StrafeRead=0x77a6a7,WalkRead=0x77a6ba;    // after the two stick reads for movement
constexpr uintptr_t StartRead=0x69d1dd,StopRead=0x69d33a,SpeedRead=0x7b7888; // after the speed reads
struct Signature {uintptr_t address;unsigned char bytes[8];};
// The first that differs in the running game, or 0: the calls above, the sprint test and the branch
// on it, the end of 0x7B89C0, and where the yaw is read. None covers an address the loader rewrites.
inline uintptr_t Differs(uintptr_t base) {
    static constexpr Signature signatures[]{
        {0x69d1d8,{0xe8,0xa3,0x9c,0x11,0x00,0xd9,0x40,0x04}},
        {0x69d335,{0xe8,0x46,0x9b,0x11,0x00,0xd9,0x40,0x04}},
        {0x7b7883,{0xe8,0xf8,0xf5,0xff,0xff,0x6a,0x01,0x6a}},
        {0x77a6a2,{0xe8,0x39,0x44,0xd3,0xff,0xd9,0x5c,0x24}},
        {0x77a6b5,{0xe8,0x26,0x44,0xd3,0xff,0xd9,0x5c,0x24}},
        {0x7b8a3a,{0x8b,0x90,0x84,0x00,0x00,0x00,0xff,0xd2}},
        {0x787850,{0x6a,0x6b,0xe8,0x89,0x8c,0xff,0xff,0xc3}},
        {0x7b8bf0,{0x0f,0x29,0x00,0x5f,0x5e,0x5b,0x8b,0xe5}},
        {0x8285cc,{0x8b,0x70,0x04,0x8d,0x46,0x30,0x50,0x8d}},
    };
    for(const auto& s:signatures)if(std::memcmp(reinterpret_cast<const void*>(base+s.address-0x400000),s.bytes,sizeof(s.bytes)))return s.address;
    return 0;
}
}
