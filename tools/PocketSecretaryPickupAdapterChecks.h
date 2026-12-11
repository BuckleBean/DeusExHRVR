#pragma once
#include "../src/PocketSecretary/PickupCaptureAdapter.h"
namespace PickupAdapterChecks {
using A=SecretaryExperiment::PickupCaptureAdapter<8>;
namespace H=SecretaryExperiment::PickupNativeHooks;
inline bool proven=true,left=true;
inline A::Admission Admit(uint32_t component,uint32_t actor,uint32_t target){
    Check(component==0x30000&&actor==0x40000&&target==0x50000,"world admission sees actual component actor and target");
    return {proven,left};
}
inline void Run(){
    auto reader=Fixture();A adapter(reader,Admit);adapter.changeWorld(1);
    Word(0x30008,0x40000);Word(0x30050,0x50000);Word(0x30010,0x10000);
    Word(0x12814,0);Word(0x12818,0);Word(0x6000c,42);
    auto end=[&](H::Notice& n,uint32_t result){n.result=result;n.completed=true;adapter.notice(n,false);};
    auto flush=[&](){
        H::Notice f{H::Kind::Flush,reinterpret_cast<void*>(0x10000)};adapter.notice(f,true);
        H::Notice j{H::Kind::Journal,reinterpret_cast<void*>(0x70000)};j.count=4;j.args[0]=42;j.args[1]=2;j.args[2]=1;
        j.caller=0x7766cc;j.inventory=0x10000;j.ordinal=0;adapter.notice(j,true);end(j,1);
        Word(0x12814,0);Word(0x12818,0);end(f,0);
    };
    auto pickup=[&](bool sync,int16_t quantity,bool worldResult){
        H::Notice w{H::Kind::WorldAcquire,reinterpret_cast<void*>(0x30000)};adapter.notice(w,true);
        H::Notice add{H::Kind::InventoryAdd,w.self};add.count=7;add.args[0]=9;add.args[1]=1;add.args[2]=0x60000;add.args[5]=8;add.caller=0x6717b9;
        adapter.notice(add,true);
        H::Notice en{H::Kind::Enqueue,reinterpret_cast<void*>(0x10000)};en.count=1;en.args[0]=0x60000;en.caller=0x776d5a;
        adapter.notice(en,true);
        Word(0x12814,0x20000);Word(0x12818,0x21000);Word(0x21000,1);Word(0x21008,0x22000);Word(0x22000,42);
        if(sync){flush();Check(!adapter.take(),"synchronous text waits for positive world completion");}
        end(en,0);end(add,uint16_t(quantity));end(w,worldResult?1:0);
        if(!sync)flush();
    };
    pickup(true,1,true);auto a=adapter.take();
    Check(a&&a->left&&a->message.id==42&&a->message.text.title=="Subject"&&!adapter.failed(),"actual observation adapter captures synchronous pickup");
    left=false;pickup(false,1,true);a=adapter.take();
    Check(a&&!a->left&&a->message.text.body=="Body\r\n\x92literal <text>"&&!adapter.failed(),"delayed flush retains original hand and exact text");
    pickup(true,0,true);Check(!adapter.take()&&!adapter.failed(),"world Boolean cannot accept zero quantity");
    pickup(true,-1,true);Check(!adapter.take()&&!adapter.failed(),"negative AX rejects capture");
    proven=false;pickup(false,1,true);Check(!adapter.take()&&!adapter.failed(),"unproven action never borrows preceding hand");
    proven=true;pickup(true,1,false);Check(!adapter.take()&&!adapter.failed(),"unsuccessful world completion never publishes");
    for(unsigned i=0;i<12;++i){pickup(true,1,true);Check(bool(adapter.take()),"successive pickups reclaim completed acquisition bookkeeping");}
    H::Notice old{H::Kind::WorldAcquire,reinterpret_cast<void*>(0x30000)};adapter.notice(old,true);
    adapter.changeWorld(2);end(old,1);Check(!adapter.take()&&!adapter.failed(),"world reset during observation invalidates old completion");
    H::Notice unknown{H::Kind::Flush,reinterpret_cast<void*>(0x10000)};adapter.notice(unknown,true);end(unknown,0);
    Check(!adapter.failed()&&!adapter.take(),"untracked or empty native flush is ignored without guessing ordinals");
}
}
