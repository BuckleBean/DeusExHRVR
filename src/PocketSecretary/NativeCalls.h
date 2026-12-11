#pragma once
#include "NativeContext.h"
#include <windows.h>

namespace SecretaryExperiment::NativeCalls {
inline uintptr_t image{};
struct Signature {uintptr_t address;const char* bytes;size_t length;};
inline const Signature signatures[]={
    {0x5a7120,"\x8b\x4c\x24\x04\x33\xd2",6},
    {0x5a6a50,"\x8b\x44\x24\x04\x8b\x00",6},
    {0x5a6a70,"\x8b\x44\x24\x04\x85\xc0",6},
    {0x5a6e40,"\x56\x8b\x74\x24\x08\x8b\x0e",7},
    {0x72c0d0,"\x56\x8b\x74\x24\x08\x57\x8b\xf9",8},
    {0x72f830,"\x8b\x49\x4c\x8b\x01\x8b\x40\x5c",8},
    {0x72f9f0,"\x8b\x44\x24\x04\x56\x50\x8b\xf1",8},
    {0x858ab0,"\x8b\x44\x24\x04\x8b\x40\x04",7},
    {0x859b00,"\x81\xec\x28\x01\x00\x00",6},
    {0x72f8b0,"\x8b\x54\x24\x10\x8b\x49\x4c",7},
};
inline bool Match(uintptr_t address,const char* bytes,size_t length){
    __try{return std::memcmp(reinterpret_cast<void*>(address),bytes,length)==0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Run before the shared probe patches invoke/shutdown. Later calls use their
// public entrypoints, preserving the single existing observation owner.
inline bool Validate(uintptr_t base){
    if(!base||base>UINT32_MAX-0x1890b03u)return false;
    for(const auto& s:signatures)if(!Match(base+s.address-0x400000,s.bytes,s.length))return false;
    image=base;return true;
}
template<class T>T at(uintptr_t address){return reinterpret_cast<T>(image+address-0x400000);}
// GFxMovieView::CreateObject is void, with four stack arguments (ret 10h).
// The game's own wrapper calls slot +34h with this signature at 0x731a38.
// Validate the actual slot before calling; do not treat an undefined result as success.
inline bool CreateMovieObject(void* wrapper,MovieValue* out,const char* name,const MovieValue* args,unsigned count){
    using Create=void(__thiscall*)(void*,MovieValue*,const char*,const MovieValue*,unsigned);
    void* movie{};Create create{};
    __try{
        movie=*reinterpret_cast<void**>(static_cast<unsigned char*>(wrapper)+0x4c);
        if(!movie)return false;
        create=reinterpret_cast<Create>((*reinterpret_cast<uintptr_t**>(movie))[0x34/4]);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    if(create!=at<Create>(0x859b00))return false;
    create(movie,out,name,args,count);
    return (out->type&0x40)&&out->interfacePtr;
}
inline void* __cdecl Lookup(uint32_t key){
    // Validate the real archive name as well as its hash; never adopt another
    // cached resource or change its callback fields.
    auto* handle=at<void*(__cdecl*)(uint32_t)>(0x5a7120)(key);
    NativeContext context{image};uint32_t name{};
    return context.field(reinterpret_cast<uintptr_t>(handle),0x18,name)&&
        context.string(name,"pc-w\\ebook_a.drm")?handle:nullptr;
}
inline unsigned Thread(){return GetCurrentThreadId();}
inline LeaseApi Lease(){return {Lookup,at<decltype(LeaseApi::retain)>(0x5a6a50),
    at<decltype(LeaseApi::settled)>(0x5a6a70),at<decltype(LeaseApi::release)>(0x5a6e40)};}
inline PageApi Page(){return {at<PageApi::Factory>(0x72c0d0),at<PageApi::Shutdown>(0x72f9f0),Thread,
    {at<TextApi::Invoke>(0x72f830),at<ColorApi::Drop>(0x858ab0)}};}
}
