#pragma once
#include <cmath>
#include <cstdint>

namespace HandHitSound {
constexpr unsigned Definition=2197; // authored hard hand impact, waves 341–343
enum class Result {Skipped,Unavailable,Queued,Fault};
// Called after hit admission/cooldown accounting. Feedback never changes that
// result. The backend owns only a temporary audio reference, never an NPC.
template<class Backend>
Result Play(bool enabled,bool accepted,bool weapon,const float* contact,Backend& audio) {
    if(!enabled||!accepted||weapon||!contact)return Result::Skipped;
    for(int i=0;i<3;i++)if(!std::isfinite(contact[i]))return Result::Skipped;
    auto definition=audio.Lookup(Definition);
    if(!definition)return audio.fault?Result::Fault:Result::Unavailable;
    const bool created=audio.Create(definition);
    alignas(16) const float position[4]{contact[0],contact[1],contact[2],1.f};
    const bool positioned=created&&audio.Position(position);
    // Release even when creation returns an empty/expired reference or positioning
    // fails. The sound manager retains its own reference for a registered sound.
    audio.Close();
    if(audio.fault)return Result::Fault;
    return positioned?Result::Queued:Result::Unavailable;
}
}
