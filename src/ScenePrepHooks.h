#pragma once
#include "LoopTiming.h"
#if defined(_M_IX86)
#include <MinHook.h>
namespace SlowFrame::Scene::Native {
using Method=unsigned(__thiscall*)(void*);
using Plain=unsigned(__cdecl*)();
using Pair=unsigned(__cdecl*)(unsigned,unsigned);
using Fx=void(__cdecl*)(unsigned);
inline Method clothJoin{},clothApply{},join{};
inline Plain world{},ui{};
inline Pair frame{},cleanup{};
inline Fx fx{};

inline unsigned __fastcall clothJoinHook(void* p,void*){Phase t(ClothJoin);return clothJoin(p);}
inline unsigned __fastcall clothApplyHook(void* p,void*){Phase t(ClothApply);return clothApply(p);}
inline unsigned __cdecl worldHook(){Phase t(World);return world();}
inline unsigned __fastcall joinHook(void* p,void*){Nested t(Join);return join(p);}
// Fallbacks only when the normal feature does not own this entry.
inline unsigned __cdecl uiHook(){Phase t(UI);return ui();}
inline unsigned __cdecl frameHook(unsigned a,unsigned b){assembly();return frame(a,b);}
inline unsigned __cdecl cleanupHook(unsigned a,unsigned b){Phase t(Cleanup);return cleanup(a,b);}
inline void __cdecl fxHook(unsigned a){Phase t(Effects);fx(a);}

// Only the two verified call instructions in the game's own job-join path.
// Never hook an OS API, poll the event, or issue a second wait. Read the
// original import slot at call time. The native caller consumes EAX.
using WaitFn=DWORD(WINAPI*)(HANDLE,DWORD);
inline WaitFn* waitImport{};
inline void *afterWait{},*afterRun{},*runTarget{};
inline __declspec(noinline) DWORD WINAPI timedWait(HANDLE h,DWORD ms){
    Nested t(Wait);
    Loop::Timed loopWait(Loop::JobWait);
    return (*waitImport)(h,ms);
}
inline __declspec(naked) void waitSite(){
    __asm call timedWait
    __asm jmp dword ptr [afterWait]
}
// 4D367A passes the dequeued job in EAX. Worker dispatch at 4D3750 is
// deliberately untouched. The outer function sets AL itself on return.
inline __declspec(naked) unsigned __fastcall invokeJob(void*){
    __asm mov eax,ecx
    __asm jmp dword ptr [runTarget]
}
inline __declspec(noinline) unsigned __fastcall timedRun(void* p){
    Nested t(Work);
    return invokeJob(p);
}
inline __declspec(naked) void runSite(){
    __asm mov ecx,eax
    __asm call timedRun
    __asm jmp dword ptr [afterRun]
}
inline bool attach(void* target,void* detour,void** original){
    if(MH_CreateHook(target,detour,original)!=MH_OK)return false;
    if(MH_EnableHook(target)==MH_OK)return true;
    MH_RemoveHook(target);
    return false;
}
struct Image {
    uintptr_t base;
    void* at(unsigned va)const{return reinterpret_cast<void*>(base+va-0x400000);}
    template<size_t N> bool matches(unsigned va,const char (&bytes)[N])const{
        return !memcmp(at(va),bytes,N-1);
    }
    bool points(unsigned va,unsigned target)const{
        void* value{};memcpy(&value,at(va),sizeof(value));return value==at(target);
    }
    bool validWait()const{
        return matches(0x4d3be7,"\x8b\x8e\x34\x40\x00\x00\x6a\xff\x51\xff\x15")&&
            points(0x4d3bf2,0xa81284)&&matches(0x4d3bf6,"\x85\xc0\x74\xc7\x5f\x5e\x5d\x5b\xc3");
    }
    bool validRun()const{
        return matches(0x4d3676,"\x8d\x44\x24\x08\xe8\x01\xfe\xff\xff\x5f\xb0\x01\x5e\x8b\xe5\x5d\xc3")&&
            matches(0x4d3480,"\x56\x8b\xf0\x83\x3e\x01\x57\x0f\x85\xb3\x00\x00\x00");
    }
    void installWait()const{
        if(coverage.load()&WaitBit)return;
        if(!validWait())return;
        waitImport=static_cast<WaitFn*>(at(0xa81284));afterWait=at(0x4d3bf6);
        if(attach(at(0x4d3bf0),(void*)&waitSite,nullptr)){
            coverage.fetch_or(WaitBit);
            Loop::available(Loop::JobWait);
        }
    }
    void install()const{
        const auto have=[](Stage s){return (coverage.load()&(1u<<s))!=0;};
        if(!have(Effects)&&matches(0x57f610,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x34\x02\x00\x00")&&
           matches(0x63156f,"\xe8\x9c\xe0\xf4\xff\x83\xc4\x04")&&
           attach(at(0x57f610),(void*)&fxHook,(void**)&fx))available(Effects);
        if(!have(UI)&&matches(0x81b120,"\x83\xec\x08\xe8\xe8\x79\x18\x00")&&
           attach(at(0x81b120),(void*)&uiHook,(void**)&ui))available(UI);
        if(!have(Assembly)&&matches(0x618f30,"\xe8\x3b\xea\xff\xff\xe8\x16\xfd\xff\xff")&&
           attach(at(0x618f30),(void*)&frameHook,(void**)&frame))available(Assembly);
        if(!have(Cleanup)&&matches(0x6091c0,"\x57\x8b\x3d")&&points(0x6091c3,0xe04eb4)&&
           matches(0x6091c7,"\x85\xff\x0f\x84\xaa\x00\x00\x00")&&
           attach(at(0x6091c0),(void*)&cleanupHook,(void**)&cleanup))available(Cleanup);
        if(matches(0x484560,"\x56\x8b\xf1\x8b\x4e\x0c\xe8\xa5\xe9\x04\x00")&&
           attach(at(0x484560),(void*)&clothJoinHook,(void**)&clothJoin))available(ClothJoin);
        if(matches(0x484690,"\x56\x57\x8b\xf1\x33\xff\x39\x3e\x7e\x23")&&
           attach(at(0x484690),(void*)&clothApplyHook,(void**)&clothApply))available(ClothApply);
        if(matches(0x61b1b0,"\x51\x80\x3d")&&points(0x61b1b3,0x1c4c730)&&
           matches(0x61b1b7,"\x00\x74\x19")&&
           attach(at(0x61b1b0),(void*)&worldHook,(void**)&world))available(World);
        if(!matches(0x4d3b30,"\x53\x55\x56\x57\x8b\xf1\x8d\xbe\x1c\x40\x00\x00")||
           !points(0xa92d28,0x4d3b30)||!matches(0x4d3b80,"\xe8\x5b\xfa\xff\xff\x84\xc0")||
           !matches(0x4d3bb8,"\xe8\x23\xfa\xff\xff\x84\xc0")||
           !attach(at(0x4d3b30),(void*)&joinHook,(void**)&join))return;
        coverage.fetch_or(JoinBit);
        installWait();
        if(validRun()){
            runTarget=at(0x4d3480);afterRun=at(0x4d367f);
            if(attach(at(0x4d367a),(void*)&runSite,nullptr))coverage.fetch_or(WorkBit);
        }
    }
};
inline std::atomic<bool> initialized{},attempted{};
inline void ensure(uintptr_t base){
    if(attempted.load(std::memory_order_relaxed)||!sceneMode(live())||
       !initialized.load()||attempted.exchange(true))return;
    const auto e=GetLastError();
    Image{base}.install();
    SetLastError(e);
}
}
#endif
