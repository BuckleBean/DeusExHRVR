#include "SaveNotices.h"
#include "ScenePrep.h"
#include "SessionTrace.h"
#include <MinHook.h>
#include <intrin.h>
#include "SaveGateRuntime.inl"

namespace SaveNotices {
// HUD dispatch registers cdecl callbacks for 29, 2a/2b, 2c, 2d/2e (hex).
// Each reads just its first stack argument and ends with a plain ret.
using Fn=void(__cdecl*)(void*);
Fn original[4]{};
template<unsigned I> void __cdecl notice(void* self){
    constexpr const char* labels[]{"performed","saving","real-performed","real-saving"};
    if(SessionTrace::quick)SessionTrace::write(SessionTrace::Quick,"HUD %s",labels[I]);
    original[I](self);
}
void start(const wchar_t* path,bool developer,uintptr_t base){
    auto VA=[base](uintptr_t address){return base+address-0x400000;};
    using namespace SessionTrace;
    const bool q=GetPrivateProfileIntW(L"VR",L"QuickSaveLog",0,path)!=0;
    const bool c=GetPrivateProfileIntW(L"VR",L"CrashTraceLog",0,path)!=0;
    const bool fix=SaveGateTrace::cleanupRequested(path);
    if(q||developer||fix){
        SaveGateTrace::install(base);
        if(wcslen(path)<MAX_PATH){
            wcscpy_s(SaveGateTrace::Owner::ini,path);
            SaveGateTrace::Owner::cleanupAvailable=SaveGateTrace::Owner::compatible&&gateObservers==6;
        }
        constexpr uintptr_t methods[]{0xaabeb0,0xaabec8,0xabe050,0xabe06c};
        const Fn hooks[]{notice<0>,notice<1>,notice<2>,notice<3>};
        for(unsigned i=0;i<4;i++){
            auto* p=reinterpret_cast<unsigned char*>(VA(0x8073c0+0x50*i));
            uint32_t name{};int32_t displacement{};
            memcpy(&name,p+25,4);memcpy(&displacement,p+30,4);
            if(memcmp(p,"\x83\xec\x10\x8b\x4c\x24\x14\x33\xc0\x50\x50\x89\x44\x24\x08\x89\x44\x24\x0c\x8d\x44\x24\x08\x50\x68",25)||
               name!=VA(methods[i])||p[29]!=0xe8||uintptr_t(p+34)+displacement!=VA(0x7c07b0)||
               memcmp(p+64,"\x83\xc4\x10\xc3",4))continue;
            if(MH_CreateHook(p,(void*)hooks[i],(void**)&original[i])!=MH_OK)continue;
            if(MH_EnableHook(p)==MH_OK)++observers;
            else MH_RemoveHook(p);
        }
    }
    configure((1u<<Quick)|(1u<<Crash),(unsigned(q)<<Quick)|(unsigned(c)<<Crash));
    write(Quick,"cleanup=config requested=%u enabled=%u",unsigned(fix),unsigned(SaveGateTrace::Owner::enabled()));
}
void mode(int camera,uint64_t frame){
    SessionTrace::camera=camera;
    SessionTrace::write(SessionTrace::Crash,"camera=%d frame=%llu",camera,frame);
}
void configureLogs(unsigned changed,unsigned saved){SessionTrace::configure(changed,saved);}
unsigned active(){
    return (unsigned(SessionTrace::quick.load())<<SessionTrace::Quick)|
           (unsigned(SessionTrace::crash.load())<<SessionTrace::Crash);
}
}
