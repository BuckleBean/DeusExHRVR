#include "../src/PocketSecretary/SecretaryCapture.h"
#include "../src/PocketSecretary/PickupCaptureLedger.h"
#include "../src/PocketSecretary/NativePageSessions.h"
#include "../src/PocketSecretary/ReaderArtwork.h"
#include "../src/PocketSecretary/EmailDatabaseLease.h"
#include "../src/PocketSecretary/NativeSecretaryQueue.h"
#include "DiagnosticOptions.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <cstdio>
#include <cstdlib>
using namespace SecretaryExperiment;
unsigned checks{};
void Check(bool ok,const char* why){++checks;if(!ok){printf("FAIL %s\n",why);exit(1);}}
#include "PocketSecretaryPickupHookChecks.h"
std::map<uint32_t,unsigned char> memory;
bool Read(uint32_t a,char& out){auto it=memory.find(a);if(it==memory.end())return false;out=char(it->second);return true;}
void Word(uint32_t a,uint32_t v,unsigned n=4){for(unsigned i=0;i<n;++i)memory[a+i]=static_cast<unsigned char>(v>>(8*i));}
void String(uint32_t a,const std::string& s){for(unsigned i=0;i<=s.size();++i)memory[a+i]=i<s.size()?static_cast<unsigned char>(s[i]):0;}
SecretaryCapture Fixture(uint32_t base=0x400000){
    memory.clear();const auto offset=base-0x400000;
    Word(offset+0x19806e8+42*4,0x1000);Word(0x1004,0,1);
    for(unsigned i=0;i<4;++i)Word(0x1010+i*2,i,2);
    Word(offset+0xb243fc,0x2000);Word(offset+0xb243f8,0x3000);Word(0x3004,4);
    for(unsigned i=0;i<4;++i)Word(0x2000+i*4,0x4000+i*0x100);
    String(0x4000,"Sender");String(0x4100,"Recipient");String(0x4200,"Subject");String(0x4300,"Body\r\n\x92literal <text>");
    return {base,Read};
}
SecretaryCapture::Message Message(uint32_t id){SecretaryCapture::Message m;m.id=id;m.text={"title","body"};return m;}
using Pool=NativePageSessions<3>;
Pool* pool{};unsigned refs{},shutdowns{};int asset{},movie{},resource{},fakePageManager{},descriptor{};
unsigned Thread(){return 7;}
void* __cdecl Lookup(uint32_t){return &asset;}
void __cdecl Retain(void**){++refs;}
bool loadSettled=true,nullLoad{},emailLoad{};unsigned loads{};
bool __cdecl Settled(void* p){Check(p!=nullptr,"never poll null native load handle");return loadSettled;}
int __cdecl Release(void**){--refs;return 0;}
bool ReadCleanup(uintptr_t a,uint32_t& out){out=0;return a==uintptr_t(&movie)+0x10||a==uintptr_t(&movie)+0x4c;}
void* __fastcall Factory(void*,void*,void*,uint32_t,unsigned,PageCallback callback,void* token,void*){
    using namespace PocketSecretaryNativeHooks;
    Notice n{Kind::Constructor,&movie};n.count=7;n.args[3]=uintptr_t(&resource);n.args[4]=uintptr_t(callback);n.args[5]=uintptr_t(token);
    pool->active()->events.observe(n,true,7,ReadCleanup);
    Check(pool->active()->events.omit(&movie,7),"only new page owns constructor interception");
    Check(callback(&movie,"IReader_onASAPIReady",nullptr,0,token)==0,"new callback token accepted");
    n.completed=true;pool->active()->events.observe(n,false,7,ReadCleanup);return &movie;
}
void __fastcall Shutdown(void*,void*,unsigned){
    using namespace PocketSecretaryNativeHooks;++shutdowns;
    Notice n{Kind::Unregister,&resource};n.count=1;n.args[0]=uintptr_t(&movie);
    pool->active()->events.observe(n,true,7,ReadCleanup);n.completed=true;pool->active()->events.observe(n,false,7,ReadCleanup);
    Notice d{Kind::ResourceDestroy,&resource};d.completed=true;pool->active()->events.observe(d,false,7,ReadCleanup);
}
bool __fastcall Invoke(void*,void*,const char*,MovieValue*,const MovieValue*,unsigned){return true;}
void __fastcall Drop(void*,void*,MovieValue*,void*){}
bool NativeRead(uintptr_t a,uint32_t& out){if(a>UINT32_MAX)return false;return SecretaryCapture{0x400000,Read}.word(uint32_t(a),4,out);}
void* __cdecl Load(const char* path,ReaderArtwork::Callback cb,void* user,uint32_t data,void** result,ReaderArtwork::Cleanup cleanup,void* cleanupUser,uint32_t flag0,uint32_t flag1){
    ++loads;Check(std::string(path)==(emailLoad?"pc-w\\email_database.drm":"pc-w\\ebook_a.drm")&&!cb&&!user&&!data&&!result&&!cleanup&&!cleanupUser&&!flag0&&flag1==1,"native nine-argument load ABI with no shared callbacks");
    if(nullLoad)return nullptr;++refs;return &asset;
}
void ArtworkMemory(){
    memory.clear();String(0xe5b530,"pc-w\\");Word(0xe5b535,0);
    Word(0x19806e8+9719*4,0x5000);Word(0x5004,0);Word(0x5010,0x8000);Word(0x5010+0x18,0);Word(0x5010+0x94,9729);
    const std::string name="scaleform\\inworld\\readables\\ireader\\ireader";String(0x8000,name);Word(0x8000+uint32_t(name.size()),0);
}
// Fixture helpers above supply private native-layout memory to this suite.
#include "PocketSecretaryPickupAdapterChecks.h"
#include "PocketSecretaryPickupInputChecks.h"
#include "PocketSecretaryPickupReadChecks.h"
#include "PocketSecretaryPickupLootChecks.h"
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    const auto logFile=std::filesystem::absolute(argv[1])/L"pickup-failures.log";
    {std::ofstream clear(logFile);}
    DiagnosticOptions::failures=false;
    FailureLog::prepare(logFile.c_str());
    PickupPipeline<> quiet({},nullptr);
    quiet.disable("pickup observer exception");quiet.changeWorld(1);
    Check(!FailureLog::worker.load()&&!FailureLog::issued,"R-1 off does not start worker");
    DiagnosticOptions::failures=true;DiagnosticOptions::runtime=true;
    FailureLog::prepare(logFile.c_str());
    Check(FailureLog::worker.load()!=nullptr,"R-1 worker");
    PickupPipeline<> faults({},nullptr);
    faults.changeWorld(1);
    Check(!FailureLog::issued,"R-1 normal world change silent");
    faults.disableLoad(true,false,true,100,0);
    faults.disable("duplicate reason");Sleep(32);faults.changeWorld(2);
    Check(faults.failed(),"world reset retained the disabled pickup pipeline");
    PickupPipeline<> db({},nullptr),slow({},nullptr),bad({},nullptr),other({},nullptr),caught({},nullptr);
    db.disableLoad(false,true,false,100,0);
    slow.disableLoad(false,true,true,16001,1000);
    bad.disableLoad(true,true,true,100,0);
    other.disable("off-thread inventory cancellation or destruction");
    caught.disable("real-page runtime exception");
    quiet.changeWorld(4);
    DiagnosticOptions::runtime=false;
    faults.changeWorld(3);
    WaitForThreadpoolWorkCallbacks(FailureLog::worker.load(),FALSE);
    std::ifstream stream(logFile);
    std::string rows((std::istreambuf_iterator<char>(stream)),{});
    Check(rows.find("pickup disabled until restart reason=artwork request failed")!=std::string::npos&&
        rows.find("still disabled after world reset reason=artwork request failed item=2 count=1")!=std::string::npos&&
        rows.find("duplicate")==std::string::npos&&FailureLog::events[1].elapsed>0,"R-1 first reason and elapsed time");
    for(auto reason:{"database request failed","asset timeout over 15000ms","invalid artwork descriptor",
                     "off-thread inventory cancellation or destruction","real-page runtime exception"})
        Check(rows.find(reason)!=std::string::npos,"R-1 reason missing");
    Check(rows.find("still disabled after world reset reason=pickup observer exception item=4 count=1")!=std::string::npos&&
        FailureLog::events[7].elapsed>0,"R-1 missing reason when logging enabled after shutdown");
    Check(FailureLog::written==8&&FailureLog::issued==8,"R-1 silent after live switch off");
    puts("PASS R-1 late enable records first reason and elapsed time at the next reset");
    puts("PASS R-1 first reason, artwork, database, timeout, descriptor, off-thread, exception, elapsed after reset, normal and off silent");
    PickupLootChecks::Run();
    PickupReadChecks::Run();
    PickupInputChecks::Run();
    PickupAdapterChecks::Run();
    PickupHookChecks::Run();
    auto capture=Fixture();SecretaryCapture::Message m;
    Check(capture.capture(42,m)&&m.id==42&&m.text.title=="Subject"&&m.text.body=="Body\r\n\x92literal <text>","email offsets and raw localization bytes");
    memory.clear();Check(m.sender=="Sender"&&m.recipient=="Recipient"&&m.text.title=="Subject","snapshot survives unloaded records and strings");
    capture=Fixture(0x750000);Check(capture.capture(42,m),"rebased native tables");
    Word(0x1004,1,1);Check(!capture.capture(42,m)&&m.text.title=="Subject","unavailable record refuses atomically");
    capture=Fixture();Word(0x1014,0xffff,2);Check(!capture.capture(42,m),"missing subject is not fallback text");
    capture=Fixture();Word(0x1010,0xffff,2);Check(capture.capture(42,m)&&m.sender.empty(),"optional absent sender");
    capture=Fixture();Word(0x1016,4,2);Check(!capture.capture(42,m),"out of range localization");
    capture=Fixture();memory.erase(0x4300+2);Check(!capture.capture(42,m),"unreadable string refuses instead of truncating");
    capture=Fixture();Word(0x200c,0xfffffffdu);String(0xfffffffdu,"abc");Check(!capture.capture(42,m),"address overflow cannot wrap a string");
    capture=Fixture();Word(0x200c,0x100000);String(0x100000,std::string(65536,'x'));Check(!capture.capture(42,m),"unterminated within cap refused");
    Check(!capture.capture(0x18000,m),"record table bound");
    capture=Fixture();NativeSecretaryQueue queue{capture};NativeSecretaryQueue::Snapshot snapshot;
    Word(0x10000+0x2814,0x20000);Word(0x10000+0x2818,0x21000);
    Word(0x21000,3);Word(0x21008,0x22000);
    Word(0x22000,99);Word(0x22004,42);Word(0x22008,42);
    Check(queue.snapshot(0x10000,snapshot)&&snapshot.count==3,"native loader and queue layout");
    Check(!queue.capture(snapshot,0,42,2,1,m),"skipped unresolved record cannot shift journal ordinal");
    Check(queue.capture(snapshot,1,42,2,1,m)&&m.text.title=="Subject","native ordinal resolves after skipped record");
    Check(queue.capture(snapshot,2,42,2,1,m),"duplicate IDs retain distinct native ordinals");
    Check(!queue.capture(snapshot,1,42,1,1,m)&&!queue.capture(snapshot,1,42,2,0,m),"unexpected journal state or support refused");
    Word(0x21000,4);uint32_t queueId{};
    Check(!queue.id(snapshot,1,queueId),"queue mutation invalidates snapshot");
    Word(0x21000,3);Word(0x21008,0xfffffff8u);
    Check(!queue.snapshot(0x10000,snapshot),"native queue extent overflow refused");
    Word(0x21000,0);Word(0x21008,0);
    Check(queue.snapshot(0x10000,snapshot)&&!queue.id(snapshot,0,queueId),"empty queue never reads absent data");
    Word(0x10000+0x2814,0);
    Check(!queue.snapshot(0x10000,snapshot),"absent loader cannot provide live record lifetime");
    using L=PickupCaptureLedger<8>;L ledger;ledger.changeWorld(1);L::Queue q{1,10,20};
    auto a=ledger.begin(1,true,true),b=ledger.begin(1,false,true);
    Check(a&&b&&a!=b&&!ledger.begin(1,false,false),"immutable acquisition tokens require admitted interaction");
    Check(ledger.append(q,0,42,a)&&ledger.append(q,1,77,0)&&ledger.append(q,2,43,b),"all shared-loader ordinals observed including unproven grant");
    Check(ledger.journal(q,0,42,1,true,Message(42))&&!ledger.take(),"synchronous journal outcome waits for world commit");
    Check(!ledger.retire(a),"cannot retire transaction before commit");
    Check(ledger.settle(a,1,true),"positive acquired quantity publishes captured message");
    auto first=ledger.take();Check(first&&first->left&&first->message.id==42,"correct left hand and message");
    Check(!ledger.journal(q,1,77,1,true,Message(77)),"scripted grant does not inherit prior hand");
    Check(ledger.settle(b,1,true)&&ledger.journal(q,2,43,1,true,Message(43)),"asynchronous result matches its own acquisition");
    auto second=ledger.take();Check(second&&!second->left&&second->message.id==43,"right-hand association survives shared loader");
    Check(ledger.retire(a)&&ledger.retire(b),"completed transactions reclaim bookkeeping");
    a=ledger.begin(1,true,true);Check(ledger.append(q,3,44,a)&&ledger.journal(q,3,44,1,true,Message(44)),"provisional capture before failed acquisition");
    Check(!ledger.settle(a,0,true)&&!ledger.take(),"overall success flag cannot replace positive acquired quantity");
    ledger.changeWorld(2);Check(!ledger.settle(a,1,true)&&!ledger.journal(q,0,42,1,true,Message(42)),"old world cannot publish into new save");
    q={2,10,21};a=ledger.begin(2,true,true);ledger.append(q,0,42,a);
    Check(!ledger.journal(q,0,43,1,true,Message(43))&&ledger.saturated()&&!ledger.take(),"mismatched id disables auto-display without shifting later messages");
    ledger.changeWorld(3);q={3,10,22};
    for(unsigned i=0;i<3;++i){a=ledger.begin(3,false,true);ledger.append(q,i,50+i,a);ledger.settle(a,1,true);ledger.journal(q,i,50+i,1,true,Message(50+i));ledger.retire(a);}
    Check(ledger.take()->message.id==50,"oldest ready first");
    a=ledger.begin(3,false,true);ledger.append(q,3,53,a);ledger.settle(a,1,true);ledger.journal(q,3,53,1,true,Message(53));
    Check(ledger.take()->message.id==51&&ledger.take()->message.id==52&&ledger.take()->message.id==53,"slot reuse cannot reorder messages");
    Pool sessions;pool=&sessions;LeaseApi lease{Lookup,Retain,Settled,Release};
    PageApi api{reinterpret_cast<PageApi::Factory>(Factory),reinterpret_cast<PageApi::Shutdown>(Shutdown),Thread,{reinterpret_cast<TextApi::Invoke>(Invoke),reinterpret_cast<ColorApi::Drop>(Drop)}};
    NativePageOwner* old{};
    for(unsigned i=0;i<3;++i){auto* s=sessions.reserve(1,7,lease,api);Check(s&&s->generation==i+1,"new stable session generation");
        Check(!sessions.reserve(1,7,lease,api),"cannot overlap page sessions");
        Check(s->lease.acquire(123,7,true)&&s->owner.begin({&fakePageManager,&descriptor,99,1,nullptr,true},{"title","body"},true,true,true,7),"new page uses actual owner and lease");
        s->owner.tick(true,true);
        if(old)Check(NativePageOwner::Callback(&movie,"IReader_StopInteracting",nullptr,0,old)==-1&&!s->owner.cancelling(),"late callback to retired token cannot close reused wrapper");
        Check(!sessions.finish(1,s->generation,7,true,true),"live page cannot retire slot");
        s->owner.cancel();s->owner.tick(false,true);
        Check(!sessions.finish(1,s->generation,7,true,true)&&s->owner.releaseLease(true),"separate resource lease must retire first");
        Check(!sessions.finish(1,s->generation,7,false,true)&&!sessions.finish(1,s->generation+1,7,true,true),"input release and exact generation required");
        Check(sessions.finish(1,s->generation,7,true,true)&&refs==0,"cleanup permits next distinct session");old=&s->owner;
    }
    Check(!sessions.reserve(1,7,lease,api)&&shutdowns==3,"bounded token storage refuses safely instead of recycling callbacks");
    ArtworkMemory();loadSettled=false;
    ReaderArtwork art({0x400000,NativeRead},{Load,Settled,Release,Thread},7);
    Check(!art.begin(false,true)&&!art.begin(true,false)&&loads==0,"cold request requires opt-in and safe boundary");
    Check(art.begin(true,true)&&refs==1&&!art.poll(true)&&!art.release(true),"pending request retained without cancellation guess");
    loadSettled=true;Check(art.poll(true)&&art.descriptor()==0x5010,"loaded descriptor validated independently of settled predicate");
    CachedAssetLease pageLease(lease);Check(art.handoff(pageLease,true)&&refs==2,"distinct page reference acquired before load release");
    Check(art.release(true)&&refs==1&&!art.release(true)&&pageLease.release(7,true)&&refs==0,"two owners release exactly their own references");
    ArtworkMemory();Word(0x5010+0x94,14162);
    ReaderArtwork wrong({0x400000,NativeRead},{Load,Settled,Release,Thread},7);
    Check(wrong.begin(true,true)&&!wrong.poll(true)&&wrong.state()==ReaderArtwork::State::Failed&&wrong.release(true)&&refs==0,"settled wrong artwork refused and released");
    ArtworkMemory();nullLoad=true;
    ReaderArtwork absent({0x400000,NativeRead},{Load,Settled,Release,Thread},7);
    Check(!absent.begin(true,true)&&!absent.poll(true)&&!absent.owns(),"null request cannot become ready");
    ArtworkMemory();nullLoad=false;emailLoad=true;loadSettled=false;
    Word(uint32_t(uintptr_t(&asset))+0x18,0x170000);String(0x170000,"pc-w\\email_database.drm");Word(0x170017,0);
    EmailDatabaseLease database({0x400000,NativeRead},{Load,Settled,Release,Thread},7);
    Check(!database.begin(false,true)&&!database.begin(true,false),"email database cold load requires opt-in and safe thread");
    Check(database.begin(true,true)&&!database.begin(true,true)&&refs==1&&!database.poll(true)&&!database.release(true,true),"pending database owns one reference without retry or unsafe release");
    loadSettled=true;
    Check(database.poll(true)&&database.ready()&&!database.release(true,false)&&refs==1,"retained script definitions cannot be released while a temporary owns them");
    Check(database.release(true,true)&&refs==0&&!database.ready()&&!database.release(true,true),"database releases once after all script owners retire");
    printf("PASS %u pickup capture and repeat-session checks; fake native engine only\n",checks);
}
