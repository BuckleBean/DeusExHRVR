#pragma once
#include "FrameBoundaryAudit.h"
#include "../PocketSecretaryNativeBindings.h"
#include "../PocketSecretaryRenderFence.h"
#include <cstdio>

namespace SecretaryExperiment::BoundaryRuntime {
#if defined(_M_IX86)
namespace Hooks=PocketSecretaryNativeHooks;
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
// Only the authoritative startup thread writes this file or reads non-atomic
// session fields. Hook callbacks on other threads update atomic counters only.
inline void PreFrame() noexcept {
    uint32_t startup{};
    if(!PocketSecretaryRenderFence::Read32(image+0xe50700-0x400000,startup)||!startup)return;
    expectedThread.store(startup);
    if(GetCurrentThreadId()!=startup)return;
    const unsigned current=phase.load();
    if(!current||current>2||samples[current]>=120)return;
    const auto snapshot=audit.snapshot();
    const auto result=PocketSecretaryRenderFence::SampleNative(image,true);
    ++samples[current];
    if(result==PocketSecretaryRenderFence::Result::Complete)++complete[current];
    else if(result==PocketSecretaryRenderFence::Result::Busy)++busy[current];
    else ++rejected[current];
    const bool milestone=current!=lastPhase||samples[current]==8||samples[current]==32||samples[current]==120;
    lastPhase=current;
    if(report&&milestone&&lines<8){
        ++lines;
        std::fprintf(report,"boundary phase=%s generation=%llu left=%d samples=%u complete=%u busy=%u rejected=%u last=%s overlap=%u foreign=%u thread=%lu factory=DISABLED\n",
            current==1?"ordinary-open":"ordinary-closed",static_cast<unsigned long long>(generation),int(leftHand),
            samples[current],complete[current],busy[current],rejected[current],ResultName(result),snapshot.overlap,snapshot.foreign,GetCurrentThreadId());
        std::fprintf(report," ordinary identityRead=%d movie=%p resource=%p unregistered=%d resourceGone=%d cleanupClear=%d cleanupIncomplete=%d\n",
            int(identityRead.load()),reinterpret_cast<void*>(ordinaryMovie),reinterpret_cast<void*>(ordinaryResource),
            int(unregistered.load()),int(resourceGone.load()),int(cleanupClear.load()),int(cleanupIncomplete.load()));
        for(unsigned i=0;i<FrameBoundaryAudit::count;++i){const auto& row=snapshot.rows[i];
            std::fprintf(report," scope=%s entries=%u firstThread=%u otherThreads=%u depth=%u incomplete=%u unbalanced=%u\n",
                names[i],row.entries,row.firstThread,row.otherThreads,row.depth,row.incomplete,row.unbalanced);
        }
        std::fflush(report);
    }
}
inline void Observe(const Hooks::Notice& notice,bool entering) noexcept {
    if(!ready.load(std::memory_order_acquire))return;
    if(entering&&notice.kind==Hooks::Kind::FrameBegin)PreFrame();
    audit.observe(notice.kind,entering,notice.completed,GetCurrentThreadId(),expectedThread.load());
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
inline bool Omit(void*) noexcept {return false;} // Observation phase never bypasses game behavior.
inline void OrdinaryBook(bool open,void* controller,uint64_t serial,bool left) noexcept {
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
    }else if(phase.load()==1&&ordinary==controller&&generation==serial)phase.store(2);
}
inline bool Install(uintptr_t base,const wchar_t* config){
    const bool enabled=GetPrivateProfileIntW(L"VR",L"PocketSecretaryIndependentExperiment",0,config)!=0;
    if(!enabled)return PocketSecretaryNativeBindings::Install(base,config,false);
    image=base;
    // Without the report this preparatory mode would impose hooks with no useful
    // evidence. Fail before installing extra hooks, preserving probe-only mode.
    if(fopen_s(&report,"DeusExHRVR-pocket-secretary-boundary.log","w")||!report){
        PocketSecretaryNativeBindings::Install(base,config,false);return false;
    }
    std::fprintf(report,"independent-page boundary revision=1 mode=OBSERVE_ONLY factory=DISABLED reason=native-exclusion-not-established\n");
    const bool installed=PocketSecretaryNativeBindings::Install(base,config,true,{Observe,Omit});
    const bool probe=GetPrivateProfileIntW(L"VR",L"PocketSecretaryProbe",0,config)!=0;
    std::fprintf(report,"startup installed=%d experimentTargets=13 combinedTargets=%u image=%p\n",int(installed),probe?20u:13u,reinterpret_cast<void*>(base));
    std::fflush(report);
    ready.store(installed,std::memory_order_release);return installed;
}
#else
inline bool Install(uintptr_t base,const wchar_t* config){return PocketSecretaryProbe::Install(base,config);}
inline void OrdinaryBook(bool,void*,uint64_t,bool) noexcept {}
#endif
}
