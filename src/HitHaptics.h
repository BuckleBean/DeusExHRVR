#pragma once
#include <cstdint>
#include <cmath>
// Hit haptics (Mark, December 3: "add hit haptics to the list of things to add next").
// The game side counts pulses per physical controller into one 32-bit word, sent each
// game frame in RenderInfo::hitHaptics. The companion vibrates a controller when that
// controller's count changes. Bits 0-7 right count, 8-15 right strength, 16-23 left
// count, 24-31 left strength. Strength 1-255; a word of 0 means "nothing sent yet".
// [VR] HitHaptics=1 (default; 0 off): a person hit that lands vibrates the hand or the gun hand.
// [VR] ObjectHitHaptics=1 (default; 0 off): a hand or weapon pushing an object vibrates, by speed.
// [VR] HitHapticsStrength=100: percent of full strength, 10-100. All read at launch.
namespace HitHaptics {
enum Hand {Right=0,Left=1};
constexpr int DefaultPercent=100,MinPercent=10,MaxPercent=100;
constexpr float PersonHit=1.f;
inline int ClampPercent(int percent){return percent<MinPercent?MinPercent:percent>MaxPercent?MaxPercent:percent;}
// 0-1 amplitude times the strength setting, as a 1-255 byte (0 = no pulse).
inline uint8_t Strength(float amplitude,int percent) {
    if(!(amplitude>0))return 0;
    if(amplitude>1)amplitude=1;
    const int value=int(std::lround(amplitude*float(ClampPercent(percent))*2.55f));
    return uint8_t(value<1?1:value>255?255:value);
}
// An object pushed at walking pace is a light knock; a fast swing (2 m/s or more) a firm one.
inline float ObjectAmplitude(float metresPerSecond) {
    if(!std::isfinite(metresPerSecond)||metresPerSecond<=0)return 0.f;
    const float t=metresPerSecond>=2.f?1.f:metresPerSecond/2.f;
    return .3f+.4f*t;
}
// Adds one pulse for a hand; the newest strength replaces any not yet sent.
inline uint32_t Add(uint32_t word,int hand,uint8_t strength) {
    if(!strength||(hand!=Right&&hand!=Left))return word;
    const int shift=hand==Left?16:0;
    const uint32_t count=((word>>shift)+1u)&255u;
    const uint32_t mask=0xffffu<<shift;
    return (word&~mask)|((count|(uint32_t(strength)<<8))<<shift);
}
// 20 ms for the lightest pulse to 60 ms for the strongest.
inline int64_t DurationNs(uint8_t strength){return (20+40*int64_t(strength)/255)*1000000;}
inline float Amplitude(uint8_t strength){return float(strength)/255.f;}
// Companion side. The first word seen and a word of 0 (a game that has just
// connected) only set the starting counts; they never vibrate.
struct Reader {
    uint32_t last{};bool primed{};
    // out[hand] = strength of a new pulse for that hand, or 0.
    void Read(uint32_t word,uint8_t (&out)[2]) {
        out[0]=out[1]=0;
        if(!primed||!word){last=word;primed=true;return;}
        for(int hand=0;hand<2;hand++) {
            const int shift=hand==Left?16:0;
            if(((word>>shift)&255u)!=((last>>shift)&255u))out[hand]=uint8_t((word>>(shift+8))&255u);
        }
        last=word;
    }
};
}
