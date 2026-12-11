#pragma once
#include "OwnerEvents.h"
#include "ReaderTextTheme.h"
#include <array>
#include <optional>

namespace SecretaryExperiment {
// Stable per-page callback storage. Retired slots are tombstones, never rebound
// to a newer movie, even when the engine reuses a wrapper address. Bounded storage
// exhaustion leaves messages in the native journal. Not a runtime integration.
template<size_t Capacity=256> class NativePageSessions {
public:
    struct Session {
        uint64_t generation,epoch;unsigned thread;
        CachedAssetLease lease;NativePageOwner owner;OwnerEvents events;
        ReaderTextTheme theme; // Each new page gets its own single styling attempt.
        Session(uint64_t g,uint64_t e,unsigned t,LeaseApi l,PageApi p)
            :generation(g),epoch(e),thread(t),lease(l),owner(p,lease),events(owner,t){}
    };
private:
    std::array<std::optional<Session>,Capacity> slots_{};
    size_t used_{};Session* active_{};
public:
    NativePageSessions()=default;
    NativePageSessions(const NativePageSessions&)=delete;
    Session* active()const{return active_;}
    Session* reserve(uint64_t epoch,unsigned thread,LeaseApi lease,PageApi page){
        if(active_||!epoch||!thread||used_==Capacity)return nullptr;
        auto& slot=slots_[used_];slot.emplace(used_+1,epoch,thread,lease,page);
        ++used_;active_=&*slot;return active_;
    }
    bool finish(uint64_t epoch,uint64_t generation,unsigned thread,bool inputReleased,bool presentationReleased){
        if(!active_||active_->epoch!=epoch||active_->generation!=generation||active_->thread!=thread||
           !inputReleased||!presentationReleased||active_->events.failed()||active_->lease.owns())return false;
        const auto state=active_->owner.state();
        if(state!=NativePageOwner::State::Retired&&state!=NativePageOwner::State::Idle)return false;
        active_=nullptr;return true;
    }
};
}
