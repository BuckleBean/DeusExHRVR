#pragma once
#include <atomic>
#include <cstdint>
#include <limits>

// Game-thread ownership. Render code must consume a copied presentation snapshot,
// never this object or its owner pointer. Timestamps are not session identities.
namespace ReaderSession {
// The only reader identity shared with the depth and clear hooks. Zero is
// inactive. An odd number cannot be a DeviceScreen tag (low eight bits zero).
inline std::atomic<std::uint32_t> depthTag{};
enum class Source { None, Controller, Independent };
struct State {
    Source source=Source::None;
    void* owner{};
    std::uint64_t generation{},openedAt{};
    int kind{};
    bool left{};
};
class Owner {
    State state_{};
    std::uint64_t serial_{};
public:
    const State& state()const{return state_;}
    std::uint64_t open(Source source,void* owner,int kind,bool left,std::uint64_t now){
        if(source==Source::None||!owner||(kind!=1&&kind!=2)||serial_==std::numeric_limits<std::uint64_t>::max())return 0;
        state_={source,owner,++serial_,now,kind,left};return state_.generation;
    }
    bool matches(Source source,void* owner,std::uint64_t generation)const{
        return owner&&generation&&state_.source==source&&state_.owner==owner&&state_.generation==generation;
    }
    bool close(Source source,void* owner,std::uint64_t generation){
        if(!matches(source,owner,generation))return false;
        state_={};return true;
    }
};
}
