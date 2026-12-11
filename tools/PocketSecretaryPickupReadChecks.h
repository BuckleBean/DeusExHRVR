#pragma once
#include "../src/PocketSecretary/SecretaryReadEffects.h"
#include <vector>
namespace PickupReadChecks {
using R=SecretaryExperiment::SecretaryReadEffects;
inline R* currentOwner{};inline bool sameWorld=true,safe=true,moveJournal{},transition{},delayCleanup{};
inline std::vector<std::string> order;
inline SecretaryExperiment::NativeReadData data{{0x400000,Read}};
inline R::Identity identity{1,0x120000,0x40000,42};
inline R::Effects effect{{71,72},0x123400};
inline bool Current(const R::Identity& id){return sameWorld&&id.epoch==1&&id.id==42;}
inline bool Safe(){return safe;}
inline bool State(const R::Identity& id,uint32_t& value){uint32_t entry{};return data.journal(id,entry,value);}
inline bool Discover(const R::Identity&,uint32_t id){
    order.push_back("discover"+std::to_string(id));
    Check(!currentOwner->canReleaseDatabase(),"in-flight read effects keep database even before script construction");
    Check(!currentOwner->begin(identity,effect,true,true,7),"read effects cannot reenter from discoveries");return true;
}
inline bool Mark(const R::Identity& id){
    uint32_t entry{},value{};if(!data.journal(id,entry,value))return false;
    order.push_back("mark");Word(entry+4,1);return true;
}
inline void* __fastcall Construct(void* storage,void*,const void* definition,uint32_t mode){
    Check(definition==reinterpret_cast<void*>(0x123400)&&mode==0,"native read-script constructor ABI");
    const SecretaryExperiment::ScriptStorage zero{};
    Check(std::memcmp(storage,&zero,sizeof(zero))==0,"read-script storage is the native 16-byte value");
    order.push_back("construct");return storage;
}
inline void __fastcall Evaluate(void*,void*){
    order.push_back("evaluate");
    if(moveJournal){Word(0x130014,0x150000);Word(0x150000,42);Word(0x150004,2);Word(0x150008,1);}
    if(transition)sameWorld=false;if(delayCleanup)safe=false;
}
inline void __fastcall Destroy(void*,void*){order.push_back("destroy");}
inline R::Api Api(){return {Current,Safe,State,Discover,Mark,
    {reinterpret_cast<SecretaryExperiment::ScriptApi::Construct>(Construct),reinterpret_cast<SecretaryExperiment::ScriptApi::Evaluate>(Evaluate),reinterpret_cast<SecretaryExperiment::ScriptApi::Destroy>(Destroy)}};}
inline void Reset(){
    Fixture();sameWorld=safe=true;moveJournal=transition=delayCleanup=false;order.clear();
    Word(0x120004,0x40000);Word(0x120038,0x130000);Word(0x13000c,1);Word(0x130014,0x140000);
    Word(0x140000,42);Word(0x140004,2);Word(0x140008,1);
    Word(0x1024,1,1);Word(0x1028,0x123400);Word(0x102c,2);Word(0x1030,0x160000);Word(0x160000,71);Word(0x160004,72);
}
inline void Run(){
    Reset();R::Effects copied;
    Check(!data.effects(42,false,copied)&&data.effects(42,true,copied)&&copied.script==0x123400&&copied.discoveries==effect.discoveries,"native read effects require retained database and copy linked IDs");
    Word(0x102c,5000);Check(!data.effects(42,true,copied),"oversized discovery array refuses without truncation");
    Reset();{R owner(Api(),7);currentOwner=&owner;
        Check(!owner.begin(identity,effect,false,true,7)&&order.empty(),"no read effects before confirmed presentation");
        Check(!owner.begin(identity,effect,true,false,7)&&order.empty(),"no script pointers without retained definitions");
        moveJournal=true;
        Check(owner.begin(identity,effect,true,true,7)&&owner.state()==R::State::Complete&&!owner.ownsTemporary(),"discoveries and optional native script complete");
        Check(owner.canReleaseDatabase(),"completed script allows database release");
        Check(order==std::vector<std::string>({"discover71","discover72","construct","evaluate","mark","destroy"}),"native effect order and mark-before-destroy preserved");
        uint32_t old{},fresh{};data.reader.word(0x140004,4,old);data.reader.word(0x150004,4,fresh);
        Check(old==2&&fresh==1,"final read write re-resolves moved journal storage");
        Check(!owner.begin(identity,effect,true,true,7),"completed effects are never repeated by the page");}
    Reset();{R owner(Api(),7);currentOwner=&owner;Word(0x140004,1);
        Check(owner.begin(identity,effect,true,true,7)&&owner.state()==R::State::AlreadyRead&&order.empty(),"native read state suppresses all duplicate effects");}
    Reset();{R owner(Api(),7);currentOwner=&owner;R::Effects plain;
        Check(owner.begin(identity,plain,true,true,7)&&order==std::vector<std::string>({"mark"}),"no-script secretary still becomes read");}
    Reset();{R owner(Api(),7);currentOwner=&owner;transition=true;
        Check(!owner.begin(identity,effect,true,true,7)&&owner.state()==R::State::Interrupted&&!owner.ownsTemporary(),"world transition prevents read write but cleans native temporary");
        Check(order.back()=="destroy"&&order[order.size()-2]=="evaluate","interrupted script is not marked read or retried");}
    Reset();{R owner(Api(),7);currentOwner=&owner;delayCleanup=true;
        Check(!owner.begin(identity,effect,true,true,7)&&owner.state()==R::State::CleanupPending&&owner.ownsTemporary(),"lost mutation window retains script storage for safe cleanup");
        Check(!owner.canReleaseDatabase(),"deferred script cleanup prevents database release");
        safe=true;Check(!owner.cleanup(8)&&owner.cleanup(7)&&owner.state()==R::State::Interrupted,"only creator thread completes deferred cleanup");}
}
}
