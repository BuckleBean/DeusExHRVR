#pragma once
#include "BoundaryRuntime.h"
#if defined(_M_IX86)
#include "NativeCalls.h"
#include "SyntheticCoordinator.h"
#include "ReaderTextTheme.h"
#include "PickupRuntime.h"

namespace SecretaryExperiment::FunctionalRuntime {
inline std::optional<SyntheticCoordinator> coordinator;
inline std::atomic<bool> yellow{};
inline ReaderTextTheme theme;
inline ReaderTextTheme& Theme(){
    if(PickupRuntime::enabled&&PickupRuntime::pages&&PickupRuntime::pages->active())return PickupRuntime::pages->active()->theme;
    return theme;
}
inline unsigned messages{};
inline const char* preparation="off";
inline void Log(const char* event){
    if(BoundaryRuntime::report&&messages++<64){
        std::fprintf(BoundaryRuntime::report,"synthetic tick=%llu event=%s\n",GetTickCount64(),event);
        std::fflush(BoundaryRuntime::report);
    }
}
inline GamepadBridge::PageInputCommand Take(uint64_t token){
    const auto command=GamepadBridge::TakeIndependentPageCommand(token);
    if(command!=GamepadBridge::PageInputCommand::None){
        const auto at=GamepadBridge::IndependentPageCommandQueuedAt(),now=GetTickCount64();
        char line[160]{};
        sprintf_s(line,"input consumed command=%u queuedAt=%llu ageMs=%llu",unsigned(command),
            static_cast<unsigned long long>(at),static_cast<unsigned long long>(at&&now>=at?now-at:0));
        Log(line);
    }
    return command;
}
inline void Arm(uintptr_t movie,uint64_t generation,bool left,unsigned thread){
    if(coordinator)coordinator->arm(movie,generation,left,thread);
}
inline void Frame(unsigned thread,uint64_t now,bool closed,bool gone,bool valid) noexcept {
    if(PickupRuntime::enabled){
        try{PickupRuntime::Frame(thread,now);}
        catch(...){
            PickupRuntime::pipeline->disable("real-page runtime exception");
            if(PickupRuntime::pages->active())PickupRuntime::pages->active()->coordinator.invalidate("blocked: real-page runtime exception");
            PickupRuntime::Log("real-page runtime exception; native ownership retained");
        }
        return;
    }
    if(!coordinator)return;
    try{coordinator->frame(thread,now,closed,gone,valid);}
    catch(...){coordinator->invalidate("blocked: exception during synthetic operation; native ownership retained");}
}
inline void Notice(const PocketSecretaryNativeHooks::Notice& n,bool entering,unsigned thread) noexcept {
    if(thread!=BoundaryRuntime::expectedThread.load())return;
    if(PickupRuntime::enabled&&PickupRuntime::pages)PickupRuntime::pages->notice(n,entering,thread);
    if(coordinator)coordinator->notice(n,entering,thread);
}
inline bool Omit(void* movie,unsigned thread) noexcept {
    if(PickupRuntime::enabled)return thread==BoundaryRuntime::expectedThread.load()&&PickupRuntime::pages&&PickupRuntime::pages->omit(movie,thread);
    return thread==BoundaryRuntime::expectedThread.load()&&coordinator&&coordinator->omit(movie,thread);
}
inline BoundaryRuntime::Functional Prepare(uintptr_t base,const wchar_t* config,SyntheticCoordinator::Services services){
    const bool pickups=GetPrivateProfileIntW(L"VR",L"PocketSecretaryInHand",1,config)!=0;
    if(!pickups&&GetPrivateProfileIntW(L"VR",L"PocketSecretaryIndependentExperiment",0,config)==0)return {};
    if(!NativeCalls::Validate(base)){preparation="native call signature mismatch; observation only";return {};}
    yellow=GetPrivateProfileIntW(L"VR",L"PocketSecretaryYellow",1,config)!=0;
    services.log=Log;
    services.takeCommand=Take;
    services.pendingCommand=GamepadBridge::IndependentPageCommandPending;
    services.awaitSafe=BoundaryRuntime::AwaitMutationWindow;
    if(pickups){
        services.log=PickupRuntime::Log;
        if(!PickupRuntime::Prepare(base,services,GetPrivateProfileIntW(L"VR",L"PocketSecretaryLootInHand",1,config)!=0)){preparation="real pickups refused: native call signature mismatch";return {};}
        preparation="real pickups prepared; cold assets, native read effects and repeated pages require live validation";
        return {nullptr,Frame,Notice,Omit,true,PickupNativeBindings::requests,
            sizeof(PickupNativeBindings::requests)/sizeof(PickupNativeBindings::requests[0]),PickupRuntime::Installed};
    }
    coordinator.emplace(NativeContext{base},NativeCalls::Lease(),NativeCalls::Page(),services);
    preparation="functional synthetic page ready; one shot; live boundary checks required";
    return {Arm,Frame,Notice,Omit};
}
}
#endif
