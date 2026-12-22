#pragma once
#include "../src/PocketSecretary/PickupRuntime.h"
// Included after the coordinator fixture. Runs the actual runtime frame method
// against private memory, a test-owned render event, and fake loading/page APIs.
namespace PickupRuntimeChecks {
namespace R=SecretaryExperiment::PickupRuntime;
namespace B=SecretaryExperiment::BoundaryRuntime;
inline unsigned requests{},marked{};
inline bool ReadByte(uint32_t address,char& out){
    for(unsigned i=0;i<4;++i){auto at=memory.find(address-i);
        if(at!=memory.end()){out=char((at->second>>(i*8))&255);return true;}}
    return false;
}
inline GamepadBridge::PickupInputDelivery Query(){return {};}
inline bool Discover(const NativeReadData::Identity&,uint32_t){Check(false,"fixture has no discoveries");return false;}
inline bool Mark(const NativeReadData::Identity& id){
    uint32_t entry{},value{};if(!R::Current(id)||!R::data.journal(id,entry,value))return false;
    memory[entry+4]=1;++marked;return true;
}
inline void* __cdecl Load(const char* path,ReaderArtwork::Callback cb,void* user,uint32_t data,void** result,
    ReaderArtwork::Cleanup cleanup,void* cleanupUser,uint32_t a,uint32_t b){
    Check(!cb&&!user&&!data&&!result&&!cleanup&&!cleanupUser&&!a&&b==1,"runtime cold loads have no shared callbacks");
    Check(std::string(path)=="pc-w\\ebook_a.drm"||std::string(path)=="pc-w\\email_database.drm","runtime requests only reader and message archives");
    ++requests;++retains;return &asset;
}
inline void Ready(uint32_t id,bool left){
    PickupCaptureLedger<>::Ready ready;ready.epoch=R::epoch;ready.left=left;
    ready.message.id=id;ready.message.sender="Sender";ready.message.recipient="Recipient";
    ready.message.text={"Captured subject","Captured body"};R::waiting=std::move(ready);
}
inline void Run(){
    Fixture fixture(false);requests=marked=0;drewPage=false;threadId=GetCurrentThreadId();
    auto* image=static_cast<unsigned char*>(VirtualAlloc(nullptr,0xeac000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    Check(image!=nullptr,"allocate private non-executable renderer fixture");
    const auto base=uintptr_t(image),renderer=base+0x800000,graphics=base+0xa00000;
    *reinterpret_cast<uintptr_t*>(image+0xeaab48-0x400000)=renderer;
    *reinterpret_cast<uintptr_t*>(image+0x12ab940-0x400000)=graphics;
    *reinterpret_cast<uintptr_t*>(image+0xe50700-0x400000)=GetCurrentThreadId();
    *reinterpret_cast<uintptr_t*>(renderer)=base+0xa976fc-0x400000;
    *reinterpret_cast<uintptr_t*>(renderer-0x10)=base+0xa978a4-0x400000;
    *reinterpret_cast<unsigned*>(graphics+0x178)=GetCurrentThreadId();
    const auto complete=CreateEventW(nullptr,TRUE,TRUE,nullptr);
    Check(complete!=nullptr,"create private completed render event");
    *reinterpret_cast<uintptr_t*>(graphics+0x17c)=uintptr_t(complete);
    *reinterpret_cast<uintptr_t*>(renderer+0x111584)=uintptr_t(complete);
    B::image=base;B::expectedThread=GetCurrentThreadId();B::draining=true;
    Check(B::MutationWindow(),"actual boundary validates private renderer fixture");
    R::context={0x400000,Read};R::data={{0x400000,ReadByte}};
    R::pipeline.emplace(R::data.reader,Query);
    R::services={Safe,Eligible,Request,Status,End,Take,Place,Update,Remove,Visible,Style,Log,Pending,Await,Presented,R::Presented};
    R::pages.emplace(R::context,LeaseApi{Lookup,Retain,Settled,Release},
        PageApi{reinterpret_cast<PageApi::Factory>(Factory),reinterpret_cast<PageApi::Shutdown>(Shutdown),Thread,
        {reinterpret_cast<TextApi::Invoke>(Invoke),reinterpret_cast<ColorApi::Drop>(Drop)}},R::services);
    R::artworkApi={Load,Settled,Release,Thread};
    R::readApi={R::Current,Safe,R::ReadState,Discover,Mark,{}};
    memory[0x19806e8+9719*4]=0x4ff0;memory[0x4ff4]=0;
    memory[uintptr_t(&asset)+0x18]=0xa000;str(0xa000,"pc-w\\email_database.drm");
    memory[0x4038]=0xb000;memory[0xb00c]=1;memory[0xb014]=0xc000;
    memory[0xc000]=42;memory[0xc004]=2;memory[0xc008]=1;
    memory[0x19806e8+42*4]=0xd000;memory[0xd004]=0;
    memory[0xd024]=0;memory[0xd028]=0;memory[0xd02c]=0;memory[0xd030]=0;
    R::Frame(threadId,1);Check(R::epoch&&R::world.actor==99&&!requests,"cold runtime establishes world without unsolicited archive loads");
    for(unsigned i=0;i<2;++i){
        if(i){R::ChangeWorld({});R::Frame(threadId,100);Check(R::world.actor==99&&!R::database,"reload establishes new lifetime without a retained message database");}
        memory[0xc004]=2;Ready(42,true);assetSettled=false;
        R::Frame(threadId,10+i*100);Check(!R::pages->active()&&R::waiting,"pending assets leave ordinary gameplay and pickup waiting");
        assetSettled=true;R::Frame(threadId,11+i*100);
        Check(R::pages->active()&&!R::waiting,"actual runtime submits captured message when both assets settle");
        current=&R::pages->active()->coordinator;
        R::Frame(threadId,12+i*100);R::Frame(threadId,13+i*100);
        Check(deliveredTitle=="Captured subject"&&deliveredBody=="From: Sender\nTo: Recipient\n\nCaptured body","runtime supplies captured subject, sender, recipient and body");
        drewPage=true;command=PageInputCommand::Close;R::Frame(threadId,14+i*100);R::Frame(threadId,15+i*100);drewPage=false;
        Check(!R::pages->active()&&marked==i+1&&memory[0xc004]==1,"actual runtime applies read state and releases each page on close");
        Check(!R::database&&!R::effects&&retains-releases==1,"closed page releases message database and script owner but keeps reader artwork");
    }
    Check(requests==3&&retains-releases==1,"successive pages reacquire database while sharing only artwork");
    Ready(42,true);memory[0x4004]=100;R::Frame(threadId,300);
    Check(!R::waiting&&!R::pages->active()&&marked==2,"world change discards pending secretary without read effects");
    Check(R::artwork->release(true)&&!R::database&&retains==releases,"test releases final artwork reference explicitly");
    R::artwork.reset();
    // The two completed pages and the reset with no owner must stay quiet.
    Check(!FailureLog::issued,"R-2 normal pages and reset stayed silent");
    NativeContext::Identity sample{};
    auto verifyLost=[&](uintptr_t address,const char* expected){
        const auto saved=memory.at(address);memory.erase(address);
        const auto why=R::context.identityIssue(sample);
        Check(why&&!strcmp(why,expected)&&!R::context.identity(sample),"R-2 identity failure reason");
        memory[address]=saved;
    };
    verifyLost(0x1c90b00,"manager unavailable");verifyLost(0x3000,"player unavailable");
    verifyLost(0x4004,"actor unavailable");verifyLost(0x401c,"input index unavailable");
    Check(!strcmp(NativeContext::changed(R::world,{1,0,0,0}),"manager changed")&&
        !strcmp(NativeContext::changed(R::world,{0x2000,1,0,0}),"player changed")&&
        !strcmp(NativeContext::changed(R::world,{0x2000,0x4000,1,0}),"actor changed"),"R-2 first changed identity");
    command=PageInputCommand::None;memory[0x4004]=99;R::Frame(threadId,310);
    memory[0xc004]=2;Ready(42,true);R::Frame(threadId,311);
    Check(R::pages->active()!=nullptr,"R-2 captured page submitted");
    current=&R::pages->active()->coordinator;
    R::Frame(threadId,312);R::Frame(threadId,313);
    auto priorEnds=inputEnds,priorShutdowns=shutdowns;
    memory[0x401c]=1;R::Frame(threadId,314);
    Check(current->state()==SyntheticCoordinator::State::Blocked&&!R::pages->available()&&
          inputEnds==priorEnds+1&&shutdowns==priorShutdowns,"R-2 identity loss retains page and releases input");
    memory[0x401c]=0;R::Frame(threadId,315);
    for(unsigned i=0;i<100;++i)R::Frame(threadId,316+i);
    Check(!R::pages->available()&&marked==2,"R-2 a later world and idle frames cannot free or read a blocked page");
    PickupCaptureLedger<2> ledger;
    Sleep(32);ledger.changeWorld(5);
    for(unsigned i=0;i<3;++i){
        const auto token=ledger.begin(5,true,true,i==1?17:0);
        SecretaryCapture::Message msg{};msg.id=42;msg.text={"Private subject","secret body"};
        Check(token&&ledger.append({5,1,1},i,42,token)&&ledger.journal({5,1,1},i,42,1,true,std::move(msg))&&
              ledger.settle(token,1,true)&&ledger.retire(token),"R-2 later confirmed capture");
    }
    Check(ledger.saturated(),"R-2 unchanged captured queue limit");
    DiagnosticOptions::runtime=false;
    ledger.changeWorld(6);
    const auto next=ledger.begin(6,true,true);
    SecretaryCapture::Message msg{};msg.id=1;
    Check(ledger.append({6,1,1},0,1,next)&&ledger.journal({6,1,1},0,1,1,true,std::move(msg))&&
        ledger.settle(next,1,true),"R-2 off remains functional");
    R::effects.reset();R::waiting.reset();R::pages.reset();R::pipeline.reset();R::artwork.reset();R::database.reset();
    B::draining=false;CloseHandle(complete);Check(VirtualFree(image,0,MEM_RELEASE)!=FALSE,"release private renderer fixture");
    current=nullptr;
}
}
