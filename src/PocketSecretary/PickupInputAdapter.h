#pragma once
#include "PickupNativeHooks.h"
#include "NativeInputProvenance.h"
#include "NativePickupBinding.h"
namespace SecretaryExperiment {
#if defined(_M_IX86)
// Serialized native hook adapter. query() returns the current thread's bridge
// observation. It proves an admitted input callback, not later action insertion
// or acquisition. Queued action ownership must retain the returned Press itself.
class PickupInputAdapter {
    using K=PickupNativeHooks::Kind;using N=PickupNativeHooks::Notice;
public:
    using Query=GamepadBridge::PickupInputDelivery(*)();
    struct RequestPress {NativeInputProvenance::Press press;uint32_t component{},actor{},target{},controllerActor{};};
    struct Counts {unsigned producerAccepted{},ringAttributed{},bindingAccepted{},pickupAttributed{},requestClaimed{};};
private:
    struct Frame {
        K kind{};uint32_t self{},slot{};uint64_t before{},epoch{};
        bool evaluates{},accepted{},claimed{};
        std::optional<NativeInputProvenance::Write> write;
        std::optional<NativeInputProvenance::Press> press;
        uint32_t component{},actor{},target{},controllerActor{};
    };
    SecretaryCapture reader_;NativeInputProvenance provenance_;NativePickupBinding binding_;Query query_{};
    std::array<Frame,48> frames_{};size_t depth_{};unsigned overflow_{};uint64_t epoch_{};bool failed_{};
    Counts counts_;
    bool caller(uintptr_t actual,uint32_t preferred)const{return actual==uint64_t(reader_.image)+preferred-0x400000;}
    uint32_t localSlot()const{uint32_t slot{};return reader_.global(0xe50980,slot)?slot:0;}
    Frame* nearest(K kind){for(size_t i=depth_-1;i;--i)if(frames_[i-1].kind==kind)return &frames_[i-1];return nullptr;}
    void fail(){failed_=true;provenance_.changeWorld(0);}
public:
    PickupInputAdapter(SecretaryCapture reader,Query query):reader_(reader),provenance_(reader),binding_{reader},query_(query){}
    void changeWorld(uint64_t epoch){epoch_=epoch;failed_=false;provenance_.changeWorld(epoch);}
    bool failed()const{return failed_;}
    const Counts& counts()const{return counts_;}
    std::optional<RequestPress> claimRequest(uint32_t controller){
        if(failed_)return {};
        for(size_t i=depth_;i;--i){auto& f=frames_[i-1];if(f.kind!=K::Pickup)continue;
            if(f.epoch!=epoch_||f.self!=controller||f.claimed||!f.press||!f.component||!f.actor||!f.target)return {};
            f.claimed=true;++counts_.requestClaimed;return RequestPress{*f.press,f.component,f.actor,f.target,f.controllerActor};
        }return {};
    }
    std::optional<NativeInputProvenance::Press> claimPickup(uint32_t controller){
        if(failed_)return {};
        for(size_t i=depth_;i;--i){auto& f=frames_[i-1];if(f.kind!=K::Pickup)continue;
            if(f.epoch!=epoch_||f.self!=controller||f.claimed)return {};f.claimed=true;return f.press;
        }return {};
    }
    void notice(const N& n,bool entering){
        if(entering){
            if(depth_==frames_.size()||overflow_){++overflow_;fail();return;}
            auto& f=frames_[depth_++];f={};f.kind=n.kind;f.self=uint32_t(uintptr_t(n.self));f.epoch=epoch_;
            if(failed_||!epoch_)return;
            if(n.kind==K::Producer){if(query_)f.before=query_().sequence;}
            else if(n.kind==K::SlotReset)provenance_.resetSlot(f.self);
            else if(n.kind==K::RingWrite&&n.count==2&&f.self==localSlot()){
                auto* update=nearest(K::SlotUpdate);
                f.write=provenance_.beforeWrite(f.self,n.args[0],n.args[1],caller(n.caller,0x4ad76b)&&update&&update->self==f.self);
                if(f.write&&f.write->press)++counts_.ringAttributed;
            }else if(n.kind==K::Dispatch&&n.count==1&&n.args[0]==0){f.slot=localSlot();}
            else if(n.kind==K::Evaluate&&n.count==2&&n.args[1]==0&&caller(n.caller,0x4aeda8)){
                auto* dispatch=nearest(K::Dispatch);
                f.evaluates=dispatch&&dispatch->self==f.self&&dispatch->slot&&binding_.uncached(f.self)&&binding_.isPickup(f.self,n.args[0]);
                if(f.evaluates)++counts_.bindingAccepted;
            }else if(n.kind==K::Pickup&&n.count==1&&caller(n.caller,0x4aedd2)){
                auto* dispatch=nearest(K::Dispatch);
                if(dispatch&&dispatch->accepted&&dispatch->self==n.args[0]&&binding_.isPickup(n.args[0]))f.press=provenance_.rising(dispatch->slot);
                if(f.press)++counts_.pickupAttributed;
            }
            return;
        }
        if(overflow_){--overflow_;return;}
        if(!depth_){fail();return;}
        auto& f=frames_[depth_-1];if(f.kind!=n.kind||f.self!=uint32_t(uintptr_t(n.self))){fail();return;}
        if(!failed_&&f.epoch==epoch_){
            if(!n.completed)fail();
            else if(n.kind==K::Producer&&query_){if(provenance_.producerCompleted(f.self,f.before,(n.result&255)!=0,query_()))++counts_.producerAccepted;}
            else if(n.kind==K::RingWrite&&f.write)provenance_.afterWrite(*f.write,true);
            else if(n.kind==K::Evaluate&&f.evaluates){auto* dispatch=nearest(K::Dispatch);if(dispatch)dispatch->accepted=(n.result&255)!=0;}
            else if(n.kind==K::InventoryLookup&&n.count==1&&caller(n.caller,0x7bb602)){
                auto* pickup=nearest(K::Pickup);uint32_t controllerActor{},vtable{},actor{},target{},table{},player{},liveActor{};
                if(pickup&&pickup->press&&!pickup->component&&reader_.field(pickup->self,0x8c,4,controllerActor)&&controllerActor==n.args[0]&&
                   reader_.field(n.result,0,4,vtable)&&vtable==uint64_t(reader_.image)+0xaa63ec-0x400000&&
                   reader_.field(n.result,8,4,actor)&&actor&&reader_.field(n.result,0x50,4,target)&&target&&
                   reader_.global(0x1a07b1c,table)&&reader_.field(table,0,4,player)&&reader_.field(player,4,4,liveActor)&&liveActor==actor){
                    pickup->component=n.result;pickup->actor=actor;pickup->target=target;pickup->controllerActor=controllerActor;
                }
            }
        }
        f={};--depth_;
    }
};
#endif
}
