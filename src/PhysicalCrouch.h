#pragma once
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace PhysicalCrouch {
// HMD metres from the upright recenter pose, independent of game world scale.
constexpr float down=.35f,up=.18f;
enum Sense : unsigned { Valid=1, Low=2, High=4, Standing=8, Crouched=16, Ceiling=32 };
inline unsigned sense(float drop,float eye,float room){
    if(!std::isfinite(drop)||!std::isfinite(eye)||eye<150||eye>700||std::abs(drop)>2)return 0;
    return Valid|(drop>=down?Low:drop<=up?High:0)|
        (eye<350?Crouched:eye>490?Standing:0)|(room<540?Ceiling:0);
}
// The headset already lowers the eyes and hands. Count only the larger
// descent, keeping the native crouch depth available in a low passage.
inline float overlap(float drop,float eye,float scale){
    if(!sense(drop,eye,1000)||!(scale>0))return 0;
    return std::min(std::max(0.f,drop*scale),std::max(0.f,540.f-eye));
}
struct Sample {uint32_t tick;uint16_t generation;uint16_t sense;};
inline std::atomic<Sample> latest{};
inline std::atomic<bool> enabled{};
struct Camera {
    uintptr_t actor{};
    uint16_t generation{};
    void publish(uintptr_t player,bool reset,unsigned value,uint32_t now){
        if(reset||actor!=player){++generation;actor=player;}
        latest.store({now,generation,uint16_t(value)});
    }
};
struct Input {
    enum Phase { Idle, Lowering, Down, Rising } phase{};
    uint16_t generation{};
    bool armed{},candidate{},pulsing{};
    uint32_t since{},sent{};
    bool poll(Sample sample,uint32_t now,bool gameplay,bool manual){
        if(generation!=sample.generation){*this={};generation=sample.generation;}
        const unsigned s=sample.sense;
        if(!gameplay||!(s&Valid)||now-sample.tick>150){
            candidate=pulsing=false;
            return false;
        }
        // A mapped click or real gamepad always takes control. Never undo a
        // stick crouch just because the headset is still at standing height.
        if(manual){
            phase=Idle;armed=candidate=pulsing=false;
            return false;
        }
        if(pulsing&&now-sent<90)return true;
        pulsing=false;
        if(phase==Lowering){
            if(s&Crouched)phase=Down;
            else if(now-sent>=900)phase=Idle;
            return false;
        }
        if(phase==Rising){
            if(s&Standing)phase=Idle;
            else if(now-sent>=900&&(s&Crouched))phase=Down;
            return false;
        }
        if(phase==Down&&(s&Standing)){phase=Idle;candidate=false;}
        if(phase==Idle&&(s&High))armed=true;
        const bool want=phase==Idle ? armed&&(s&Low)&&(s&Standing)
                                    : (s&High)&&(s&Crouched)&&!(s&Ceiling);
        if(!want){candidate=false;return false;}
        if(!candidate){candidate=true;since=now;return false;}
        if(now-since<80)return false;
        phase=phase==Idle?Lowering:Rising;
        armed=candidate=false;pulsing=true;sent=now;
        return true;
    }
};
}
