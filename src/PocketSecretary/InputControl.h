#pragma once
#include "PageInputOwner.h"
#include "PageCommandMailbox.h"
#include <atomic>

namespace SecretaryExperiment {
// Value-only handoff. Native calls must not run while the command mutex is held.
// begin/end belong to the game-thread coordinator; step belongs to the input
// bridge under its existing guard. Source release gates survive session close.
class InputControl {
public:
    enum class Status { Ended, Requested, Owned, Rejected };
    struct Sample {PhysicalPad pad{};bool available{};};
    struct Result {PhysicalPad vr{},physical{};bool exclusive{};};
private:
    PageCommandMailbox commands_;
    std::atomic<std::uint64_t> wanted_{},acknowledged_{},rejected_{};
    PageInputOwner vr_{{30,7849}},physical_{{30,7849}};
    std::uint64_t current_{},vrToken_{},physicalToken_{},event_{};
    PhysicalPad lastVR_{},lastPhysical_{};
    std::uint16_t previousVR_{},previousPhysical_{};
    bool used_{};
    // Internal direction bits are derived from triggers, not A/X face buttons.
    static constexpr std::uint16_t previousButton=0x0400, nextButton=0x0800,
        closeButton=0x2000,vrUpperButton=0x8000,leftButton=0x0004,rightButton=0x0008;
    static constexpr std::uint16_t pageButtons=closeButton|leftButton|rightButton;
    static std::uint16_t controls(const PhysicalPad& pad){
        return static_cast<std::uint16_t>(pad.buttons|
            (pad.leftTrigger>30?previousButton:0)|(pad.rightTrigger>30?nextButton:0));
    }
    void retire(){
        if(vrToken_)vr_.end(vrToken_,lastVR_);
        if(physicalToken_)physical_.end(physicalToken_,lastPhysical_);
        current_=vrToken_=physicalToken_=event_=0;
        previousVR_=previousPhysical_=0;acknowledged_.store(0);
    }
    void post(std::uint16_t pressed,std::uint64_t now){
        PageCommand command{};
        if(pressed&(closeButton|vrUpperButton))command=PageCommand::Close;
        else {
            const bool previous=(pressed&(previousButton|leftButton))!=0;
            const bool next=(pressed&(nextButton|rightButton))!=0;
            if(previous==next)return;
            command=previous?PageCommand::Previous:PageCommand::Next;
        }
        if(event_==UINT64_MAX){end(current_);return;}
        commands_.post(current_,++event_,command,now);
    }
public:
    std::uint64_t begin(){
        if(wanted_.load())return 0;
        const auto token=commands_.begin();
        if(token)wanted_.store(token,std::memory_order_release);
        return token;
    }
    bool end(std::uint64_t token){
        if(!token)return false;
        auto expected=token;
        if(!wanted_.compare_exchange_strong(expected,0))return false;
        commands_.end(token);return true;
    }
    Status status(std::uint64_t token)const{
        if(!token)return Status::Ended;
        if(rejected_.load()==token)return Status::Rejected;
        if(wanted_.load()!=token)return Status::Ended;
        return acknowledged_.load()==token?Status::Owned:Status::Requested;
    }
    bool pending(std::uint64_t token){return commands_.pending(token);}
    PageCommandMailbox::Item take(std::uint64_t token){return commands_.take(token);}
    // Caller reads this only under the input guard; used_ is input-thread state.
    bool needsRouting()const{return used_||wanted_.load()!=0;}
    bool ownsSources()const{return vrToken_!=0&&physicalToken_!=0;}
    template<class ClearPending>
    Result step(Sample vr,Sample physical,bool eligible,ClearPending&& clearPending,std::uint64_t now=0){
        auto wanted=wanted_.load(std::memory_order_acquire);
        if(current_&&current_!=wanted){retire();clearPending();}
        if(wanted&&!eligible){rejected_.store(wanted);end(wanted);wanted=0;if(current_){retire();clearPending();}}
        if(vr.available)lastVR_=vr.pad;
        if(physical.available)lastPhysical_=physical.pad;
        if(wanted){
            used_=true;current_=wanted;
            if(!vrToken_){
                if(vr.available)vr_.holdUntilReleased(vr.pad);else vr_.unavailable();
                if(physical.available)physical_.holdUntilReleased(physical.pad);else physical_.unavailable();
                // Actual clearing/release is invoked, not asserted by a caller's
                // optimistic Boolean. No acknowledgement until it succeeds.
                if(!clearPending()||(!vr.available&&!physical.available))return {{},{},true};
                vrToken_=vr_.begin(vr.available?vr.pad:PhysicalPad{},true,true);
                physicalToken_=physical_.begin(physical.available?physical.pad:PhysicalPad{},true,true);
                if(!vrToken_||!physicalToken_){rejected_.store(wanted);end(wanted);retire();}
                else acknowledged_.store(wanted,std::memory_order_release);
            }
        }
        const auto v=vr.available?vr_.sample(vr.pad,pageButtons|vrUpperButton,true):vr_.unavailable();
        const auto p=physical.available?physical_.sample(physical.pad,pageButtons,true):physical_.unavailable();
        if(current_){
            const auto vrControls=controls(v.page),physicalControls=controls(p.page);
            const auto pressed=static_cast<std::uint16_t>((vrControls&~previousVR_)|(physicalControls&~previousPhysical_));
            previousVR_=vrControls;previousPhysical_=physicalControls;post(pressed,now);
            return {{},{},true};
        }
        return {v.gameplay,p.gameplay,false};
    }
};
}
