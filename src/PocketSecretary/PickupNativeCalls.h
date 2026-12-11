#pragma once
#include "NativeCalls.h"
#include "ReaderArtwork.h"
#include "ScriptTemporary.h"
namespace SecretaryExperiment::PickupNativeCalls {
// Validate before the shared installer patches InventoryLookup.
inline bool Validate(uintptr_t base){
    const NativeCalls::Signature signatures[]={
        {0x5a7590,"\x56\x8b\x74\x24\x08\x56\xe8\xd5",8},
        {0x66c190,"\x8b\x81\x8c\x00\x00\x00\x8b\x91",8},
        {0x7d07f0,"\x8b\x44\x24\x08\x56\x8b\xf1\x8b",8},
        {0x7d4fd0,"\x51\x56\x57\x8b\xf1\x0f\xb7\x0e",8},
        {0x7d1160,"\xe9\xeb\xfc\xff\xff",5},
        // Cached-loader continuation relies on this publication/callback order.
        {0x776974,"\x89\x86\x14\x28\x00\x00",6},
        {0x776613,"\x83\xbe\x14\x28\x00\x00\x00",7},
        {0x81f1f4,"\xff\xd0\x83\xc4\x08",5},
        {0x81f100,"\xff\xd0\x83\xc4\x08",5},
    };
    if(!NativeCalls::Validate(base))return false;
    for(const auto& s:signatures)if(!NativeCalls::Match(base+s.address-0x400000,s.bytes,s.length))return false;
    return true;
}
inline bool Read(uint32_t address,char& out){
    __try{out=*reinterpret_cast<const char*>(address);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool WriteState(uint32_t address){
    __try{*reinterpret_cast<uint32_t*>(address)=1;return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline ReaderArtwork::Api Artwork(){return {NativeCalls::at<ReaderArtwork::Request>(0x5a7590),
    NativeCalls::at<decltype(ReaderArtwork::Api::settled)>(0x5a6a70),
    NativeCalls::at<decltype(ReaderArtwork::Api::release)>(0x5a6e40),NativeCalls::Thread};}
inline ScriptApi Script(){return {NativeCalls::at<ScriptApi::Construct>(0x7d07f0),
    NativeCalls::at<ScriptApi::Evaluate>(0x7d4fd0),NativeCalls::at<ScriptApi::Destroy>(0x7d1160)};}
}
