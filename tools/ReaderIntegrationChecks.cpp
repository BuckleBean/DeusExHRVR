#include "ReaderSession.h"
#include "OwnedKeyState.h"
#include "PocketSecretaryRenderFence.h"
#include "PocketSecretaryHookPlan.h"
#include <map>
#include <vector>
#include <cstdio>
#include <cstdlib>
unsigned checks{};
void Check(bool ok,const char* label){++checks;if(!ok){std::printf("FAIL %s\n",label);std::exit(1);}}
struct HookApi {
    unsigned matchesCount{},createCount{},queueCount{},applyCount{};
    unsigned failMatch{},failCreate{},failQueue{},failRemove{},failDisable{};bool failApply{};
    std::vector<std::uintptr_t> removed,disabled;
    bool matches(const PocketSecretaryHookPlan::Hook&){return ++matchesCount!=failMatch;}
    bool create(const PocketSecretaryHookPlan::Hook& h){
        if(++createCount==failCreate)return false;*h.original=reinterpret_cast<void*>(h.address+1000);return true;}
    bool queue(const PocketSecretaryHookPlan::Hook&){return ++queueCount!=failQueue;}
    bool apply(){++applyCount;return !failApply;}
    bool remove(const PocketSecretaryHookPlan::Hook& h){removed.push_back(h.address);return removed.size()!=failRemove;}
    bool disable(const PocketSecretaryHookPlan::Hook& h){disabled.push_back(h.address);return disabled.size()!=failDisable;}
};
void HookChecks(){
    using namespace PocketSecretaryHookPlan;
    void* originalA{};void* originalB{};void* extensionA{};void* routeA{};
    Hook a{1,reinterpret_cast<void*>(100),&originalA,"abcde",5};
    Hook b{2,reinterpret_cast<void*>(200),&originalB,"12345",5};
    Hook extended{1,reinterpret_cast<void*>(300),&extensionA,"abcde",5};
    Plan plan;Check(plan.add(a,&routeA)&&plan.add(b)&&plan.add(extended,nullptr,true)&&plan.size()==2,
        "shared probe/experiment address has one installation entry");
    HookApi api;Check(Install(plan,api)&&api.createCount==2&&api.applyCount==1,"combined registry installed once");
    Check(routeA==extended.hook&&extensionA==originalA&&originalA==reinterpret_cast<void*>(1001),
          "probe route forwards extension using same original trampoline");
    Check(api.removed.empty(),"successful install removes no hook");
    Plan probeOnly;Check(probeOnly.add(a,&routeA),"probe-only plan accepted");HookApi probeApi;
    Check(Install(probeOnly,probeApi)&&routeA==originalA,"probe-only route forwards original");
    Plan experimentOnly;Check(experimentOnly.add(extended,nullptr,true),"experiment-only plan accepted");HookApi expApi;
    Check(Install(experimentOnly,expApi)&&expApi.createCount==1,"experiment-only installs no extra probe hooks");
    Plan off;HookApi offApi;Check(Install(off,offApi)&&offApi.createCount==0&&offApi.applyCount==0,
        "both disabled perform no hook operation");
    HookApi signature;signature.failMatch=2;
    Check(!Install(plan,signature)&&signature.createCount==0&&signature.removed.empty(),
          "all signatures verified before any hook creation");
    HookApi create;create.failCreate=2;
    Check(!Install(plan,create)&&create.removed==std::vector<std::uintptr_t>{1}&&create.queueCount==0,
          "creation conflict rolls back only previously created hook");
    HookApi queue;queue.failQueue=2;
    Check(!Install(plan,queue)&&queue.removed==std::vector<std::uintptr_t>({2,1})&&queue.applyCount==0,
          "queue failure removes only this transaction in reverse order");
    HookApi apply;apply.failApply=true;
    Cleanup cleanup{};
    Check(!Install(plan,apply,&cleanup)&&apply.disabled==std::vector<std::uintptr_t>({2,1})&&apply.removed.empty()&&cleanup==Cleanup::RetainedDisabled,
          "partial enable disables owned hooks without freeing in-flight trampolines");
    HookApi incomplete;incomplete.failApply=true;incomplete.failDisable=1;
    Check(!Install(plan,incomplete,&cleanup)&&cleanup==Cleanup::RetainedActive&&incomplete.disabled.size()==2&&incomplete.removed.empty(),
          "disable failure reported without freeing live forwarding code");
    HookApi removal;removal.failCreate=2;removal.failRemove=1;
    Check(!Install(plan,removal,&cleanup)&&cleanup==Cleanup::RemovalIncomplete,
          "pre-enable removal failure remains distinct from successful cleanup");
    Plan duplicate;duplicate.add(a,&routeA);duplicate.add(extended,nullptr,true);
    void* duplicateOriginal{};extended.original=&duplicateOriginal;
    Check(!duplicate.add(extended,nullptr,true)&&!duplicate.valid(),"second extension for one address rejected");
    Plan mismatch;mismatch.add(a,&routeA);extended.bytes="wrong";
    Check(!mismatch.add(extended,nullptr,true),"shared signature disagreement rejected");HookApi invalid;
    Check(!Install(mismatch,invalid)&&invalid.matchesCount==0,"invalid plan is inert");
    Plan alias;alias.add(a,&routeA);b.original=&originalA;
    Check(!alias.add(b),"distinct hooks cannot overwrite the same original slot");
    Plan full;void* originals[65]{};bool accepted=true;
    for(unsigned i=0;i<64;++i)accepted&=full.add({100+i,reinterpret_cast<void*>(std::uintptr_t(1000+i)),&originals[i],"12345",5});
    Check(accepted&&full.size()==64,"combined reader and pickup hook plan has room for 64 entries");
    Check(!full.add({164,reinterpret_cast<void*>(1064),&originals[64],"12345",5})&&!full.valid(),"hook-plan overflow fails without writing beyond storage");
}
int main(){
    HookChecks();
    ReaderSession::Owner session;int book,news,page;
    using S=ReaderSession::Source;
    const auto a=session.open(S::Controller,&book,1,true,100);
    Check(a&&session.state().left&&session.state().kind==1,"ordinary book identity");
    const auto b=session.open(S::Controller,&news,2,false,100);
    Check(b>a&&session.state().openedAt==100,"same timestamp gets new session");
    Check(!session.close(S::Controller,&book,a)&&session.state().owner==&news,"old close preserves replacement reader");
    Check(!session.close(S::Independent,&news,b),"wrong source cannot close reader");
    Check(session.close(S::Controller,&news,b),"matching newspaper closes");
    const auto c=session.open(S::Independent,&page,1,false,101);
    Check(c>b&&!session.matches(S::Controller,&page,c),"standalone owner is not a fake controller");
    Check(!session.close(S::Independent,&page,b)&&session.close(S::Independent,&page,c),"standalone close requires generation");
    const auto d=session.open(S::Independent,&page,1,true,101);
    Check(d>c&&!session.close(S::Independent,&page,c),"reused pointer rejects old generation");
    Check(!session.open(S::None,&page,1,true,101)&&session.state().generation==d,"invalid open preserves current reader");
    OwnedKeyState::Key key;unsigned sends=0;bool succeed=true;
    auto send=[&](bool){++sends;return succeed;};
    Check(key.sync(false,send)&&sends==0,"released key does not emit redundant keyup");
    succeed=false;Check(!key.sync(true,send)&&!key.down(),"failed keydown remains unowned");
    succeed=true;Check(key.sync(true,send)&&key.down(),"successful keydown owned");
    const auto old=sends;Check(key.sync(true,send)&&sends==old,"held key not duplicated");
    succeed=false;Check(!key.sync(false,send)&&key.down(),"failed keyup retains release obligation");
    succeed=true;Check(key.sync(false,send)&&!key.down(),"later confirmed release clears ownership");
    using R=PocketSecretaryRenderFence::Result;
    std::map<std::uintptr_t,std::uint32_t> memory={
        {0xe50700,7},{0xeaab48,0x2000010},{0x12ab940,0x3000000},
        {0x2000010,0xa976fc},{0x2000000,0xa978a4},
        {0x2000050,0},
        {0x3000178,7},{0x300017c,123},{0x2111594,123}};
    auto read=[&](std::uintptr_t address,std::uint32_t& out){
        auto it=memory.find(address);if(it==memory.end())return false;out=it->second;return true;};
    unsigned polls=0;DWORD wait=WAIT_OBJECT_0;bool replace=false;
    auto poll=[&](std::uint32_t event){++polls;Check(event==123,"correct completion event offset");
        if(replace)memory[0xeaab48]=0;return wait;};
    auto sample=[&](bool validated=true,unsigned thread=7){
        return PocketSecretaryRenderFence::Sample(0x400000,validated,thread,read,poll);};
    Check(sample(false)==R::Unvalidated&&polls==0,"unvalidated bindings do not poll native handles");
    Check(sample(true,8)==R::WrongThread&&polls==0,"non-owner thread rejected before event access");
    Check(sample()==R::Complete,"matching DX11 event complete");
    memory[0x2000050]=1;const auto beforeFrame=polls;
    Check(sample()==R::FrameBuilding&&polls==beforeFrame,"current frame data prevents mutation even if prior frame complete");
    memory[0x2000050]=0x100;
    Check(sample()==R::Complete,"only the native active-frame byte is used");
    memory[0x2000050]=0;
    wait=WAIT_TIMEOUT;Check(sample()==R::Busy,"busy renderer defers work");
    wait=WAIT_FAILED;Check(sample()==R::Failed,"failed wait never authorizes work");
    wait=WAIT_ABANDONED;Check(sample()==R::Failed,"unexpected wait result rejected");
    wait=WAIT_OBJECT_0;replace=true;Check(sample()==R::IdentityMismatch,"renderer replacement invalidates sample");
    replace=false;memory[0xeaab48]=0x2000010;
    memory[0x2000010]=0xa99acc;const auto before=polls;
    Check(sample()==R::UnsupportedRenderer&&polls==before,"alternate backend never uses DX11 offsets");
    memory[0x2000010]=0xa976fc;memory[0x300017c]=124;
    Check(sample()==R::IdentityMismatch&&polls==before,"different graphics event rejected before polling");
    memory[0x300017c]=123;memory[0x3000178]=8;
    Check(sample()==R::WrongThread,"graphics creator must match native thread");
    memory[0x3000178]=7;memory.erase(0x2111594);
    Check(sample()==R::Unreadable,"missing event field rejected");
    memory[0x12ab940]=UINT32_MAX-100;
    Check(sample()==R::Unreadable,"field address overflow rejected");
    // Exercise real Win32 manual-reset semantics; this uses our own test event,
    // never a game process or its handles. Repeated polling must not consume it.
    HANDLE event=CreateEventW(nullptr,TRUE,TRUE,nullptr);
    Check(event!=nullptr,"test event created");
    Check(reinterpret_cast<std::uintptr_t>(event)<=UINT32_MAX,"test event fits native handle field");
    memory[0x12ab940]=0x3000000;
    memory[0x2111594]=memory[0x300017c]=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(event));
    auto realPoll=[](std::uint32_t handle){return WaitForSingleObject(reinterpret_cast<HANDLE>(std::uintptr_t(handle)),0);};
    Check(PocketSecretaryRenderFence::Sample(0x400000,true,7,read,realPoll)==R::Complete&&
          PocketSecretaryRenderFence::Sample(0x400000,true,7,read,realPoll)==R::Complete,
          "actual adapter repeatedly samples our event without consumption");
    Check(WaitForSingleObject(event,0)==WAIT_OBJECT_0&&
          WaitForSingleObject(event,0)==WAIT_OBJECT_0,"manual event polling does not consume signal");
    Check(ResetEvent(event)&&WaitForSingleObject(event,0)==WAIT_TIMEOUT,"reset event reports busy without blocking");
    Check(PocketSecretaryRenderFence::Sample(0x400000,true,7,read,realPoll)==R::Busy,
          "actual adapter defers on real unsignaled event");
    Check(SetEvent(event)&&WaitForSingleObject(event,0)==WAIT_OBJECT_0,"completion becomes observable again");
    Check(CloseHandle(event)!=FALSE,"test event released");
    memory[0xf50700]=memory[0xe50700];memory[0xfaab48]=memory[0xeaab48];
    memory[0x13ab940]=memory[0x12ab940];
    memory[0x2000010]+=0x100000;memory[0x2000000]+=0x100000;
    auto signaled=[](std::uint32_t){return DWORD(WAIT_OBJECT_0);};
    Check(PocketSecretaryRenderFence::Sample(0x500000,true,7,read,signaled)==R::Complete,
          "rebased globals and vtables resolve while object offsets stay fixed");
    SetLastError(1234);
    Check(PocketSecretaryRenderFence::SampleNative(0,false)==R::Unvalidated&&GetLastError()==1234,
          "native adapter preserves last error when disabled");
    std::printf("PASS %u reader session/input integration checks\n",checks);
}
