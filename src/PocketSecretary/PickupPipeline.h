#pragma once
#include "PickupActionAdapter.h"
#include "LootSessionAdapter.h"
#include "../FailureLog.h"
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
    uint64_t disabledAt_{},resets_{};
    const char* firstReason_{}; // static labels from the disable sites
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
    void changeWorld(uint64_t epoch){
        input_.changeWorld(epoch);actions_.changeWorld(epoch);capture_.changeWorld(epoch);loot_.changeWorld(epoch);
        if(disabled_&&firstReason_&&DiagnosticOptions::runtime){
            ++resets_;
            if(resets_<=8||(resets_&(resets_-1))==0)
                FailureLog::record("pickup still disabled after world reset",firstReason_,epoch,resets_,GetTickCount64(),disabledAt_);
        }
    }
    void disable(const char* reason){
        const bool first=!disabled_;disabled_=true;
        if(first){
            // Retain only the static cause and time. A later opt-in can explain
            // an ongoing failure on the next reset without logging while off.
            firstReason_=reason;disabledAt_=GetTickCount64();
            if(!DiagnosticOptions::runtime)return;
            FailureLog::record("pickup disabled until restart",reason,0,1,disabledAt_,disabledAt_);
        }
    }
    // Called only after the existing failed poll and stop condition.
    void disableLoad(bool artworkFailed,bool hasArtwork,bool hasDatabase,uint64_t now,uint64_t started){
        disable(artworkFailed?(hasArtwork?"invalid artwork descriptor":"artwork request failed"):
            !hasDatabase?"database request failed":now<started?"load clock reversed":"asset timeout over 15000ms");
    }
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
