#pragma once
#include "SecretaryCapture.h"
#include "BlockedPageLog.h"
#include <array>
#include <optional>

namespace SecretaryExperiment {
// Main-thread observation ledger. No game/journal/read-effect calls. Tokens must
// come from native adapters that validate world acquisition or a player loot
// session; passing a hand alone is not such proof. Overflow refuses auto-display only.
template<size_t Capacity=8> class PickupCaptureLedger {
    static_assert(Capacity>0);
public:
    struct Queue {uint64_t epoch{},inventory{},generation{};
        bool operator==(const Queue&)const=default;};
    struct Ready {uint64_t epoch{},transaction{},order{};bool left{};SecretaryCapture::Message message;uint64_t lootSession{};};
private:
    struct Transaction {uint64_t token{};bool left{},settled{},accepted{};uint64_t lootSession{};};
    struct Entry {bool used{},captured{};Queue queue;uint32_t ordinal{},id{};uint64_t transaction{};SecretaryCapture::Message message;};
    std::array<Transaction,Capacity> transactions_{};
    std::array<Entry,Capacity> entries_{};
    std::array<std::optional<Ready>,Capacity> ready_{};
    uint64_t epoch_{},serial_{},readySerial_{};bool saturated_{};
    Transaction* transaction(uint64_t token){for(auto& t:transactions_)if(token&&t.token==token)return &t;return nullptr;}
    void publish(Entry& e,Transaction& t){
        if(t.accepted&&!saturated_&&readySerial_!=UINT64_MAX){
            for(auto& r:ready_)if(!r){
                r=Ready{epoch_,t.token,++readySerial_,t.left,std::move(e.message),t.lootSession};
                BlockedPageLog::ready(t.lootSession!=0,false);
                e={};return;
            }
            BlockedPageLog::ready(t.lootSession!=0,true);
            saturated_=true;
        }
        e={};
    }
public:
    void changeWorld(uint64_t epoch){epoch_=epoch;transactions_={};entries_={};ready_={};saturated_=false;}
    bool saturated()const{return saturated_;}
    uint64_t begin(uint64_t epoch,bool left,bool admittedInteraction,uint64_t lootSession=0){
        if(!epoch_||epoch!=epoch_||!admittedInteraction||saturated_||serial_==UINT64_MAX)return 0;
        for(auto& t:transactions_)if(!t.token){t={++serial_,left,false,false,lootSession};return t.token;}
        saturated_=true;return 0;
    }
    bool append(Queue q,uint32_t ordinal,uint32_t id,uint64_t token){
        if(saturated_||!q.epoch||q.epoch!=epoch_||!q.inventory||!q.generation)return false;
        for(auto& e:entries_)if(e.used&&e.queue==q&&e.ordinal==ordinal){saturated_=true;return false;}
        // Unknown grants are tracked too, but can never inherit another hand.
        if(token&&!transaction(token))token=0;
        for(auto& e:entries_)if(!e.used){e.used=true;e.queue=q;e.ordinal=ordinal;e.id=id;e.transaction=token;return true;}
        saturated_=true;return false;
    }
    bool journal(Queue q,uint32_t ordinal,uint32_t id,unsigned support,bool added,SecretaryCapture::Message message){
        if(saturated_||q.epoch!=epoch_)return false;
        for(auto& e:entries_)if(e.used&&e.queue==q&&e.ordinal==ordinal&&!e.captured){
            if(e.id!=id||message.id!=id){saturated_=true;return false;}
            auto* t=transaction(e.transaction);
            if(!added||support!=1||!t){e={};return false;}
            e.captured=true;e.message=std::move(message);
            if(t->settled)publish(e,*t);
            return true; // Captured provisionally, not necessarily ready to display.
        }
        return false;
    }
    bool settle(uint64_t token,int acquiredQuantity,bool confirmedWorldOutcome){
        auto* t=transaction(token);if(!t||t->settled)return false;
        t->settled=true;t->accepted=confirmedWorldOutcome&&acquiredQuantity>0&&acquiredQuantity<=32767;
        for(auto& e:entries_)if(e.used&&e.transaction==token&&e.captured)publish(e,*t);
        return t->accepted;
    }
    void finishQueue(Queue q){
        for(auto& e:entries_)if(e.used&&e.queue==q&&!e.captured)e={};
    }
    bool retire(uint64_t token){
        auto* t=transaction(token);if(!t||!t->settled)return false;
        for(const auto& e:entries_)if(e.used&&e.transaction==token)return false;
        *t={};return true;
    }
    std::optional<Ready> take(){
        if(saturated_)return {};
        std::optional<Ready>* first=nullptr;
        for(auto& r:ready_)if(r&&(!first||r->order<(*first)->order))first=&r;
        if(!first)return {};
        auto result=std::move(*first);first->reset();return result;
    }
};
}
