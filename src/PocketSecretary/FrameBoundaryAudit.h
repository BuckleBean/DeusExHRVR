#pragma once
#include "../PocketSecretaryNativeHooks.h"
#include <array>
#include <atomic>

namespace SecretaryExperiment {
#if defined(_M_IX86)
// Observations only. Even an entirely clean sample does not grant a native
// mutation permit. No mutex/wait is inserted into native traversal callbacks.
class FrameBoundaryAudit {
public:
    using Kind=PocketSecretaryNativeHooks::Kind;
    static constexpr unsigned count=static_cast<unsigned>(Kind::Count);
    struct Row {unsigned entries{},firstThread{},otherThreads{},depth{},incomplete{},unbalanced{};};
    struct Snapshot {std::array<Row,count> rows{};unsigned foreign{},overlap{};};
private:
    struct Counters {
        std::atomic<unsigned> entries{},firstThread{},otherThreads{},depth{},incomplete{},unbalanced{};
    };
    std::array<Counters,count> rows_{};
    std::atomic<unsigned> foreign_{};
public:
    void observe(Kind kind,bool entering,bool completed,unsigned thread,unsigned expectedThread) noexcept {
        const unsigned index=static_cast<unsigned>(kind);if(index>=count)return;
        auto& row=rows_[index];
        if(entering){
            ++row.entries;++row.depth;
            unsigned unset=0;row.firstThread.compare_exchange_strong(unset,thread);
            if(row.firstThread.load()!=thread)++row.otherThreads;
            if(expectedThread&&thread!=expectedThread)++foreign_;
        }else{
            auto depth=row.depth.load();
            while(depth&&!row.depth.compare_exchange_weak(depth,depth-1)){}
            if(!depth)++row.unbalanced;
            if(!completed)++row.incomplete;
        }
    }
    // Called before recording FrameBegin entry. A nested call still sees the
    // enclosing FrameBegin depth. Atomic snapshots are diagnostic, not locks.
    Snapshot snapshot()const noexcept {
        Snapshot result;result.foreign=foreign_.load();
        for(unsigned i=0;i<count;++i){
            const auto& row=rows_[i];auto& out=result.rows[i];
            out={row.entries.load(),row.firstThread.load(),row.otherThreads.load(),row.depth.load(),row.incomplete.load(),row.unbalanced.load()};
            result.overlap+=out.depth;
        }
        return result;
    }
};
#endif
}
