#pragma once
#include "NativeContext.h"

namespace SecretaryExperiment {
// A callback-free archive request owns one reference. A page acquires a separate
// CachedAssetLease before the request is released. Never release a pending load
// through the settled-release API, and never call native APIs from a destructor.
class ReaderArtwork {
public:
    using Callback=void(__cdecl*)(void*,void*,uint32_t,void*);
    using Cleanup=void(__cdecl*)(void*,void*);
    using Request=void*(__cdecl*)(const char*,Callback,void*,uint32_t,void**,Cleanup,void*,uint32_t,uint32_t);
    struct Api {Request request{};bool(__cdecl* settled)(void*){};int(__cdecl* release)(void**){};unsigned(*thread)(){};};
    enum class State { Idle, Loading, Ready, Failed, Released };
private:
    NativeContext context_;Api api_;unsigned creator_{};void* handle_{};
    uint32_t descriptor_{};State state_=State::Idle;bool busy_{};
    bool allowed(bool safe)const{return safe&&!busy_&&creator_&&api_.thread&&api_.thread()==creator_;}
public:
    ReaderArtwork(NativeContext context,Api api,unsigned creator):context_(context),api_(api),creator_(creator){}
    ReaderArtwork(const ReaderArtwork&)=delete;
    State state()const{return state_;}
    bool owns()const{return handle_!=nullptr;}
    uint32_t descriptor()const{return state_==State::Ready?descriptor_:0;}
    bool begin(bool enabled,bool safe){
        if(!enabled||state_!=State::Idle||!allowed(safe)||!api_.request||!api_.settled||!api_.release||!context_.prefix())return false;
        busy_=true;
        // Literal remains alive through asynchronous use; no helper callback can
        // overwrite another user's cleanup callback on a shared cache hit.
        handle_=api_.request("pc-w\\ebook_a.drm",nullptr,nullptr,0,nullptr,nullptr,nullptr,0,1);
        state_=handle_?State::Loading:State::Failed;busy_=false;return handle_!=nullptr;
    }
    bool poll(bool safe){
        if(!allowed(safe)||!handle_||(state_!=State::Loading&&state_!=State::Ready))return false;
        busy_=true;const bool settled=api_.settled(handle_);busy_=false;
        if(!settled)return false;
        uint32_t entry{},flags{};
        const bool valid=context_.image<=UINT32_MAX-(0x19806e8-0x400000+9719*4+3)&&
            context_.read(context_.va(0x19806e8)+9719*4,entry)&&context_.field(entry,4,flags)&&
            !(flags&255)&&entry<=UINT32_MAX-0x10&&context_.descriptor(entry+0x10);
        if(!valid){state_=State::Failed;descriptor_=0;return false;}
        descriptor_=entry+0x10;state_=State::Ready;return true;
    }
    bool handoff(CachedAssetLease& page,bool safe){
        if(state_!=State::Ready||!allowed(safe)||!poll(safe))return false;
        return page.acquire(0xcdde518e,creator_,true)&&page.settled(creator_);
    }
    bool release(bool safe){
        if(!allowed(safe)||!handle_)return false;
        busy_=true;
        if(!api_.settled(handle_)){busy_=false;return false;}
        auto* releasing=handle_;api_.release(&releasing);handle_=nullptr;
        descriptor_=0;state_=State::Released;busy_=false;return true;
    }
};
}
