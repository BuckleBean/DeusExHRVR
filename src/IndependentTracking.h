#pragma once
#include "SharedPair.h"

namespace IndependentTracking {
using Transport::Tracking;
using Transport::Preview;
using Transport::HeadTracked;
using Transport::RightTracked;
using Transport::LeftTracked;

// Each side gets one attempt. No blocking, spinning, or access to the keyed texture.
inline uint64_t receipt(Preview& slot){
    return uint64_t(InterlockedCompareExchange64(&slot.consumed,0,0));
}
inline bool publish(Preview& slot,LONG generation,const Tracking& candidate){
    if(!generation||!candidate.valid||!candidate.id||InterlockedCompareExchange(&slot.lock,1,0))return false;
    slot.generation=generation;
    slot.pose=candidate;
    InterlockedExchange(&slot.lock,0);
    return true;
}
inline bool tracked(const Tracking& t){
    return t.valid&&(t.reserved&HeadTracked)&&(!t.leftGrip.valid||(t.reserved&LeftTracked))&&
        (!t.rightGrip.valid||(t.reserved&RightTracked));
}
inline bool matches(const Tracking& t,const Tracking& p,uint64_t now){
    return tracked(t)&&tracked(p)&&t.id&&p.id==t.id+1&&p.id&&t.displayTime&&p.displayTime>t.displayTime&&
        p.tick>=t.tick&&p.tick<=now&&now-p.tick<250&&
        t.leftGrip.valid==p.leftGrip.valid&&t.rightGrip.valid==p.rightGrip.valid&&
        t.leftController.valid==p.leftController.valid&&t.rightController.valid==p.rightController.valid;
}
// The game still samples actions exactly once via its usual mailbox. Reuse only
// pose data from one locate time, keeping the authoritative buttons and grip values.
inline void usePose(Tracking& t,const Tracking& p){
    const auto pad=t.gamepad;
    const auto buttons=t.controllerButtons,flags=t.reserved;
    t=p;
    t.gamepad=pad;t.controllerButtons=buttons;t.reserved=flags;
}
enum class Pick:unsigned { Normal, Previewed, Held };
struct Camera {
    uint64_t last{};
    LONG generation{};
    Tracking chosen{};
    void clear(Preview* slot){
        if(last&&slot)InterlockedExchange64(&slot->consumed,0);
        last=0;generation=0;chosen.id=0;
    }
    // Only the gameplay camera participates. Never write a preview into the
    // tracking reader's cache, scope sample, menus or paused scenes.
    Pick choose(Preview& slot,LONG gen,Tracking& t,uint64_t now,bool fresh=true){
        if(!gen||generation!=gen||!tracked(t)){
            clear(&slot);return Pick::Normal;
        }
        // An extra camera update can occur while the normal producer is still
        // behind. Never take a backwards step or mix two poses for one target.
        if(chosen.id&&chosen.id==last&&t.id<last&&matches(t,chosen,now)){
            usePose(t,chosen);return Pick::Held;
        }
        // A contended primary read can retain an already chosen pose, but
        // cannot advance to a new target on the strength of cached input.
        if(!fresh||t.id!=last||InterlockedCompareExchange(&slot.lock,1,0)){
            return holdOrNormal(t,now);
        }
        const auto candidate=slot.pose;
        const bool same=slot.generation==gen;
        InterlockedExchange(&slot.lock,0);
        if(!same||!matches(t,candidate,now))return holdOrNormal(t,now);
        chosen=candidate;usePose(t,chosen);return Pick::Previewed;
    }
    Pick holdOrNormal(Tracking& t,uint64_t now){
        if(chosen.id&&t.id==chosen.id&&t.displayTime==chosen.displayTime&&
           now>=chosen.tick&&now-chosen.tick<250&&
           t.leftGrip.valid==chosen.leftGrip.valid&&t.rightGrip.valid==chosen.rightGrip.valid&&
           t.leftController.valid==chosen.leftController.valid&&t.rightController.valid==chosen.rightController.valid){
            usePose(t,chosen);return Pick::Held;
        }
        chosen.id=0;return Pick::Normal;
    }
    void used(Preview& slot,LONG gen,const Tracking& t){
        if(!gen||!tracked(t)||!t.id||!t.displayTime){clear(&slot);return;}
        generation=gen;last=t.id;
        InterlockedExchange64(&slot.consumed,LONG64(last));
    }
};
}
