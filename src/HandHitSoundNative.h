#pragma once
#include <cstdint>
#include <cstring>
namespace HandHitSoundNative {
inline bool Matches(uintptr_t base) {
    // Relocation-free entry bytes for the pinned DXHRDC executable.
    if(std::memcmp(reinterpret_cast<const void*>(base+0x5a4c80-0x400000),"\x8b\x44\x24\x04\x3d\x00\x80\x01\x00\x73\x15",11))return false;
    if(std::memcmp(reinterpret_cast<const void*>(base+0x5f08f0-0x400000),"\xd9\xee\x8b\x44\x24\x08\x56\x8b\x74\x24\x08\x6a\x00\x6a\x00\x51",16))return false;
    if(std::memcmp(reinterpret_cast<const void*>(base+0x5f2f70-0x400000),"\x55\x8b\xec\x83\xe4\xf0\x8b\xc1\x83\xec\x0c\xb9\x00\x01\x00\x00",16))return false;
    if(std::memcmp(reinterpret_cast<const void*>(base+0x45dad0-0x400000),"\x8b\x01\x85\xc0\x74\x13\x83\x40\x04\xff\x75\x0d",12))return false;
    // A new sound's gain is 1.0 at +0x14 (constructor 0x5F3020), and each voice's volume
    // is that gain times its group's (0x5F29F0, run again for every voice by 0x5F2BB0).
    if(std::memcmp(reinterpret_cast<const void*>(base+0x5f3038-0x400000),"\xd9\x56\x14\xd9\xee\x33\xdb\xd9\x5e\x18",10))return false;
    if(std::memcmp(reinterpret_cast<const void*>(base+0x5f29f0-0x400000),"\x51\x8b\x51\x74\x85\xd2\x74\x37\x8b\x41\x78\x85\xc0\x74\x30\xd9",16))return false;
    if(std::memcmp(reinterpret_cast<const void*>(base+0x5f2bd2-0x400000),"\x8b\x3c\xab\x8b\xcf\x45\xe8\x13\xfe\xff\xff",11))return false;
    return true;
}
}
