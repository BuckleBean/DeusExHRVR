#pragma once
#include <cstdint>
namespace FrameCapture {
// Carried under the pair mutex in a formerly reserved word. Zero keeps legacy F8.
enum Mode : uint32_t { Independent=0, Linked=1, Requested=2 };
struct Request {
    bool down{},pending{};
    uint64_t started{};
    bool Poll(bool pressed,bool linked,uint64_t now=0) {
        const bool edge=pressed&&!down;
        down=pressed;
        if(linked&&edge)started=now;
        pending=linked&&(pending||edge)&&now-started<1000;
        return edge;
    }
    Mode Next(bool linked) const {return !linked?Independent:pending?Requested:Linked;}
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
