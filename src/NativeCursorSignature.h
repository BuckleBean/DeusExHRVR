#pragma once
#include <cstdint>
#include <cstring>
namespace NativeCursorSignature {
// Verify complete setter/getter bodies, including relocated operands and call targets.
inline bool Matches(uintptr_t memory,uintptr_t loaded){
    auto VA=[&](uintptr_t address){return loaded+address-0x400000;};
    auto At=[&](uintptr_t address){return reinterpret_cast<const void*>(memory+address-0x400000);};
    unsigned char setter[]={0x8a,0x44,0x24,0x04,0x38,0x05,0,0,0,0,0x74,0x19,0xa2,0,0,0,0,
        0xe8,0x6a,0xfc,0xff,0xff,0x8b,0x0d,0,0,0,0,0x85,0xc9,0x74,0x05,0xe9,0xcb,0x62,0xc9,0xff,0xc3};
    uint32_t flag=uint32_t(VA(0x1cad9b9)),owner=uint32_t(VA(0xe51498));
    memcpy(setter+6,&flag,4);memcpy(setter+13,&flag,4);memcpy(setter+24,&owner,4);
    unsigned char getter[]={0xa0,0,0,0,0,0xc3};memcpy(getter+1,&flag,4);
    // Refresh starts with a fixed stack allocation and a relocated mode flag.
    unsigned char refresh[]={0x83,0xec,0x14,0x80,0x3d,0,0,0,0,0,0x53,0x56};
    uint32_t mode=uint32_t(VA(0x1cad9b8));memcpy(refresh+5,&mode,4);
    return !memcmp(At(0x81a4b0),setter,sizeof(setter))&&
        !memcmp(At(0x81a110),getter,sizeof(getter))&&
        !memcmp(At(0x81a130),refresh,sizeof(refresh));
}
}
