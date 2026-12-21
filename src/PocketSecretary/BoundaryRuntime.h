#pragma once
#include "FrameBoundaryAudit.h"
#include "../PocketSecretaryNativeBindings.h"
#include "../PocketSecretaryRenderFence.h"
#include <cstdio>

namespace SecretaryExperiment::BoundaryRuntime {
#if defined(_M_IX86)
namespace Hooks=PocketSecretaryNativeHooks;
struct Functional {
    void (*arm)(uintptr_t movie,uint64_t generation,bool left,unsigned thread){};
    void (*frame)(unsigned thread,uint64_t now,bool closed,bool gone,bool cleanupValid){};
    void (*notice)(const Hooks::Notice&,bool entering,unsigned thread) noexcept{};
    bool (*omit)(void*,unsigned thread) noexcept{};
    bool pickups{};
    const PocketSecretaryProbe::Hook* extra{};
    size_t extraCount{};
    void (*installed)(bool){};
};
inline Functional functional;
inline bool draining{};
inline FrameBoundaryAudit audit;
inline uintptr_t image{};
inline std::atomic<unsigned> phase{}; // 0 waiting, 1 ordinary book open, 2 closed
inline std::atomic<unsigned> expectedThread{};
inline std::atomic<bool> ready{};
inline FILE* report{};
inline unsigned samples[3]{},complete[3]{},busy[3]{},rejected[3]{};
inline unsigned lastPhase{},lines{};
inline bool leftHand{};
inline void* ordinary{};
inline uint64_t generation{};
inline uintptr_t ordinaryMovie{},ordinaryResource{};
inline std::atomic<bool> identityRead{},unregistered{},resourceGone{},cleanupClear{},cleanupIncomplete{};
inline const Hooks::Notice* unregisterCall{}; // accessed only on the authoritative thread
inline bool pendingCleanupClear{};
inline const char* names[]={"constructor","attachment","unregister","resource-destroy",
    "manager-update","manager-render","deferred-cleanup","resource-pass","callback",
    "movie-update","outer-update","pre-frame","submit"};
static_assert(sizeof(names)/sizeof(names[0])==FrameBoundaryAudit::count);
inline const char* ResultName(PocketSecretaryRenderFence::Result result){
    using R=PocketSecretaryRenderFence::Result;
    switch(result){
    case R::Unvalidated:return "unvalidated";case R::WrongThread:return "wrong-thread";
    case R::Unreadable:return "unreadable";case R::UnsupportedRenderer:return "unsupported-renderer";
    case R::IdentityMismatch:return "identity-mismatch";case R::FrameBuilding:return "frame-building";
    case R::Busy:return "busy";case R::Failed:return "wait-failed";case R::Complete:return "complete";
    }return "unknown";
}
inline bool MutationWindow(){
    const unsigned thread=GetCurrentThreadId();
    if(thread!=expectedThread.load()||!draining)return false;
    const auto snapshot=audit.snapshot();
    if(snapshot.overlap||snapshot.foreign)return false;
    for(const auto& row:snapshot.rows)
        if(row.incomplete||row.unbalanced||row.otherThreads||(row.entries&&row.firstThread!=thread))return false;
    return PocketSecretaryRenderFence::SampleNative(image,true)==PocketSecretaryRenderFence::Result::Complete;
}
// Called at most once by the coordinator per frame, only for pending work.
// Revalidate after the wait: a signaled event alone is not a mutation permit.
inline bool AwaitMutationWindow(){
    if(GetCurrentThreadId()!=expectedThread.load()||!draining)return false;
    const auto snapshot=audit.snapshot();
    if(snapshot.overlap||snapshot.foreign)return false;
    for(const auto& row:snapshot.rows)
        if(row.incomplete||row.unbalanced||row.otherThreads||(row.entries&&row.firstThread!=GetCurrentThreadId()))return false;
    LARGE_INTEGER start{},end{},frequency{};
    if(report)QueryPerformanceCounter(&start);
    const auto result=PocketSecretaryRenderFence::SampleNative(image,true,8);
    if(report){QueryPerformanceCounter(&end);QueryPerformanceFrequency(&frequency);}
    const bool admitted=result==PocketSecretaryRenderFence::Result::Complete&&MutationWindow();
    static unsigned waitLines{};
    if(report&&waitLines++<64){
        const double elapsed=frequency.QuadPart?1000.0*double(end.QuadPart-start.QuadPart)/double(frequency.QuadPart):0;
        std::fprintf(report,"render-wait tick=%llu requestedMs=8 elapsedMs=%.3f result=%s admitted=%d\n",
            GetTickCount64(),elapsed,ResultName(result),int(admitted));std::fflush(report);
    }
    return admitted;
}
// Only the authoritative startup thread writes this file or reads non-atomic
// session fields. Hook callbacks on other threads update atomic counters only.
inline void PreFrame() noexcept {
    uint32_t startup{};
    if(!PocketSecretaryRenderFence::Read32(image+0xe50700-0x400000,startup)||!startup)return;
    expectedThread.store(startup);
    if(GetCurrentThreadId()!=startup)return;
    const unsigned current=functional.pickups?2:phase.load();
    if(!current||current>2||draining)return;
    const bool sampling=samples[current]<120;
    if(!sampling&&!functional.frame)return;
    const auto snapshot=audit.snapshot();
    const auto result=PocketSecretaryRenderFence::SampleNative(image,true);
    if(sampling){
        ++samples[current];
        if(result==PocketSecretaryRenderFence::Result::Complete)++complete[current];
        else if(result==PocketSecretaryRenderFence::Result::Busy)++busy[current];
        else ++rejected[current];
    }
    const bool milestone=sampling&&(current!=lastPhase||samples[current]==8||samples[current]==32||samples[current]==120);
    lastPhase=current;
    if(report&&milestone&&lines<8){
        ++lines;
        std::fprintf(report,"boundary phase=%s generation=%llu left=%d samples=%u complete=%u busy=%u rejected=%u last=%s overlap=%u foreign=%u thread=%lu factory=%s\n",
            current==1?"ordinary-open":"ordinary-closed",static_cast<unsigned long long>(generation),int(leftHand),
            samples[current],complete[current],busy[current],rejected[current],ResultName(result),snapshot.overlap,snapshot.foreign,GetCurrentThreadId(),functional.frame?"GUARDED":"DISABLED");
        std::fprintf(report," ordinary identityRead=%d movie=%p resource=%p unregistered=%d resourceGone=%d cleanupClear=%d cleanupIncomplete=%d\n",
            int(identityRead.load()),reinterpret_cast<void*>(ordinaryMovie),reinterpret_cast<void*>(ordinaryResource),
            int(unregistered.load()),int(resourceGone.load()),int(cleanupClear.load()),int(cleanupIncomplete.load()));
        for(unsigned i=0;i<FrameBoundaryAudit::count;++i){const auto& row=snapshot.rows[i];
            std::fprintf(report," scope=%s entries=%u firstThread=%u otherThreads=%u depth=%u incomplete=%u unbalanced=%u\n",
                names[i],row.entries,row.firstThread,row.otherThreads,row.depth,row.incomplete,row.unbalanced);
        }
        std::fflush(report);
    }
    if(functional.frame){
        draining=true;
        functional.frame(startup,GetTickCount64(),current==2,unregistered.load()&&resourceGone.load(),
            !cleanupIncomplete.load()&&(!unregistered.load()||cleanupClear.load()));
        draining=false;
    }
}
inline void Observe(const Hooks::Notice& notice,bool entering) noexcept {
    if(!ready.load(std::memory_order_acquire))return;
    if(entering&&notice.kind==Hooks::Kind::FrameBegin)PreFrame();
    audit.observe(notice.kind,entering,notice.completed,GetCurrentThreadId(),expectedThread.load());
    if(functional.notice)functional.notice(notice,entering,GetCurrentThreadId());
    if(!phase.load()||GetCurrentThreadId()!=expectedThread.load()||!identityRead.load())return;
    if(notice.kind==Hooks::Kind::Unregister&&notice.count==1&&notice.args[0]==ordinaryMovie&&!unregistered.load()){
        if(entering){
            if(unregisterCall){cleanupIncomplete=true;return;}
            uint32_t input{},gfx{};unregisterCall=&notice;
            pendingCleanupClear=PocketSecretaryRenderFence::Read32(ordinaryMovie+0x10,input)&&input==0&&
                PocketSecretaryRenderFence::Read32(ordinaryMovie+0x4c,gfx)&&gfx==0;
        }else if(unregisterCall==&notice){
            unregisterCall=nullptr;
            cleanupClear=pendingCleanupClear&&notice.completed;
            if(notice.completed)unregistered=true;else cleanupIncomplete=true;
        }else cleanupIncomplete=true;
    }
    if(notice.kind==Hooks::Kind::ResourceDestroy&&!entering&&reinterpret_cast<uintptr_t>(notice.self)==ordinaryResource){
        if(notice.completed)resourceGone=true;else cleanupIncomplete=true;
    }
}
inline bool Omit(void* movie) noexcept {return functional.omit&&functional.omit(movie,GetCurrentThreadId());}
inline void OrdinaryBook(bool open,void* controller,uint64_t serial,bool left) noexcept {
    if(functional.pickups)return;
    if(!ready.load()||!controller||!serial)return;
    uint32_t startup{};
    if(!PocketSecretaryRenderFence::Read32(image+0xe50700-0x400000,startup)||startup!=GetCurrentThreadId())return;
    if(open){
        if(phase.load())return; // one ordinary reading arms the observation window
        uint32_t wrapper{},resource{};const auto address=reinterpret_cast<uintptr_t>(controller);
        const bool valid=address<=UINT32_MAX-0x23&&PocketSecretaryRenderFence::Read32(address+0x20,wrapper)&&
            wrapper&&wrapper<=UINT32_MAX-0x4f&&PocketSecretaryRenderFence::Read32(wrapper+4,resource)&&resource;
        ordinaryMovie=valid?wrapper:0;ordinaryResource=valid?resource:0;identityRead=valid;
        expectedThread=startup;
        ordinary=controller;generation=serial;leftHand=left;phase.store(1);
        if(valid&&functional.arm)functional.arm(ordinaryMovie,serial,left,startup);
    }else if(phase.load()==1&&ordinary==controller&&generation==serial)phase.store(2);
}
inline bool Install(uintptr_t base,const wchar_t* config,Functional functions={}){
    const bool enabled=GetPrivateProfileIntW(L"VR",L"PocketSecretaryIndependentExperiment",0,config)!=0||
        GetPrivateProfileIntW(L"VR",L"PocketSecretaryInHand",1,config)!=0;
    if(!enabled){
        const bool installed=PocketSecretaryProbe::Install(base,config,functions.extra,functions.extraCount);
        if(functions.installed)functions.installed(installed);
        return installed;
    }
    image=base;
    functional=functions;
    // Logging is optional; filesystem availability must not gate the feature.
    const bool logging=GetPrivateProfileIntW(L"VR",L"PocketSecretaryBoundaryLog",0,config)!=0;
    if(logging)fopen_s(&report,"DeusExHRVR-pocket-secretary-boundary.log","w");
    if(report)std::fprintf(report,"independent-page boundary revision=2 mode=%s factory=%s\n",
        functional.pickups?"REAL_PICKUPS":functional.frame?"FUNCTIONAL_SYNTHETIC":"OBSERVE_ONLY",functional.frame?"GUARDED":"DISABLED");
    const bool installed=PocketSecretaryNativeBindings::Install(base,config,true,{Observe,Omit},functions.extra,functions.extraCount);
    const bool probe=GetPrivateProfileIntW(L"VR",L"PocketSecretaryProbe",0,config)!=0;
    if(report){std::fprintf(report,"startup installed=%d experimentTargets=%u combinedTargets=%u image=%p\n",int(installed),
        unsigned(13+functions.extraCount),unsigned((probe?20u:13u)+functions.extraCount),reinterpret_cast<void*>(base));
    std::fflush(report);}
    ready.store(installed,std::memory_order_release);
    if(functions.installed)functions.installed(installed);
    return installed;
}
#else
inline bool Install(uintptr_t base,const wchar_t* config){return PocketSecretaryProbe::Install(base,config);}
inline void OrdinaryBook(bool,void*,uint64_t,bool) noexcept {}
#endif
}
