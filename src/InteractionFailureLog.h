#pragma once
#include "FailureLog.h"

namespace InteractionFailureLog {
// Keep both results until cleanup finishes. A failed search can also fail to clean up.
struct ContactFaults {
    bool search{},cleanup{};
    static constexpr const char* cleanupReason="cleanup exception, shape may not have been returned";

    void pushDisabled(bool weapon,unsigned point) const noexcept {
        const auto now=GetTickCount64();
        const char* reason=!cleanup ? "search exception" : !search ? cleanupReason :
            "search and cleanup exceptions, shape may not have been returned";
        FailureLog::record(weapon ? "pushing disabled until restart (weapon point)" :
                                    "pushing disabled until restart (hand)",
                           reason,point,1,now,now,FailureLog::Kind::Failure);
    }

    void reportCarry() const noexcept {
        if((!search&&!cleanup)||!DiagnosticOptions::failures.load())return;
        // Pickups retry. Reserve at most one event per kind per launch while enabled.
        static std::atomic<bool> searchReported{},cleanupReported{};
        const auto now=GetTickCount64();
        if(search&&!searchReported.exchange(true))
            FailureLog::record("carry contact","search exception",0,1,now,now,FailureLog::Kind::Failure);
        if(cleanup&&!cleanupReported.exchange(true))
            FailureLog::record("carry contact",cleanupReason,0,1,now,now,FailureLog::Kind::Failure);
    }
};

// Called only when the whole search fails. Empty candidate lists are valid.
// The threshold and counter are independent of whether logging is enabled.
inline void failed(const char* reason,unsigned& faults,bool& enabled) noexcept {
    if(++faults>=3)enabled=false;
    const auto now=GetTickCount64();
    FailureLog::record("contact search failed",reason,0,faults,now,now,FailureLog::Kind::Detail);
    if(faults==3)FailureLog::record("contact targeting disabled until restart",reason,0,faults,now,now);
}
}
