#pragma once
#include "NativeReadData.h"
#include "ScriptTemporary.h"
namespace SecretaryExperiment {
// One durable attempt per page. Native journal state remains authoritative.
// Retained email/script definitions must outlive this object and its temporary.
class SecretaryReadEffects {
public:
    using Identity=NativeReadData::Identity;using Effects=NativeReadData::Effects;
    enum class State { Idle, InFlight, Complete, AlreadyRead, Missing, Interrupted, CleanupPending, Uncertain };
    struct Api {
        bool (*current)(const Identity&);
        bool (*safe)();
        bool (*readState)(const Identity&,uint32_t&);
        bool (*discover)(const Identity&,uint32_t);
        bool (*markRead)(const Identity&); // Re-resolve the entry; never a saved pointer.
        ScriptApi script;
    };
private:
    Api api_;unsigned thread_;ScriptTemporary temporary_;
    State state_=State::Idle,outcome_=State::Idle;
    void finish(State outcome){
        outcome_=outcome;
        if(temporary_.owns()){
            state_=State::CleanupPending;
            if(!api_.safe()||!temporary_.destroy(thread_,true))return;
        }
        state_=outcome_;
    }
    bool current(const Identity& id)const{return api_.safe()&&api_.current(id);}
public:
    SecretaryReadEffects(Api api,unsigned thread):api_(api),thread_(thread),temporary_(api.script,thread){}
    SecretaryReadEffects(const SecretaryReadEffects&)=delete;
    State state()const{return state_;}
    bool ownsTemporary()const{return temporary_.owns();}
    bool canReleaseDatabase()const{return !temporary_.owns()&&state_!=State::InFlight&&state_!=State::Uncertain;}
    bool begin(const Identity& identity,const Effects& effects,bool presented,bool retainedEmailDatabase,unsigned thread){
        if(state_!=State::Idle||!presented||!retainedEmailDatabase||!thread_||thread!=thread_||
           !api_.current||!api_.safe||!api_.readState||!api_.discover||!api_.markRead||!current(identity))return false;
        uint32_t read{};
        if(!api_.readState(identity,read)){state_=State::Missing;return false;}
        if(read==1){state_=State::AlreadyRead;return true;}
        state_=State::InFlight; // Before discovery or script calls can reenter.
        try{
            for(const auto id:effects.discoveries){
                if(!current(identity)||!api_.discover(identity,id)){finish(State::Interrupted);return false;}
            }
            if(effects.script){
                if(!current(identity)||!temporary_.construct(reinterpret_cast<void*>(effects.script),true,thread_,true,true)){
                    finish(State::Interrupted);return false;
                }
                if(!current(identity)||!temporary_.evaluate(thread_,true)){finish(State::Interrupted);return false;}
            }
            if(!current(identity)||!api_.readState(identity,read)||!current(identity)||
               (read!=1&&!api_.markRead(identity))){finish(State::Interrupted);return false;}
            // Matches 6B3E9F/6B3EAA: mark read BEFORE script-value destruction.
            finish(State::Complete);return state_==State::Complete;
        }catch(...){
            // C++ observer/test faults only; this is not access-violation recovery.
            // A partial native operation is never automatically retried.
            state_=State::Uncertain;return false;
        }
    }
    bool cleanup(unsigned thread){
        if(thread!=thread_||state_!=State::CleanupPending||!api_.safe())return false;
        try{if(!temporary_.destroy(thread_,true))return false;state_=outcome_;return true;}
        catch(...){state_=State::Uncertain;return false;}
    }
};
}
