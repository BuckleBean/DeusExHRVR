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
    R::effects.reset();R::waiting.reset();R::pages.reset();R::pipeline.reset();R::artwork.reset();R::database.reset();
    B::draining=false;CloseHandle(complete);Check(VirtualFree(image,0,MEM_RELEASE)!=FALSE,"release private renderer fixture");
    current=nullptr;
}
}
