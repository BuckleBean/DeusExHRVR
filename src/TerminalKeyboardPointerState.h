#pragma once
#include <atomic>
#include <cstdint>
namespace TerminalKeyboard {
inline bool Fresh(uint64_t tick,uint64_t now){return tick&&now>=tick&&now-tick<=250;}
struct CursorLease {
    std::atomic<bool> enabled{};
    std::atomic<uint64_t> keyboard{},keypad{},ray{};
    bool active(uint64_t now)const{return enabled.load()&&(Fresh(keyboard.load(),now)||Fresh(keypad.load(),now));}
    bool visible(uint64_t now)const{return active(now)&&Fresh(ray.load(),now);}
};
inline CursorLease cursorLease;
}
