// Exercise the actual installer against a private byte buffer and fake MinHook.
// No game process, native function, executable patch or real INI is used.
#include "PocketSecretaryProbe.h"
#include "PocketSecretary/BoundaryRuntime.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#if defined(_M_IX86)
#include "PocketSecretary/NativeCalls.h"
#include "PocketSecretary/PickupNativeBindings.h"
unsigned creates{},queues{},applies{},removes{},disables{},failCreate{},failQueue{};
bool failApply{},failRemove{},failDisable{};
std::vector<void*> createdTargets,removedTargets;
MH_STATUS WINAPI MH_CreateHook(void* target,void*,void** original){
    if(++creates==failCreate)return MH_ERROR_ALREADY_CREATED;
    createdTargets.push_back(target);*original=target;return MH_OK;
}
MH_STATUS WINAPI MH_QueueEnableHook(void*){return ++queues==failQueue?MH_ERROR_NOT_CREATED:MH_OK;}
MH_STATUS WINAPI MH_ApplyQueued(){++applies;return failApply?MH_ERROR_MEMORY_PROTECT:MH_OK;}
MH_STATUS WINAPI MH_RemoveHook(void* target){++removes;removedTargets.push_back(target);return failRemove?MH_ERROR_MEMORY_PROTECT:MH_OK;}
MH_STATUS WINAPI MH_DisableHook(void*){++disables;return failDisable?MH_ERROR_MEMORY_PROTECT:MH_OK;}
unsigned checks{};
void Check(bool ok,const char* what){++checks;if(!ok){std::printf("FAIL %s\n",what);std::exit(1);}}
void Reset(){
    if(PocketSecretaryProbe::log){std::fclose(PocketSecretaryProbe::log);PocketSecretaryProbe::log=nullptr;}
    PocketSecretaryProbe::startupAttempted=false; // Test-only reset: our fake API installed no actual hooks.
    PocketSecretaryNativeBindings::attempted=false;PocketSecretaryNativeHooks::active=false;
    creates=queues=applies=removes=disables=failCreate=failQueue=0;failApply=failRemove=failDisable=false;
    createdTargets.clear();removedTargets.clear();
}
void Extension(){}
void ObserveNative(const PocketSecretaryNativeHooks::Notice&,bool) noexcept{}
bool OmitNative(void*) noexcept{return false;}
unsigned functionalFrames{};
bool windowExpected{};
void FunctionalFrame(unsigned,uint64_t,bool,bool,bool){
    namespace R=SecretaryExperiment::BoundaryRuntime;
    ++functionalFrames;
    Check(R::draining&&R::MutationWindow()==windowExpected,"functional callback uses immediate native mutation-window check");
    PocketSecretaryNativeHooks::Notice nested{PocketSecretaryNativeHooks::Kind::FrameBegin};
    R::Observe(nested,true);nested.completed=true;R::Observe(nested,false);
}
int wmain(int argc,wchar_t** argv){
    Check(argc==2&&SetCurrentDirectoryW(argv[1]),"use isolated test output directory");
    FILE* resetLog{};Check(fopen_s(&resetLog,"DeusExHRVR-pocket-secretary-probe.log","wb")==0,"reset test-owned startup log");
    std::fclose(resetLog);
    wchar_t config[MAX_PATH]{};
    Check(GetFullPathNameW(L"probe-startup-test.ini",MAX_PATH,config,nullptr)>0,"test-only config path");
    auto setProbe=[&](bool on){Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryProbe",on?L"1":L"0",config)!=FALSE,"write test-owned option");};
    auto* memory=static_cast<unsigned char*>(VirtualAlloc(nullptr,0xeac000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    Check(memory!=nullptr,"allocate non-executable fake image");
    const auto base=reinterpret_cast<uintptr_t>(memory);
    for(const auto& h:PocketSecretaryProbe::hooks)std::memcpy(memory+h.address-0x400000,h.bytes,h.length);
    for(const auto& h:PocketSecretaryNativeBindings::requests)std::memcpy(memory+h.address-0x400000,h.bytes,h.length);
    for(const auto& h:SecretaryExperiment::PickupNativeBindings::requests)std::memcpy(memory+h.address-0x400000,h.bytes,h.length);
    for(const auto& h:SecretaryExperiment::NativeCalls::signatures)std::memcpy(memory+h.address-0x400000,h.bytes,h.length);
    Check(SecretaryExperiment::NativeCalls::Validate(base),"actual native call bindings validate before hooks");
    memory[0x5a6a50-0x400000]^=1;
    Check(!SecretaryExperiment::NativeCalls::Validate(base),"native retain signature mismatch refuses functional preparation");
    memory[0x5a6a50-0x400000]^=1;
    auto install=[&](const PocketSecretaryProbe::Hook* h=nullptr,size_t n=0){return PocketSecretaryProbe::Install(base,config,h,n);};
    setProbe(false);Check(install()&&creates==0&&applies==0,"both modes off install nothing");
    Reset();setProbe(true);Check(install()&&creates==12&&queues==12&&applies==1,"probe-only installs twelve entries");
    Check(!install()&&creates==12,"second startup attempt does not create or replace any hook");
    Check(PocketSecretaryProbe::routes[9]==PocketSecretaryProbe::originals[9],"probe-only stub route initialized before enabling");
    void* original{};auto h=PocketSecretaryProbe::hooks[0];h.hook=reinterpret_cast<void*>(&Extension);h.original=&original;
    Reset();Check(install(&h,1)&&creates==12,"shared experiment hook does not add a duplicate target");
    Check(original==PocketSecretaryProbe::originals[0]&&PocketSecretaryProbe::routes[0]==h.hook,
          "actual installer publishes shared original and extension route");
    void* secondOriginal{};auto second=h;second.address=0x730000;second.original=&secondOriginal;
    std::memcpy(memory+second.address-0x400000,second.bytes,second.length);
    PocketSecretaryProbe::Hook both[]={h,second};Reset();
    Check(install(both,2)&&creates==13&&queues==13,"new target extends union while shared target remains single");
    Reset();setProbe(false);Check(install(&h,1)&&creates==1&&queues==1,"experiment-only installs only requested entry");
    Check(PocketSecretaryProbe::log==nullptr,"probe disabled opens no probe log");
    Reset();setProbe(true);memory[0x731b80-0x400000]^=1;
    Check(!install(&h,1)&&creates==0&&applies==0,"actual signature mismatch refuses all mutation");
    memory[0x731b80-0x400000]^=1;
    Reset();failCreate=2;Check(!install(&h,1)&&creates==2&&removes==1&&queues==0,"existing hook conflict rolls back only created entry");
    Check(removedTargets.size()==1&&removedTargets[0]==createdTargets[0],"conflicting foreign hook never removed");
    Reset();failQueue=2;Check(!install(&h,1)&&creates==12&&removes==12&&applies==0,"queue failure rolls back actual union");
    Reset();failApply=true;Check(!install(&h,1)&&disables==12&&removes==0,"apply failure disables all owned entries without freeing trampolines");
    Reset();failApply=failDisable=true;Check(!install(&h,1)&&disables==12&&removes==0,"incomplete disable remains startup failure");
    std::fflush(PocketSecretaryProbe::log);std::fclose(PocketSecretaryProbe::log);PocketSecretaryProbe::log=nullptr;
    FILE* f{};Check(fopen_s(&f,"DeusExHRVR-pocket-secretary-probe.log","rb")==0,"read isolated startup log");
    char data[16384]{};std::fread(data,1,sizeof(data)-1,f);std::fclose(f);
    Check(std::strstr(data,"FAILED (disable incomplete; trampolines retained)")!=nullptr,"disable failure is not reported as removed");
    Reset();setProbe(false);
    Check(PocketSecretaryNativeBindings::Install(base,config,false)&&creates==0&&!PocketSecretaryNativeHooks::active,
          "actual binding installer disabled path does not install experiment hooks");
    Check(!PocketSecretaryNativeBindings::Install(base,config,true)&&creates==0,
          "missing callbacks rejected before hook installation");
    const PocketSecretaryNativeHooks::Callbacks events{&ObserveNative,&OmitNative};
    Check(PocketSecretaryNativeBindings::Install(base,config,true,events)&&creates==13&&PocketSecretaryNativeHooks::active,
          "actual full experiment bindings activate only after thirteen hooks succeed");
    Reset();setProbe(true);
    Check(PocketSecretaryNativeBindings::Install(base,config,true,events)&&creates==20&&PocketSecretaryNativeHooks::active,
          "actual combined bindings use twenty unique targets, not twenty-five");
    Reset();failApply=true;
    Check(!PocketSecretaryNativeBindings::Install(base,config,true,events)&&creates==20&&disables==20&&
          removes==0&&!PocketSecretaryNativeHooks::active,"failed combined startup leaves lifecycle observers inactive");
    Reset();
    const auto& pickup=SecretaryExperiment::PickupNativeBindings::requests;
    Check(PocketSecretaryNativeBindings::Install(base,config,true,events,pickup,std::size(pickup))&&creates==50&&queues==50&&applies==1,
          "real pickups and existing probe share one transaction with 50 unique hooks");
    Reset();failCreate=50;
    Check(!PocketSecretaryNativeBindings::Install(base,config,true,events,pickup,std::size(pickup))&&creates==50&&removes==49&&applies==0&&!PocketSecretaryNativeHooks::active,
          "last pickup hook failure rolls back whole union without activating observers");
    Reset();setProbe(false);
    Check(PocketSecretaryNativeBindings::Install(base,config,true,events,pickup,std::size(pickup))&&creates==43,
          "real pickups do not require the optional twelve-hook probe");
    setProbe(true);
    Reset();
    namespace Runtime=SecretaryExperiment::BoundaryRuntime;
    using Kind=PocketSecretaryNativeHooks::Kind;
    Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryInHand",L"0",config)!=FALSE,"reset test pickup setting");
    Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryIndependentExperiment",L"0",config)!=FALSE,"write default-off runtime option");
    Check(Runtime::Install(base,config)&&creates==12&&!Runtime::ready&&Runtime::report==nullptr,"actual runtime off preserves probe-only and opens no new report");
    // Exercise real pickup installation with absent/off logging and an unwritable optional log.
    FILE* sentinel{};Check(fopen_s(&sentinel,"DeusExHRVR-pocket-secretary-boundary.log","wb")==0,"create test-owned preserved log");
    std::fputs("preserve-existing-log",sentinel);std::fclose(sentinel);
    for(unsigned mode=0;mode<3;++mode){
        Reset();setProbe(false);Runtime::ready=false;
        Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryInHand",mode==0?nullptr:L"1",config)!=FALSE,"test absent and explicit pickup-on settings independently of experiment");
        Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryBoundaryLog",mode==0?nullptr:mode==1?L"0":L"1",config)!=FALSE,"select absent, off or requested diagnostics");
        HANDLE locked=CreateFileW(L"DeusExHRVR-pocket-secretary-boundary.log",GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        Check(locked!=INVALID_HANDLE_VALUE,"hold test report unwritable without altering permissions");
        Runtime::Functional pickupFunctions{};pickupFunctions.pickups=true;pickupFunctions.extra=pickup;pickupFunctions.extraCount=std::size(pickup);
        Check(Runtime::Install(base,config,pickupFunctions)&&creates==43&&Runtime::ready&&Runtime::report==nullptr&&PocketSecretaryProbe::log==nullptr,
            "pickup hooks active without probe or experiment; absent/off/unwritable report never disables feature");
        CloseHandle(locked);
        Check(fopen_s(&sentinel,"DeusExHRVR-pocket-secretary-boundary.log","rb")==0,"read preserved test report");
        char preserved[32]{};std::fread(preserved,1,sizeof(preserved)-1,sentinel);std::fclose(sentinel);
        Check(std::strcmp(preserved,"preserve-existing-log")==0,"quiet startup neither truncates nor writes existing report");
    }
    Reset();setProbe(true);Runtime::ready=false;
    Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryInHand",L"0",config)!=FALSE,"restore observation-only test mode");
    Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryIndependentExperiment",L"1",config)!=FALSE,"enable isolated runtime observation option");
    Check(WritePrivateProfileStringW(L"VR",L"PocketSecretaryBoundaryLog",L"1",config)!=FALSE,"enable optional report for diagnostic tests");
    Check(Runtime::Install(base,config)&&creates==20&&Runtime::ready,"actual runtime installs shared union and activates observer");
    *reinterpret_cast<unsigned*>(memory+0xe50700-0x400000)=GetCurrentThreadId();
    unsigned char controller[0x24]{},movie[0x50]{},resource[4]{},unrelated[0x24]{};
    *reinterpret_cast<uintptr_t*>(controller+0x20)=reinterpret_cast<uintptr_t>(movie);
    *reinterpret_cast<uintptr_t*>(movie+4)=reinterpret_cast<uintptr_t>(resource);
    Runtime::OrdinaryBook(true,&controller,51,true);
    Check(Runtime::phase==1&&Runtime::generation==51&&Runtime::leftHand,"ordinary reader event arms generation and chosen hand");
    Runtime::OrdinaryBook(true,&unrelated,52,false);
    Check(Runtime::generation==51&&Runtime::leftHand,"second reader cannot replace one-shot request");
    PocketSecretaryNativeHooks::Notice frame{Kind::FrameBegin};
    Runtime::Observe(frame,true);frame.completed=true;Runtime::Observe(frame,false);
    Check(Runtime::samples[1]==1&&Runtime::rejected[1]==1&&Runtime::complete[1]==0,"unavailable renderer is reported rather than treated as safe");
    Runtime::OrdinaryBook(false,&unrelated,51,true);
    Runtime::OrdinaryBook(false,&controller,50,true);
    Check(Runtime::phase==1,"unrelated and stale closes do not advance observation");
    PocketSecretaryNativeHooks::Notice unregister{Kind::Unregister,&resource};
    unregister.count=1;unregister.args[0]=reinterpret_cast<uintptr_t>(movie);
    Runtime::Observe(unregister,true);
    Check(!Runtime::unregistered,"unregister entry alone does not acknowledge cleanup");
    unregister.completed=true;Runtime::Observe(unregister,false);
    Check(Runtime::identityRead&&Runtime::unregistered&&Runtime::cleanupClear,"runtime correlates actual movie identity and completed field cleanup");
    PocketSecretaryNativeHooks::Notice destroy{Kind::ResourceDestroy,resource};
    Runtime::Observe(destroy,true);destroy.completed=true;Runtime::Observe(destroy,false);
    Check(Runtime::resourceGone,"runtime tracks separate resource completion");
    Runtime::OrdinaryBook(false,&controller,51,true);
    Check(Runtime::phase==2,"matching ordinary close begins teardown window");
    for(unsigned i=0;i<140;++i){Runtime::Observe(frame,true);Runtime::Observe(frame,false);}
    Check(Runtime::samples[2]==120&&Runtime::lines==5,"runtime sampling and report milestones are bounded");
    Check(!Runtime::Omit(&controller),"observation never suppresses normal attachment");
    Check(!Runtime::MutationWindow(),"outside pre-frame callback cannot authorize mutation");
    Runtime::functional.frame=FunctionalFrame;
    Runtime::Observe(frame,true);Runtime::Observe(frame,false);
    Check(functionalFrames==1&&!Runtime::draining,"functional tick survives diagnostic cap without recursive drain");
    const auto renderer=reinterpret_cast<uintptr_t>(memory+0x800000),graphics=reinterpret_cast<uintptr_t>(memory+0xa00000);
    *reinterpret_cast<uintptr_t*>(memory+0xeaab48-0x400000)=renderer;
    *reinterpret_cast<uintptr_t*>(memory+0x12ab940-0x400000)=graphics;
    *reinterpret_cast<uintptr_t*>(renderer)=base+0xa976fc-0x400000;
    *reinterpret_cast<uintptr_t*>(renderer-0x10)=base+0xa978a4-0x400000;
    *reinterpret_cast<unsigned*>(graphics+0x178)=GetCurrentThreadId();
    HANDLE completed=CreateEventW(nullptr,TRUE,TRUE,nullptr);Check(completed!=nullptr,"test-owned manual event");
    *reinterpret_cast<uintptr_t*>(graphics+0x17c)=reinterpret_cast<uintptr_t>(completed);
    *reinterpret_cast<uintptr_t*>(renderer+0x111584)=reinterpret_cast<uintptr_t>(completed);
    windowExpected=true;Runtime::Observe(frame,true);Runtime::Observe(frame,false);
    Check(functionalFrames==2,"validated native boundary reaches functional callback");
    const auto oldPhase=Runtime::phase.load();Runtime::phase=0;Runtime::functional.pickups=true;
    Runtime::Observe(frame,true);Runtime::Observe(frame,false);
    Check(functionalFrames==3&&Runtime::phase==0,"real-pickup frame runs cold without opening any ordinary e-book");
    Runtime::OrdinaryBook(true,&controller,99,false);
    Check(Runtime::phase==0,"ordinary books cannot arm the synthetic experiment in real-pickup mode");
    Runtime::functional.pickups=false;Runtime::phase=oldPhase;
    Check(ResetEvent(completed)!=FALSE,"reset test-owned event");windowExpected=false;
    Runtime::Observe(frame,true);Runtime::Observe(frame,false);
    Check(functionalFrames==4,"busy native event cannot reuse earlier completion");
    Check(!Runtime::AwaitMutationWindow(),"bounded wait refused outside reviewed callback");
    Runtime::draining=true;
    Check(!Runtime::AwaitMutationWindow(),"unsignaled manual event times out without admission");
    Check(SetEvent(completed)!=FALSE&&Runtime::AwaitMutationWindow(),"signaled completion admits only after fresh scope and renderer validation");
    *reinterpret_cast<unsigned*>(renderer+0x40)=1;
    Check(!Runtime::AwaitMutationWindow(),"active frame is refused even with signaled completion");
    *reinterpret_cast<unsigned*>(renderer+0x40)=0;
    Check(PocketSecretaryRenderFence::SampleNative(base,true,9)==PocketSecretaryRenderFence::Result::Unvalidated,
        "native adapter refuses wait budgets above eight milliseconds");
    Runtime::draining=false;
    auto* savedReport=Runtime::report;Runtime::report=nullptr;
    Runtime::functional.pickups=true;windowExpected=true;
    const auto previousFrames=functionalFrames;Runtime::Observe(frame,true);Runtime::Observe(frame,false);
    Check(functionalFrames==previousFrames+1,"real pickup frame and mutation guards remain active with logging off");
    Runtime::draining=true;Check(Runtime::AwaitMutationWindow(),"quiet mode still validates and waits for native completion");
    *reinterpret_cast<unsigned*>(renderer+0x40)=1;
    Check(!Runtime::AwaitMutationWindow(),"quiet mode still refuses unsafe active frame");
    *reinterpret_cast<unsigned*>(renderer+0x40)=0;Runtime::draining=false;Runtime::report=savedReport;
    Runtime::functional={};CloseHandle(completed);
    std::fclose(Runtime::report);Runtime::report=nullptr;Runtime::ready=false;
    Check(fopen_s(&f,"DeusExHRVR-pocket-secretary-boundary.log","rb")==0,"read actual test-owned boundary report");
    char boundaryData[32768]{};std::fread(boundaryData,1,sizeof(boundaryData)-1,f);std::fclose(f);
    Check(std::strstr(boundaryData,"mode=OBSERVE_ONLY factory=DISABLED")&&std::strstr(boundaryData,"startup installed=1")&&
        std::strstr(boundaryData,"phase=ordinary-closed")&&std::strstr(boundaryData,"last=identity-mismatch"),"actual startup and runtime report contains mode, successful install, close and refusal reason");
    SecretaryExperiment::FrameBoundaryAudit scoped;
    scoped.observe(Kind::ManagerUpdate,true,false,7,7);
    scoped.observe(Kind::Callback,true,false,8,7);
    auto snap=scoped.snapshot();
    Check(snap.overlap==2&&snap.foreign==1,"audit detects overlapping scope and foreign thread");
    scoped.observe(Kind::Callback,false,false,8,7);
    scoped.observe(Kind::ManagerUpdate,false,true,7,7);
    scoped.observe(Kind::ManagerUpdate,false,true,7,7);
    snap=scoped.snapshot();
    Check(snap.overlap==0&&snap.rows[static_cast<unsigned>(Kind::Callback)].incomplete==1&&
        snap.rows[static_cast<unsigned>(Kind::ManagerUpdate)].unbalanced==1,"audit records incomplete and unbalanced exits without depth underflow");
    Reset();Check(VirtualFree(memory,0,MEM_RELEASE)!=FALSE,"free fake image");
    std::printf("PASS %u actual shared installer checks\n",checks);return 0;
}
#else
int main(){puts("PASS native installer excluded from x64");return 0;}
#endif
