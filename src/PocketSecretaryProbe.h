#pragma once
// Probe observations do not call the engine or change arguments. Optional shared
// hook extensions are supplied explicitly by the experiment installer; none are
// supplied in probe-only mode. Constructor fields are deliberately not read.
#include <windows.h>
#include <MinHook.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <atomic>
#include "PocketSecretaryHookPlan.h"
namespace PocketSecretaryProbe {
using Hook=PocketSecretaryHookPlan::Hook;
#if defined(_M_IX86)
inline uintptr_t image{};
inline std::atomic<bool> startupAttempted{};
inline SRWLOCK lock=SRWLOCK_INIT;
inline FILE* log{};
inline unsigned lines{}, sequence{};
struct Tracked {uintptr_t instance{}; unsigned generation{}, updates{}, invokes{}, callbacks{};};
inline Tracked tracked[32]{};
inline void* originals[13]{};
inline void* routes[13]{};
inline uintptr_t Read(uintptr_t p) {
    __try {return *reinterpret_cast<const uintptr_t*>(p);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline unsigned Byte(uintptr_t p) {
    __try {return *reinterpret_cast<const unsigned char*>(p);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline void Text(uintptr_t p,char* out,unsigned size) {
    unsigned i=0;
    __try {for(;i+1<size;++i){char c=*reinterpret_cast<const char*>(p+i);if(!c)break;out[i]=(c>=32&&c<127)?c:'?';}}
    __except(EXCEPTION_EXECUTE_HANDLER){}
    out[i]=0;
}
inline const char* names[]={"construct-entry","attach-entry","callback-entry","input-entry","show-entry","hide-entry","shutdown-entry","delete-mark-entry","destructor-entry","update-entry","invoke-entry","bind-entry","unregister-entry"};
// frame: flags, edi, esi, ebp, pushad-esp, ebx, edx, ecx, eax,
// return address, then original stack arguments. Never edit this frame.
inline void __cdecl Observe(unsigned event,const uint32_t* frame) {
    const DWORD lastError=GetLastError();
    AcquireSRWLockExclusive(&lock);
    if(log && lines<1200 && event<13) {
        uintptr_t self=frame[7], instance=self, resource=0,descriptor=0;
        if(event==2)instance=Read(self+0x10);
        if(event==7 || event==12)instance=frame[10];
        if(event==11)instance=frame[10]; // controller bind's wrapper argument
        Tracked* item=nullptr;
        for(auto& t:tracked)if(t.instance && t.instance==instance){item=&t;break;}
        if(event==0) {
            resource=frame[13];descriptor=Read(resource+0x18);
            // Stable asset identity: descriptor 9719 identifies movie 9729.
            char path[96]{};Text(Read(descriptor),path,sizeof(path));
            if(Read(descriptor+0x94)==9729 && !strcmp(path,"scaleform\\inworld\\readables\\ireader\\ireader")) {
                if(!item)for(auto& t:tracked)if(!t.instance){item=&t;break;}
                if(item)*item={instance,++sequence,0,0,0};
            } else item=nullptr;
        }
        bool emit=item!=nullptr;
        if(item && event==9)emit=item->updates++<3;
        if(item && event==10)emit=item->invokes++<48;
        if(item && event==2)emit=item->callbacks++<96;
        if(emit) {
            if(event!=0){resource=Read(instance+4);descriptor=Read(instance+8);}
            char method[128]{};
            if(event==2)Text(frame[11],method,sizeof(method));
            if(event==10)Text(frame[10],method,sizeof(method));
            fprintf(log,"%u tick=%llu thread=%lu gen=%u %s self=%08x instance=%08x resource=%08x descriptor=%08x caller=%08x args=%08x,%08x,%08x,%08x",
                ++lines,GetTickCount64(),GetCurrentThreadId(),item->generation,names[event],unsigned(self),unsigned(instance),unsigned(resource),unsigned(descriptor),frame[9],frame[10],frame[11],frame[12],frame[13]);
            if(event!=0)fprintf(log," controllers=%u input=%08x gfx=%08x marked=%u inputActive=%u hidden=%u",unsigned(Read(instance+0x14)),unsigned(Read(instance+0x10)),unsigned(Read(instance+0x4c)),Byte(instance+0x38),Byte(instance+0x2f4),Byte(instance+0x1bc));
            if(method[0])fprintf(log," method=%s",method);
            fputc('\n',log);fflush(log);
        }
        // Base destructor unregisters after input cleanup. Retire here so nested
        // input-disable entries during destruction remain visible, without ever
        // dereferencing the object after its lifetime ends.
        if(item && event==12)*item={};
    }
    ReleaseSRWLockExclusive(&lock);
    SetLastError(lastError);
}
// Preserve integer registers, flags, x87, MXCSR and XMM registers; align the
// scratch area for FXSAVE and the C++ call. Tail-jump preserves original ABI.
#define PS_STUB(n) __declspec(naked) inline void Stub##n(){ \
    __asm pushad __asm pushfd __asm mov eax,esp \
    __asm sub esp,544 __asm and esp,0fffffff0h \
    __asm mov [esp+512],eax __asm fxsave [esp] \
    __asm cld __asm sub esp,8 __asm push eax __asm push n \
    __asm call Observe __asm add esp,16 __asm fxrstor [esp] \
    __asm mov esp,[esp+512] __asm popfd __asm popad \
    __asm jmp dword ptr [routes+n*4] }
PS_STUB(0) PS_STUB(1) PS_STUB(2) PS_STUB(3) PS_STUB(4) PS_STUB(5)
PS_STUB(6) PS_STUB(7) PS_STUB(8) PS_STUB(9) PS_STUB(10) PS_STUB(11)
PS_STUB(12)
#undef PS_STUB
inline const Hook hooks[]={
        {0x731b80,(void*)&Stub0,&originals[0],"\x55\x8b\xec\x83\xe4\xf0",6},
        {0x7294b0,(void*)&Stub1,&originals[1],"\x83\xec\x08\x53\x57\x8b\xf9",7},
        {0x731980,(void*)&Stub2,&originals[2],"\x53\x8b\x5c\x24\x10",5},
        {0x728bf0,(void*)&Stub3,&originals[3],"\x80\x7c\x24\x04\x00",5},
        {0x7301a0,(void*)&Stub4,&originals[4],"\x56\x8b\xf1\x8b\x4e\x4c",6},
        {0x7301f0,(void*)&Stub5,&originals[5],"\x56\x8b\xf1\x8b\x4e\x4c",6},
        {0x72f9f0,(void*)&Stub6,&originals[6],"\x8b\x44\x24\x04\x56",5},
        {0x72d080,(void*)&Stub7,&originals[7],"\x8b\x44\x24\x04\xc6\x40\x38\x01",8},
        {0x7302d0,(void*)&Stub8,&originals[8],"\x56\x8b\xf1\x80\xbe\xf4\x02\x00\x00\x00",10},
        {0x730510,(void*)&Stub9,&originals[9],"\x81\xec\x90\x00\x00\x00",6},
        {0x72f830,(void*)&Stub10,&originals[10],"\x8b\x49\x4c\x8b\x01",5},
        // 0x7C05F0 belongs to HudIsolationCheck::InitHook. Do not hook it
        // again. The earlier 0x7294B0 attachment entry provides our observation.
        {0x72d620,(void*)&Stub12,&originals[12],"\x56\x57\x8b\xf9\x8b\x47\x6c",7},
    };
inline bool Install(uintptr_t base,const wchar_t* config,const Hook* extensions=nullptr,size_t extensionCount=0) {
    const bool probeEnabled=GetPrivateProfileIntW(L"VR",L"PocketSecretaryProbe",0,config)!=0;
    if(!probeEnabled && !extensionCount)return true;
    if(extensionCount && !extensions)return false;
    if(startupAttempted.exchange(true))return false; // Includes failed/quarantined attempts; restart required.
    image=base;
    PocketSecretaryHookPlan::Plan plan;
    if(probeEnabled)for(const auto& h:hooks){
        void** route=nullptr;
        for(unsigned i=0;i<13;++i)if(h.original==&originals[i])route=&routes[i];
        if(!route || !plan.add(h,route))return false;
    }
    for(size_t i=0;i<extensionCount;++i)if(!plan.add(extensions[i],nullptr,true))return false;
    // Existing probe-only logging is unchanged. The experiment supplies its own
    // startup outcome when the probe is disabled; no unsolicited log is opened.
    if(probeEnabled){
        if(fopen_s(&log,"DeusExHRVR-pocket-secretary-probe.log","a"))return false;
        fprintf(log,"\nPocketSecretaryProbe v2 ebook-only entry snapshots pid=%lu base=%08x cap=1200\n",GetCurrentProcessId(),unsigned(base));
    }
    struct Api {
        uintptr_t base;unsigned created{};
        void* target(const Hook& h)const{return reinterpret_cast<void*>(base+h.address-0x400000);}
        bool matches(const Hook& h)const{
            const bool ok=std::memcmp(target(h),h.bytes,h.length)==0;
            if(!ok&&log)fprintf(log,"signature mismatch %08x\n",unsigned(h.address));
            return ok;
        }
        bool create(const Hook& h){
            if(MH_CreateHook(target(h),h.hook,h.original)!=MH_OK)return false;
            ++created;return true;
        }
        bool queue(const Hook& h)const{return MH_QueueEnableHook(target(h))==MH_OK;}
        bool apply()const{return MH_ApplyQueued()==MH_OK;}
        bool remove(const Hook& h)const{return MH_RemoveHook(target(h))==MH_OK;}
        bool disable(const Hook& h)const{const auto status=MH_DisableHook(target(h));return status==MH_OK||status==MH_ERROR_DISABLED;}
    } api{base};
    PocketSecretaryHookPlan::Cleanup cleanup{};
    const bool ok=PocketSecretaryHookPlan::Install(plan,api,&cleanup);
    const char* outcome=ok?"enabled":"FAILED (removed)";
    using C=PocketSecretaryHookPlan::Cleanup;
    if(cleanup==C::RemovalIncomplete)outcome="FAILED (removal incomplete)";
    if(cleanup==C::RetainedDisabled)outcome="FAILED (disabled; trampolines retained)";
    if(cleanup==C::RetainedActive)outcome="FAILED (disable incomplete; trampolines retained)";
    if(log){fprintf(log,"hooks=%s count=%u\n",outcome,api.created);fflush(log);}
    return ok;
}
#else
inline bool Install(uintptr_t,const wchar_t*,const Hook* =nullptr,size_t count=0){return count==0;}
#endif
}
