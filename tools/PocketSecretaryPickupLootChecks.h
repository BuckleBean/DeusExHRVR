#pragma once
#include "../src/PocketSecretary/PickupPipeline.h"
namespace PickupLootChecks {
using namespace SecretaryExperiment;namespace H=PickupNativeHooks;
inline bool left=true;
inline unsigned routes{},closed{},rejected{},bound{},admitted{};
inline void Trace(const char* stage,uint64_t,unsigned detail) noexcept {
    if(!strcmp(stage,"transfer")&&detail<=2)routes|=1u<<detail;
    if(!strcmp(stage,"closed"))++closed;
    if(!strcmp(stage,"bound"))++bound;
    if(!strcmp(stage,"transfer-admitted"))++admitted;
    if(!strcmp(stage,"cleanup-rejected")&&detail==8)++rejected;
}
inline bool Hand(){return left;}
inline void Run(){
    constexpr uint32_t owner=0x80000,source=0x81000,actor=0x82000,player=0x83000,controller=0x84000,wrapper=0x85000,component=0x30000;
    auto reader=Fixture();
    PickupPipeline<> p(reader,nullptr,Hand,true);p.changeWorld(1);p.lootTrace(Trace);
    auto begin=[&](H::Notice& n){p.notice(n,true);};
    auto end=[&](H::Notice& n,uint32_t result=1){n.completed=true;n.result=result;p.notice(n,false);};
    auto notice=[](H::Kind k,uint32_t self,uint32_t caller=0){H::Notice n{k,reinterpret_cast<void*>(self)};n.caller=caller;return n;};
    auto setup=[&](){
        Word(0x1a07b1c,0x110000);Word(0x110000,player);Word(player+4,actor);
        Word(owner,source);Word(owner+8,0);Word(owner+12,0,1);Word(owner+0x10,0);
        Word(source+0x70,0,1);Word(actor+0x70,0,1);
        Word(controller,0xabc684);Word(controller+0x30,owner);
        Word(component,0xaa63ec);Word(component+8,actor);Word(component+0x10,0x10000);
        Word(0x12814,0);Word(0x12818,0);Word(0x6000c,42);Word(0x1cac220,1);
    };
    auto emptyEntry=[&](){
        auto e=notice(H::Kind::Enqueue,0x10000,0x776d5a);e.count=1;e.args[0]=0;begin(e);end(e);
    };
    auto open=[&](bool bind=true,uint32_t who=0,bool emptyBeforeBind=false){
        if(!who)who=player;
        auto n=notice(H::Kind::LootOpen,owner,0x6d5bd7);n.count=1;n.args[0]=who;begin(n);
        if(emptyBeforeBind)emptyEntry();
        Word(owner+0x10,who);Word(owner+8,wrapper);
        if(bind){auto b=notice(H::Kind::LootBind,controller,0x6d5aa1);b.count=1;b.args[0]=owner;begin(b);end(b);}
        end(n);
    };
    auto flush=[&](bool added=true){
        Word(0x12814,0x20000);
        auto f=notice(H::Kind::Flush,0x10000);begin(f);
        auto j=notice(H::Kind::Journal,0x70000,0x7766cc);j.count=4;j.args[0]=42;j.args[1]=2;j.args[2]=1;j.inventory=0x10000;
        begin(j);end(j,added?1:0);Word(0x12814,0);Word(0x12818,0);end(f);
    };
    auto transfer=[&](int quantity=1,bool sync=true,bool added=true,uint32_t site=0x7f3312,bool secretary=true,bool checkProvisional=false){
        auto t=notice(H::Kind::LootTransfer,owner,site);t.count=1;begin(t);
        auto a=notice(H::Kind::InventoryAdd,component,0x6d562c);a.count=7;a.args[0]=9;a.args[1]=1;a.args[2]=0x60000;a.args[5]=1;a.args[6]=1;begin(a);
        if(secretary){
            auto e=notice(H::Kind::Enqueue,0x10000,0x776d5a);e.count=1;e.args[0]=0x60000;begin(e);
            Word(0x12818,0x21000);Word(0x21000,1);Word(0x21008,0x22000);Word(0x22000,42);
            // Cached queue callback arrived before publication: same repair applies to loot.
            auto early=notice(H::Kind::Flush,0x10000,0x81f1f6);begin(early);end(early);
            Word(0x12814,0x20000);Word(0x20000,0x7768b0);Word(0x20004,0x10000);Word(0x20008,0x23000);
            if(checkProvisional){
                Check(p.claimCachedCompletion(0x10000,[](uint32_t h){return h==0x23000;}),"loot capture permits cached completion only after loader publication");
                Check(!p.claimCachedCompletion(0x10000,[](uint32_t){return true;}),"loot cached completion claimed once only");
            }
            if(sync){flush(added);if(checkProvisional)Check(!p.take(),"loot text is provisional until inventory call succeeds");}
            end(e);
        }
        end(a,uint16_t(quantity));end(t);
    };
    auto close=[&](bool normal=true,bool release=true){
        Word(owner+12,normal?1:0,1);
        auto n=notice(H::Kind::LootUpdate,owner);begin(n);
        if(release){Word(owner+8,0);Word(owner+0x10,0);}
        end(n);
    };
    setup();open();left=false;transfer(1,true,true,0x7f3312,true,true);auto first=p.take();
    Check(first&&first->lootSession==1&&first->left&&first->message.text.title=="Subject"&&!p.failed(),"successful NPC-style transfer captures owned text and opening hand");
    Check(p.lootState(1)==LootSessionAdapter::State::Waiting,"successful transfer does not permit display while loot UI is open");
    unsigned pending{},owners{};
    Check(!p.lootUiReleased(&pending,&owners)&&pending==1,"trace identifies outstanding loot session");
    close(true,false);Check(p.lootState(1)==LootSessionAdapter::State::Waiting,"close request alone does not release loot session");
    close();Check(p.lootState(1)==LootSessionAdapter::State::Closed&&!p.lootUiReleased(),"wrapper/input release still waits for UI owner stack");
    pending=0;
    Check(!p.lootUiReleased(&pending,&owners)&&!pending&&owners>0,"trace distinguishes UI stack from outstanding sessions");
    Word(0x1cac220,0);Check(p.lootUiReleased(),"empty UI owner stack allows existing safe-frame gate");
    Check(!p.take(),"captured transfer delivered once only");
    setup();open();close();Check(!p.take(),"opening and closing an empty container publishes nothing");
    setup();open();transfer(1,false,true,0x7f33c3);close();flush();auto delayed=p.take();
    Check(delayed&&delayed->lootSession==3&&!delayed->left&&p.lootState(3)==LootSessionAdapter::State::Closed,"single-item path and late journal completion retain exact closed session");
    Check((routes&6)==6&&admitted==2&&closed==3&&bound==3,"trace distinguishes both transfer routes and confirmed cleanup");
    setup();open();transfer(0);Check(!p.take(),"zero acquired quantity never publishes looted message");
    transfer(-1);Check(!p.take(),"negative acquired quantity never publishes looted message");
    transfer(1,true,false);Check(!p.take(),"failed journal insertion never publishes looted message");
    transfer(1,true,true,0x7f3312,false);Check(!p.take(),"ordinary item transfer creates no reader");
    transfer(1,true,true,0x12345);Check(!p.take(),"unrecognized transfer caller cannot borrow active loot session");
    transfer();transfer();auto a=p.take(),b=p.take();
    Check(a&&b&&a->transaction!=b->transaction&&a->lootSession==b->lootSession&&!p.take(),"two collected messages queue separately without overwriting");
    close(false);Check(p.lootState(a->lootSession)==LootSessionAdapter::State::Cancelled,"forced cleanup cancels deferred pages");
    setup();open();transfer(1,false);p.changeWorld(2);flush();Check(!p.take(),"reload discards uncompleted message attribution");
    setup();open();transfer();a=p.take();close();Check(a&&a->epoch==2&&p.lootState(a->lootSession)==LootSessionAdapter::State::Closed,"new world can read same secretary again");
    setup();open(false);transfer();Check(!p.take(),"missing verified loot controller refuses capture");
    setup();Word(0x90004,actor+4);open(true,0x90000);transfer();Check(!p.take(),"nonplayer loot owner cannot grant an in-hand message");
    setup();open();transfer();a=p.take();auto clear=notice(H::Kind::LootClear,owner);begin(clear);end(clear);
    Check(a&&p.lootState(a->lootSession)==LootSessionAdapter::State::Cancelled,"native owner destruction cancels outstanding pages");
    setup();open();transfer();a=p.take();Word(owner+8,0);open();
    Check(a&&p.lootState(a->lootSession)==LootSessionAdapter::State::Cancelled,"same-address session reuse never revives older captured page");
    Check(rejected>0,"trace reports forced cleanup without stop request");
    p.lootTrace(nullptr);
    const auto before=admitted;
    setup();open();transfer();close();
    Check(p.take().has_value()&&admitted==before,"turning trace off preserves pickup and silences events");
    // Off switch rejects loot independently; direct-pickup suites run separately.
    LootSessionAdapter off(reader,Hand,false);off.changeWorld(1);
    Check(!off.admit(component).proven&&off.state(1)==LootSessionAdapter::State::Cancelled,"loot off switch cannot admit transfers");
    Check(!p.failed(),"loot refusal and lifecycle cases leave shared pickup pipeline usable");
    for(auto site:{0x7f3312u,0x7f33c3u}){
        setup();open(true,0,true);emptyEntry();
        Check(!p.failed()&&!p.take(),"null data before and after loot binding leaves capture active");
        transfer(125,false,true,site,false);emptyEntry();
        transfer(1,false,true,site);emptyEntry();
        transfer(1,false,true,site,false);
        Check(!p.failed()&&!p.take(),"empty entries cannot complete a pending journal message");
        flush();close();auto page=p.take();
        Check(page&&p.lootState(page->lootSession)==LootSessionAdapter::State::Closed&&!p.take()&&!p.failed(),
              "mixed loot with null entries delivers exactly one page on either route");
    }
    auto bad=notice(H::Kind::Enqueue,0x10000,0x776d5a);bad.count=1;bad.args[0]=0xfffffffcu;
    begin(bad);end(bad);Check(p.failed(),"unreadable non-null data still disables capture");
    p.changeWorld(3);bad.count=0;bad.args[0]=0;begin(bad);end(bad);
    Check(p.failed(),"missing enqueue argument is not a null entry");
}
}
