#pragma once
#include <cstdint>

namespace MenuCursorPolicy {
// Keep game intent distinct from the temporary presentation override.
struct Intent {
    bool held{},desired{};
    bool Acquire(bool current){if(!held){desired=current;held=true;}return false;}
    bool Set(bool value){desired=value;return held?false:value;}
    bool Get(bool native)const{return held?desired:native;}
    bool Release(){held=false;return desired;}
};
struct Acknowledgment {
    uint32_t request{};uint64_t hiddenFrom{};
    void Reset(){request=0;hiddenFrom=0;}
    bool Observe(uint32_t wanted,bool hidden,uint64_t frame){
        if(!wanted||!hidden||!frame){Reset();return false;}
        if(request!=wanted){request=wanted;hiddenFrom=frame;return false;}
        return frame>hiddenFrom;
    }
};
inline bool Allows(uint32_t request,uint32_t ack,uint64_t hiddenFrame,uint64_t sourceFrame,bool fresh){
    // Exact frame matching also rejects an old acknowledgment after restoration.
    // A mailbox race may keep one frame opaque; it must never reveal a cursor.
    return request&&ack==request&&hiddenFrame&&sourceFrame==hiddenFrame&&fresh;
}
// MenuTranslucency on its own (Mark, December 4): with MenuCursorSuppression off the
// panel is translucent whenever requested, so the game's own cursor may show through.
// With suppression on, the confirmed cursor-free frame (allowed) is still required.
inline bool Translucent(bool requested,bool suppression,bool allowed){
    return requested&&(!suppression||allowed);
}
}
