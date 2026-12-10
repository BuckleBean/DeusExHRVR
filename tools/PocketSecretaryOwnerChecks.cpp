#include "../src/PocketSecretary/OwnerEvents.h"
#include "../src/PocketSecretary/ReadinessWatchdog.h"
#include <cstdio>
#include <cstdlib>
using namespace SecretaryExperiment;
namespace {
unsigned checks{},threadId=7,factories{},invokes{},shutdowns{},releases{},refs{};
int asset,movie,resource,manager,descriptor,context,other;
constexpr std::uint32_t actorKey=0x12345678;
NativePageOwner* active{};
OwnerEvents* adapter{};
unsigned cleanupReads{};bool readable=true;
bool readCleanup(uintptr_t address,std::uint32_t& value){
    ++cleanupReads;value=0;return readable&&(address==reinterpret_cast<uintptr_t>(&movie)+0x10||address==reinterpret_cast<uintptr_t>(&movie)+0x4c);
}
enum Mode { Normal, NullFactory, WrongFactory, NoClaim, EarlyClose, EarlyGone,
            BadEarlyGone, FailedInvoke, GoneInInvoke, CloseInInvoke, NoReady };
Mode mode=Normal;
enum CommandMode { PlainCommand, CommandCloseCallback, CommandFails, CommandGone, CommandResourceGone };
CommandMode commandMode=PlainCommand;
double commandKey=39;
void check(bool value,const char* label){++checks;if(!value){std::printf("FAIL: %s\n",label);std::exit(1);}}
unsigned thread(){return threadId;}
void* __cdecl lookup(std::uint32_t){return &asset;}
void __cdecl retain(void**){++refs;}
bool __cdecl settled(void*){return true;}
int __cdecl release(void**){++releases;--refs;return 0;}
void __fastcall drop(void*,void*,MovieValue*,void*){}
void* __fastcall factory(void* self,void*,void* desc,std::uint32_t act,unsigned flag,
                        PageCallback callback,void* token,void* ctx){
    ++factories;
    check(self==&manager && desc==&descriptor && act==actorKey && flag==1 && ctx==&context,
          "factory ECX and six stack arguments");
    auto* owner=static_cast<NativePageOwner*>(token);active=owner;
    if(mode==NullFactory)return nullptr;
    if(mode==NoClaim)return &movie;
    check(!owner->claim(&other,&resource,callback,nullptr),"unrelated token not claimed");
    if(adapter){
        PocketSecretaryNativeHooks::Notice n{PocketSecretaryNativeHooks::Kind::Constructor,&movie};
        n.count=7;n.args[3]=reinterpret_cast<uintptr_t>(&resource);
        n.args[4]=reinterpret_cast<uintptr_t>(callback);n.args[5]=reinterpret_cast<uintptr_t>(token);
        adapter->observe(n,true,threadId,readCleanup);
        check(adapter->omit(&movie,threadId)&&!adapter->omit(&other,threadId),"adapter claims only matching constructor");
        n.completed=true;adapter->observe(n,false,threadId,readCleanup);
    }else check(owner->claim(&movie,&resource,callback,token),"claim matching constructor");
    check(owner->omitControllers(&movie) && !owner->omitControllers(&other),"only owned controller omitted");
    if(mode!=NoReady)check(callback(&movie,"IReader_onASAPIReady",nullptr,0,token)==0,"early ready consumed");
    check(callback(&movie,"LocalizeString",nullptr,0,token)==-1,"generic callback forwarded");
    const unsigned before=invokes;owner->tick(true,true);
    check(invokes==before,"no invocation within factory");
    if(mode==EarlyClose)callback(&movie,"IReader_StopInteracting",nullptr,0,token);
    if(mode==EarlyGone || mode==BadEarlyGone){
        const bool good=mode==EarlyGone;
        check(owner->unregistered(&movie,good,true)==good,"early cleanup result");
        check(owner->retainsText(),"text lives until factory return");
    }
    return mode==WrongFactory?&other:&movie;
}
bool __fastcall invoke(void* self,void*,const char* method,MovieValue*,const MovieValue* args,unsigned count){
    ++invokes;
    if(std::strcmp(method,"_root.IReader_mc.doKeyDown")==0){
        check(self==&movie && count==1 && args[0].type==3 && args[0].number==commandKey,"owned command invoke ABI");
        const unsigned before=shutdowns,oldInvokes=invokes;
        check(active->command(55,PageCommand::Next,true,true)==NativePageOwner::CommandResult::Refused,"recursive command refused");
        check(!active->bindCommandSession(56),"cannot bind session inside invoke");
        if(commandMode==CommandCloseCallback)
            check(NativePageOwner::Callback(&movie,"IReader_StopInteracting",nullptr,0,active)==0,"command close callback consumed");
        if(commandMode==CommandGone){
            check(active->unregistered(&movie,true,true),"command synchronous unregister recorded");
            check(active->resourceDestroyed(&resource),"command synchronous resource completion recorded");
        }
        if(commandMode==CommandResourceGone)
            check(active->resourceDestroyed(&resource),"command premature resource completion recorded");
        active->tick(true,true);
        check(shutdowns==before && invokes==oldInvokes,"callback cannot reenter native mutation");
        check(active->retainsText() && !active->releaseLease(true),"command call retains text and lease until return");
        return commandMode!=CommandFails;
    }
    check(self==&movie && count==2 && std::strcmp(method,"_root.IReader_mc.SetReadableData")==0,"text invoke ABI");
    const char* body{};std::memcpy(&body,&args[1].number,sizeof(body));
    check(args[0].type==4 && args[1].type==4 && std::strcmp(body,"Synthetic body")==0,"owned text forwarded");
    if(mode==GoneInInvoke){
        check(active->unregistered(&movie,true,true),"cleanup inside invoke recorded");
        check(active->retainsText() && std::strcmp(body,"Synthetic body")==0,"borrowed strings live through invoke return");
    }
    if(mode==CloseInInvoke){
        NativePageOwner::Callback(&movie,"IReader_StopInteracting",nullptr,0,active);
        const unsigned before=shutdowns;active->tick(true,true);
        check(before==shutdowns,"close cannot mutate reentrantly inside invoke");
    }
    return mode!=FailedInvoke;
}
void __fastcall shutdown(void* self,void*,unsigned flag){
    ++shutdowns;check(self==&movie,"shutdown thiscall wrapper");
    check(flag==1,"shutdown stack argument matches four observed closes");
    check(active->unregistered(&movie,true,true),"shutdown cleanup");
    check(active->retainsText(),"storage retained until shutdown returns");
}
struct Fixture {
    CachedAssetLease lease{{lookup,retain,settled,release}};
    NativePageOwner owner{{reinterpret_cast<PageApi::Factory>(factory),
        reinterpret_cast<PageApi::Shutdown>(shutdown),thread,
        {reinterpret_cast<TextApi::Invoke>(invoke),reinterpret_cast<ColorApi::Drop>(drop)}},lease};
    FactoryContext ctx{&manager,&descriptor,actorKey,1,&context,true};
    Fixture(){threadId=7;check(lease.acquire(0xCDDE518E,7,true),"asset acquired");}
    bool begin(bool enabled=true,bool safe=true){return owner.begin(ctx,{"Synthetic title","Synthetic body"},true,enabled,safe,7);}
};
}
int main(){
    static_assert(sizeof(void*)==4,"Compile x86");
    { Fixture f;const unsigned before=factories;
      check(!f.begin(false) && !f.begin(true,false),"off/unsafe inert");
      f.ctx.verified=false;check(!f.begin(),"unverified factory context inert");
      check(factories==before,"no factory calls when gated"); }
    { Fixture f;check(f.begin(),"normal begin");check(f.owner.rightHand(),"requested hand stored");
      check(!f.owner.textAccepted(),"ready alone not text delivery");
      f.owner.tick(true,false);check(f.owner.state()==NativePageOwner::State::Waiting,"unsafe tick deferred");
      threadId=8;f.owner.tick(true,true);check(!f.owner.textAccepted(),"wrong-thread tick inert");threadId=7;
      f.owner.tick(true,true);check(f.owner.textAccepted(),"text accepted");
      check(!f.owner.omitControllers(&movie),"no omission after construction");
      f.owner.cancel();f.owner.tick(false,false);check(f.owner.state()==NativePageOwner::State::Open,"close waits for safe mutation");
      f.owner.tick(false,true);check(f.owner.state()==NativePageOwner::State::Retired && !f.owner.retainsText(),"movie retires after call returns");
      check(!f.owner.releaseLease(true),"movie unregister alone cannot release archive");
      check(!f.owner.resourceDestroyed(&other),"unrelated resource ignored");
      check(f.owner.resourceDestroyed(&resource),"owned resource finalization");
      check(!f.owner.releaseLease(false),"unsafe lease release refused");
      check(f.owner.releaseLease(true) && !f.owner.releaseLease(true),"lease released exactly once");
      check(!f.begin(),"one-shot token not reused"); }
    for(bool deliverFirst:{false,true}){
        Fixture f;check(f.begin(),"resource-order scenario begins");
        if(deliverFirst)f.owner.tick(true,true);
        const unsigned oldInvokes=invokes,oldShutdowns=shutdowns,oldReleases=releases;
        check(f.owner.resourceDestroyed(&resource),"premature matching resource event recorded");
        check(f.owner.state()==NativePageOwner::State::Blocked,"resource gone before unregister blocks owner");
        f.owner.tick(true,true);f.owner.cancel();f.owner.tick(false,true);
        check(invokes==oldInvokes && shutdowns==oldShutdowns,"no calls through unexpectedly invalid resource");
        check(f.owner.retainsText() && !f.owner.releaseLease(true) && releases==oldReleases,
            "unexpected order retains lifetime evidence");
        check(f.owner.unregistered(&movie,true,true),"late unregister recorded after resource anomaly");
        check(f.owner.state()==NativePageOwner::State::Blocked && !f.owner.releaseLease(true),
            "late unregister does not erase anomaly");
    }
    for(Mode m:{NullFactory,WrongFactory,NoClaim,EarlyClose,EarlyGone,BadEarlyGone,
                FailedInvoke,GoneInInvoke,CloseInInvoke}){
        mode=m;Fixture f;const unsigned oldInvokes=invokes,oldShutdowns=shutdowns;
        const bool began=f.begin();
        if(m==WrongFactory || m==NoClaim || m==BadEarlyGone){
            check(!began && f.owner.state()==NativePageOwner::State::Blocked,"identity/cleanup mismatch blocks");
            f.owner.tick(true,true);check(invokes==oldInvokes && shutdowns==oldShutdowns,"blocked owner issues no guessed calls");
        } else if(m==NullFactory || m==EarlyGone){
            check(!began && f.owner.state()==NativePageOwner::State::Retired,"factory failure or early complete teardown retires");
            check(!f.owner.retainsText(),"retired storage cleared");
        } else {
            check(began,"adverse callback scenario begins");f.owner.tick(true,true);
            if(m==FailedInvoke || m==CloseInInvoke)f.owner.tick(true,true);
            check(f.owner.state()==NativePageOwner::State::Retired,"adverse scenario drains to retired");
            check(shutdowns-oldShutdowns==(m==GoneInInvoke?0u:1u),"no duplicate shutdown or shutdown of already gone movie");
            if(m==EarlyClose)check(invokes==oldInvokes,"early close never delivers text");
        }
    }
    mode=Normal;
    using R=NativePageOwner::CommandResult;
    { Fixture f;
      check(!f.owner.bindCommandSession(55),"idle owner cannot bind commands");
      check(f.begin(),"command gates begin");
      check(!f.owner.bindCommandSession(55),"waiting owner cannot bind commands");
      f.owner.tick(true,true);
      check(!f.owner.bindCommandSession(0)&&f.owner.bindCommandSession(55),"open owner binds nonzero command session");
      check(!f.owner.bindCommandSession(55)&&!f.owner.bindCommandSession(56),"command identity cannot be rebound");
      const unsigned oldInvokes=invokes;
      check(f.owner.command(54,PageCommand::Close,true,true)==R::Refused,"old session rejected by owner");
      check(f.owner.command(55,static_cast<PageCommand>(99),true,true)==R::Refused,"invalid action refused");
      check(f.owner.command(55,PageCommand::Next,true,false)==R::Refused,"unsafe command refused");
      threadId=8;check(f.owner.command(55,PageCommand::Next,true,true)==R::Refused,"wrong-thread command refused");threadId=7;
      check(invokes==oldInvokes,"refused commands issue no native calls");
      check(f.owner.command(55,PageCommand::Next,true,true)==R::Accepted,"normal next accepted");
      commandKey=37;check(f.owner.command(55,PageCommand::Previous,true,true)==R::Accepted,"normal previous accepted");commandKey=39;
      const unsigned oldShutdowns=shutdowns;
      check(f.owner.command(55,PageCommand::Next,false,true)==R::Stop,"gameplay transition requests cancellation");
      check(shutdowns==oldShutdowns,"transition cancellation deferred");
      check(f.owner.command(55,PageCommand::Next,true,true)==R::Refused,"cancelled owner rejects more commands");
      f.owner.tick(true,true);check(f.owner.state()==NativePageOwner::State::Retired,"transition teardown completes");
    }
    for(CommandMode cm:{PlainCommand,CommandCloseCallback,CommandFails,CommandGone,CommandResourceGone}){
        commandMode=cm;Fixture f;check(f.begin(),"command lifecycle scenario begins");
        f.owner.tick(true,true);check(f.owner.bindCommandSession(55),"command lifecycle session bound");
        const unsigned oldShutdowns=shutdowns;
        commandKey=cm==PlainCommand?98:39;
        const auto action=cm==PlainCommand?PageCommand::Close:PageCommand::Next;
        check(f.owner.command(55,action,true,true)==R::Stop,"close/failure/teardown stops draining");
        check(shutdowns==oldShutdowns,"command does not shut down inline");
        const unsigned oldInvokes=invokes;
        check(f.owner.command(55,PageCommand::Next,true,true)==R::Refused,"no command after stop");
        f.owner.tick(true,true);f.owner.tick(true,true);
        check(invokes==oldInvokes,"failed or cancelled command never retried");
        if(cm==CommandResourceGone){
            check(f.owner.state()==NativePageOwner::State::Blocked&&shutdowns==oldShutdowns,"resource anomaly blocks guessed shutdown");
        }else{
            check(f.owner.state()==NativePageOwner::State::Retired,"command termination retires");
            check(shutdowns-oldShutdowns==(cm==CommandGone?0u:1u),"no duplicate shutdown after callback teardown");
        }
    }
    mode=NoReady;
    { Fixture f;ReadinessWatchdog watchdog;
      check(f.begin()&&watchdog.arm(91,100,10,true,true),"missing-ready owner and watchdog start after factory return");
      const unsigned oldInvokes=invokes,oldShutdowns=shutdowns,oldReleases=releases;
      const auto result=watchdog.poll(91,110,f.owner.textAccepted(),true,true);
      check(ReadinessWatchdog::cancels(result),"deadline requests cancellation");
      if(ReadinessWatchdog::cancels(result))f.owner.cancel();
      f.owner.tick(true,false);
      check(invokes==oldInvokes&&shutdowns==oldShutdowns&&releases==oldReleases,"deadline cannot authorize unsafe mutation");
      check(f.owner.retainsText()&&f.owner.state()==NativePageOwner::State::Waiting,"timeout retains waiting owner data");
      check(NativePageOwner::Callback(&movie,"IReader_onASAPIReady",nullptr,0,&f.owner)==0,"late ready callback consumed");
      f.owner.tick(true,true);
      check(invokes==oldInvokes&&shutdowns==oldShutdowns+1,"late ready cannot deliver text after cancellation");
      check(f.owner.state()==NativePageOwner::State::Retired&&!f.owner.releaseLease(true),"timeout shutdown still waits for resource finalization");
      check(f.owner.resourceDestroyed(&resource)&&f.owner.releaseLease(true),"confirmed resource cleanup permits normal lease release");
    }
    mode=Normal;
    for(unsigned failure=0;failure<3;++failure){
        Fixture f;OwnerEvents events(f.owner,7);adapter=&events;
        check(f.begin(),"native event adapter begins owned page");adapter=nullptr;
        using namespace PocketSecretaryNativeHooks;
        Notice unregister{Kind::Unregister,&resource};unregister.count=1;
        unregister.args[0]=reinterpret_cast<uintptr_t>(&movie);
        readable=failure!=1;cleanupReads=0;
        events.observe(unregister,true,8,readCleanup);
        check(cleanupReads==0,"foreign-thread notice does not read movie");
        events.observe(unregister,true,7,readCleanup);
        const unsigned reads=cleanupReads;
        check(reads==2,"unregister snapshots both fields before native operation");
        unregister.completed=failure!=2;
        events.observe(unregister,false,7,readCleanup);
        check(cleanupReads==reads,"completion never rereads destroyed movie fields");
        if(failure){
            check(events.failed()&&f.owner.state()==NativePageOwner::State::Blocked,"incomplete or unreadable cleanup blocks lifetime mutation");
            const auto calls=shutdowns;f.owner.cancel();f.owner.tick(false,true);
            check(shutdowns==calls&&!f.owner.releaseLease(true),"failed cleanup retains ownership without guessed shutdown");
        }else{
            check(f.owner.state()==NativePageOwner::State::Retired&&!f.owner.releaseLease(true),"unregister completion still retains archive");
            Notice resourceEnd{Kind::ResourceDestroy,&resource};resourceEnd.completed=true;
            events.observe(resourceEnd,false,7,readCleanup);
            check(f.owner.releaseLease(true),"resource completion allows owned archive release");
            const unsigned beforeReuse=cleanupReads;
            events.observe(unregister,true,7,readCleanup);events.observe(unregister,false,7,readCleanup);
            events.observe(resourceEnd,false,7,readCleanup);
            check(!events.failed()&&cleanupReads==beforeReuse&&f.owner.state()==NativePageOwner::State::Retired,
                  "retired pointer reuse cannot become a new owned cleanup");
        }
    }
    readable=true;
    std::printf("PASS: %u combined x86 owner checks; fake engine only.\n",checks);
}
