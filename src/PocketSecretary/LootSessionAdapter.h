#pragma once
#include "PickupCaptureAdapter.h"

namespace SecretaryExperiment {
#if defined(_M_IX86)
// Observe native loot lifetime; never close, transfer, or re-open native UI here.
// Hand is sampled at native OPEN (ordinary readers' convention), not at transfer
// or eventual display. This is intentionally separate from world-action proof.
class LootSessionAdapter {
    using K=PickupNativeHooks::Kind;using N=PickupNativeHooks::Notice;
public:
    enum class State { Cancelled, Waiting, Closed };
    using Hand=bool(*)();
    using Trace=void(*)(const char*,uint64_t,unsigned) noexcept;
private:
    Trace trace_{};
    void note(const char* stage,uint64_t id=0,unsigned detail=0)const{
        if(trace_)trace_(stage,id,detail);
    }
    struct Session {
        uint32_t owner{},source{},actor{},context{},wrapper{},controller{};
        bool left{};State state=State::Waiting;
    };
    struct Frame {K kind{};uint32_t self{};uint64_t epoch{},session{};bool normalClose{};unsigned reason{};};
    SecretaryCapture reader_;Hand hand_{};bool enabled_{};
    std::array<Session,256> sessions_{};size_t used_{};
    std::array<Frame,64> frames_{};size_t depth_{};unsigned overflow_{};
    uint64_t epoch_{};bool failed_{};
    bool caller(uintptr_t a,uint32_t p)const{return a==uint64_t(reader_.image)+p-0x400000;}
    Session* get(uint64_t id){return id&&id<=used_?&sessions_[size_t(id-1)]:nullptr;}
    uint64_t find(uint32_t owner)const{
        for(size_t i=used_;i;--i)if(sessions_[i-1].owner==owner&&sessions_[i-1].state==State::Waiting)return i;
        return 0;
    }
    bool local(uint32_t actor)const{
        uint32_t table{},player{},live{};
        return actor&&reader_.global(0x1a07b1c,table)&&reader_.field(table,0,4,player)&&
            reader_.field(player,4,4,live)&&live==actor;
    }
    // First failed comparison, with the same short-circuit order as the live checks.
    unsigned mismatch(const Session& s)const{
        uint32_t source{},context{},actor{},wrapper{},controllerOwner{},vtable{};
        if(!local(s.actor))return 1;
        if(!reader_.field(s.owner,0,4,source)||source!=s.source)return 2;
        if(!reader_.field(s.owner,0x10,4,context)||context!=s.context)return 3;
        if(!reader_.field(context,4,4,actor)||actor!=s.actor)return 4;
        if(!reader_.field(s.owner,8,4,wrapper)||!wrapper||wrapper!=s.wrapper)return 5;
        if(!reader_.field(s.controller,0,4,vtable)||!caller(vtable,0xabc684))return 6;
        if(!reader_.field(s.controller,0x30,4,controllerOwner)||controllerOwner!=s.owner)return 7;
        return 0;
    }
    void fail(){failed_=true;for(size_t i=0;i<used_;++i)sessions_[i].state=State::Cancelled;}
public:
    LootSessionAdapter(SecretaryCapture reader,Hand hand,bool enabled):reader_(reader),hand_(hand),enabled_(enabled){}
    void trace(Trace sink){trace_=sink;}
    void changeWorld(uint64_t epoch){epoch_=epoch;used_=0;sessions_={};failed_=false;}
    State state(uint64_t id)const{
        return !enabled_||failed_||!id||id>used_?State::Cancelled:sessions_[size_t(id-1)].state;
    }
    bool uiReleased(unsigned* pending=nullptr,unsigned* owners=nullptr)const{
        for(size_t i=0;i<used_;++i)if(sessions_[i].state==State::Waiting){
            if(pending)*pending=unsigned(i+1);
            return false;
        }
        uint32_t count{};
        if(!reader_.global(0x1cac220,count))return false;
        if(owners)*owners=count;
        return count==0;
    }
    PickupCaptureAdapter<>::Admission admit(uint32_t component){
        if(!enabled_||failed_||!epoch_)return {};
        for(size_t i=depth_;i;--i){const auto& f=frames_[i-1];if(f.kind!=K::LootTransfer)continue;
            auto* s=get(f.session);uint32_t actor{},vtable{};
            if(!s||f.epoch!=epoch_||s->state!=State::Waiting){note("no-transfer-session",f.session);return {};}
            if(auto why=mismatch(*s)){note("transfer-owner-changed",f.session,why);return {};}
            if(!reader_.field(component,0,4,vtable)||!caller(vtable,0xaa63ec)){note("inventory-class",f.session);return {};}
            if(!reader_.field(component,8,4,actor)||actor!=s->actor){note("inventory-player",f.session);return {};}
            note("transfer-admitted",f.session);
            return {true,s->left,f.session};
        }return {};
    }
    void notice(const N& n,bool entering){
        if(!enabled_)return;
        if(entering){
            if(depth_==frames_.size()||overflow_){++overflow_;fail();return;}
            auto& f=frames_[depth_++];f={n.kind,uint32_t(uintptr_t(n.self)),epoch_};
            if(failed_||!epoch_)return;
            if(n.kind==K::LootOpen&&n.count==1){
                // Invalidate any previous incarnation, even if the same address is reused.
                if(auto* old=get(find(f.self)))old->state=State::Cancelled;
                uint32_t source{},wrapper{},actor{};
                if(!hand_||used_==sessions_.size()){note("open-capacity");return;}
                if(!caller(n.caller,0x6d5bd7)){note("open-caller");return;}
                if(!reader_.field(f.self,0,4,source)||!source){note("open-source");return;}
                if(!reader_.field(f.self,8,4,wrapper)||wrapper){note("open-wrapper");return;}
                if(!reader_.field(n.args[0],4,4,actor)||!local(actor)){note("open-player");return;}
                f.session=++used_;sessions_[used_-1]={f.self,source,actor,n.args[0],0,0,hand_(),State::Waiting};
                note("opened",f.session,sessions_[used_-1].left);
            }else if(n.kind==K::LootBind&&n.count==1&&caller(n.caller,0x6d5aa1)){
                for(size_t i=depth_-1;i;--i){auto& open=frames_[i-1];if(open.kind!=K::LootOpen)continue;
                    auto* s=get(open.session);uint32_t vtable{};
                    if(s&&open.epoch==epoch_&&s->owner==n.args[0]&&
                       reader_.field(f.self,0,4,vtable)&&caller(vtable,0xabc684)){
                        note(s->controller?"duplicate-bind":"bound",open.session);
                        if(s->controller)s->state=State::Cancelled;else s->controller=f.self;
                    }break;
                }
            }else if(n.kind==K::LootTransfer){
                if(caller(n.caller,0x7f3312)||caller(n.caller,0x7f33c3))f.session=find(f.self);
                note("transfer",f.session,caller(n.caller,0x7f3312)?1:caller(n.caller,0x7f33c3)?2:0);
            }else if(n.kind==K::LootUpdate||n.kind==K::LootCloseEvent||n.kind==K::LootClear){
                f.session=find(f.self);auto* s=get(f.session);if(!s)return;
                uint32_t stop{},sourceFlags{},actorFlags{};
                if(n.kind==K::LootUpdate){
                    f.reason=mismatch(*s);
                    if(!f.reason){
                        if(!reader_.field(f.self,12,1,stop)||!stop)f.reason=8;
                        else if(!reader_.field(s->source,0x70,1,sourceFlags)||(sourceFlags&1))f.reason=9;
                        else if(!reader_.field(s->actor,0x70,1,actorFlags)||(actorFlags&1))f.reason=10;
                    }
                    f.normalClose=!f.reason;
                }
                if(n.kind==K::LootClear){note("owner-clear",f.session);s->state=State::Cancelled;}
            }
            return;
        }
        if(overflow_){--overflow_;return;}if(!depth_){fail();return;}
        auto& f=frames_[depth_-1];
        if(f.kind!=n.kind||f.self!=uint32_t(uintptr_t(n.self))){fail();return;}
        if(!failed_&&f.epoch==epoch_){if(auto* s=get(f.session)){
            if(!n.completed)s->state=State::Cancelled;
            else if(n.kind==K::LootOpen){
                const unsigned why=reader_.field(s->owner,8,4,s->wrapper)?mismatch(*s):5;
                if(why)s->state=State::Cancelled;
                note(why?"open-rejected":"open-valid",f.session,why);
            }else if(n.kind==K::LootUpdate||n.kind==K::LootCloseEvent){
                uint32_t wrapper{},context{};
                if(!reader_.field(s->owner,8,4,wrapper)||!reader_.field(s->owner,0x10,4,context))s->state=State::Cancelled;
                else if(!wrapper&&!context)s->state=f.normalClose?State::Closed:State::Cancelled;
                else if(wrapper!=s->wrapper||context!=s->context)s->state=State::Cancelled;
                if(s->state!=State::Waiting)
                    note(s->state==State::Closed?"closed":n.kind==K::LootCloseEvent?"close-event":"cleanup-rejected",
                         f.session,f.reason+100u*(wrapper!=0)+200u*(context!=0));
            }
        }}
        f={};--depth_;
    }
};
#endif
}
