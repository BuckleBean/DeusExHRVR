// Actual coordinator, fake native engine and private memory. No game calls.
#include "../src/PocketSecretary/SyntheticCoordinator.h"
#include "../src/PocketSecretary/CapturedPages.h"
#include "../src/PocketSecretary/PickupRuntime.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <cstdio>
#include <cstdlib>
using namespace SecretaryExperiment;
using namespace PocketSecretaryNativeHooks;
using namespace GamepadBridge;
unsigned checks{},retains{},releases{},factories{},invokes{},shutdowns{},placed{},removed{},updates{},shown{},hidden{},styles{},inputEnds{};
bool safe=true,eligible=true,readyCallback=true,nullFactory{},failText{},failPlace{},contextReadable=true,assetSettled=true;
unsigned waits{};bool completeWait{},changeDuringWait{};
unsigned readEffects{};bool drewPage{},changeDuringRead{};
unsigned threadId=7;
PageInputStatus status=PageInputStatus::Owned;
PageInputCommand command=PageInputCommand::None;
std::map<uintptr_t,uint32_t> memory;
int movie{},resource{},asset{};
SyntheticCoordinator* current{};
std::string deliveredTitle,deliveredBody;
PageCallback lastCallback{};void* lastCallbackToken{};
void Check(bool good,const char* label){++checks;if(!good){std::printf("FAIL %s\n",label);std::exit(1);}}
void str(uintptr_t address,const char* value){for(unsigned i=0;;++i){memory[address+i]=static_cast<unsigned char>(value[i]);if(!value[i])break;}}
bool Read(uintptr_t address,uint32_t& value){if(!contextReadable)return false;auto i=memory.find(address);if(i==memory.end())return false;value=i->second;return true;}
unsigned Thread(){return threadId;}
void* __cdecl Lookup(uint32_t hash){Check(hash==0xcdde518e,"archive hash");return &asset;}
void __cdecl Retain(void** p){Check(*p==&asset&&safe,"retain only cached asset at safe boundary");++retains;}
bool __cdecl Settled(void* p){return p==&asset&&assetSettled;}
int __cdecl Release(void** p){Check(*p==&asset&&safe,"release at safe boundary");++releases;return 0;}
void __fastcall Drop(void*,void*,MovieValue*,void*){}
void* __fastcall Factory(void* manager,void*,void* descriptor,uint32_t actor,unsigned flag,PageCallback callback,void* token,void* context){
    lastCallback=callback;lastCallbackToken=token;
    ++factories;Check(safe&&manager==reinterpret_cast<void*>(0x2000)&&descriptor==reinterpret_cast<void*>(0x5000)&&actor==99&&flag==1&&!context,"validated independent factory arguments");
    if(nullFactory)return nullptr;
    Notice n{Kind::Constructor,&movie};n.count=7;n.args[3]=reinterpret_cast<uintptr_t>(&resource);
    n.args[4]=reinterpret_cast<uintptr_t>(callback);n.args[5]=reinterpret_cast<uintptr_t>(token);
    current->notice(n,true,threadId);
    Check(current->omit(&movie,threadId)&&!current->omit(&asset,threadId),"only owned movie suppresses interaction controller");
    if(readyCallback)Check(callback(&movie,"IReader_onASAPIReady",nullptr,0,token)==0,"ready-before-factory-return accepted");
    n.completed=true;current->notice(n,false,threadId);return &movie;
}
bool __fastcall Invoke(void* self,void*,const char* path,MovieValue*,const MovieValue* args,unsigned count){
    ++invokes;Check(self==&movie&&safe,"invoke only owned page at safe boundary");
    if(std::strstr(path,"SetReadableData")){Check(count==2&&args[0].type==4&&args[1].type==4,"two borrowed text arguments");
        const char* title{};const char* body{};std::memcpy(&title,&args[0].number,sizeof(title));std::memcpy(&body,&args[1].number,sizeof(body));
        deliveredTitle=title;deliveredBody=body;return !failText;}
    Check(count==1&&args[0].type==3,"one numeric page command");return true;
}
void __fastcall Shutdown(void* self,void*,unsigned flag){
    ++shutdowns;Check(safe&&self==&movie&&flag==1,"deferred shutdown of owned movie");
    Notice n{Kind::Unregister,&resource};n.count=1;n.args[0]=reinterpret_cast<uintptr_t>(&movie);
    current->notice(n,true,threadId);n.completed=true;current->notice(n,false,threadId);
    Notice r{Kind::ResourceDestroy,&resource};current->notice(r,true,threadId);r.completed=true;current->notice(r,false,threadId);
}
bool Safe(){return safe;}bool Eligible(bool){return eligible;}
uint64_t Request(){return 44;}PageInputStatus Status(uint64_t n){Check(n==44,"matching input token");return status;}
bool End(uint64_t n){Check(n==44,"matching input release");++inputEnds;return true;}
PageInputCommand Take(uint64_t n){Check(n==44,"matching command token");auto result=command;command=PageInputCommand::None;return result;}
uint64_t Place(void*,void* m,bool left,uint64_t){Check(safe&&m==&movie&&left,"placement captures chosen hand");++placed;return failPlace?0:900;}
bool Update(void*,void* m,uint64_t generation){Check(safe&&m==&movie&&generation==900,"placement generation");++updates;return true;}
void Remove(void*,void*,uint64_t generation,bool){Check(safe&&generation==900,"placement retires at boundary");++removed;}
bool Visible(void* m,bool show){Check(safe&&m==&movie,"visibility only on owned page");if(show)++shown;else ++hidden;return true;}
void Style(void* m,uint64_t generation){Check(safe&&m==&movie&&generation==900,"style only owned page");++styles;}
void Log(const char*){}
bool Pending(uint64_t n){Check(n==44,"pending query preserves matching ownership");return command!=PageInputCommand::None;}
bool Await(){++waits;if(changeDuringWait)memory[0x4004]=100;safe=completeWait;return safe;}
bool Presented(void*,void* m,uint64_t generation){Check(m==&movie&&generation==900,"presentation evidence belongs to this page");return drewPage;}
void OnPresented(){++readEffects;if(changeDuringRead)memory[0x4004]=100;}

