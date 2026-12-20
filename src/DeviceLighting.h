#pragma once
#include <cstdint>

// EffectShader IDs of the captured DXBC corresponding to LumaPasses' lighting
// variants. Works even when the optional shader swap table isn't installed.
// An unknown shader is not evidence of missing lighting.
namespace DeviceLighting {
inline unsigned identify(uint64_t shader){
    switch(shader){
    case 0x1995e4ceb0d05816ull:return 0x0b16dd34u;
    case 0x2fad84570c584d4dull:return 0x944c549du;
    case 0x2fd52de3b0b01fe4ull:return 0x00c1331bu;
    case 0x52b2448c6e3f414full:return 0x7e526193u;
    case 0x742494d780d985adull:return 0x5ef35a1eu;
    case 0xa606f2f5d3087a54ull:return 0x4c48af67u;
    case 0xd60f04e26fce2af3ull:return 0xd6937db8u;
    case 0xe4bbb6b6c86cceb9ull:return 0x2175b8f6u;
    case 0xff3c7df229b52590ull:return 0xc7b58ef0u;
    default:return 0;
    }
}
}
