#pragma once
#include "ScenePrepHooks.h"
#if defined(_M_IX86)
#include <intrin.h>
namespace SlowFrame::Loop::Native {
using namespace SlowFrame::Scene::Native;
using Tick=unsigned(__cdecl*)(void*);
using One=unsigned(__thiscall*)(void*,unsigned);
using Request=unsigned(__thiscall*)(void*,void*,unsigned);
inline Tick tick{},update{};
inline Plain actors{};
inline One physics{},vs{},ps{};
inline Method submit{},busy{};
inline Request request{};
inline uintptr_t imageBase{};
inline unsigned __cdecl tickHook(void* p){
    point(TickEntry);
    const auto r=tick(p);
    point(TickExit);
    return r;
}
inline unsigned __cdecl updateHook(void* p){point(UpdateEntry);return update(p);}
inline unsigned __cdecl actorsHook(){Timed t(Actors);return actors();}
inline unsigned __fastcall physicsHook(void* p,void*,unsigned step){Timed t(Physics);return physics(p,step);}
inline unsigned __fastcall submitHook(void* p,void*){Timed t(Submit);return submit(p);}

// Preserve the engine's actual ESI target and EAX result. Only these two
// contiguous push/call sites are intercepted, never a process-wide wait.
inline void *afterFirst{},*afterSecond{};
inline __declspec(noinline) DWORD WINAPI first(HANDLE h,WaitFn original){
    Timed t(PreviousResources);return original(h,INFINITE);
}
inline __declspec(noinline) DWORD WINAPI second(HANDLE h,WaitFn original){
    Timed t(PreviousPresent);return original(h,500);
}
inline __declspec(naked) void firstSite(){
    __asm push esi
    __asm push eax
    __asm call first
    __asm jmp dword ptr [afterFirst]
}
inline __declspec(naked) void secondSite(){
    __asm push esi
    __asm push ecx
    __asm call second
    __asm jmp dword ptr [afterSecond]
}
inline unsigned source(uintptr_t returnPC){
    const auto pc=returnPC-imageBase+0x400000;
    if(pc==0x54f8bf)return Pixel;
    if(pc==0x54f9ef)return Vertex;
    return Other;
}
inline unsigned __fastcall busyHook(void* p,void*){
    if(!drawing)return busy(p);
    Resource t(0,lookup(p),source(uintptr_t(_ReturnAddress())));
    return busy(p);
}
inline unsigned __fastcall requestHook(void* p,void*,void* obj,unsigned arg){
    if(!loopMode(live()))return request(p,obj,arg);
    Resource t(1,issue(obj),Other);
    return request(p,obj,arg);
}
inline unsigned build(One fn,Source kind,void* obj,unsigned arg){
    const auto token=live();
    if(!loopMode(token))return fn(obj,arg);
    const auto id=lookup(obj);
    if(!id)return fn(obj,arg);
    Clock a{};
    {Errors guard;a=Clock::read();}
    const unsigned result=fn(obj,arg);
    Errors guard;const auto b=Clock::read();
    if(token==live()&&a.cycles&&b.cycles>=a.cycles&&b.ticks>=a.ticks)
        record({0,ResourceBuild,GetCurrentThreadId(),kind,id,0,a.ticks,b.ticks,
                a.cycles,b.cycles,0,0,token,0},token);
    return result;
}
inline unsigned __fastcall vsHook(void* p,void*,unsigned arg){return build(vs,Vertex,p,arg);}
inline unsigned __fastcall psHook(void* p,void*,unsigned arg){return build(ps,Pixel,p,arg);}
struct Sites:Image {
    bool validFences()const{
        return matches(0x53c2ce,"\x8b\x35")&&points(0x53c2d0,0xa81284)&&
            matches(0x53c2d4,"\x6a\xff\x50\xff\xd6\x8b\x8d\x7c\x15\x11\x00")&&
            matches(0x53c2df,"\x68\xf4\x01\x00\x00\x51\xff\xd6\x3d\x02\x01\x00\x00");
    }
    void start()const{
        imageBase=base;
        if(matches(0x631b60,"\x55\x8b\xec\x83\xe4\xf0\x8b\x0d")&&
           matches(0x633ba9,"\xe8\xb2\xdf\xff\xff\x59\xc3")&&
           attach(at(0x631b60),(void*)&tickHook,(void**)&tick)){
            available(TickEntry);available(TickExit);
        }
        if(matches(0x631190,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x64\x53\x56")&&
           matches(0x631b8e,"\xe8\xfd\xf5\xff\xff\x83\xc4\x04")&&
           attach(at(0x631190),(void*)&updateHook,(void**)&update))available(UpdateEntry);
        if(matches(0x608e30,"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x34")&&
           matches(0x63134f,"\xe8\xdc\x7a\xfd\xff\xe8\x37\xee\x12\x00")&&
           attach(at(0x608e30),(void*)&actorsHook,(void**)&actors))available(Actors);
        if(matches(0x4c7ef0,"\x56\x57\x8b\xf9\x8d\x77\x10\x6a\x00\x8b\xce")&&
           points(0xaa3b10,0x4c7ef0)&&matches(0x4c7ff1,"\xc2\x04\x00")&&
           attach(at(0x4c7ef0),(void*)&physicsHook,(void**)&physics))available(Physics);
        if(!(Loop::coverage.load()&(1u<<Submit))&&
           matches(0x53c270,"\x53\x55\x8b\xe9\x8b\x45\x00\x8b\x50\x24\xff\xd2")&&
           attach(at(0x53c270),(void*)&submitHook,(void**)&submit))available(Submit);
        if(validFences()){
            afterFirst=at(0x53c2d9);afterSecond=at(0x53c2e7);
            if(attach(at(0x53c2d4),(void*)&firstSite,nullptr))available(PreviousResources);
            if(attach(at(0x53c2df),(void*)&secondSite,nullptr))available(PreviousPresent);
        }
        installWait();
        if(matches(0x54c800,"\x56\x8b\xf1\x8a\x46\x08\x84\xc0\x74\x13\x57\x8b\x3d")&&
           points(0x54c80d,0xa812a0)&&matches(0x54c813,"\xff\xd7\x8a\x4e\x08\x84\xc9\x75\xf5")&&
           attach(at(0x54c800),(void*)&busyHook,(void**)&busy))Loop::coverage.fetch_or(BusyBit);
        if(matches(0x54a000,"\x56\x8b\xf1\x8b\x86\xa4\xa1\x00\x00\x6a\xff\x50")&&
           matches(0x54a054,"\xc2\x08\x00")&&
           attach(at(0x54a000),(void*)&requestHook,(void**)&request))Loop::coverage.fetch_or(QueueBit);
        if(matches(0x553600,"\xa1")&&points(0x553601,0x12ab940)&&points(0xa98eb4,0x553600)&&
           matches(0x553605,"\x8b\x40\x24\x8b\x10\x8b\x52\x30\x56\x8d\x71\x18")&&
           attach(at(0x553600),(void*)&vsHook,(void**)&vs))Loop::coverage.fetch_or(VSBit);
        if(matches(0x54c8a0,"\xa1")&&points(0x54c8a1,0x12ab940)&&points(0xa98b6c,0x54c8a0)&&
           matches(0x54c8a5,"\x8b\x40\x24\x8b\x10\x8b\x52\x3c\x56\x8d\x71\x18")&&
           attach(at(0x54c8a0),(void*)&psHook,(void**)&ps))Loop::coverage.fetch_or(PSBit);
    }
};
inline std::atomic<bool> started{};
inline void ensure(uintptr_t base){
    if(started.load(std::memory_order_relaxed)||!loopMode(live())||
       !Scene::Native::initialized.load()||started.exchange(true))return;
    Errors guard;Sites{{base}}.start();
}
}
#endif
