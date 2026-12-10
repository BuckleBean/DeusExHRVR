#pragma once
// Injected native asset ownership; addresses are supplied by the runtime adapter.
// The eventual adapter must establish serialized access and a real cache key.
#include <cstdint>

namespace SecretaryExperiment {
struct LeaseApi {
    void* (__cdecl* lookup)(std::uint32_t);       // candidate native 0x5A7120
    void (__cdecl* retain)(void**);              // candidate native 0x5A6A50
    bool (__cdecl* settled)(void*);              // candidate native 0x5A6A70
    int (__cdecl* release)(void**);              // candidate native 0x5A6E40
};

class CachedAssetLease {
    LeaseApi api_;
    void* handle_{};
    unsigned thread_{};
    bool busy_{};
    bool usedByMovie_{};
    bool movieGone_{};
    bool resourceGone_{};
public:
    explicit CachedAssetLease(LeaseApi api):api_(api){}
    CachedAssetLease(const CachedAssetLease&)=delete;
    CachedAssetLease& operator=(const CachedAssetLease&)=delete;
    // Deliberately no native release in destructor: its thread/lifetime would be
    // unproven. The adapter must explicitly release, or retain until safe teardown.
    bool acquire(std::uint32_t key,unsigned thread,bool serialized) {
        if(handle_||busy_||!serialized||!thread)return false;
        busy_=true;
        void* candidate=api_.lookup(key);
        if(candidate)api_.retain(&candidate);
        handle_=candidate;
        thread_=candidate?thread:0;
        usedByMovie_=movieGone_=resourceGone_=false;
        busy_=false;
        return candidate!=nullptr;
    }
    bool settled(unsigned thread) {
        // Native predicate returns true for null; never forward null here.
        if(!handle_||busy_||thread!=thread_)return false;
        busy_=true;
        bool result=api_.settled(handle_);
        busy_=false;
        return result; // Adapter must ALSO resolve/validate descriptor, not "loaded".
    }
    bool attachMovie(unsigned thread) {
        if(!handle_||busy_||usedByMovie_||thread!=thread_)return false;
        usedByMovie_=true;
        return true;
    }
    // Adapter validates page/resource generation before reporting these events.
    void movieUnregistered(unsigned thread) {
        if(handle_&&usedByMovie_&&thread==thread_&&!busy_)movieGone_=true;
    }
    void resourceDestroyed(unsigned thread) {
        if(handle_&&usedByMovie_&&thread==thread_&&!busy_)resourceGone_=true;
    }
    bool release(unsigned thread,bool serialized) {
        if(!handle_||busy_||!serialized||thread!=thread_)return false;
        if(usedByMovie_&&(!movieGone_||!resourceGone_))return false;
        busy_=true;
        // 0x81F130 uses a distinct pending-request cancellation function. This
        // cached-only owner has not adopted that contract; do not silently route
        // a pending load through the completed-asset release boundary.
        if(!api_.settled(handle_)){busy_=false;return false;}
        // A native release may leave the shared handle nonnull if another owner
        // remains. Our ownership is nevertheless consumed exactly once.
        void* releasing=handle_;
        api_.release(&releasing);
        handle_=nullptr;
        thread_=0;
        busy_=false;
        return true;
    }
    bool owns()const{return handle_!=nullptr;}
};
}
