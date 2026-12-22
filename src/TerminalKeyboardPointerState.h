#pragma once
#include "DeviceScreen.h"
#include <atomic>
#include <cstdint>
namespace TerminalKeyboard {
inline std::atomic<bool> loginPrompts{};
inline std::atomic<bool> loginField{};
inline unsigned LoginTag(){
    if(!loginPrompts)return 0;
    const auto& s=DeviceScreen::session;
    const auto tag=s.pointer();
    if(!tag)return 0;
    for(unsigned i=0;i<unsigned(DeviceScreen::Page::Count);++i)
        if(bool(s.owners[i].load())!=(i==unsigned(DeviceScreen::Page::Login)))return 0;
    return tag;
}
inline bool Fresh(uint64_t tick,uint64_t now){return tick&&now>=tick&&now-tick<=250;}
struct CursorLease {
    std::atomic<bool> enabled{};
    std::atomic<uint64_t> keyboard{},keypad{},ray{};
    std::atomic<uint64_t> loginTick{};
    std::atomic<unsigned> loginTag{};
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
    bool active(uint64_t now)const{
        if(!enabled)return false;
        if(Fresh(keyboard.load(),now)||Fresh(keypad.load(),now))return true;
        const auto tag=loginTag.load();
        return tag&&tag==LoginTag()&&Fresh(loginTick.load(),now);
    }
    bool visible(uint64_t now)const{return active(now)&&Fresh(ray.load(),now)&&!hidden(now);}
};
inline CursorLease cursorLease;
inline bool FieldPointer(uint64_t now){
    return loginField&&(Fresh(cursorLease.ray.load(),now)||cursorLease.hidden(now));
}
}
