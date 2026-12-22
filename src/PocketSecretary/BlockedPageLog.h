#pragma once
#include "../FailureLog.h"

namespace SecretaryExperiment::BlockedPageLog {
// The main-thread capture ledger publishes a confirmed page once. A blocked
// owner prevents take(), so waiting for a submitLoaded call would miss it.
// Report a persistent block only when diagnostics are enabled.
inline bool (*requested)(bool loot){};
inline uint64_t page{},since{},refused{};
// Preserve the first local cause across a late opt-in. No message text,
// game pointers or native owner are retained by this diagnostic.
inline char firstCause[128]{};
inline bool announced{};
inline void blocked(uint64_t generation,const char* reason) noexcept {
    if(page)return;
    page=generation;since=GetTickCount64();
    for(size_t i=0;i+1<sizeof(firstCause)&&reason[i];++i)firstCause[i]=reason[i];
    if(DiagnosticOptions::failures){
        FailureLog::record("page Blocked until restart",firstCause,page,1,since,since);
        announced=true;
    }
}
inline void ready(bool loot,bool full) noexcept {
    if(!page||(requested&&!requested(loot)))return;
    if(!announced&&DiagnosticOptions::failures){
        FailureLog::record("page still Blocked",firstCause,page,1,GetTickCount64(),since);
        announced=true;
    }
    if(!DiagnosticOptions::runtime)return;
    // Leave room for other failure records even over many world resets.
    ++refused;
    if(refused>64&&(refused&(refused-1))!=0)return;
    FailureLog::record(refused>64?"page refusal total":"page opening refused",full?"Blocked and ready queue full":
        loot?"Blocked loot pickup":"Blocked world pickup",page,refused,GetTickCount64(),since,FailureLog::Kind::Detail);
}
}
