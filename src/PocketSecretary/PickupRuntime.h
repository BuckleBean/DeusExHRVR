#pragma once
#include "BoundaryRuntime.h"
#include "PickupNativeCalls.h"
#include "PickupNativeBindings.h"
#include "PickupPipeline.h"
#include "CapturedPages.h"
#include "EmailDatabaseLease.h"
#include "SecretaryReadEffects.h"

namespace SecretaryExperiment::PickupRuntime {
#if defined(_M_IX86)
inline bool enabled{};
inline NativeContext context;
inline NativeReadData data;
inline NativeContext::Identity world;
inline uint64_t epoch{};
inline uint64_t loadStarted{};
inline std::atomic<uint32_t> inventory{};
inline std::atomic<bool> foreignMutation{};
inline std::optional<PickupPipeline<>> pipeline;
inline std::optional<CapturedPages<>> pages;
inline std::optional<ReaderArtwork> artwork;
inline std::optional<EmailDatabaseLease> database;
inline std::optional<PickupCaptureLedger<>::Ready> waiting;
inline std::optional<SecretaryReadEffects> effects;
inline NativeReadData::Identity reading;
inline SyntheticCoordinator::Services services;
inline ReaderArtwork::Api artworkApi;
inline SecretaryReadEffects::Api readApi;
inline unsigned events{},seen[unsigned(PickupNativeHooks::Kind::Count)]{};
inline uintptr_t diagnosticQueue{};
inline bool failedReported{};
inline void Log(const char* event){
    if(BoundaryRuntime::report&&events++<256){
        std::fprintf(BoundaryRuntime::report,"secretary tick=%llu epoch=%llu event=%s\n",GetTickCount64(),
            static_cast<unsigned long long>(epoch),event);std::fflush(BoundaryRuntime::report);
    }
}
inline void ChangeWorld(const NativeContext::Identity& next){
    if(epoch==UINT64_MAX){pipeline->disable();return;}
    ++epoch;world=next;inventory=0;diagnosticQueue=0;waiting.reset();pipeline->changeWorld(epoch);
    failedReported=false;
    if(pages&&pages->active())pages->active()->coordinator.invalidate("blocked: secretary world lifetime changed");
    Log("world lifetime changed; old pickup tickets discarded");
}
inline bool Current(const NativeReadData::Identity& id){
    NativeContext::Identity live;
    return id.epoch==epoch&&id.player==world.player&&id.actor==world.actor&&
        !foreignMutation.load()&&context.identity(live)&&NativeContext::same(world,live);
}
inline bool ReadState(const NativeReadData::Identity& id,uint32_t& value){
    uint32_t entry{};return Current(id)&&data.journal(id,entry,value);
}
inline bool Discover(const NativeReadData::Identity& id,uint32_t value){
    if(!Current(id)||!BoundaryRuntime::MutationWindow())return false;
    const auto component=NativeCalls::at<uint32_t(__cdecl*)(uint32_t)>(0x66af40)(id.actor);
    uint32_t actor{},vtable{};
    if(!component||!data.reader.field(component,8,4,actor)||actor!=id.actor||
       !data.reader.field(component,0,4,vtable)||vtable!=context.va(0xaa63ec)||!Current(id))return false;
    NativeCalls::at<void(__thiscall*)(void*,uint32_t)>(0x66c190)(reinterpret_cast<void*>(component),value);
    return Current(id);
}
inline bool MarkRead(const NativeReadData::Identity& id){
    uint32_t entry{},state{};
    return Current(id)&&BoundaryRuntime::MutationWindow()&&data.journal(id,entry,state)&&
        Current(id)&&(state==1||PickupNativeCalls::WriteState(entry+4));
}
inline void Presented(){
    if(!effects||!database||!database->ready()||!Current(reading))return;
    NativeReadData::Effects copied;
    if(!data.effects(reading.id,true,copied)){Log("read effects refused: retained record unavailable");return;}
    const bool done=effects->begin(reading,copied,true,true,GetCurrentThreadId());
    char line[128]{};sprintf_s(line,"presentation confirmed id=%u readEffects=%u completed=%d",reading.id,
        unsigned(effects->state()),int(done));Log(line);
}
inline void Observe(const PickupNativeHooks::Notice& n,bool entering) noexcept {
    if(!pipeline)return;
    using K=PickupNativeHooks::Kind;
    if(GetCurrentThreadId()!=BoundaryRuntime::expectedThread.load()){
        if(entering&&(n.kind==K::InventoryDestroy||n.kind==K::InventoryCancel)&&
           inventory.load()&&uintptr_t(n.self)==inventory.load())foreignMutation=true;
        return;
    }
    try{
        if(entering){
            ++seen[unsigned(n.kind)];
            if((n.kind==K::InventoryDestroy||n.kind==K::InventoryCancel)&&
               inventory.load()&&uintptr_t(n.self)==inventory.load())ChangeWorld({});
        }else if(n.kind==K::InventoryLookup&&n.completed&&n.count==1&&n.args[0]==world.actor&&n.result){
            uint32_t actor{},container{};
            if(data.reader.field(n.result,8,4,actor)&&actor==world.actor&&
               data.reader.field(n.result,0x10,4,container)&&container)inventory=container;
        }
        pipeline->notice(n,entering);
        // Flush is asynchronous: its outcome can occur after the pickup callback
        // has returned. Record these boundaries as well, never message contents.
        if(!entering&&n.kind==K::Enqueue)diagnosticQueue=uintptr_t(n.self);
        const bool queuedFlush=n.kind==K::Flush&&diagnosticQueue&&diagnosticQueue==uintptr_t(n.self);
        if(!entering&&(n.kind==K::Pickup||n.kind==K::Enqueue||queuedFlush)){
            if(queuedFlush)diagnosticQueue=0;
            const auto& input=pipeline->inputCounts();const auto& capture=pipeline->captureCounts();
            char line[256]{};
            sprintf_s(line,"progress kind=%u complete=%d producer=%u ring=%u binding=%u hand=%u request=%u acquisition=%u attributedQueue=%u decoded=%u added=%u journalCalls=%u refused=%d",
                unsigned(n.kind),int(n.completed),input.producerAccepted,input.ringAttributed,input.bindingAccepted,
                input.pickupAttributed,input.requestClaimed,capture.acquisitions,capture.attributedEnqueues,
                capture.decoded,capture.journalAdded,seen[unsigned(K::Journal)],int(pipeline->failed()));
            Log(line);
        }
        if(!entering&&n.kind==K::Pickup){
            char line[200]{};sprintf_s(line,"pickup callback complete=%d request=%u worldAcquire=%u enqueue=%u journal=%u refused=%d",
                int(n.completed),seen[unsigned(K::ActionRequest)],seen[unsigned(K::WorldAcquire)],
                seen[unsigned(K::Enqueue)],seen[unsigned(K::Journal)],int(pipeline->failed()));Log(line);
            const auto sample=GamepadBridge::LastPickupInputDelivery();
            sprintf_s(line,"last delivery diagnostic only: sequence=%llu sources=%u physicalX=%d buttons=%04x producer=%u ringWrite=%u",
                static_cast<unsigned long long>(sample.sequence),sample.sources,int(sample.physicalInteract),unsigned(sample.buttons),
                seen[unsigned(K::Producer)],seen[unsigned(K::RingWrite)]);Log(line);
        }
    }catch(...){pipeline->disable();Log("capture disabled: observer exception; normal interaction retained");}
}
inline bool CachedReady(uint32_t handle){return artworkApi.settled&&artworkApi.settled(reinterpret_cast<void*>(handle));}
inline bool CompleteCached(void* self) noexcept {
    if(!pipeline||GetCurrentThreadId()!=BoundaryRuntime::expectedThread.load()||foreignMutation.load())return false;
    NativeContext::Identity live;
    if(!world.player||!context.identity(live)||!NativeContext::same(world,live))return false;
    try{
        if(!pipeline->claimCachedCompletion(uint32_t(uintptr_t(self)),CachedReady))return false;
        Log("cached pickup completion: early callback deferred until loader published");
        return true;
    }catch(...){pipeline->disable();Log("cached completion refused: observer exception");return false;}
}
inline void Installed(bool success){
    PickupNativeHooks::observe=Observe;
    PickupNativeHooks::completeCached=CompleteCached;
    PickupNativeHooks::active.store(success,std::memory_order_release);
    GamepadBridge::EnablePickupInputObservation(success);
    Log(success?"real pickup observation enabled":"real pickup observation not installed");
}
inline void Frame(unsigned thread,uint64_t now) {
    if(!pipeline||!pages)return;
    if(foreignMutation.exchange(false)){ChangeWorld({});pipeline->disable();Log("capture disabled: foreign-thread inventory destruction");}
    NativeContext::Identity live;
    if(!context.identity(live)){
        if(world.player)ChangeWorld({});
    }else if(!world.player||!NativeContext::same(world,live))ChangeWorld(live);
    if(effects)effects->cleanup(thread);
    pages->frame(thread,now);
    // Owned text is independent of the database. Release our extra reference
    // once no page/read-effect script can use definitions from that database.
    if(database&&!pages->active()&&!waiting&&(!effects||effects->canReleaseDatabase())&&BoundaryRuntime::MutationWindow()){
        if(database->release(true,true)){
            effects.reset();database.reset();Log("idle message database reference released");
        }
    }
    if(pipeline->failed()){
        if(!failedReported){Log("pickup capture refused: provenance or lifetime check failed");failedReported=true;}
        return;
    }
    if(!world.player||!pages->available()||(effects&&(effects->ownsTemporary()||effects->state()==SecretaryReadEffects::State::Uncertain)))return;
    if(!waiting){waiting=pipeline->take();if(waiting)Log("confirmed secretary copied; waiting for safe page opening");}
    if(!waiting)return;
    if(waiting->epoch!=epoch){waiting.reset();return;}
    if(waiting->lootSession){
        const auto state=pipeline->lootState(waiting->lootSession);
        if(state==LootSessionAdapter::State::Cancelled){Log("loot page discarded: session cancelled");waiting.reset();return;}
        if(state!=LootSessionAdapter::State::Closed||!pipeline->lootUiReleased())return;
    }
    if(!services.eligible(false)||!BoundaryRuntime::MutationWindow())return;
    if(!artwork){
        artwork.emplace(context,artworkApi,thread);
        artwork->begin(true,true);
    }
    if(!database){
        database.emplace(context,artworkApi,thread);
        loadStarted=now;
        database->begin(true,true);
        Log("requested reader artwork and retained message database");
    }
    // Callback-free requests; artwork remains shared, database is per reading.
    if(!artwork->poll(true)||!database->poll(true)){
        if(artwork->state()==ReaderArtwork::State::Failed||!database->owns()||now<loadStarted||now-loadStarted>15000){
            Log("capture disabled: cold assets failed or exceeded 15 seconds; any pending native references retained");
            waiting.reset();pipeline->disable();
        }
        return;
    }
    uint32_t entry{},state{};
    reading={epoch,world.player,world.actor,waiting->message.id};
    NativeReadData::Effects check;
    if(!Current(reading)||!data.journal(reading,entry,state)||!data.effects(reading.id,true,check)){
        Log("page refused: journal or read-effect definition unavailable");waiting.reset();return;
    }
    effects.reset();effects.emplace(readApi,thread);
    const bool left=waiting->left;
    auto text=std::move(waiting->message.text);
    std::string header;
    if(!waiting->message.sender.empty())header+="From: "+waiting->message.sender+"\n";
    if(!waiting->message.recipient.empty())header+="To: "+waiting->message.recipient+"\n";
    if(!header.empty()){text.metadataCharacters=ReaderCharacterCount(header);text.body=header+"\n"+text.body;}
    waiting.reset();
    const bool accepted=pages->submitLoaded(artwork->descriptor(),std::move(text),left,thread);
    char line[128]{};sprintf_s(line,"page submitted id=%u left=%d accepted=%d",reading.id,int(left),int(accepted));Log(line);
}
inline bool Prepare(uintptr_t base,SyntheticCoordinator::Services supplied,bool lootEnabled=false){
    if(!PickupNativeCalls::Validate(base))return false;
    context={base};data={{uint32_t(base),PickupNativeCalls::Read}};
    artworkApi=PickupNativeCalls::Artwork();
    readApi={Current,BoundaryRuntime::MutationWindow,ReadState,Discover,MarkRead,PickupNativeCalls::Script()};
    services=supplied;services.onPresented=Presented;
    pipeline.emplace(data.reader,GamepadBridge::LastPickupInputDelivery,GamepadBridge::LastInteractWasLeft,lootEnabled);
    pages.emplace(context,NativeCalls::Lease(),NativeCalls::Page(),services);
    enabled=true;return true;
}
#endif
}
