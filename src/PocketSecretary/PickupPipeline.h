#pragma once
#include "PickupActionAdapter.h"
#include "LootSessionAdapter.h"
namespace SecretaryExperiment {
#if defined(_M_IX86)
// Serialized main-thread observer. Native hook callback catches exceptions and
// calls disable(); it must never let observer failure prevent the original call.
template<size_t Capacity=8> class PickupPipeline {
    PickupInputAdapter input_;
    PickupActionAdapter<Capacity> actions_;
    PickupCaptureAdapter<Capacity> capture_;
    LootSessionAdapter loot_;
    bool disabled_{};
    static typename PickupCaptureAdapter<Capacity>::Admission Admit(void* self,uint32_t component,uint32_t actor,uint32_t target){
        return static_cast<PickupPipeline*>(self)->actions_.claimWorld(component,actor,target);
    }
    static typename PickupCaptureAdapter<Capacity>::Admission AdmitLoot(void* self,uint32_t component){
        const auto a=static_cast<PickupPipeline*>(self)->loot_.admit(component);return {a.proven,a.left,a.lootSession};
    }
public:
    PickupPipeline(SecretaryCapture reader,PickupInputAdapter::Query query,LootSessionAdapter::Hand hand=nullptr,bool lootEnabled=false)
        :input_(reader,query),actions_(reader,input_),capture_(reader,Admit,this),loot_(reader,hand,lootEnabled){capture_.lootAdmission(AdmitLoot);}
    PickupPipeline(const PickupPipeline&)=delete;
    void changeWorld(uint64_t epoch){input_.changeWorld(epoch);actions_.changeWorld(epoch);capture_.changeWorld(epoch);loot_.changeWorld(epoch);}
    void disable(){disabled_=true;}
    bool failed()const{return disabled_||input_.failed()||actions_.failed()||capture_.failed();}
    const auto& inputCounts()const{return input_.counts();}
    const auto& captureCounts()const{return capture_.counts();}
    bool claimCachedCompletion(uint32_t inventory,bool(*ready)(uint32_t)){
        return !failed()&&capture_.claimCachedCompletion(inventory,ready);
    }
    void notice(const PickupNativeHooks::Notice& n,bool entering){
        if(disabled_)return;
        // Enter outer correlation first; acquisition can claim its action ticket.
        // Exit in reverse so originals' results are committed before scope removal.
        if(entering){loot_.notice(n,true);input_.notice(n,true);actions_.notice(n,true);capture_.notice(n,true);}
        else{capture_.notice(n,false);actions_.notice(n,false);input_.notice(n,false);loot_.notice(n,false);}
    }
    auto lootState(uint64_t id)const{return loot_.state(id);}
    void lootTrace(LootSessionAdapter::Trace sink){loot_.trace(sink);}
    bool lootUiReleased(unsigned* pending=nullptr,unsigned* owners=nullptr)const{return loot_.uiReleased(pending,owners);}
    auto take(){return failed()?std::optional<typename PickupCaptureLedger<Capacity>::Ready>{}:capture_.take();}
};
#endif
}
