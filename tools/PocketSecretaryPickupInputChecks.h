#pragma once
#include "../src/PocketSecretary/NativeInputProvenance.h"
#include "../src/PocketSecretary/PickupInputAdapter.h"
#include "PocketSecretaryPickupActionChecks.h"
#include <functional>
namespace PickupInputChecks {
inline GamepadBridge::PickupInputDelivery latest;
inline GamepadBridge::PickupInputDelivery Query(){return latest;}
inline void Run(){
    auto reader=Fixture();SecretaryExperiment::NativeInputProvenance proof(reader);proof.changeWorld(1);
    constexpr uint32_t device=0x90000,otherDevice=0x91000,slot=0xa0000,source=0xb0000;
    Word(0xe514cc,0);
    Word(device+0x88,0);Word(device+0x94,0x4000,2);Word(device+6,127,1);Word(device+40,0,1);
    Word(otherDevice+6,0,1);Word(otherDevice+40,0,1);
    Word(slot+4,2);Word(slot+12,0xc0000);Word(0xc0000,device);Word(0xc0004,otherDevice);
    Word(source+2,127,1);Word(source+36,0,1);
    GamepadBridge::PickupInputDelivery delivery{1,device+0x90,0,0x4000,1,true,false};
    Check(proof.producerCompleted(device,0,true,delivery),"producer binds exact GetState buffer and converted native button");
    const auto address=[&](uint32_t serial){return slot+0x24+(serial&15)*0x70;};
    const auto write=[&](uint32_t serial,bool recognized){
        Word(address(serial)+0x68,UINT32_MAX);
        auto ticket=proof.beforeWrite(slot,serial,source,recognized);Check(bool(ticket),"read native ring write identity");
        Word(address(serial)+0x68,serial);Word(address(serial)+2,127,1);Word(address(serial)+36,0,1);
        Check(proof.afterWrite(*ticket,true),"native completed ring write recorded");
        Word(slot+0x10,address(serial));Word(slot+0x14,address(serial-1));
        Word(address(serial-1)+0x68,serial-1);Word(address(serial-1)+2,0,1);Word(address(serial-1)+36,0,1);
    };
    // Native 4AC680 polls every controller before merging slot zero. A dormant
    // controller can return without making any GetState call of its own.
    Word(otherDevice+0x88,1);
    Check(!proof.producerCompleted(otherDevice,delivery.sequence,false,delivery),"inactive second controller has no valid sample");
    write(1,true);auto press=proof.rising(slot);
    Check(press&&press->left&&press->sequence==1&&!proof.rising(slot),"inactive-controller polling preserves the local accepted rising edge");
    delivery.sequence=2;delivery.sources=2;proof.producerCompleted(device,1,true,delivery);write(2,false);
    Check(!proof.rising(slot),"unrecognized ring writer cannot claim VR hand");
    delivery.sequence=3;proof.producerCompleted(device,2,true,delivery);write(3,true);
    delivery.sequence=4;delivery.sources=1;proof.producerCompleted(device,3,true,delivery);
    auto skipped=proof.beforeWrite(slot,3,source,true);
    Check(skipped&&proof.afterWrite(*skipped,true),"native duplicate serial write observed without replacement");
    press=proof.rising(slot);Check(press&&press->sequence==3&&!press->left,"skipped ring write keeps older right-hand provenance");
    delivery.sequence=5;delivery.sources=3;
    Check(!proof.producerCompleted(device,4,true,delivery),"ambiguous hands cannot become native producer proof");
    delivery.sources=1;delivery.physicalInteract=true;
    Check(!proof.producerCompleted(device,4,true,delivery),"mixed physical interaction refused");
    delivery.physicalInteract=false;delivery.output=0xd0000;
    Check(!proof.producerCompleted(device,4,true,delivery),"connection-check or foreign output poll cannot substitute for producer output");
    delivery.output=device+0x90;proof.producerCompleted(device,4,true,delivery);
    Word(otherDevice+6,127,1);write(4,true);
    Check(!proof.rising(slot),"second attached device makes interaction ambiguous");
    Word(otherDevice+6,0,1);Word(otherDevice+40,1,1);write(5,true);
    Check(!proof.rising(slot),"alternate pickup binding withholds attribution");
    Word(otherDevice+40,0,1);write(17,true);
    press=proof.rising(slot);Check(press&&press->sequence==5,"full serial handles reused ring position");
    delivery.sequence=6;proof.producerCompleted(device,5,true,delivery);
    auto foreign=delivery;foreign.output=otherDevice+0x90;foreign.index=1;foreign.sequence=7;
    Check(!proof.producerCompleted(otherDevice,6,true,foreign),"successful nonlocal controller cannot replace local ownership");
    write(18,true);press=proof.rising(slot);Check(press&&press->sequence==6,"local ownership survives a different controller's successful poll");
    Check(!proof.producerCompleted(device,6,false,delivery),"local producer failure clears its own stale evidence");
    write(19,true);Check(!proof.rising(slot),"failed local update cannot reuse earlier valid input");
    proof.resetSlot(slot);Check(!proof.rising(slot),"slot reset invalidates retained native provenance");
    delivery.sequence=5;proof.changeWorld(2);Check(!proof.producerCompleted(device,5,true,delivery),"old polling sequence cannot masquerade as a new producer completion");
    Word(0xe514cc,1);delivery.sequence=6;
    Check(!proof.producerCompleted(device,5,true,delivery),"disabled native conversion cannot claim a fresh input sample");Word(0xe514cc,0);
    // Full native-observation path: producer -> merge/ring -> expression -> callback.
    using namespace SecretaryExperiment;
    namespace H=PickupNativeHooks;
    PickupInputAdapter adapter(reader,Query);adapter.changeWorld(1);
    PickupPipeline<8> pipeline(reader,Query);pipeline.changeWorld(1);
    auto enter=[&](H::Notice& n){adapter.notice(n,true);pipeline.notice(n,true);};
    auto leave=[&](H::Notice& n){adapter.notice(n,false);pipeline.notice(n,false);};
    constexpr uint32_t action=0xd0000,desc=0xd1000,group=0xd3000,children=0xd4000,controller=0xf0000;
    Word(0xe50980,slot);Word(action,0);Word(action+4,desc);Word(desc,0xd2000);String(0xd2000,"pickupitem");
    Word(desc+4,2);Word(desc+8,group);Word(group,1);Word(group+4,2);Word(group+8,children);
    for(unsigned i=0;i<2;++i){const uint32_t leaf=0xd5000+i*0x1000;
        Word(children+i*12,0);Word(children+i*12+4,leaf);Word(leaf,i?4:0);Word(leaf+4,i?36:1);Word(leaf+8,0);
    }
    unsigned serial=30;latest={100,device+0x90,0,0x4000,2,true,false};
    std::function<void()> onPickup;
    auto fire=[&](bool forced,bool differentBinding){
        auto end=[&](H::Notice& n){n.completed=true;n.result=1;leave(n);};
        H::Notice producer{H::Kind::Producer,reinterpret_cast<void*>(device)};producer.count=1;enter(producer);++latest.sequence;end(producer);
        // Same sequence as the game's device loop, including idle pads after
        // the active pad. Carries through the full input/action/capture pipeline.
        for(unsigned index=1;index<4;++index){
            const auto unused=otherDevice+index*0x1000;Word(unused+0x88,index);
            H::Notice idle{H::Kind::Producer,reinterpret_cast<void*>(unused)};idle.count=1;enter(idle);
            idle.completed=true;idle.result=0;leave(idle);
        }
        H::Notice update{H::Kind::SlotUpdate,reinterpret_cast<void*>(slot)};update.count=1;update.args[0]=serial;enter(update);
        Word(address(serial)+0x68,UINT32_MAX);
        H::Notice writer{H::Kind::RingWrite,update.self};writer.count=2;writer.args[0]=serial;writer.args[1]=source;writer.caller=0x4ad76b;enter(writer);
        Word(address(serial)+0x68,serial);Word(address(serial)+2,127,1);Word(address(serial)+36,0,1);end(writer);
        Word(slot+0x10,address(serial));Word(slot+0x14,address(serial-1));
        Word(address(serial-1)+0x68,serial-1);Word(address(serial-1)+2,0,1);Word(address(serial-1)+36,0,1);end(update);
        H::Notice dispatch{H::Kind::Dispatch,reinterpret_cast<void*>(action)};dispatch.count=1;enter(dispatch);
        Word(action,forced?1:0,1);Word(0xd5004,differentBinding?2:1);
        H::Notice evaluate{H::Kind::Evaluate,dispatch.self};evaluate.count=2;evaluate.args[0]=desc+4;evaluate.caller=0x4aeda8;enter(evaluate);Word(action,0,1);end(evaluate);
        H::Notice pickup{H::Kind::Pickup,reinterpret_cast<void*>(controller)};pickup.count=1;pickup.args[0]=action;pickup.caller=0x4aedd2;enter(pickup);
        if(onPickup)onPickup();
        auto admitted=adapter.claimPickup(controller);Check(!adapter.claimPickup(controller),"native pickup input claim is single-use");
        end(pickup);end(dispatch);++serial;return admitted;
    };
    auto admitted=fire(false,false);Check(admitted&&!admitted->left&&!adapter.failed(),"actual input adapter links accepted sample to registered pickup callback");
    Check(!fire(true,false),"forced action activation cannot inherit VR hand");
    Check(!fire(false,true),"modified native binding cannot borrow shipped binding assumptions");
    latest.physicalInteract=true;Check(!fire(false,false),"physical plus VR action cannot produce admitted hand");
    latest.physicalInteract=false;
    onPickup=[&](){PickupActionChecks::Run(reader,adapter,controller,false,&pipeline);};fire(false,false);
    onPickup=[&](){PickupActionChecks::Run(reader,adapter,controller,true,&pipeline);};fire(false,false);
}
}
