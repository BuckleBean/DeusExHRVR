#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

namespace PocketSecretaryHookPlan {
struct Hook {std::uintptr_t address;void* hook;void** original;const char* bytes;std::size_t length;};
// One trampoline per address. When the probe also owns an entry stub, that stub
// forwards to the extension, which receives the SAME original trampoline.
struct Binding {Hook hook{};void** route{};void** alias{};void* extension{};bool extended{};};
class Plan {
    Binding entries_[64]{};
    std::size_t count_{};
    bool valid_=true;
    bool reject(){valid_=false;return false;}
public:
    bool add(const Hook& h,void** route=nullptr,bool extension=false){
        if(!valid_ || !h.address || !h.hook || !h.original || !h.bytes || !h.length || route==h.original)
            return reject();
        for(std::size_t i=0;i<count_;++i){const auto& b=entries_[i];
            if(h.original==b.hook.original || h.original==b.route || h.original==b.alias ||
               (route && (route==b.hook.original || route==b.route || route==b.alias)))return reject();
        }
        for(std::size_t i=0;i<count_;++i){
            auto& b=entries_[i];
            if(b.hook.address!=h.address)continue;
            if(!extension || !b.route || b.extended || h.hook==b.hook.hook ||
               b.hook.length!=h.length || std::memcmp(b.hook.bytes,h.bytes,h.length))
                return reject();
            b.alias=h.original;b.extension=h.hook;b.extended=true;return true;
        }
        if(count_==64)return reject();
        entries_[count_++]={h,route,nullptr,nullptr,extension};return true;
    }
    bool valid()const{return valid_;}
    std::size_t size()const{return count_;}
    const Binding& operator[](std::size_t i)const{return entries_[i];}
    // Call only after every trampoline exists and BEFORE enabling any hook.
    void publish()const{
        for(std::size_t i=0;i<count_;++i){const auto& b=entries_[i];
            if(b.route)*b.route=b.extension?b.extension:*b.hook.original;
            if(b.alias)*b.alias=*b.hook.original;
        }
    }
};
enum class Cleanup { None, Removed, RemovalIncomplete, RetainedDisabled, RetainedActive };
// API operations return bool. Validate the WHOLE plan before changing anything.
// After partial enable, a detour may still be running. Disable owned hooks but
// retain trampolines/routes for process lifetime; never free under that detour.
// Extensions must remain pass-through until Install succeeds, and their storage
// must survive failed startup. This transaction is not a runtime uninstaller.
template<class Api> bool Install(const Plan& plan,Api&& api,Cleanup* cleanup=nullptr){
    if(cleanup)*cleanup=Cleanup::None;
    if(!plan.valid())return false;
    for(std::size_t i=0;i<plan.size();++i)if(!api.matches(plan[i].hook))return false;
    std::size_t created=0;
    for(;created<plan.size();++created)if(!api.create(plan[created].hook))break;
    bool ok=created==plan.size();
    if(ok){
        plan.publish();
        for(std::size_t i=0;i<plan.size();++i)if(!api.queue(plan[i].hook)){ok=false;break;}
    }
    bool applied=false;
    if(ok && plan.size()){applied=true;ok=api.apply();}
    if(!ok){
        bool complete=true;
        while(created){--created;
            const bool done=applied?api.disable(plan[created].hook):api.remove(plan[created].hook);
            if(!done)complete=false;
        }
        if(cleanup)*cleanup=applied?(complete?Cleanup::RetainedDisabled:Cleanup::RetainedActive):
                                  (complete?Cleanup::Removed:Cleanup::RemovalIncomplete);
    }
    return ok;
}
}
