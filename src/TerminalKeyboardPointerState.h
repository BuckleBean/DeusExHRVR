#pragma once
#include "DeviceScreen.h"
#include <atomic>
#include <cstdint>
namespace TerminalKeyboard {
inline bool Fresh(uint64_t tick,uint64_t now){return tick&&now>=tick&&now-tick<=250;}
struct CursorLease {
    std::atomic<bool> enabled{};
    std::atomic<uint64_t> keyboard{},keypad{},ray{};
    std::atomic<unsigned> touchTag{};
    std::atomic<uint64_t> touchTick{};
    void touch(unsigned tag,uint64_t now){
        if(tag)touchTick=now;
        touchTag=tag;
    }
    bool hidden(uint64_t now)const{
        const auto tag=touchTag.load();
        const auto stamp=touchTick.load();
        return tag&&enabled&&tag==DeviceScreen::session.pointer()&&stamp&&now>=stamp&&now-stamp<120;
    }
    bool active(uint64_t now)const{return enabled.load()&&(Fresh(keyboard.load(),now)||Fresh(keypad.load(),now));}
    bool visible(uint64_t now)const{return active(now)&&Fresh(ray.load(),now)&&!hidden(now);}
};
inline CursorLease cursorLease;
}
