#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace HandHitSound {
constexpr unsigned Definition=2197; // authored hard hand impact, waves 341–343
// [VR] HandHitSoundVolume, percent of the game's own level for this one sound.
// The game multiplies a sound's own gain (1.0 when made) into its volume every frame.
constexpr int DefaultVolumePercent=1000,MinVolumePercent=50,MaxVolumePercent=2000;
inline float Gain(int percent){
    if(percent<MinVolumePercent)percent=MinVolumePercent;
    if(percent>MaxVolumePercent)percent=MaxVolumePercent;
    return float(percent)/100.f;
}
// As the menu sends it (transport 35): 0 unavailable or keep, 1 off, else volume / 10 (5-200).
constexpr unsigned WireOff=1,WireMin=MinVolumePercent/10,WireMax=MaxVolumePercent/10,WireFine=5,WireCoarse=25,WireCoarseFrom=100;
inline constexpr bool ValidWire(unsigned v){return v==WireOff||(v>=WireMin&&v<=WireMax);}
inline unsigned Wire(bool on,int percent){
    if(!on)return WireOff;
    const unsigned v=unsigned((std::lround(Gain(percent)*100.f)+5)/10);
    return v<WireMin?WireMin:v>WireMax?WireMax:v;
}
// Menu steps: OFF, then 50% to 1000% by 50%, then to 2000% by 250%.
inline unsigned WireUp(unsigned v){
    if(v==WireOff)return WireMin;
    return v<WireCoarseFrom?std::min(WireCoarseFrom,(v/WireFine+1)*WireFine):std::min(WireMax,(v/WireCoarse+1)*WireCoarse);
}
inline unsigned WireDown(unsigned v){
    if(v==WireOff||v<=WireMin)return WireOff;
    return v<=WireCoarseFrom?std::max(WireMin,(v-1)/WireFine*WireFine):std::max(WireCoarseFrom,(v-1)/WireCoarse*WireCoarse);
}
enum class Result {Skipped,Unavailable,Queued,Fault};
// Called after hit admission/cooldown accounting. Feedback never changes that
// result. The backend owns only a temporary audio reference, never an NPC.
template<class Backend>
Result Play(bool enabled,bool accepted,bool weapon,const float* contact,float gain,Backend& audio) {
    (void)weapon; // hand and weapon hits sound the same
    if(!enabled||!accepted||!contact)return Result::Skipped;
    for(int i=0;i<3;i++)if(!std::isfinite(contact[i]))return Result::Skipped;
    auto definition=audio.Lookup(Definition);
    if(!definition)return audio.fault?Result::Fault:Result::Unavailable;
    const bool created=audio.Create(definition);
    // A gain that cannot be set leaves the game's own level; the sound still plays.
    if(created&&gain!=1.f)audio.Gain(gain);
    alignas(16) const float position[4]{contact[0],contact[1],contact[2],1.f};
    const bool positioned=created&&audio.Position(position);
    // Release even when creation returns an empty/expired reference or positioning
    // fails. The sound manager retains its own reference for a registered sound.
    audio.Close();
    if(audio.fault)return Result::Fault;
    return positioned?Result::Queued:Result::Unavailable;
}
}
