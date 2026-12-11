#pragma once
#include "ReaderArtwork.h"
namespace SecretaryExperiment {
// One callback-free, retained database reference. Script definitions must never
// outlive it. Unlike page ownership, this may be shared across successive reads.
class EmailDatabaseLease {
    NativeContext context_;ReaderArtwork::Api api_;unsigned thread_{};void* handle_{};
    bool attempted_{},ready_{},busy_{};
    bool allowed(bool safe)const{return safe&&!busy_&&thread_&&api_.thread&&api_.thread()==thread_;}
public:
    EmailDatabaseLease(NativeContext context,ReaderArtwork::Api api,unsigned thread):context_(context),api_(api),thread_(thread){}
    EmailDatabaseLease(const EmailDatabaseLease&)=delete;
    bool attempted()const{return attempted_;}
    bool ready()const{return ready_;}
    bool owns()const{return handle_!=nullptr;}
    bool begin(bool enabled,bool safe){
        if(!enabled||attempted_||!allowed(safe)||!context_.prefix()||!api_.request||!api_.settled||!api_.release)return false;
        attempted_=busy_=true;
        handle_=api_.request("pc-w\\email_database.drm",nullptr,nullptr,0,nullptr,nullptr,nullptr,0,1);
        busy_=false;return handle_!=nullptr;
    }
    bool poll(bool safe){
        if(!handle_||!allowed(safe))return false;
        busy_=true;const bool settled=api_.settled(handle_);busy_=false;
        uint32_t name{};
        ready_=settled&&context_.field(reinterpret_cast<uintptr_t>(handle_),0x18,name)&&context_.string(name,"pc-w\\email_database.drm");
        return ready_;
    }
    bool release(bool safe,bool noScriptOwners){
        if(!handle_||!noScriptOwners||!allowed(safe))return false;
        busy_=true;
        if(!api_.settled(handle_)){busy_=false;return false;}
        auto* releasing=handle_;api_.release(&releasing);handle_=nullptr;ready_=false;busy_=false;return true;
    }
};
}