struct Fixture {
    SyntheticCoordinator coordinator{NativeContext{0x400000,Read},{Lookup,Retain,Settled,Release},
        {reinterpret_cast<PageApi::Factory>(Factory),reinterpret_cast<PageApi::Shutdown>(Shutdown),Thread,
        {reinterpret_cast<TextApi::Invoke>(Invoke),reinterpret_cast<ColorApi::Drop>(Drop)}},
        {Safe,Eligible,Request,Status,End,Take,Place,Update,Remove,Visible,Style,Log,Pending,Await,Presented,OnPresented}};
    Fixture(bool arm=true){
        deliveredTitle.clear();deliveredBody.clear();
        waits=0;completeWait=changeDuringWait=false;
        readEffects=0;drewPage=changeDuringRead=false;
        retains=releases=factories=invokes=shutdowns=placed=removed=updates=shown=hidden=styles=inputEnds=0;
        safe=eligible=readyCallback=contextReadable=assetSettled=true;nullFactory=failText=failPlace=false;threadId=7;status=PageInputStatus::Owned;command=PageInputCommand::None;
        memory.clear();memory[0x1c90b00]=0x2000;memory[0x1a07b1c]=0x3000;memory[0x3008]=0;memory[0x3000]=0x4000;memory[0x4004]=99;memory[0x401c]=0;
        memory[0x6004]=0x7000;memory[0x6008]=0x5000;memory[0x6038]=0;memory[0x7018]=0x5000;memory[0x7020]=0x7100;
        memory[0x5000]=0x8000;memory[0x5094]=9729;memory[0x5018]=0;str(0x8000,"scaleform\\inworld\\readables\\ireader\\ireader");str(0xe5b530,"pc-w\\");
        memory[reinterpret_cast<uintptr_t>(&movie)+0x10]=0;memory[reinterpret_cast<uintptr_t>(&movie)+0x4c]=0;
        current=&coordinator;if(arm)coordinator.arm(0x6000,1,true,7);
    }
    void frame(uint64_t now,bool closed=false,bool gone=false){coordinator.frame(threadId,now,closed,gone,true);}
    void open(){frame(100);frame(200,true,true);frame(300,true,true);Check(coordinator.state()==SyntheticCoordinator::State::Reading,"synthetic reader opened");}
};
#include "PocketSecretaryPickupRuntimeChecks.h"
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    const auto logFile=std::filesystem::absolute(argv[1])/L"blocked-page.log";
    {std::ofstream clear(logFile);}
    DiagnosticOptions::runtime=true;
    FailureLog::prepare(logFile.c_str());
    Check(FailureLog::worker.load()!=nullptr,"R-2 worker prepared");
    PickupRuntimeChecks::Run();
    WaitForThreadpoolWorkCallbacks(FailureLog::worker.load(),FALSE);
    std::ifstream stream(logFile);
    std::string rows((std::istreambuf_iterator<char>(stream)),{});
    Check(rows.find("page Blocked until restart reason=input index changed")!=std::string::npos,
          "R-2 first blocked identity reason missing");
    Check(FailureLog::written==4&&FailureLog::events[1].elapsed>0&&
        rows.find("Blocked world pickup item=3 count=1")!=std::string::npos&&
        rows.find("Blocked loot pickup item=3 count=2")!=std::string::npos&&
        rows.find("Blocked and ready queue full item=3 count=3")!=std::string::npos&&
        rows.find("Private")==std::string::npos&&rows.find("secret body")==std::string::npos,
        "R-2 record each confirmed refusal once and count without text");
    puts("PASS R-2 first Blocked cause, 100 frames quiet, world/loot/full counts 1/2/3, no text, off silent, ownership retained");
    stream.close();
    // Simulate more confirmed pickups over many resets. No repeated frame
    // events should consume the shared log or hide a later feature failure.
    DiagnosticOptions::runtime=true;
    for(unsigned i=4;i<=1024;++i)BlockedPageLog::ready(false,false);
    WaitForThreadpoolWorkCallbacks(FailureLog::worker.load(),FALSE);
    Check(BlockedPageLog::refused==1024&&FailureLog::written==69&&
        FailureLog::events[68].count==1024,"R-2 long blocked session consumed the shared log");
    DiagnosticOptions::runtime=false;
    puts("PASS R-2 1024 refusals counted in 68 records plus first reason");
    {Fixture f(false);
     Check(f.coordinator.beginCaptured(0x5000,{"Secretary","Body"},true,7,1),"read-effects presentation test starts captured page");
     f.frame(100);f.frame(200);f.frame(201);
     Check(shown==1&&!readEffects,"visible property alone does not mark a message read");
     drewPage=true;f.frame(202);f.frame(203);
     Check(readEffects==1,"confirmed drawing runs read effects once before later commands");
     command=PageInputCommand::Close;f.frame(204);f.frame(205);
     Check(readEffects==1&&f.coordinator.disposed(),"close cannot repeat native read effects");}
    {Fixture f(false);
     Check(f.coordinator.beginCaptured(0x5000,{"Secretary","Body"},true,7,1),"transition read-effects test starts captured page");
     f.frame(100);f.frame(200);drewPage=changeDuringRead=true;command=PageInputCommand::Next;
     const auto before=invokes;f.frame(201);
     Check(readEffects==1&&invokes==before&&!shutdowns&&inputEnds==1&&f.coordinator.state()==SyntheticCoordinator::State::Blocked,
        "world-changing read script prevents subsequent stale movie calls");}
    {Fixture f(false);
     CapturedPages<2> pages({0x400000,Read},{Lookup,Retain,Settled,Release},
        {reinterpret_cast<PageApi::Factory>(Factory),reinterpret_cast<PageApi::Shutdown>(Shutdown),Thread,
        {reinterpret_cast<TextApi::Invoke>(Invoke),reinterpret_cast<ColorApi::Drop>(Drop)}},
        {Safe,Eligible,Request,Status,End,Take,Place,Update,Remove,Visible,Style,Log,Pending,Await});
     void* retiredToken{};
     for(unsigned i=0;i<2;++i){
        Check(pages.submitLoaded(0x5000,{"Secretary "+std::to_string(i),"Body "+std::to_string(i)},true,7),"successive captured session accepted");
        current=&pages.active()->coordinator;
        Check(!pages.submitLoaded(0x5000,{"overlap","body"},true,7),"second page waits for preceding teardown");
        pages.frame(7,100);pages.frame(7,200);
        Check(deliveredTitle=="Secretary "+std::to_string(i)&&deliveredBody=="Body "+std::to_string(i),"successive session uses its own text");
        if(retiredToken)Check(lastCallback(&movie,"IReader_StopInteracting",nullptr,0,retiredToken)==-1,"old callback cannot close later captured page");
        retiredToken=lastCallbackToken;command=PageInputCommand::Close;pages.frame(7,201);pages.frame(7,202);
        Check(!pages.active()&&retains==releases,"successive page releases controls and archive before advancing");
     }
     Check(shown==2&&styles==2&&shutdowns==2&&!pages.available(),"bounded successive sessions each display style and close once");}
    {Fixture f(false);memory.erase(0x6004);memory.erase(0x6008);
     Check(f.coordinator.beginCaptured(0x5000,{"Secretary subject","Sender\r\nExact message <bytes>"},true,7,42),"captured message retains artwork without any ordinary reader");
     f.frame(100);f.frame(200);Check(shown==1&&deliveredTitle=="Secretary subject"&&deliveredBody=="Sender\r\nExact message <bytes>","captured text reaches existing page API exactly");
     Check(!f.coordinator.beginCaptured(0x5000,{"other","body"},true,7,43),"live callback storage cannot be reused for another message");
     command=PageInputCommand::Close;f.frame(201);f.frame(202);
     Check(f.coordinator.disposed()&&shutdowns==1&&releases==1&&inputEnds==1,"captured page completes accepted close and reference cleanup");}
    {Fixture f(false);safe=false;Check(!f.coordinator.beginCaptured(0x5000,{"a","b"},true,7,1)&&!retains,"captured entry refuses busy boundary");}
    {Fixture f(false);Check(!f.coordinator.beginCaptured(0x5000,{"a",std::string("b\0c",3)},true,7,1)&&!retains,"captured entry rejects embedded NUL instead of silently truncating");}
    {Fixture f;safe=false;f.frame(100);Check(!retains&&!factories,"busy boundary does not acquire or create");safe=true;f.frame(101);Check(retains==1&&!factories,"retain while ordinary book lives");
     f.frame(102,true,false);Check(!factories&&!inputEnds,"close request alone cannot create");f.frame(103,true,true);status=PageInputStatus::Requested;f.frame(104,true,true);Check(!factories,"pending input acknowledgment gates creation");
     status=PageInputStatus::Owned;f.frame(105,true,true);Check(factories==1&&invokes==1&&placed==1&&styles==1&&shown==1&&hidden==1,"complete synthetic initialization through actual coordinator");
     command=PageInputCommand::Next;safe=false;f.frame(106,true,true);Check(invokes==1&&command==PageInputCommand::Next,"busy boundary preserves queued page turn");
     safe=true;f.frame(107,true,true);Check(invokes==2,"one native page turn after safe boundary");command=PageInputCommand::Close;f.frame(108,true,true);f.frame(109,true,true);f.frame(110,true,true);
     Check(shutdowns==1&&removed==1&&inputEnds==1&&releases==1&&f.coordinator.state()==SyntheticCoordinator::State::Done,"close retires presentation input movie and resource lease once");}
    {Fixture f;f.frame(100,true,true);Check(f.coordinator.state()==SyntheticCoordinator::State::Done&&!retains&&!factories,"closing before retention refuses creation");}
    {Fixture f;f.frame(100);f.frame(200,true,true);status=PageInputStatus::Rejected;f.frame(201,true,true);Check(!factories&&inputEnds==1&&releases==1,"rejected input releases unused lease");}
    {Fixture f;readyCallback=false;f.open();Check(!shown&&!placed,"waiting page stays hidden");command=PageInputCommand::Close;f.frame(301,true,true);f.frame(302,true,true);Check(shutdowns==1&&releases==1,"close during initialization works");}
    {Fixture f;nullFactory=true;f.frame(100);f.frame(200,true,true);f.frame(300,true,true);Check(factories==1&&!shutdowns&&releases==1&&inputEnds==1,"null factory cleans up without guessed shutdown");}
    {Fixture f;f.open();memory[0x4004]=100;f.frame(301,true,true);Check(f.coordinator.state()==SyntheticCoordinator::State::Blocked&&!shutdowns&&!releases&&inputEnds==1,"world identity change retains native storage and refuses stale calls");}
    {Fixture f;readyCallback=false;f.open();f.frame(10300,true,true);f.frame(10301,true,true);Check(shutdowns==1&&releases==1&&!shown,"readiness timeout closes without exposing placeholder");}
    {Fixture f;failText=true;f.open();f.frame(301,true,true);f.frame(302,true,true);Check(invokes==1&&shutdowns==1&&releases==1&&!shown,"text failure is never retried");}
    {Fixture f;f.open();threadId=8;const auto old=updates;f.frame(301,true,true);Check(updates==old&&!shutdowns,"foreign-thread frame is inert");}
    {Fixture f;memory[0x5018]=1;f.frame(100);Check(!retains&&!factories&&f.coordinator.state()==SyntheticCoordinator::State::Done,"child descriptor cannot enter root factory path");}
    {Fixture f;memory[0x5094]=14162;f.frame(100);Check(!retains&&!factories,"wrong readable movie refused");}
    {Fixture f;memory[0x3008]=1;f.frame(100);Check(!retains&&!factories,"unsupported player index cannot become an actor pointer");}
    {Fixture f;status=PageInputStatus::Requested;f.frame(100);f.frame(200,true,true);f.frame(5200,true,true);Check(!factories&&releases==1&&inputEnds==1,"input handoff timeout releases unused native ownership");}
    {Fixture f;failPlace=true;f.open();f.frame(301,true,true);f.frame(302,true,true);Check(!shown&&shutdowns==1&&releases==1,"placement failure closes hidden page");}
    {Fixture f;f.frame(100);f.frame(200,true,true);assetSettled=false;f.frame(300,true,true);
     Check(!factories&&!shutdowns&&!releases&&inputEnds==1&&f.coordinator.state()==SyntheticCoordinator::State::Done,"failed creation precondition relinquishes input without unsafe pending-asset release");
     f.frame(400,true,true);Check(inputEnds==1&&!factories,"failed precondition cannot retry or hold input");}
    {Fixture f;f.open();Check(factories==1&&shown==1,"valid input index zero reaches visible synthetic page");}
    {Fixture f;memory[0x401c]=UINT32_MAX;f.frame(100);Check(!retains&&!factories,"invalid input-index sentinel refused");}
    {Fixture f;f.open();memory[0x401c]=1;f.frame(301,true,true);Check(f.coordinator.state()==SyntheticCoordinator::State::Blocked&&!shutdowns&&inputEnds==1,"changed input index invalidates existing ownership");}
    {Fixture f;f.open();command=PageInputCommand::Close;f.frame(301,true,true);
     Check(shutdowns==1&&removed==1&&inputEnds==1,"close uses its current safe boundary and releases input after unregister");
     safe=false;f.frame(302,true,true);Check(shutdowns==1&&inputEnds==1,"busy following frame cannot delay or repeat completed close");}
    {Fixture f;f.open();safe=false;completeWait=true;f.frame(301,true,true);
     Check(waits==0&&!safe,"idle page never adds a blocking wait");
     command=PageInputCommand::Next;f.frame(302,true,true);
     Check(waits==1&&invokes==2&&command==PageInputCommand::None,"pending page turn completes in current frame after bounded wait");}
    {Fixture f;f.open();safe=false;command=PageInputCommand::Close;f.frame(301,true,true);
     Check(waits==1&&shutdowns==0&&command==PageInputCommand::Close,"timed-out wait preserves close and makes no native mutation");
     completeWait=true;f.frame(302,true,true);Check(waits==2&&shutdowns==1&&inputEnds==1,"next completed wait closes without a second-frame delay");}
    {Fixture f;f.open();safe=false;command=PageInputCommand::Next;completeWait=changeDuringWait=true;f.frame(301,true,true);
     Check(invokes==1&&inputEnds==1&&f.coordinator.state()==SyntheticCoordinator::State::Blocked,"world identity revalidated after render wait");}
    {Fixture f;f.frame(100);safe=false;completeWait=true;f.frame(101,false,false);
     Check(waits==0,"retained artwork awaiting ordinary close does not block frames");}
    std::printf("PASS %u actual synthetic coordinator checks\n",checks);
}
