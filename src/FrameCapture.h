#pragma once
#include <cstdint>
namespace FrameCapture {
// Carried under the pair mutex in a formerly reserved word. Zero keeps legacy F8.
enum Mode : uint32_t { Independent=0, Linked=1, Requested=2 };
// The companion waits for gameplay before asking the producer for one pair.
struct AfterResume {
    uint64_t expires{},since{},last{};
    void Toggle(uint64_t now){expires=expires?0:now+90000;since=last=0;}
    bool Poll(uint64_t now,bool gameplay){
        if(!expires)return false;
        if(now>=expires){*this={};return false;}
        if(!gameplay){since=last=0;return false;}
        if(!since||now-last>250)since=now;
        last=now;
        if(now-since<1000)return false;
        *this={};return true;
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
