#pragma once
#include <cstdint>

namespace SecretaryExperiment {
// One-shot, serialized game-thread policy. No engine calls, clock reads or frees.
// Monitor successful initial text delivery after factory return, not user reading time.
class ReadinessWatchdog {
public:
    enum class Result { Ignored, Waiting, Ready, Timeout, Disabled, InvalidClock };
private:
    std::uint64_t session_{},start_{},last_{},limit_{};
    Result result_=Result::Ignored;
public:
    bool arm(std::uint64_t session,std::uint64_t now,std::uint64_t duration,
             bool enabled,bool clockValid){
        if(session_ || !session || !duration || !enabled || !clockValid)return false;
        session_=session;start_=last_=now;limit_=duration;result_=Result::Waiting;return true;
    }
    Result poll(std::uint64_t session,std::uint64_t now,bool initialized,
                bool enabled,bool clockValid){
        if(!session || session!=session_)return Result::Ignored;
        if(result_!=Result::Waiting)return result_;
        if(!enabled)return result_=Result::Disabled;
        if(!clockValid || now<last_)return result_=Result::InvalidClock;
        last_=now;
        // Subtraction avoids overflowing an absolute deadline near UINT64_MAX.
        // Readiness first observed at/after the limit is intentionally too late.
        if(now-start_>=limit_)return result_=Result::Timeout;
        if(initialized)return result_=Result::Ready;
        return result_;
    }
    static bool cancels(Result result){
        return result==Result::Timeout || result==Result::Disabled || result==Result::InvalidClock;
    }
};
}
