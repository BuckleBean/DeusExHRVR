#pragma once
#include "SyntheticCoordinator.h"
#include "ReaderTextTheme.h"
#include "ReaderBackdropTheme.h"
#include "ReaderAccentTheme.h"
#include "ReaderMetadataTheme.h"
#include <array>

namespace SecretaryExperiment {
// Runtime owner must have process lifetime. Finished slots remain alive as
// callback tombstones; never recreate an owner at an address held by native code.
// Loading and message queuing are external. submitLoaded acquires the page's own
// reference before the caller may release its loader's reference.
template<size_t Capacity=256> class CapturedPages {
public:
    struct Session {
        SyntheticCoordinator coordinator;ReaderTextTheme theme;ReaderBackdropTheme backdrop;ReaderAccentTheme accents,header;ReaderMetadataTheme metadata;
        unsigned metadataCharacters{},bodyCharacters{};
        Session(NativeContext context,LeaseApi lease,PageApi page,SyntheticCoordinator::Services services)
            :coordinator(context,lease,page,services){}
    };
private:
    NativeContext context_;LeaseApi lease_;PageApi page_;SyntheticCoordinator::Services services_;
    std::array<std::optional<Session>,Capacity> sessions_{};
    size_t used_{};Session* active_{};
public:
    CapturedPages(NativeContext context,LeaseApi lease,PageApi page,SyntheticCoordinator::Services services)
        :context_(context),lease_(lease),page_(page),services_(services){}
    CapturedPages(const CapturedPages&)=delete;
    Session* active()const{return active_;}
    bool available()const{return !active_&&used_<Capacity;}
    bool submitLoaded(uint32_t descriptor,OwnedMessage text,bool left,unsigned thread){
        if(!available())return false;
        auto& slot=sessions_[used_++];slot.emplace(context_,lease_,page_,services_);active_=&*slot;
        active_->metadataCharacters=text.metadataCharacters;active_->bodyCharacters=ReaderCharacterCount(text.body);
        const bool accepted=active_->coordinator.beginCaptured(descriptor,std::move(text),left,thread,used_);
        if(!accepted&&(active_->coordinator.state()==SyntheticCoordinator::State::Dormant||active_->coordinator.disposed()))active_=nullptr;
        return accepted;
    }
    void frame(unsigned thread,uint64_t now){
        if(!active_)return;
        active_->coordinator.frame(thread,now,true,true,true);
        if(active_->coordinator.disposed())active_=nullptr;
    }
    void notice(const PocketSecretaryNativeHooks::Notice& n,bool entering,unsigned thread)noexcept{
        if(active_)active_->coordinator.notice(n,entering,thread);
    }
    bool omit(void* movie,unsigned thread)const{return active_&&active_->coordinator.omit(movie,thread);}
};
}
