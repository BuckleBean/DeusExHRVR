#pragma once
#include <cstdint>
#include <cstring>
// [VR] SoundTraceLog=1: a diagnostic log of the sounds the game starts, to find how it
// makes an object's own impact sound. Pure parts here; the hooks are in SoundTraceRuntime.inl.
namespace SoundTrace {
constexpr unsigned MaxLines=20000;
// Code addresses in the preferred image (0x400000) are what the log prints.
constexpr uintptr_t TextStart=0x401000,TextEnd=0xa7e000;
// Is a value on the stack a return address: inside the game's code, right after a call?
// bytes: the 7 bytes before the address. call rel32 (E8), call [abs]/reg+disp32 (FF 15/FF 9x),
// call reg+disp8 (FF 5x), call reg (FF Dx).
inline bool AfterCall(const unsigned char* before7) {
    if(before7[2]==0xe8)return true;
    if(before7[1]==0xff&&(before7[2]==0x15||(before7[2]&0xf8)==0x90))return true;
    if(before7[4]==0xff&&(before7[5]&0xf8)==0x50)return true;
    if(before7[5]==0xff&&(before7[6]&0xf8)==0xd0)return true;
    return false;
}
#if defined(_M_IX86)
// Pinned to DXHRDC.exe SHA256 8266B6B4...BA510A1. Relocation-free bytes only.
inline bool Matches(uintptr_t base) {
    auto at=[&](uintptr_t a){return reinterpret_cast<const void*>(base+a-0x400000);};
    // Every sound is created here (thiscall, five arguments).
    if(std::memcmp(at(0x5f3717),"\x53\x57\x8b\xd9\x75\x11\x8b\x7c\x24",9))return false;
    // A sound's position (thiscall, one float4).
    if(std::memcmp(at(0x5f2f70),"\x55\x8b\xec\x83\xe4\xf0\x8b\xc1\x83\xec\x0c\xb9\x00\x01\x00\x00",16))return false;
    // One sound from an object's sound table, with its switch and strength.
    if(std::memcmp(at(0x605370),"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x24\x53\x8b\x5d\x08\x56\x57\x85",16))return false;
    // An object's sound table run for one event type (three entry points).
    if(std::memcmp(at(0x605820),"\x8b\x44\x24\x14\x33\xc9\x83\xec\x08\x3b\xc1\x74\x2c",13))return false;
    if(std::memcmp(at(0x605b00),"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x14\x8b\x45\x14",12))return false;
    if(std::memcmp(at(0x605950),"\x8b\x44\x24\x1c\x33\xd2\x83\xec\x18\x3b\xc2\x74\x2c\x8b\x08\x89",16))return false;
    return true;
}
#endif
}
