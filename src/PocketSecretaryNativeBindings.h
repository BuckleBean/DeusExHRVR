#pragma once
#include "PocketSecretaryProbe.h"
#include "PocketSecretaryNativeHooks.h"
namespace PocketSecretaryNativeBindings {
#if defined(_M_IX86)
namespace H=PocketSecretaryNativeHooks;
// Requests to the SHARED installer, not a second MinHook owner. Keep exact
// signatures identical to the probe for overlapping entries.
inline const PocketSecretaryProbe::Hook requests[]={
    {0x731b80,(void*)&H::Constructor,&H::originals[0],"\x55\x8b\xec\x83\xe4\xf0",6},
    {0x7294b0,(void*)&H::Attach,&H::originals[1],"\x83\xec\x08\x53\x57\x8b\xf9",7},
    {0x72d620,(void*)&H::Unregister,&H::originals[2],"\x56\x57\x8b\xf9\x8b\x47\x6c",7},
    {0x72d8c0,(void*)&H::ResourceDestroy,&H::originals[3],"\x53\x56\x8b\xf1\x33\xdb",6},
    {0x72b920,(void*)&H::ManagerUpdate,&H::originals[4],"\x51\x55\x8b\xe9\x83\x7d\x2c\x00",8},
    {0x72bf90,(void*)&H::ManagerRender,&H::originals[5],"\x51\x53\x56\x57\x8b\xf9",6},
    {0x72b070,(void*)&H::Deferred,&H::originals[6],"\x56\x57\x8b\xf9\x8b\x77\x60",7},
    {0x72d680,(void*)&H::ResourcePass,&H::originals[7],"\x83\xec\x08\x33\xc0",5},
    {0x731980,(void*)&H::Callback,&H::originals[8],"\x53\x8b\x5c\x24\x10",5},
    {0x730510,(void*)&H::MovieUpdate,&H::originals[9],"\x81\xec\x90\x00\x00\x00",6},
    {0x81b120,(void*)&H::OuterUpdate,&H::originals[10],"\x83\xec\x08\xe8\xe8\x79\x18\x00",8},
    {0x618f30,(void*)&H::FrameBegin,&H::originals[11],"\xe8\x3b\xea\xff\xff",5},
    {0x53c270,(void*)&H::Submit,&H::originals[12],"\x53\x55\x8b\xe9\x8b\x45\x00",7},
};
static_assert(sizeof(requests)/sizeof(requests[0])==static_cast<unsigned>(H::Kind::Count));
inline std::atomic<bool> attempted{};
// The coordinator must provide stable callbacks and all non-hook prerequisites.
// This function does not authorize factory calls or infer native mutation safety.
inline bool Install(uintptr_t base,const wchar_t* config,bool experiment,H::Callbacks events={},
                    const PocketSecretaryProbe::Hook* extra=nullptr,size_t extraCount=0){
    if(!experiment)return PocketSecretaryProbe::Install(base,config);
    if(!events.observe || !events.omitAttachment || attempted.exchange(true))return false;
    H::callbacks=events;
    constexpr size_t ordinaryCount=sizeof(requests)/sizeof(requests[0]);
    PocketSecretaryProbe::Hook combined[64]{};
    if(extraCount>64-ordinaryCount||(extraCount&&!extra))return false;
    for(size_t i=0;i<ordinaryCount;++i)combined[i]=requests[i];
    for(size_t i=0;i<extraCount;++i)combined[ordinaryCount+i]=extra[i];
    const bool installed=PocketSecretaryProbe::Install(base,config,combined,ordinaryCount+extraCount);
    if(installed)H::active.store(true,std::memory_order_release);
    return installed;
}
#else
inline bool Install(uintptr_t base,const wchar_t* config,bool experiment){
    return !experiment&&PocketSecretaryProbe::Install(base,config);
}
#endif
}
