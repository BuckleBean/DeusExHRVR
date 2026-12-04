#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstring>
// [VR] ObjectHitSound=1: a hand or held weapon that pushes a loose object makes that
// object's own impact sound. The game's physics makes it the same way for a collision:
// it asks for a collision-sound record for the bodies that touched (0x515150), which
// chooses the object's sound, and marks an impact on it with the place and the speed
// (0x514010 does this); its sound update then plays it (0x514DE0, 0x514AB0).
namespace ObjectHitSound {
// The game's collision speeds are in body-velocity units (HandPush::VelocityFieldFactor
// world units per second each). percent: [VR] ObjectHitSoundStrength, 10-1000, default 100.
constexpr int DefaultStrengthPercent=1000,MinStrengthPercent=10,MaxStrengthPercent=1000;
inline float Strength(float worldPerSecond,float fieldFactor,int percent) {
    if(percent<MinStrengthPercent)percent=MinStrengthPercent;
    if(percent>MaxStrengthPercent)percent=MaxStrengthPercent;
    if(!std::isfinite(worldPerSecond)||worldPerSecond<=0||!(fieldFactor>0))return 0;
    return worldPerSecond/fieldFactor*float(percent)/100.f;
}
// As the menu sends it (transport 36): 0 unavailable or keep, 1 off, else strength / 10
// (2-100, 20%-1000%). Menu steps: by 10% to 100%, by 50% to 500%, then by 100%.
constexpr unsigned WireOff=1,WireMin=2,WireMax=100;
inline constexpr bool ValidWire(unsigned v){return v==WireOff||(v>=WireMin&&v<=WireMax);}
inline unsigned Wire(bool on,int percent){
    if(!on)return WireOff;
    percent=std::clamp(percent,MinStrengthPercent,MaxStrengthPercent);
    return std::clamp(unsigned((percent+5)/10),WireMin,WireMax);
}
inline unsigned WireStep(unsigned v){return v<10?1:v<50?5:10;}
inline unsigned WireUp(unsigned v){
    if(v==WireOff)return WireMin;
    const unsigned step=WireStep(v);return std::min(WireMax,(v/step+1)*step);
}
inline unsigned WireDown(unsigned v){
    if(v==WireOff||v<=WireMin)return WireOff;
    const unsigned step=WireStep(v-1);return std::max(WireMin,(v-1)/step*step);
}
// One sound per object per touch: not again within AgainMs of the last for that object.
struct Recent {
    static constexpr int Size=8;static constexpr uint64_t AgainMs=300;
    uintptr_t body[Size]{};uint64_t tick[Size]{};int next{};
    bool Take(uintptr_t b,uint64_t now) {
        for(int i=0;i<Size;i++)if(body[i]==b){
            const bool again=now>=tick[i]+AgainMs;tick[i]=now;return again;
        }
        body[next]=b;tick[next]=now;next=(next+1)%Size;return true;
    }
};
// Emitter fields, as 0x514010 writes an impact and 0x514DE0/0x514AB0 read it.
constexpr size_t Definition=4,ImpactStrength=8,ImpactCount=0x1c,ImpactPosition=0x80,ImpactFlag=0xa0;
#if defined(_M_IX86)
// Pinned to DXHRDC.exe SHA256 8266B6B4...BA510A1. Relocation-free bytes only.
inline bool Matches(uintptr_t base) {
    auto at=[&](uintptr_t a){return reinterpret_cast<const void*>(base+a-0x400000);};
    // Collision-sound record for two bodies (thiscall: body, body, definition or 0).
    if(std::memcmp(at(0x515150),"\x51\x8b\x01\x89\x0c\x24\x3b\x41\x04\x72\x06\x33\xc0\x59\xc2\x0c",16))return false;
    // Its sound chosen from the second body's owner (the first may be none).
    if(std::memcmp(at(0x5edfa0),"\x56\x57\x8b\xf9\x8b\x4c\x24\x10\x85\xc9\x75\x04\x33\xf6\xeb\x18",16))return false;
    // An impact written: +0xA0 = 1, position at +0x80, strength at +8, count +0x1C = 1.
    if(std::memcmp(at(0x5140d3),"\xc6\x86\xa0\x00\x00\x00\x01\x8b\x17\x89\x96\x80\x00\x00\x00\x8b",16))return false;
    if(std::memcmp(at(0x5140fd),"\xd9\x5e\x08\xd9\xe8\xd9\x5e\x1c",8))return false;
    // And read back: position divided by the count, then played (0x514AB0).
    if(std::memcmp(at(0x514dec),"\x80\xbe\xa0\x00\x00\x00\x00\x74\x23\xf3\x0f\x10\x46\x1c\x0f\x28",16))return false;
    if(std::memcmp(at(0x514e9a),"\x8b\xce\xe8\x0f\xfc\xff\xff",7))return false;
    return true;
}
#endif
}
