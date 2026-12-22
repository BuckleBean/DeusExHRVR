#pragma once
#include <cstdint>
namespace FrameCapture {
// Carried under the pair mutex in a formerly reserved word. Zero keeps legacy F8.
enum Mode : uint32_t { Independent=0, Linked=1, Requested=2 };
// The sequence stays in the companion. Each shot uses the existing one-pair request.
enum class Sequence : unsigned { Single=1, Burst=3 };
struct AfterResume {
    Sequence sequence{Sequence::Single};
    unsigned remaining{};
    uint64_t expires{},due{},last{};
    bool Armed(Sequence choice) const {return remaining&&sequence==choice;}
    void Toggle(uint64_t now,Sequence choice){
        if(Armed(choice)){*this={};return;}
        *this={choice,unsigned(choice),now+90000};
    }
    bool Poll(uint64_t now,bool gameplay){
        if(!remaining)return false;
        if(now>=expires){*this={};return false;}
        if(!gameplay){due=last=0;return false;}
        // After a menu or a stall wait for stable play again. Never catch up
        // missed shots or restart a partially completed burst from shot one.
        if(!due||now-last>250)due=now+(remaining==unsigned(sequence)?3000:2000);
        last=now;
        if(now<due)return false;
        if(--remaining){due+=2000;expires=now+90000;}
        else *this={};
        return true;
    }
};
inline bool Recent(uint32_t stamp,uint32_t now){return stamp&&uint32_t(now-stamp)<1000;}
struct Request {
    bool down{},pending{},menu{};
    uint64_t started{};
    bool Poll(bool pressed,bool linked,uint64_t now=0,bool menuShot=false) {
        const bool edge=pressed&&!down;
        down=pressed;
        if(menuShot||(linked&&edge))started=now;
        menu=menuShot||(menu&&pending&&!edge);
        pending=(linked||menu)&&(pending||edge||menuShot)&&now-started<1000;
        if(!pending)menu=false;
        return edge||menuShot;
    }
    Mode Next(bool linked) const {return pending?Requested:linked?Linked:Independent;}
};
struct Receiver {
    Mode mode{};
    bool Take(bool localEdge,bool fresh) {
        if(mode==Independent)return localEdge;
        const bool requested=mode==Requested;
        mode=Linked;
        return fresh&&requested;
    }
};
}
