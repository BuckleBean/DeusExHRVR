#pragma once
#include <atomic>
#include <cstdint>

// A definite miss cannot be a player model. Never forget an identifier while
// another thread might still see an old pose or a submitted body packet.
// Reuse, collisions and saturation fall back to the original selection.
namespace ModelFilter {
struct History {
    std::atomic<uint32_t> words[32]{};
    static unsigned bit(uintptr_t render){return (uint32_t(render)*0x9e3779b1u)>>22;}
    void remember(uintptr_t render){
        const unsigned k=bit(render);
        words[k/32].fetch_or(1u<<(k%32));
    }
    bool possible(uintptr_t render)const{
        const unsigned k=bit(render);
        return (words[k/32].load()&(1u<<(k%32)))!=0;
    }
};
inline History history;
inline std::atomic<bool> enabled{true};
inline bool unrelated(const void* drawable,bool observing){
    if(observing||!drawable||!enabled.load(std::memory_order_relaxed))return false;
    return !history.possible(static_cast<const uint32_t*>(drawable)[3]);
}
}
