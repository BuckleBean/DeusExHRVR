#pragma once
#include "NativePageOwner.h"
#include "../PocketSecretaryNativeHooks.h"
#include <array>

namespace SecretaryExperiment {
// Single-thread adapter for one retained owner. Read cleanup fields BEFORE the
// native unregister call; acknowledge only after that same invocation completes.
// This is lifetime observation, not permission to create/update/destroy a page.
class OwnerEvents {
    using Notice=PocketSecretaryNativeHooks::Notice;
    using Kind=PocketSecretaryNativeHooks::Kind;
    struct Pending {const Notice* call{};void* movie{};bool input{},gfx{};};
    NativePageOwner& owner_;
    std::array<Pending,16> pending_{};
    void* movie_{};
    void* resource_{};
    unsigned thread_{};
    bool failed_{};
    bool unregisterComplete_{},resourceComplete_{};
    const Notice* constructorCall_{};
public:
    using Read=bool(*)(uintptr_t,std::uint32_t&);
    explicit OwnerEvents(NativePageOwner& owner,unsigned thread):owner_(owner),thread_(thread){}
    bool failed()const{return failed_;}
    bool omit(void* movie,unsigned thread)const{
        return !failed_&&thread==thread_&&owner_.omitControllers(movie);
    }
    void observe(const Notice& n,bool entering,unsigned thread,Read read) noexcept {
        // Do not touch mutable owner state from a foreign thread. The runtime
        // coordinator separately records a cross-thread event as a refusal.
        if(!thread_||thread!=thread_||failed_)return;
        if(n.kind==Kind::Constructor&&entering&&n.count==7){
            if(owner_.claim(n.self,reinterpret_cast<void*>(n.args[3]),
                    reinterpret_cast<PageCallback>(n.args[4]),reinterpret_cast<void*>(n.args[5]))){
                movie_=n.self;resource_=reinterpret_cast<void*>(n.args[3]);constructorCall_=&n;
            }
        }
        if(n.kind==Kind::Constructor&&!entering&&constructorCall_==&n){
            constructorCall_=nullptr;
            if(!n.completed){failed_=true;owner_.invalidate();return;}
        }
        if(n.kind==Kind::Unregister&&n.count==1&&reinterpret_cast<void*>(n.args[0])==movie_&&movie_&&!unregisterComplete_){
            if(entering){
                Pending* slot=nullptr;for(auto& p:pending_)if(!p.call){slot=&p;break;}
                if(!slot){failed_=true;owner_.invalidate();return;}
                std::uint32_t input{},gfx{};
                const auto address=reinterpret_cast<uintptr_t>(movie_);
                const bool valid=read&&address<=UINTPTR_MAX-0x4c;
                *slot={&n,movie_,valid&&read(address+0x10,input)&&input==0,
                    valid&&read(address+0x4c,gfx)&&gfx==0};
            }else{
                for(auto& p:pending_)if(p.call==&n){
                    const auto snapshot=p;p={};
                    if(!n.completed){failed_=true;owner_.invalidate();return;}
                    if(!owner_.unregistered(snapshot.movie,snapshot.input,snapshot.gfx))failed_=true;
                    else unregisterComplete_=true;
                    return;
                }
                failed_=true;owner_.invalidate();
            }
        }
        if(n.kind==Kind::ResourceDestroy&&!entering&&n.self==resource_&&resource_&&!resourceComplete_){
            if(!n.completed){failed_=true;owner_.invalidate();return;}
            resourceComplete_=true;owner_.resourceDestroyed(resource_);
        }
    }
};
}
