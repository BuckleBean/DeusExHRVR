#pragma once
#include <atomic>
#include <cstdint>
#include "CeilingGuard.h"

// Diagnostic only. Sample the game camera before the VR ceiling/head correction.
namespace AugView {
inline std::atomic<bool> enabled{};
inline std::atomic<uint64_t> frame{};
inline void sample(float height,uint32_t now){
    const auto value=height>0&&height<2000?uint32_t(height):0;
    frame.store((uint64_t(now)<<32)|value);
}
struct View {unsigned age,height,stance;};
inline View read(uint32_t now){
    auto value=frame.load();
    unsigned age=now-unsigned(value>>32),height=unsigned(value);
    return {age,height,!height||age>250?0u:CeilingGuard::Crouched(float(height))?1u:2u};
}
}
