#pragma once
#include "BoundaryRuntime.h"
#include "../SearchMenuInput.h"
#include "PickupNativeCalls.h"
#include "PickupNativeBindings.h"
#include "PickupPipeline.h"
#include "CapturedPages.h"
#include "EmailDatabaseLease.h"
#include "SecretaryReadEffects.h"

namespace SecretaryExperiment::PickupRuntime {
#if defined(_M_IX86)
inline bool enabled{};
inline std::atomic<bool> showPickups{true},showLoot{true};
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
inline bool failedReported{},lootEnabledAtStartup{};
inline unsigned lootLines{},lastWait{};
inline uint64_t lastTransaction{};
inline std::atomic<unsigned> foreignLoot{};
inline void LootNote(const char* stage,uint64_t session=0,unsigned detail=0) noexcept {
    auto* report=BoundaryRuntime::report;
    if(!report||lootLines>=1024)return;
    ++lootLines;
    std::fprintf(report,"loot tick=%llu epoch=%llu session=%llu stage=%s detail=%u\n",
        GetTickCount64(),epoch,session,stage,detail);
    if(lootLines==1024)std::fputs("loot diagnostic limit reached\n",report);
    std::fflush(report);
}
inline void WaitNote(unsigned reason,const char* stage,unsigned detail=0){
    if(!BoundaryRuntime::report||!waiting||!waiting->lootSession)return;
    if(lastTransaction==waiting->transaction&&lastWait==reason)return;
    lastTransaction=waiting->transaction;lastWait=reason;
    LootNote(stage,waiting->lootSession,detail);
}
inline void Progress(const PickupNativeHooks::Notice& n) noexcept {
    using K=PickupNativeHooks::Kind;
    if(!BoundaryRuntime::report||lootLines>=1024)return;
    const bool inventoryCall=n.kind==K::InventoryAdd&&n.caller==uintptr_t(data.reader.image)+0x6d562c-0x400000;
    if(!(inventoryCall||n.kind==K::LootTransfer||n.kind==K::Enqueue||n.kind==K::Journal||
         (n.kind==K::Flush&&diagnosticQueue&&diagnosticQueue==uintptr_t(n.self))))return;
    const auto& c=pipeline->captureCounts();
    char stage[272]{};
    sprintf_s(stage,"%s complete=%d shape=%d quantity=%d acquired=%u enqueue=%u attributed=%u decoded=%u journal=%u added=%u failed=%d",
        inventoryCall?"inventory":n.kind==K::LootTransfer?"transfer-end":
        n.kind==K::Enqueue?(n.count==1&&!n.args[0]?"enqueue-null":"enqueue"):n.kind==K::Journal?"journal":"flush",
        int(n.completed),int(inventoryCall&&n.count==7&&!n.args[3]&&!n.args[4]&&n.args[5]==1&&n.args[6]==1),
        inventoryCall?int(int16_t(n.result&0xffff)):0,c.acquisitions,seen[unsigned(K::Enqueue)],c.attributedEnqueues,
        c.decoded,seen[unsigned(K::Journal)],c.journalAdded,int(pipeline->failed()));
    LootNote(stage);
}
inline void Log(const char* event){
    if(BoundaryRuntime::report&&events++<256){
        std::fprintf(BoundaryRuntime::report,"secretary tick=%llu epoch=%llu event=%s\n",GetTickCount64(),
            static_cast<unsigned long long>(epoch),event);std::fflush(BoundaryRuntime::report);
    }
}
inline void ChangeWorld(const NativeContext::Identity& next,const char* why=nullptr){
    if(epoch==UINT64_MAX){pipeline->disable("world epoch exhausted");return;}
    if(waiting)WaitNote(8,"world-reset");
    lastTransaction=0;lastWait=0;
    if(!why&&DiagnosticOptions::runtime&&pages&&pages->active())why=NativeContext::changed(world,next);
    ++epoch;world=next;inventory=0;diagnosticQueue=0;waiting.reset();pipeline->changeWorld(epoch);
    failedReported=false;
    if(pages&&pages->active())pages->active()->coordinator.invalidate("blocked: secretary world lifetime changed",why);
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
inline SecretaryCapture searchReader{};
inline void ObserveSearch(const PickupNativeHooks::Notice& n,bool entering) noexcept {
    using K=PickupNativeHooks::Kind;
    const auto id=uint32_t(uintptr_t(n.self));
    auto& search=SearchMenu::session;
    if(n.kind==K::LootClear){
        if(entering)search.clear(id);
    }else if(!entering&&n.kind==K::LootOpen){
        search.opened(searchReader,id,n.completed&&n.count==1?n.args[0]:0);
    }else if(!entering&&(n.kind==K::LootUpdate||n.kind==K::LootCloseEvent)){
        if(n.completed)search.updated(searchReader,id);
        else search.clear(id);
    }
}
// Reuse the existing observers when reading in hand. When it is disabled,
// request only the four verified loot callbacks through the same installer.
inline void PrepareSearch(BoundaryRuntime::Functional& f,uintptr_t base){
    searchReader={uint32_t(base),PickupNativeCalls::Read};
    if(f.pickups||f.extraCount)return;
    using K=PickupNativeHooks::Kind;
    static const PocketSecretaryProbe::Hook hooks[]={
        PickupNativeBindings::requests[unsigned(K::LootOpen)],
        PickupNativeBindings::requests[unsigned(K::LootUpdate)],
        PickupNativeBindings::requests[unsigned(K::LootCloseEvent)],
        PickupNativeBindings::requests[unsigned(K::LootClear)]
    };
    f.extra=hooks;f.extraCount=sizeof(hooks)/sizeof(hooks[0]);
    f.installed=[](bool ok){
        PickupNativeHooks::observe=ObserveSearch;
        PickupNativeHooks::active.store(ok,std::memory_order_release);
    };
}
inline void Observe(const PickupNativeHooks::Notice& n,bool entering) noexcept {
    ObserveSearch(n,entering);
    if(!pipeline)return;
    using K=PickupNativeHooks::Kind;
    if(GetCurrentThreadId()!=BoundaryRuntime::expectedThread.load()){
        if(entering&&BoundaryRuntime::report&&(n.kind==K::LootOpen||n.kind==K::LootTransfer||n.kind==K::Enqueue))
            foreignLoot.fetch_or(n.kind==K::LootOpen?1u:n.kind==K::LootTransfer?2u:4u);
        if(entering&&(n.kind==K::InventoryDestroy||n.kind==K::InventoryCancel)&&
           inventory.load()&&uintptr_t(n.self)==inventory.load())foreignMutation=true;
        return;
    }
    try{
        if(entering){
            ++seen[unsigned(n.kind)];
            if((n.kind==K::InventoryDestroy||n.kind==K::InventoryCancel)&&
               inventory.load()&&uintptr_t(n.self)==inventory.load())ChangeWorld({},n.kind==K::InventoryDestroy?"tracked inventory destroyed":"tracked inventory cancelled");
        }else if(n.kind==K::InventoryLookup&&n.completed&&n.count==1&&n.args[0]==world.actor&&n.result){
            uint32_t actor{},container{};
            if(data.reader.field(n.result,8,4,actor)&&actor==world.actor&&
               data.reader.field(n.result,0x10,4,container)&&container)inventory=container;
        }
        if(entering&&BoundaryRuntime::report&&(n.kind==K::LootOpen||n.kind==K::LootBind||n.kind==K::LootTransfer))
            LootNote(n.kind==K::LootOpen?"open-call":n.kind==K::LootBind?"bind-call":"transfer-call",
                     0,unsigned(n.caller-uintptr_t(data.reader.image)+0x400000));
        pipeline->notice(n,entering);
        if(!entering&&BoundaryRuntime::report)Progress(n);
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
    }catch(...){pipeline->disable("pickup observer exception");Log("capture disabled: observer exception; normal interaction retained");}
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
    }catch(...){pipeline->disable("cached completion exception");Log("cached completion refused: observer exception");return false;}
}
inline void Installed(bool success){
    if(pipeline&&BoundaryRuntime::report){
        pipeline->lootTrace(LootNote);
        LootNote(success?"observer-ready":"observer-failed",0,unsigned(lootEnabledAtStartup));
    }
    PickupNativeHooks::observe=Observe;
    PickupNativeHooks::completeCached=CompleteCached;
    PickupNativeHooks::active.store(success,std::memory_order_release);
    GamepadBridge::EnablePickupInputObservation(success);
    Log(success?"real pickup observation enabled":"real pickup observation not installed");
}
inline void Frame(unsigned thread,uint64_t now) {
    if(!pipeline||!pages)return;
    if(BoundaryRuntime::report&&foreignLoot.load())LootNote("other-thread",0,foreignLoot.exchange(0));
    if(foreignMutation.exchange(false)){ChangeWorld({},"off-thread tracked inventory change");pipeline->disable("off-thread inventory cancellation or destruction");Log("capture disabled: foreign-thread inventory destruction");}
    NativeContext::Identity live;
    if(const auto issue=context.identityIssue(live)){
        if(world.player)ChangeWorld({},issue);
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
    // A preference change must not interrupt an existing page or native loot cleanup.
    if(!showPickups.load()||(waiting->lootSession&&!showLoot.load())){waiting.reset();return;}
    if(waiting->epoch!=epoch){waiting.reset();return;}
    if(waiting->lootSession){
        const auto state=pipeline->lootState(waiting->lootSession);
        if(state==LootSessionAdapter::State::Cancelled){Log("loot page discarded: session cancelled");waiting.reset();return;}
        if(state!=LootSessionAdapter::State::Closed){WaitNote(1,"waiting-cleanup");return;}
        unsigned pending{},owners=UINT32_MAX;
        if(!pipeline->lootUiReleased(&pending,&owners)){
            if(pending)WaitNote(2,"waiting-session",pending);
            else WaitNote(3,"waiting-ui-stack",owners);
            return;
        }
    }
    if(!services.eligible(false)){WaitNote(4,"waiting-eligibility");return;}
    if(!BoundaryRuntime::MutationWindow()){WaitNote(5,"waiting-frame");return;}
    WaitNote(6,"released-loading");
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
            waiting.reset();
            pipeline->disableLoad(artwork->state()==ReaderArtwork::State::Failed,artwork->owns(),database->owns(),now,loadStarted);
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
    lootEnabledAtStartup=lootEnabled;
    pipeline.emplace(data.reader,GamepadBridge::LastPickupInputDelivery,GamepadBridge::LastInteractWasLeft,lootEnabled);
    BlockedPageLog::requested=[](bool loot){return showPickups.load()&&(!loot||showLoot.load());};
    pages.emplace(context,NativeCalls::Lease(),NativeCalls::Page(),services);
    enabled=true;return true;
}
#endif
}
