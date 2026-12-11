#pragma once
#include "../src/PocketSecretary/PickupCaptureAdapter.h"
namespace PickupAdapterChecks {
using A=SecretaryExperiment::PickupCaptureAdapter<8>;
namespace H=SecretaryExperiment::PickupNativeHooks;
inline bool proven=true,left=true;
inline bool cachedReady=true;
inline bool Ready(uint32_t handle){Check(handle==0x23000,"cached completion polls exact archive handle");return cachedReady;}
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
    auto pickup=[&](bool sync,int16_t quantity,bool worldResult,unsigned warm=0){
        H::Notice w{H::Kind::WorldAcquire,reinterpret_cast<void*>(0x30000)};adapter.notice(w,true);
        H::Notice add{H::Kind::InventoryAdd,w.self};add.count=7;add.args[0]=9;add.args[1]=1;add.args[2]=0x60000;add.args[5]=8;add.caller=0x6717b9;
        adapter.notice(add,true);
        H::Notice en{H::Kind::Enqueue,reinterpret_cast<void*>(0x10000)};en.count=1;en.args[0]=0x60000;en.caller=0x776d5a;
        adapter.notice(en,true);
        Word(0x12818,0x21000);Word(0x21000,1);Word(0x21008,0x22000);Word(0x22000,42);
        if(warm){
            H::Notice early{H::Kind::Flush,en.self};early.caller=0x81f1f6;
            adapter.notice(early,true);end(early,0);
            Check(!adapter.failed()&&!adapter.take(),"ready callback before loader publication is native no-op, not capture failure");
            Check(!adapter.claimCachedCompletion(0x10000,Ready),"unpublished loader cannot be completed");
            early.caller=0x81f102;adapter.notice(early,true);end(early,0);
            Check(!adapter.failed(),"second early notification does not retire or duplicate queue");
        }
        Word(0x12814,0x20000);
        if(warm){
            Word(0x20000,0x7768b0);Word(0x20004,0x10000);Word(0x20008,0x23000);
            if(warm==2){
                adapter.changeWorld(99);
                Check(!adapter.claimCachedCompletion(0x10000,Ready),"world cancellation discards early cached callback continuation");
                end(en,0);end(add,uint16_t(quantity));end(w,worldResult?1:0);
                Word(0x12814,0);Word(0x12818,0);return;
            }
            cachedReady=false;
            Check(!adapter.claimCachedCompletion(0x10000,Ready),"pending archive never forces native flush");cachedReady=true;
            Word(0x20004,0x10004);Check(!adapter.claimCachedCompletion(0x10000,Ready),"wrong loader owner rejected");Word(0x20004,0x10000);
            Word(0x20000,0x7768b4);Check(!adapter.claimCachedCompletion(0x10000,Ready),"foreign callback rejected");Word(0x20000,0x7768b0);
            Word(0x21000,2);Check(!adapter.claimCachedCompletion(0x10000,Ready),"changed queue count rejected");Word(0x21000,1);
            Check(!adapter.claimCachedCompletion(0x10004,Ready),"different inventory cannot claim warm completion");
            const bool claimed=adapter.claimCachedCompletion(0x10000,Ready);
            Check(claimed==proven,"cached completion requires actual admitted world acquisition");
            Check(!adapter.claimCachedCompletion(0x10000,Ready),"cached completion can be claimed only once");
            if(!claimed){end(en,0);end(add,uint16_t(quantity));end(w,worldResult?1:0);adapter.changeWorld(1);Word(0x12814,0);Word(0x12818,0);return;}
        }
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
    for(unsigned i=0;i<4;++i){
        adapter.changeWorld(i+2);left=(i%2)==0;pickup(true,1,true,true);a=adapter.take();
        Check(a&&a->left==left&&a->epoch==i+2&&a->message.id==42&&!adapter.failed(),"warm pickup after reload captures new journal insertion with its own hand");
    }
    pickup(true,0,true,true);Check(!adapter.take(),"warm completion still requires positive original quantity");
    pickup(true,1,false,true);Check(!adapter.take(),"warm completion still requires successful original world result");
    proven=false;pickup(true,1,true,true);Check(!adapter.take()&&!adapter.failed(),"scripted or unknown grant does not trigger completion repair");proven=true;
    pickup(true,1,true,2);Check(!adapter.take()&&!adapter.failed(),"cancelled warm pickup cannot publish after reload");
    H::Notice old{H::Kind::WorldAcquire,reinterpret_cast<void*>(0x30000)};adapter.notice(old,true);
    adapter.changeWorld(2);end(old,1);Check(!adapter.take()&&!adapter.failed(),"world reset during observation invalidates old completion");
    H::Notice unknown{H::Kind::Flush,reinterpret_cast<void*>(0x10000)};adapter.notice(unknown,true);end(unknown,0);
    Check(!adapter.failed()&&!adapter.take(),"untracked or empty native flush is ignored without guessing ordinals");
}
}
