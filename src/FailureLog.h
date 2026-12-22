#pragma once
#include "DiagnosticOptions.h"
#include "FailureFile.h"
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>

// Rare, process-lifetime game events. The callback publishes a bounded copy.
// Only the pool worker touches the file or waits for another writer.
namespace FailureLog {
struct Event {
    uint64_t tick{},elapsed{},item{},count{};
    const char* feature{}; // static labels only
    char reason[128]{};
    std::atomic<bool> ready{};
};
inline constexpr unsigned Limit=256;
inline Event events[Limit]{};
inline std::atomic<unsigned> issued{};
inline unsigned written{};
inline SRWLOCK drainLock=SRWLOCK_INIT;
inline wchar_t path[MAX_PATH]{};
inline std::atomic<PTP_WORK> worker{};
inline void CALLBACK drain(PTP_CALLBACK_INSTANCE,void*,PTP_WORK) noexcept {
    AcquireSRWLockExclusive(&drainLock);
    while(written<Limit&&events[written].ready.load()){
        const auto& e=events[written++];
        FailureFile::append(path,"[%llu] game pid=%lu %s reason=%s item=%llu count=%llu elapsedMs=%llu\r\n%s",
            e.tick,GetCurrentProcessId(),e.feature,e.reason,e.item,e.count,e.elapsed,
            written==Limit?"Game failure log limit reached for this process\r\n":"");
    }
    ReleaseSRWLockExclusive(&drainLock);
}
// Called from initial configuration or a live developer save, before events.
// The worker and its storage live as long as the game hooks.
inline void prepare(const wchar_t* name=L"DeusExHRVR-failures.log") noexcept {
    if((!DiagnosticOptions::failures&&!DiagnosticOptions::runtime)||worker.load())return;
    const auto n=GetFullPathNameW(name,MAX_PATH,path,nullptr);
    if(n&&n<MAX_PATH)worker=CreateThreadpoolWork(drain,nullptr,nullptr);
}
enum class Kind { Failure, Detail };
inline void record(const char* feature,const char* reason,uint64_t item,uint64_t count,
                   uint64_t now,uint64_t since,Kind kind=Kind::Failure) noexcept {
    const bool enabled=kind==Kind::Detail ? DiagnosticOptions::runtime.load() : DiagnosticOptions::failures.load();
    if(!enabled)return;
    const auto job=worker.load();
    if(!job||issued.load()>=Limit)return;
    const unsigned i=issued.fetch_add(1);
    if(i>=Limit)return;
    auto& e=events[i];
    e.tick=now;e.elapsed=now>=since?now-since:0;e.item=item;e.count=count;e.feature=feature;
    for(size_t j=0;j+1<sizeof(e.reason)&&reason[j];++j)e.reason[j]=reason[j];
    e.ready.store(true);
    SubmitThreadpoolWork(job);
}
}
