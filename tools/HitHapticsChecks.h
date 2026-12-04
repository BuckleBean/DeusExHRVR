#pragma once
#include "HitHaptics.h"
// Hit haptics: the pulse word and the companion's reading of it.
template<class Check> void HitHapticsChecks(Check& check) {
    using namespace HitHaptics;
    check(Strength(1.f,100)==255&&Strength(1.f,10)==26&&Strength(1.f,500)==255&&Strength(1.f,0)==26,"haptic strength follows the setting, clamped to 10-100%");
    check(Strength(0.f,100)==0&&Strength(-1.f,100)==0&&Strength(std::nanf(""),100)==0&&Strength(.001f,10)==1,"no pulse for no amplitude; a tiny one is still felt");
    check(ObjectAmplitude(0)==0&&ObjectAmplitude(std::nanf(""))==0&&std::fabs(ObjectAmplitude(1.f)-.5f)<1e-6f&&ObjectAmplitude(2.f)==ObjectAmplitude(9.f)&&std::fabs(ObjectAmplitude(9.f)-.7f)<1e-6f,
          "object pulses grow with speed up to 2 m/s, lighter than a hit");
    check(DurationNs(1)==20000000&&DurationNs(255)==60000000,"pulses last 20-60 ms");
    uint32_t w=Add(0,Right,200);
    check(w==(1u|(200u<<8))&&Add(w,Left,0)==w&&Add(w,7,9)==w,"a right pulse sets only the right count and strength");
    w=Add(w,Left,50);w=Add(w,Right,90);
    check((w&255u)==2&&((w>>8)&255u)==90&&((w>>16)&255u)==1&&((w>>24)&255u)==50,"each hand counts separately; the newest strength is kept");
    uint32_t c=0;for(int i=0;i<256;i++)c=Add(c,Left,5);
    check(((c>>16)&255u)==0&&c!=0,"the count wraps and the word stays non-zero");
    Reader r;uint8_t out[2]{};
    r.Read(w,out);check(!out[0]&&!out[1],"the first word seen only sets the start");
    r.Read(w,out);check(!out[0]&&!out[1],"the same word again does nothing");
    uint32_t next=Add(w,Left,77);r.Read(next,out);
    check(!out[0]&&out[1]==77,"a new left pulse vibrates only the left controller");
    next=Add(Add(next,Right,10),Left,20);r.Read(next,out);
    check(out[0]==10&&out[1]==20,"pulses on both hands in one frame are both played");
    r.Read(0,out);check(!out[0]&&!out[1],"a game that reconnects (word 0) does not vibrate");
    r.Read(Add(0,Right,33),out);check(out[0]==33&&!out[1],"its first pulse after that is played");
}
