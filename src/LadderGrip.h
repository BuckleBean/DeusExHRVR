#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>

namespace LadderGrip {
// Only the local type-7 request path is evidence. Other calls include
// animation and position queries during traversal. No native pointers kept
// for dereferencing, and no game calls while holding this lock.
struct Gate {
    static constexpr uintptr_t Request=0x69aa04;
    static constexpr uint64_t FreshMs=50;
    std::atomic<bool> enabled{};
    std::mutex guard;
    uintptr_t player{};
    uint64_t ready{},clear{};
    static bool fresh(uint64_t now,uint64_t tick){
        return tick&&now>=tick&&now-tick<=FreshMs;
    }
    void reset(){
        std::lock_guard lock(guard);
        player=0;ready=clear=0;
    }
    void sense(uint64_t now,uintptr_t actor,bool free){
        std::lock_guard lock(guard);
        if(!free||!actor||actor!=player||!fresh(now,clear))ready=0;
        player=actor;
        clear=free&&actor?now:0;
    }
    void observe(uint64_t now,uintptr_t actor,bool accepted){
        std::lock_guard lock(guard);
        if(actor&&actor==player)ready=accepted?now:0;
    }
    bool available(uint64_t now){
        if(!enabled.load())return false;
        std::lock_guard lock(guard);
        return player&&fresh(now,ready)&&fresh(now,clear);
    }
};
inline Gate gate;
}
