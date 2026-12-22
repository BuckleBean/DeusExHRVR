#pragma once
#include "FailureLog.h"

namespace InteractionFailureLog {
// Called only when the whole search fails. Empty candidate lists are valid.
// The threshold and counter are independent of whether logging is enabled.
inline void failed(const char* reason,unsigned& faults,bool& enabled) noexcept {
    if(++faults>=3)enabled=false;
    if(!DiagnosticOptions::runtime)return;
    const auto now=GetTickCount64();
    FailureLog::record("contact search failed",reason,0,faults,now,now);
    if(!enabled)FailureLog::record("contact targeting disabled until restart",reason,0,faults,now,now);
}
}
