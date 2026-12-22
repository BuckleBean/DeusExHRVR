#pragma once
#include "../FailureLog.h"

namespace SecretaryExperiment::BlockedPageLog {
// The main-thread capture ledger publishes a confirmed page once. A blocked
// owner prevents take(), so waiting for a submitLoaded call would miss it.
// Keep only the generation, elapsed time and count. No message data.
inline bool (*requested)(bool loot){};
inline uint64_t page{},since{},refused{};
inline void blocked(uint64_t generation,const char* reason) noexcept {
    if(!DiagnosticOptions::runtime||page)return;
    page=generation;since=GetTickCount64();
    FailureLog::record("page Blocked until restart",reason,page,1,since,since);
}
inline void ready(bool loot,bool full) noexcept {
    if(!DiagnosticOptions::runtime||!page||(requested&&!requested(loot)))return;
    ++refused;
    FailureLog::record("page opening refused",full?"Blocked and ready queue full":
        loot?"Blocked loot pickup":"Blocked world pickup",page,refused,GetTickCount64(),since);
}
}
