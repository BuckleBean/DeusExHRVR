#pragma once
#include "PickupNativeHooks.h"
#include "PickupCaptureLedger.h"
#include "NativeSecretaryQueue.h"

namespace SecretaryExperiment {
#if defined(_M_IX86)
// Serialized observation only. World admission proves the action hand; loot
// admission supplies a separately validated session and its opening-hand snapshot.
// No page, read-effect, notification, inventory or world mutation calls.
template<size_t Capacity=8> class PickupCaptureAdapter {
    using H=PickupNativeHooks::Notice;
    using K=PickupNativeHooks::Kind;
    using Ledger=PickupCaptureLedger<Capacity>;
public:
    struct Admission {bool proven{},left{};uint64_t lootSession{};};
    using AdmitLoot=Admission(*)(void*,uint32_t component);
    struct Counts {unsigned acquisitions{},attributedEnqueues{},decoded{},journalAdded{},earlyFlushes{},cachedCompletions{};};
    using Admit=Admission(*)(uint32_t component,uint32_t actor,uint32_t target);
    using AdmitContext=Admission(*)(void*,uint32_t component,uint32_t actor,uint32_t target);
private:
    struct Queue {bool used{},flushing{};uint32_t inventory{},pointer{},count{};uint64_t generation{};};
    struct Frame {
        K kind{};void* self{};uint64_t epoch{},token{};int quantity{};bool quantitySeen{},captured{};
        uint32_t container{},data{},ordinal{},id{};typename Ledger::Queue queue;
        bool earlyFlush{},completionClaimed{},loot{};
        SecretaryCapture::Message message;
    };
    SecretaryCapture memory_;NativeSecretaryQueue decoder_;Admit admit_{};
    AdmitContext admitContext_{};void* admissionContext_{};AdmitLoot admitLoot_{};
    Ledger ledger_;std::array<Queue,Capacity> queues_{};
    std::array<Frame,32> stack_{};size_t depth_{};unsigned overflow_{};
    std::array<uint64_t,Capacity> tokens_{};
    uint64_t epoch_{},serial_{};bool failed_{};
    Counts counts_;
    bool caller(uintptr_t actual,uint32_t preferred)const{return uint64_t(memory_.image)+preferred-0x400000u==actual;}
    typename Ledger::Queue key(const Queue& q)const{return {epoch_,q.inventory,q.generation};}
    Queue* find(uint32_t inventory){for(auto& q:queues_)if(q.used&&q.inventory==inventory)return &q;return nullptr;}
    void fail(){failed_=true;ledger_.changeWorld(0);}
    void collect(){for(auto& t:tokens_)if(t&&ledger_.retire(t))t=0;}
    Frame* world(){for(size_t i=depth_;i;--i)if(stack_[i-1].kind==K::WorldAcquire)return &stack_[i-1];return nullptr;}
    void enqueue(Frame& frame,const H& n){
        // 0x776908 skips a null argument before touching the queue. Keep the
        // observer frame balanced but reserve no ordinal for this native no-op.
        if(n.count==1&&!n.args[0])return;
        const auto inventory=uint32_t(uintptr_t(n.self));uint32_t loader{},pointer{},count{},id{};
        if(n.count!=1||!memory_.field(n.args[0],12,4,id)||
           !memory_.field(inventory,0x2814,4,loader)||!memory_.field(inventory,0x2818,4,pointer)){fail();return;}
        Queue* q=find(inventory);
        if(!loader){
            if(q||serial_==UINT64_MAX){fail();return;}
            for(auto& candidate:queues_)if(!candidate.used){q=&candidate;break;}
            if(!q){fail();return;}
            *q={true,false,inventory,0,0,++serial_};
        }else{
            if(!q||q->flushing||!pointer||!memory_.field(pointer,0,4,count)||count!=q->count||
               (q->pointer&&q->pointer!=pointer)){fail();return;}
            q->pointer=pointer;
        }
        uint64_t token{};
        // Match the exact acquisition data/container inside the admitted inventory
        // +2C call. A nested nonmatching InventoryAdd masks outer provenance.
        for(size_t i=depth_-1;i;--i){auto& parent=stack_[i-1];
            if(parent.kind==K::InventoryAdd){
                if(parent.container==inventory&&parent.data==n.args[0]&&caller(n.caller,0x776d5a))token=parent.token;
                break;
            }
            if(parent.kind==K::WorldAcquire)break;
        }
        frame.queue=key(*q);frame.ordinal=q->count;frame.id=id;frame.token=token;
        if(token)++counts_.attributedEnqueues;
        if(!ledger_.append(frame.queue,q->count,id,token)){fail();return;}
        ++q->count;
    }
public:
    PickupCaptureAdapter(SecretaryCapture reader,Admit admit):memory_(reader),decoder_{reader},admit_(admit){}
    PickupCaptureAdapter(SecretaryCapture reader,AdmitContext admit,void* context)
        :memory_(reader),decoder_{reader},admitContext_(admit),admissionContext_(context){}
    void lootAdmission(AdmitLoot admit){admitLoot_=admit;}
    void changeWorld(uint64_t epoch){epoch_=epoch;failed_=false;queues_={};tokens_={};ledger_.changeWorld(epoch);}
    bool failed()const{return failed_||ledger_.saturated();}
    const Counts& counts()const{return counts_;}
    // Called only after this original Enqueue returned, with its scope still on
    // the stack. No polling, stale pointer retry, or guessed message insertion.
    bool claimCachedCompletion(uint32_t inventory,bool(*ready)(uint32_t)){
        if(failed()||!depth_||overflow_||!ready)return false;
        auto& f=stack_[depth_-1];auto* q=find(inventory);
        if(f.kind!=K::Enqueue||uintptr_t(f.self)!=inventory||f.epoch!=epoch_||
           !f.token||!f.earlyFlush||f.completionClaimed||!q||q->flushing||key(*q)!=f.queue)return false;
        NativeSecretaryQueue::Snapshot snapshot,again;uint32_t callback{},owner{},handle{};
        if(!decoder_.snapshot(inventory,snapshot)||snapshot.queue!=q->pointer||snapshot.count!=q->count||
           !memory_.field(snapshot.loader,0,4,callback)||!caller(callback,0x7768b0)||
           !memory_.field(snapshot.loader,4,4,owner)||owner!=inventory||
           !memory_.field(snapshot.loader,8,4,handle)||!handle||!ready(handle))return false;
        if(!decoder_.snapshot(inventory,again)||again!=snapshot)return false;
        f.completionClaimed=true;++counts_.cachedCompletions;return true;
    }
    auto take(){return failed()?std::optional<typename Ledger::Ready>{}:ledger_.take();}
    void notice(const H& n,bool entering){
        if(entering){
            if(depth_==stack_.size()||overflow_){++overflow_;fail();return;}
            auto& f=stack_[depth_++];f={};f.kind=n.kind;f.self=n.self;f.epoch=epoch_;
            if(!epoch_||failed_)return;
            if(n.kind==K::WorldAcquire){
                uint32_t actor{},target{};
                const auto component=uint32_t(uintptr_t(n.self));
                if(!memory_.field(component,8,4,actor)||!actor||!memory_.field(component,0x50,4,target)||!target)return;
                const auto admission=admitContext_?admitContext_(admissionContext_,component,actor,target):
                    admit_?admit_(component,actor,target):Admission{};
                f.token=ledger_.begin(epoch_,admission.left,admission.proven);
                if(f.token)++counts_.acquisitions;
                if(f.token){for(auto& t:tokens_)if(!t){t=f.token;break;}}
            }else if(n.kind==K::InventoryAdd){
                // Current frame is InventoryAdd, so nearest world is its caller scope.
                auto* w=world();
                if(w&&w->epoch==epoch_&&w->self==n.self&&w->token&&n.count==7&&caller(n.caller,0x6717b9)&&
                   n.args[3]==0&&n.args[4]==0&&n.args[5]==8&&n.args[6]==0){
                    if(!memory_.field(uint32_t(uintptr_t(n.self)),0x10,4,f.container))return;
                    f.token=w->token;f.data=n.args[2];
                }else if(admitLoot_&&n.count==7&&caller(n.caller,0x6d562c)&&
                         n.args[3]==0&&n.args[4]==0&&n.args[5]==1&&n.args[6]==1){
                    const auto component=uint32_t(uintptr_t(n.self));
                    const auto admission=admitLoot_(admissionContext_,component);
                    if(!admission.proven||!admission.lootSession||!memory_.field(component,0x10,4,f.container))return;
                    f.token=ledger_.begin(epoch_,admission.left,true,admission.lootSession);
                    f.loot=true;f.data=n.args[2];
                    if(f.token){++counts_.acquisitions;for(auto& t:tokens_)if(!t){t=f.token;break;}}
                }
            }else if(n.kind==K::Enqueue)enqueue(f,n);
            else if(n.kind==K::Flush){
                auto* q=find(uint32_t(uintptr_t(n.self)));NativeSecretaryQueue::Snapshot snapshot;
                // The engine polls empty inventories too, and a save may already
                // contain an unobserved load. Neither can prove a pickup.
                if(!q)return;
                uint32_t loader{};
                if(!memory_.field(q->inventory,0x2814,4,loader)){fail();return;}
                if(!loader){
                    // 81F1F4 (or 81F100) calls back before 776974 publishes
                    // the loader. Native 776613 simply returns in this case.
                    auto* en=depth_>=2?&stack_[depth_-2]:nullptr;
                    uint32_t pointer{},count{};
                    if(en&&en->kind==K::Enqueue&&en->self==n.self&&en->epoch==epoch_&&en->queue==key(*q)&&
                       (caller(n.caller,0x81f1f6)||caller(n.caller,0x81f102))&&
                       memory_.field(q->inventory,0x2818,4,pointer)&&pointer&&
                       memory_.field(pointer,0,4,count)&&count==q->count&&(!q->pointer||q->pointer==pointer)){
                        q->pointer=pointer;en->earlyFlush=true;++counts_.earlyFlushes;return;
                    }
                    fail();return;
                }
                if(q->flushing||!decoder_.snapshot(q->inventory,snapshot)||snapshot.count!=q->count||
                   (q->pointer&&q->pointer!=snapshot.queue)){fail();return;}
                q->pointer=snapshot.queue;q->flushing=true;f.queue=key(*q);
            }else if(n.kind==K::Journal&&caller(n.caller,0x7766cc)&&n.count==4){
                auto* q=find(n.inventory);NativeSecretaryQueue::Snapshot snapshot;
                if(!q)return;
                if(!q->flushing||!decoder_.snapshot(n.inventory,snapshot)||snapshot.queue!=q->pointer||snapshot.count!=q->count){fail();return;}
                f.queue=key(*q);f.ordinal=n.ordinal;f.id=n.args[0];
                f.captured=decoder_.capture(snapshot,n.ordinal,n.args[0],n.args[1],n.args[2],f.message);
                if(f.captured)++counts_.decoded;
            }
            return;
        }
        if(overflow_){--overflow_;return;}
        if(!depth_){fail();return;}
        auto& f=stack_[depth_-1];
        if(f.kind!=n.kind||f.self!=n.self){fail();return;}
        if(!failed_&&f.epoch==epoch_){
            if(!n.completed)fail();
            else if(n.kind==K::InventoryAdd&&f.token){
                if(f.loot)ledger_.settle(f.token,int16_t(n.result&0xffff),true);
                else{auto* w=world();
                    if(!w||w->token!=f.token||w->quantitySeen)fail();
                    else{w->quantitySeen=true;w->quantity=int16_t(n.result&0xffff);}
                }
            }else if(n.kind==K::WorldAcquire&&f.token){
                ledger_.settle(f.token,f.quantity,f.quantitySeen&&(n.result&255)!=0);
            }else if(n.kind==K::Journal&&f.captured){
                if(n.result&255)++counts_.journalAdded;
                ledger_.journal(f.queue,f.ordinal,f.id,n.args[2],(n.result&255)!=0,std::move(f.message));
            }else if(n.kind==K::Flush&&f.queue.generation){
                ledger_.finishQueue(f.queue);auto* q=find(uint32_t(f.queue.inventory));
                if(q&&q->generation==f.queue.generation)*q={};else fail();
            }
            collect();
        }
        f={};--depth_;
    }
};
#endif
}
