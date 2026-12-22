#pragma once
#include "NativeContext.h"
#include "BlockedPageLog.h"
#include "OwnerEvents.h"
#include "ReadinessWatchdog.h"
#include "../GamepadBridge.h"
#include <optional>

namespace SecretaryExperiment {
// One retained instance per page; never reuse its callback storage. All engine calls originate at the reviewed
// pre-frame boundary. Hooks only claim/observe identities; input posts values.
class SyntheticCoordinator {
public:
    enum class State { Dormant, Armed, Retained, InputPending, Reading, Closing, Done, Blocked };
    struct Services {
        bool (*safe)(); // fresh native boundary check, never a cached sample
        bool (*eligible)(bool allowReader);
        uint64_t (*requestInput)();
        GamepadBridge::PageInputStatus (*inputStatus)(uint64_t);
        bool (*releaseInput)(uint64_t);
        GamepadBridge::PageInputCommand (*takeCommand)(uint64_t);
        uint64_t (*place)(void* owner,void* wrapper,bool left,uint64_t now);
        bool (*updatePlacement)(void* owner,void* wrapper,uint64_t generation);
        void (*removePlacement)(void* owner,void* wrapper,uint64_t generation,bool alive);
        bool (*visible)(void* wrapper,bool show);
        void (*style)(void* wrapper,uint64_t generation);
        void (*log)(const char* event);
        bool (*pendingCommand)(uint64_t){};
        bool (*awaitSafe)(){}; // one bounded wait per frame, pending work only
        bool (*presented)(void* owner,void* wrapper,uint64_t generation){};
        void (*onPresented)(){};

    };
private:
    NativeContext context_;
    Services services_;
    CachedAssetLease lease_;
    NativePageOwner owner_;
    std::optional<OwnerEvents> events_;
    ReadinessWatchdog watchdog_;
    NativeContext::Identity identity_{};
    State state_=State::Dormant;
    uint32_t descriptor_{};
    uintptr_t ordinaryMovie_{};
    unsigned thread_{};
    uint64_t ordinaryGeneration_{},input_{},presentation_{},requestedAt_{};
    bool left_{},closeRequested_{},hidden_{},commandsBound_{};
    bool captured_{},presentationReported_{};OwnedMessage capturedMessage_;
    bool allowReader()const{return presentation_!=0||(!captured_&&(state_==State::Armed||state_==State::Retained));}
    void log(const char* event){if(services_.log)services_.log(event);}
    void releaseInput(){if(input_){services_.releaseInput(input_);input_=0;}}
    void removePresentation(){
        if(presentation_){services_.removePlacement(this,owner_.movie(),presentation_,owner_.alive());presentation_=0;}
    }
    void refuse(const char* reason){if(!closeRequested_)log(reason);closeRequested_=true;owner_.cancel();}
    static OwnedMessage message(){
        OwnedMessage result{"Independent page test",""};
        for(unsigned i=1;i<=10;++i){
            result.body+=std::to_string(i)+". This separate page is a mod test. It uses the game's e-book layout. "
                "Try turning the page, then closing it. The message belongs to this test and is not saved in your log.\n\n";
        }
        result.body+="END OF TEST MESSAGE";return result;
    }
public:
    SyntheticCoordinator(NativeContext context,LeaseApi lease,PageApi page,Services services)
        :context_(context),services_(services),lease_(lease),owner_(page,lease_){}
    State state()const{return state_;}
    bool active()const{return state_!=State::Dormant&&state_!=State::Done;}
    bool disposed()const{return state_==State::Done&&!lease_.owns()&&!input_&&!presentation_;}
    bool stylingOwner(void* movie,uint64_t generation)const{
        NativeContext::Identity live;
        return presentation_==generation&&generation&&!closeRequested_&&state_!=State::Blocked&&
            owner_.alive()&&!owner_.cancelling()&&owner_.movie()==movie&&context_.identity(live)&&NativeContext::same(identity_,live);
    }
    // Caller keeps the loaded artwork alive through this call. We acquire our
    // OWN reference before it can release its loading reference. No ordinary
    // e-book interaction/controller is required for a captured message.
    bool beginCaptured(uint32_t descriptor,OwnedMessage text,bool left,unsigned thread,uint64_t generation){
        if(state_!=State::Dormant||!thread||!generation||!services_.safe()||!services_.eligible(false)||
           text.title.size()+text.body.size()>65536||text.title.find('\0')!=std::string::npos||
           text.body.find('\0')!=std::string::npos||!context_.prefix()||!context_.descriptor(descriptor))return false;
        NativeContext::Identity live;
        if(!context_.identity(live))return false;
        thread_=thread;captured_=true;left_=left;ordinaryGeneration_=generation;descriptor_=descriptor;identity_=live;
        capturedMessage_=std::move(text);events_.emplace(owner_,thread);
        if(!lease_.acquire(0xcdde518e,thread,true)){state_=State::Done;return false;}
        if(!lease_.settled(thread)){
            state_=State::Blocked;
            BlockedPageLog::blocked(ordinaryGeneration_,"captured-page archive pending");
            log("blocked: captured-page archive unexpectedly pending; retained");return false;
        }
        state_=State::Retained;log("captured message and archive retained");return true;
    }
    void arm(uintptr_t ordinaryMovie,uint64_t generation,bool left,unsigned thread){
        if(state_!=State::Dormant||!ordinaryMovie||!generation||!thread)return;
        ordinaryMovie_=ordinaryMovie;ordinaryGeneration_=generation;left_=left;thread_=thread;
        events_.emplace(owner_,thread);state_=State::Armed;log("armed");
    }
    void notice(const PocketSecretaryNativeHooks::Notice& n,bool entering,unsigned thread) noexcept {
        if(events_)events_->observe(n,entering,thread,context_.read);
    }
    bool omit(void* movie,unsigned thread)const{return events_&&events_->omit(movie,thread);}
    void invalidate(const char* reason,const char* detail=nullptr){
        if(captured_&&state_!=State::Blocked)BlockedPageLog::blocked(ordinaryGeneration_,detail?detail:reason);
        owner_.invalidate();state_=State::Blocked;releaseInput();log(reason);
    }
    // ordinaryGone is passed only after matching native unregister AND resource
    // completion; a close-button callback alone is insufficient.
    void frame(unsigned thread,uint64_t now,bool ordinaryClosed,bool ordinaryGone,bool cleanupValid){
        if(!active()||thread!=thread_)return;
        if(state_==State::Blocked){if(services_.safe())removePresentation();return;}
        if(events_&&events_->failed()){invalidate("blocked: incomplete native lifetime");return;}
        if(!captured_&&!cleanupValid){invalidate("blocked: ordinary cleanup invalid");return;}
        // Releasing our input mailbox is not a native rendering mutation. Once
        // unregister has completed, do not wait for another render sample.
        if(owner_.state()==NativePageOwner::State::Retired)releaseInput();
        if(!services_.eligible(allowReader()))
            refuse("cancel: gameplay eligibility lost");
        // Identity checks never call the engine. Losing the world/manager is not
        // permission to shut down through old pointers; keep native storage alive.
        NativeContext::Identity current;
        if(const auto issue=context_.identityIssue(current)){
            if(state_!=State::Armed)invalidate("blocked: live identity unavailable",issue);
            return;
        }
        if(state_!=State::Armed&&!NativeContext::same(current,identity_)){
            invalidate("blocked: player or manager changed",NativeContext::changed(identity_,current));return;
        }
        const bool pending=input_&&services_.pendingCommand&&services_.pendingCommand(input_);
        const bool work=state_==State::Armed||
            (state_==State::Retained&&(closeRequested_||captured_||(ordinaryClosed&&ordinaryGone)))||
            (state_==State::InputPending&&services_.inputStatus(input_)!=GamepadBridge::PageInputStatus::Requested)||
            (state_==State::Reading&&(pending||closeRequested_||owner_.cancelling()||owner_.readyToDeliver()||
                (owner_.state()==NativePageOwner::State::Open&&!commandsBound_)))||
            owner_.state()==NativePageOwner::State::Retired;
        if(!services_.safe()){
            if(!work||!services_.awaitSafe||!services_.awaitSafe()||!services_.safe())return;
            // A wait can cross an eligibility/identity transition. Revalidate
            // before issuing any engine call, even if the renderer is complete.
            NativeContext::Identity after;
            const auto issue=context_.identityIssue(after);
            if(issue||!NativeContext::same(current,after)){
                invalidate("blocked: identity changed during render wait",issue?issue:NativeContext::changed(current,after));return;
            }
            if(!services_.eligible(allowReader()))
                refuse("cancel: gameplay eligibility lost during render wait");
        }
        if(state_==State::Armed){
            if(closeRequested_||ordinaryClosed){state_=State::Done;log("refused: no retained asset before ordinary close");return;}
            uint32_t descriptor{};
            if(!context_.prefix()||!context_.ordinary(ordinaryMovie_,descriptor)){
                state_=State::Done;log("refused: ordinary descriptor or archive prefix");return;
            }
            if(!lease_.acquire(0xcdde518e,thread_,true)||!lease_.settled(thread_)){
                state_=State::Done;log("refused: cached archive unavailable; any acquired lease retained");return;
            }
            descriptor_=descriptor;identity_=current;state_=State::Retained;log("asset retained");return;
        }
        if(state_==State::Retained){
            if(closeRequested_){lease_.release(thread_,true);state_=State::Done;log("cancelled before creation");return;}
            if(!captured_&&(!ordinaryClosed||!ordinaryGone))return;
            input_=services_.requestInput();
            if(!input_){closeRequested_=true;log("refused: input handoff unavailable");return;}
            requestedAt_=now;state_=State::InputPending;log("input requested");return;
        }
        if(state_==State::InputPending){
            const auto input=services_.inputStatus(input_);
            if(closeRequested_||input==GamepadBridge::PageInputStatus::Rejected||input==GamepadBridge::PageInputStatus::Ended||
                now<requestedAt_||now-requestedAt_>=5000){
                releaseInput();lease_.release(thread_,true);state_=State::Done;log("refused: input handoff cancelled or timed out");return;
            }
            if(input!=GamepadBridge::PageInputStatus::Owned)return;
            if(!context_.descriptor(descriptor_)){invalidate("blocked: retained descriptor invalid");return;}
            FactoryContext factory{reinterpret_cast<void*>(identity_.manager),reinterpret_cast<void*>(descriptor_),identity_.actor,1,nullptr,true};
            state_=State::Reading;log("factory begin");
            if(!owner_.begin(factory,captured_?std::move(capturedMessage_):message(),!left_,true,true,thread_)){
                if(owner_.state()==NativePageOwner::State::Blocked){invalidate("blocked: factory identity mismatch");return;}
                if(owner_.state()==NativePageOwner::State::Idle){
                    releaseInput();
                    const bool released=lease_.release(thread_,true);
                    state_=State::Done;
                    log(released?"refused: creation precondition; unused archive released":
                        "refused: creation precondition; unsettled archive retained");
                    return;
                }
                refuse("cancel: factory returned no usable page");
            }
            if(owner_.alive()&&services_.safe()){
                hidden_=services_.visible(owner_.movie(),false);
                if(!hidden_)refuse("cancel: could not hide initializing page");
            }
            watchdog_.arm(ordinaryGeneration_,now,10000,true,true);
        }
        if(owner_.state()==NativePageOwner::State::Blocked){invalidate("blocked: owner lifetime anomaly");return;}
        if(owner_.state()==NativePageOwner::State::Retired){
            removePresentation();releaseInput();
            if(owner_.releaseLease(true)){state_=State::Done;log("retired: movie and resource gone; archive released");}
            return;
        }
        if(!services_.safe())return;
        if(services_.inputStatus(input_)!=GamepadBridge::PageInputStatus::Owned)refuse("cancel: input ownership lost");
        if(owner_.state()==NativePageOwner::State::Waiting){
            const auto early=services_.takeCommand(input_);
            if(early==GamepadBridge::PageInputCommand::Close||early==GamepadBridge::PageInputCommand::Cancel)
                refuse("cancel: close requested during initialization");
        }
        if(ReadinessWatchdog::cancels(watchdog_.poll(ordinaryGeneration_,now,owner_.textAccepted(),true,true)))
            refuse("cancel: page readiness deadline");
        if(closeRequested_||owner_.cancelling()){
            removePresentation();owner_.cancel();state_=State::Closing;owner_.tick(false,true);return;
        }
        owner_.tick(true,true);
        if(!owner_.alive()||owner_.state()!=NativePageOwner::State::Open||!services_.safe())return;
        if(!commandsBound_){
            commandsBound_=owner_.bindCommandSession(input_);
            if(!commandsBound_){refuse("cancel: command ownership unavailable");return;}
            presentation_=services_.place(this,owner_.movie(),left_,now);
            if(!presentation_){refuse("cancel: hand placement unavailable");return;}
            if(services_.style)services_.style(owner_.movie(),presentation_);
            if(!stylingOwner(owner_.movie(),presentation_))return;
        }
        if(!services_.safe())return;
        if(!services_.updatePlacement(this,owner_.movie(),presentation_)){refuse("cancel: hand placement ownership lost");return;}
        if(hidden_){if(!services_.visible(owner_.movie(),true)){refuse("cancel: page visibility failed");return;}hidden_=false;log(captured_?"captured page initialized":"synthetic page initialized");}
        if(!services_.safe())return;
        if(captured_&&!presentationReported_&&services_.presented&&services_.onPresented&&
           services_.presented(this,owner_.movie(),presentation_)){
            presentationReported_=true; // Native effects can reenter or change the world.
            services_.onPresented();
            NativeContext::Identity after;
            const auto issue=context_.identityIssue(after);
            if(issue||!NativeContext::same(identity_,after)){
                invalidate("blocked: world changed during secretary read effects",issue?issue:NativeContext::changed(identity_,after));return;
            }
            if(state_!=State::Reading||!owner_.alive()||!services_.safe())return;
        }
        const auto command=services_.takeCommand(input_);
        using C=GamepadBridge::PageInputCommand;
        if(command==C::Cancel){refuse("cancel: command mailbox overflow");return;}
        if(command==C::None)return;
        const auto action=command==C::Previous?PageCommand::Previous:command==C::Next?PageCommand::Next:PageCommand::Close;
        log(action==PageCommand::Previous?"command previous":action==PageCommand::Next?"command next":"command close");
        if(owner_.command(input_,action,true,true)==NativePageOwner::CommandResult::Stop){
            closeRequested_=true;
            // The close command already owns a reviewed boundary. Use it now
            // if still valid instead of imposing another potentially long wait.
            if(services_.safe()){
                removePresentation();owner_.cancel();state_=State::Closing;
                log("shutdown requested after command");owner_.tick(false,true);
                if(owner_.state()==NativePageOwner::State::Retired)releaseInput();
            }
        }
    }
};
}
