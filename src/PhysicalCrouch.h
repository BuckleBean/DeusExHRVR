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
// Input owns the toggle. Publish ownership only for this player / recenter.
// Zero is reserved for ordinary stick control.
inline std::atomic<unsigned> owned{};
// If the stick lowered the camera first, leave ordinary leaning alone, then
// compress deeper bends continuously. Never apply this to a physical toggle.
inline float manualLift(float drop,float eye,float scale){
    if(!std::isfinite(drop)||!std::isfinite(eye)||drop<=0||scale<=0||eye<=0)return 0;
    const float weight=std::clamp((490.f-eye)/140.f,0.f,1.f);
    const float extra=std::max(0.f,drop*scale-eye*.15f);
    return weight*extra*(extra/(extra+eye*.35f));
}
struct Height {
    float standing{},lift{};
    uint32_t last{},lastOwned{};
    bool following{};
    float update(float eye,bool physical,uint32_t now){
        if(!std::isfinite(eye)||eye<150||eye>700)return 0;
        const float dt=std::min(now-last,50u)*.001f;
        last=now;
        if(physical&&standing>0){
            // Remove only the game's stance animation. The actor's floor
            // position and the full HMD displacement still pass through.
            following=true;
            lastOwned=now;
            lift=std::max(0.f,standing-eye);
        }else if(following){
            // The stance detector reports standing before the animation
            // finishes. Keep cancelling its tail, including a manual rise.
            // Ease out any residual if the animation stops short.
            const float decay=now-lastOwned>400?120.f*dt:0.f;
            lift=std::max(0.f,std::min(standing-eye,lift-decay));
            if(lift==0)following=false;
        }
        if(!following&&eye>490)standing=eye;
        return lift;
    }
};
struct Sample {uint32_t tick;uint16_t generation;uint16_t sense;};
inline std::atomic<Sample> latest{};
inline std::atomic<bool> enabled{};
struct Camera {
    Height height{};
    uintptr_t actor{};
    uint16_t generation{};
    void publish(uintptr_t player,bool reset,unsigned value,uint32_t now){
        if(reset||actor!=player){++generation;actor=player;height={};}
        latest.store({now,generation,uint16_t(value)});
    }
};
struct Input {
    enum Phase { Idle, Lowering, Down, Rising } phase{};
    uint16_t generation{};
    bool armed{},candidate{},pulsing{};
    bool low{},waitClick{},waitSprint{};
    uint32_t since{},sent{};
    bool poll(Sample sample,uint32_t now,bool gameplay,bool manual){
        if(generation!=sample.generation){*this={};generation=sample.generation;}
        const unsigned s=sample.sense;
        if(!gameplay||!(s&Valid)||now-sample.tick>150){
            candidate=pulsing=false;
            return false;
        }
        // The caller passes only manual clicks that survive the stance filter.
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
    // Filter gameplay actions after remapping and real-pad merge. An ignored
    // held button must not turn into a fresh press when the player rises.
    unsigned filter(Sample sample,uint32_t now,bool gameplay,unsigned buttons,
                    unsigned click,unsigned sprint){
        if(generation!=sample.generation){*this={};generation=sample.generation;}
        if(!(buttons&click))waitClick=false;
        if(!(buttons&sprint))waitSprint=false;
        if(!gameplay){
            poll(sample,now,false,false);
            return buttons;
        }
        // A missed camera sample cannot establish that the player stood up.
        if((sample.sense&Valid)&&now-sample.tick<=150){
            if(sample.sense&Low)low=true;
            if(sample.sense&High)low=false;
        }
        if(low||phase!=Idle){
            if(buttons&click)waitClick=true;
            if(buttons&sprint)waitSprint=true;
        }
        if(waitClick)buttons&=~click;
        if(waitSprint)buttons&=~sprint;
        if(poll(sample,now,true,(buttons&click)!=0))buttons|=click;
        return buttons;
    }
};
}
