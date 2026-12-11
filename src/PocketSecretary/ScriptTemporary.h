#pragma once
#include <cstdint>

namespace SecretaryExperiment {
// Separate from GFx MovieValue. See script-value-abi-findings.md.
struct ScriptStorage { std::uint32_t opaque[4]{}; };
static_assert(sizeof(ScriptStorage)==16 && alignof(ScriptStorage)==4);
struct ScriptApi {
    using Construct=void* (__thiscall*)(void*,const void*,std::uint32_t);
    using Evaluate=void (__thiscall*)(void*);
    using Destroy=void (__thiscall*)(void*);
    Construct construct;
    Evaluate evaluate;
    Destroy destroy;
};
class ScriptTemporary {
    ScriptApi api_;
    unsigned thread_;
    ScriptStorage storage_{};
    bool active_{},evaluated_{},busy_{};
    bool allowed(unsigned thread,bool safe)const {
        return thread_&&thread==thread_&&safe&&!busy_;
    }
public:
    ScriptTemporary(ScriptApi api,unsigned thread):api_(api),thread_(thread){}
    ScriptTemporary(const ScriptTemporary&)=delete;
    ScriptTemporary& operator=(const ScriptTemporary&)=delete;
    // No implicit native destructor: coordinator must explicitly destroy once
    // after marking read, while definition/runtime ownership still survives.
    bool construct(const void* definition,bool leaseValid,unsigned thread,bool safe,bool enabled) {
        if(!enabled||!definition||!leaseValid||active_||!allowed(thread,safe)||
           !api_.construct||!api_.evaluate||!api_.destroy)return false;
        storage_={};
        busy_=true;
        api_.construct(&storage_,definition,0);
        active_=true;evaluated_=false;busy_=false;
        return true;
    }
    // True means the call returned, NOT that VM effects succeeded. No result flag
    // exists in the verified caller. Do not automatically retry this temporary.
    bool evaluate(unsigned thread,bool safe) {
        if(!active_||evaluated_||!allowed(thread,safe))return false;
        busy_=true;evaluated_=true;
        api_.evaluate(&storage_);
        busy_=false;return true;
    }
    // A world transition does not waive cleanup. Adapter must retain native
    // runtime/definition lifetime and a safe thread boundary through this call.
    bool destroy(unsigned thread,bool safe) {
        if(!active_||!allowed(thread,safe))return false;
        busy_=true;
        api_.destroy(&storage_);
        active_=false;busy_=false;return true;
    }
    bool owns()const{return active_;}
};
}
