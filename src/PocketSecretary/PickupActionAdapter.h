#pragma once
#include "PickupInputAdapter.h"
#include "PickupCaptureAdapter.h"
namespace SecretaryExperiment {
#if defined(_M_IX86)
// Observes real insertion/promotion/start boundaries. Never changes an action,
// replays a request, or treats the native enqueue Boolean as acceptance.
template<size_t Capacity=8> class PickupActionAdapter {
    using K=PickupNativeHooks::Kind;using N=PickupNativeHooks::Notice;
    using Ticket=PickupInputAdapter::RequestPress;
    struct Node {uint32_t manager{},pointer{};uint64_t generation{};std::optional<Ticket> ticket;};
    struct Frame {
        K kind{};uint32_t self{},event{},data{},actor{},manager{},request{},oldNode{};
        uint64_t epoch{};bool claimed{};std::optional<Ticket> ticket;
    };
    SecretaryCapture reader_;PickupInputAdapter& input_;
    std::array<Node,Capacity> nodes_{};std::array<Frame,64> frames_{};
    size_t depth_{};unsigned overflow_{};uint64_t epoch_{},serial_{};bool failed_{};
    bool caller(uintptr_t actual,uint32_t preferred)const{return actual==uint64_t(reader_.image)+preferred-0x400000;}
    Frame* nearest(K kind){for(size_t i=depth_-1;i;--i)if(frames_[i-1].kind==kind)return &frames_[i-1];return nullptr;}
    Frame* event(unsigned id){for(size_t i=depth_-1;i;--i){auto& f=frames_[i-1];if(f.kind==K::EventDispatch&&f.event==id)return &f;}return nullptr;}
    Node* node(uint32_t manager,uint32_t pointer){for(auto& n:nodes_)if(n.manager==manager&&n.pointer==pointer)return &n;return nullptr;}
    bool tracked(uint32_t manager)const{for(const auto& n:nodes_)if(n.manager==manager&&n.pointer)return true;return false;}
    uint32_t endNode(uint32_t list,bool back)const{
        uint32_t sentinel{},value{};
        return reader_.field(list,0,4,sentinel)&&sentinel&&reader_.field(sentinel,back?4:0,4,value)&&value!=sentinel?value:0;
    }
    bool namePair(uint32_t a,unsigned offset,uint32_t b,unsigned other)const{
        uint32_t av{},bv{},ah{},bh{};
        return reader_.field(a,offset,4,av)&&reader_.field(b,other,4,bv)&&av==bv&&
               reader_.field(a,offset+4,4,ah)&&reader_.field(b,other+4,4,bh)&&ah==bh;
    }
    void clear(uint32_t manager){
        uint32_t actor{};reader_.field(manager,8,4,actor);
        for(auto& n:nodes_)if(n.manager==manager)n={};
        for(size_t i=0;i<depth_;++i)if(frames_[i].manager==manager||
            (actor&&frames_[i].ticket&&frames_[i].ticket->actor==actor))frames_[i].ticket.reset();
    }
    void fail(){failed_=true;nodes_={};for(auto& f:frames_)f.ticket.reset();}
    void reconcile(uint32_t manager){
        uint32_t sentinel{};if(!reader_.field(manager,0xe8,4,sentinel)){fail();return;}
        std::array<uint32_t,32> live{};size_t count{};
        if(sentinel){uint32_t p{};if(!reader_.field(sentinel,0,4,p)){fail();return;}
            while(p!=sentinel){
                if(!p||count==live.size()){fail();return;}
                for(size_t i=0;i<count;++i)if(live[i]==p){fail();return;}
                live[count++]=p;if(!reader_.field(p,0,4,p)){fail();return;}
            }
        }
        for(auto& n:nodes_)if(n.manager==manager){bool found=false;for(size_t i=0;i<count;++i)found|=live[i]==n.pointer;if(!found)n={};}
    }
public:
    PickupActionAdapter(SecretaryCapture reader,PickupInputAdapter& input):reader_(reader),input_(input){}
    void changeWorld(uint64_t epoch){epoch_=epoch;failed_=false;nodes_={};}
    bool failed()const{return failed_;}
    typename PickupCaptureAdapter<Capacity>::Admission claimWorld(uint32_t component,uint32_t actor,uint32_t target){
        if(failed_)return {};
        for(size_t i=depth_;i;--i){auto& f=frames_[i-1];
            if(f.kind!=K::EventDispatch||(f.event!=0x6e&&f.event!=0x6f))continue;
            if(f.event!=0x6e||f.epoch!=epoch_||!f.ticket||f.claimed||f.ticket->press.epoch!=epoch_||
               f.ticket->component!=component||f.ticket->actor!=actor||f.ticket->target!=target)return {};
            f.claimed=true;return {true,f.ticket->press.left};
        }return {};
    }
    void notice(const N& n,bool entering){
        if(entering){
            if(depth_==frames_.size()||overflow_){++overflow_;fail();return;}
            auto& f=frames_[depth_++];f={};f.kind=n.kind;f.self=uint32_t(uintptr_t(n.self));f.epoch=epoch_;
            if(failed_||!epoch_)return;
            if(n.kind==K::ActionRequest&&n.count==2&&n.args[1]==0&&caller(n.caller,0x7bb689)){
                f.request=n.args[0];f.ticket=input_.claimRequest(f.self);
            }else if(n.kind==K::EventDispatch&&n.count==3){
                f.event=n.args[0];f.data=n.args[1];f.actor=n.args[2];
                if(f.event==0x53&&caller(n.caller,0x7aed57)){
                    auto* request=nearest(K::ActionRequest);
                    if(request&&request->ticket&&request->ticket->controllerActor==f.actor&&namePair(request->request,0,f.data,12))f.ticket=request->ticket;
                }else if(f.event==0x6e&&caller(n.caller,0x6557be)){
                    auto* submit=nearest(K::ActionSubmit);uint32_t index{},definition{},copy{};
                    if(submit&&submit->ticket&&submit->ticket->actor==f.actor&&reader_.field(submit->request,0x24,1,index)&&index<5&&
                       uint64_t(submit->manager)+12+index*44==f.data&&reader_.field(submit->request,8,4,definition)&&definition&&
                       reader_.field(f.data,8,4,copy)&&copy==definition){f.manager=submit->manager;f.ticket=submit->ticket;}
                }
            }else if(n.kind==K::ActionSubmit&&n.count==1){
                f.manager=f.self;f.request=n.args[0];uint32_t actor{};
                if(!reader_.field(f.manager,8,4,actor))return;
                if(caller(n.caller,0x655978)){
                    if(tracked(f.manager))reconcile(f.manager);if(failed_)return;
                    const auto head=endNode(f.manager+0xe8,false);auto* saved=node(f.manager,head);
                    if(saved&&saved->ticket&&saved->ticket->actor==actor&&namePair(head,20,f.request,12))f.ticket=saved->ticket;
                }else{
                    auto* start=event(0x53);
                    if(start&&start->data==f.request&&start->ticket&&start->ticket->actor==actor)f.ticket=start->ticket;
                }
            }else if((n.kind==K::QueueFront||n.kind==K::QueueBack)&&n.count==1){
                if(f.self<0xe8){fail();return;}f.manager=f.self-0xe8;f.request=n.args[0];
                f.oldNode=endNode(f.self,n.kind==K::QueueBack);
                auto* submit=nearest(K::ActionSubmit);
                if(submit&&submit->manager==f.manager&&submit->request==f.request)f.ticket=submit->ticket;
            }else if(n.kind==K::QueuePop){
                if(f.self>=0xe8){f.manager=f.self-0xe8;auto* saved=node(f.manager,endNode(f.self,false));if(saved)*saved={};}
            }else if(n.kind==K::QueueClear){if(f.self>=0xe8)clear(f.self-0xe8);}
            else if(n.kind==K::ManagerClear)clear(f.self);
            return;
        }
        if(overflow_){--overflow_;return;}
        if(!depth_){fail();return;}
        auto& f=frames_[depth_-1];if(f.kind!=n.kind||f.self!=uint32_t(uintptr_t(n.self))){fail();return;}
        if(!failed_&&f.epoch==epoch_){
            if(!n.completed)fail();
            else if((n.kind==K::QueueFront||n.kind==K::QueueBack)&&(f.ticket||tracked(f.manager))){
                const auto inserted=endNode(f.self,n.kind==K::QueueBack);
                if(!inserted||inserted==f.oldNode||!namePair(inserted,20,f.request,12)){fail();}
                else{
                    if(auto* old=node(f.manager,inserted))*old={};
                    if(f.ticket){Node* free=nullptr;for(auto& candidate:nodes_)if(!candidate.pointer){free=&candidate;break;}
                        if(!free||serial_==UINT64_MAX)fail();else *free={f.manager,inserted,++serial_,f.ticket};
                    }
                }
            }else if(n.kind==K::Promote&&tracked(f.self))reconcile(f.self);
        }
        f={};--depth_;
    }
};
#endif
}
