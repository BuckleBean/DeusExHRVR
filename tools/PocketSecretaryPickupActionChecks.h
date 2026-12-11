#pragma once
#include "../src/PocketSecretary/PickupActionAdapter.h"
#include "../src/PocketSecretary/PickupPipeline.h"
namespace PickupActionChecks {
inline void Run(SecretaryExperiment::SecretaryCapture reader,SecretaryExperiment::PickupInputAdapter& input,uint32_t controller,bool queued,SecretaryExperiment::PickupPipeline<8>* pipeline=nullptr){
    using namespace SecretaryExperiment;namespace H=PickupNativeHooks;
    constexpr uint32_t component=0x30000,actor=0x40000,target=0x50000;
    Word(controller+0x8c,actor);Word(component,0xaa63ec);Word(component+8,actor);Word(component+0x50,target);
    Word(0x1a07b1c,0x110000);Word(0x110000,0x110100);Word(0x110104,actor);
    H::Notice lookup{H::Kind::InventoryLookup,nullptr};lookup.count=1;lookup.args[0]=actor;lookup.caller=0x7bb602;
    input.notice(lookup,true);if(pipeline)pipeline->notice(lookup,true);
    lookup.result=component;lookup.completed=true;input.notice(lookup,false);if(pipeline)pipeline->notice(lookup,false);
    PickupActionAdapter<8> actions(reader,input);actions.changeWorld(1);
    constexpr uint32_t name=0x120000,request=0x121000,manager=0x140000,definition=0x150000;
    Word(name,0x130000);Word(name+4,123);Word(request+12,0x130000);Word(request+16,123);
    Word(request+8,definition);Word(request+0x24,0,1);Word(manager+8,actor);Word(manager+20,definition);Word(manager+0xe8,0);
    auto begin=[&](H::Notice& n){actions.notice(n,true);if(pipeline)pipeline->notice(n,true);};
    auto end=[&](H::Notice& n){n.completed=true;n.result=1;actions.notice(n,false);if(pipeline)pipeline->notice(n,false);};
    H::Notice action{H::Kind::ActionRequest,reinterpret_cast<void*>(controller)};action.count=2;action.args[0]=name;action.caller=0x7bb689;
    begin(action);
    H::Notice event{H::Kind::EventDispatch,nullptr};event.count=3;event.args[0]=0x53;event.args[1]=request;event.args[2]=actor;event.caller=0x7aed57;begin(event);
    H::Notice submit{H::Kind::ActionSubmit,reinterpret_cast<void*>(manager)};submit.count=1;submit.args[0]=request;begin(submit);
    if(queued){
        H::Notice insert{H::Kind::QueueFront,reinterpret_cast<void*>(manager+0xe8)};insert.count=1;insert.args[0]=request;begin(insert);
        Word(manager+0xe8,0x170000);Word(0x170000,0x171000);Word(0x170004,0x171000);Word(0x171000,0x170000);Word(0x171004,0x170000);
        Word(0x171014,0x130000);Word(0x171018,123);end(insert);end(submit);end(event);end(action);
        // An unproven newer/coalesced request must not replace the inserted node.
        begin(action);begin(event);begin(submit);end(submit);end(event);end(action);
        submit.caller=0x655978;begin(submit);
    }
    H::Notice start{H::Kind::EventDispatch,nullptr};start.count=3;start.args[0]=0x6e;start.args[1]=manager+12;start.args[2]=actor;start.caller=0x6557be;
    begin(start);
    H::Notice nested=start;nested.caller=0;begin(nested);
    Check(!actions.claimWorld(component,actor,target).proven,"unknown nested action masks outer pickup hand");end(nested);
    Check(!actions.claimWorld(component,actor,target+4).proven,"changed world target cannot inherit original request");
    auto accepted=actions.claimWorld(component,actor,target);
    Check(accepted.proven&&!accepted.left&&!actions.failed(),queued?"queued promotion retains inserted hand despite newer coalesced request":"immediate action-start admits exact player pickup");
    Check(!actions.claimWorld(component,actor,target).proven,"action-start acquisition is claimed once");
    if(pipeline){
        Word(component+0x10,0x10000);Word(0x12814,0);Word(0x12818,0);Word(0x6000c,42);
        H::Notice world{H::Kind::WorldAcquire,reinterpret_cast<void*>(component)};begin(world);
        H::Notice add{H::Kind::InventoryAdd,world.self};add.count=7;add.args[0]=9;add.args[1]=1;add.args[2]=0x60000;add.args[5]=8;add.caller=0x6717b9;begin(add);
        H::Notice enqueue{H::Kind::Enqueue,reinterpret_cast<void*>(0x10000)};enqueue.count=1;enqueue.args[0]=0x60000;enqueue.caller=0x776d5a;begin(enqueue);
        Word(0x12818,0x21000);Word(0x21000,1);Word(0x21008,0x22000);Word(0x22000,42);
        if(queued){
            H::Notice early{H::Kind::Flush,enqueue.self};early.caller=0x81f1f6;begin(early);end(early);
            Check(!pipeline->failed(),"composed pipeline accepts early cached callback as no-op");
        }
        Word(0x12814,0x20000);
        if(queued){
            Word(0x20000,0x7768b0);Word(0x20004,0x10000);Word(0x20008,0x23000);
            Check(pipeline->claimCachedCompletion(0x10000,[](uint32_t h){return h==0x23000;}),
                "composed controller/action/capture pipeline authorizes cached completion only after loader publication");
        }
        H::Notice flush{H::Kind::Flush,enqueue.self};begin(flush);
        H::Notice journal{H::Kind::Journal,reinterpret_cast<void*>(0x70000)};journal.count=4;journal.args[0]=42;journal.args[1]=2;journal.args[2]=1;
        journal.caller=0x7766cc;journal.inventory=0x10000;begin(journal);end(journal);
        Word(0x12814,0);Word(0x12818,0);end(flush);end(enqueue);end(add);
        Check(!pipeline->take(),"composed pipeline waits for original world completion");end(world);
        auto ready=pipeline->take();Check(ready&&ready->message.id==42&&!ready->left&&ready->message.text.title=="Subject"&&!pipeline->failed(),
            queued?"composed input to queued action to actual message capture":"composed input to immediate action to actual message capture");
    }
    end(start);end(submit);if(!queued){end(event);end(action);}
    if(queued){
        H::Notice clear{H::Kind::ManagerClear,reinterpret_cast<void*>(manager)};clear.count=1;begin(clear);Word(manager+0xe8,0);end(clear);
        begin(submit);begin(start);
        Check(!actions.claimWorld(component,actor,target).proven,"queue cancellation invalidates future promotion");end(start);end(submit);
    }
}
}
