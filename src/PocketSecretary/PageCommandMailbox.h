#pragma once
#include "PageCommand.h"
#include <array>
#include <mutex>
#include <limits>

namespace SecretaryExperiment {
// Transfers values, never movie pointers. begin/end/take belong to one game-thread
// consumer. post may run on another thread. No native API runs with this mutex held.
// Publish the returned token with input ownership; never replace an event's old
// token with the latest token. After take, consumer must revalidate owner state.
class PageCommandMailbox {
public:
    enum class Post { Accepted, Stale, Duplicate, Closing, Overflow, Invalid };
    enum class Kind { Empty, Command, Cancel };
    struct Item { Kind kind=Kind::Empty;std::uint64_t token{};PageCommand command{};std::uint64_t queuedAt{}; };
private:
    std::mutex mutex_;
    struct Entry {PageCommand command{};std::uint64_t queuedAt{};};
    std::array<Entry,8> queue_{};
    std::uint64_t serial_{},owner_{},lastEvent_{};
    std::size_t head_{},count_{};
    bool terminal_{},cancelPending_{};
public:
    std::uint64_t begin(){
        std::lock_guard<std::mutex> lock(mutex_);
        if(owner_ || serial_==std::numeric_limits<std::uint64_t>::max())return 0;
        owner_=++serial_;lastEvent_=0;head_=count_=0;terminal_=cancelPending_=false;
        return owner_;
    }
    bool end(std::uint64_t token){
        std::lock_guard<std::mutex> lock(mutex_);
        if(!token || token!=owner_)return false;
        owner_=0;head_=count_=0;terminal_=cancelPending_=false;return true;
    }
    Post post(std::uint64_t token,std::uint64_t event,PageCommand command,std::uint64_t queuedAt=0){
        std::lock_guard<std::mutex> lock(mutex_);
        if(!token || token!=owner_)return Post::Stale;
        if(command!=PageCommand::Previous && command!=PageCommand::Next && command!=PageCommand::Close)return Post::Invalid;
        if(!event || event<=lastEvent_)return Post::Duplicate;
        if(terminal_)return Post::Closing;
        lastEvent_=event;
        if(command==PageCommand::Close){
            head_=0;count_=1;queue_[0]={command,queuedAt};terminal_=true;
            return Post::Accepted;
        }
        if(count_==queue_.size()){
            head_=count_=0;terminal_=cancelPending_=true;
            return Post::Overflow; // Request owner cancellation, never silently lose a page turn.
        }
        queue_[(head_+count_)%queue_.size()]={command,queuedAt};++count_;
        return Post::Accepted;
    }
    bool pending(std::uint64_t token){
        std::lock_guard<std::mutex> lock(mutex_);
        return token&&token==owner_&&(count_||cancelPending_);
    }
    Item take(std::uint64_t token){
        std::lock_guard<std::mutex> lock(mutex_);
        if(!token || token!=owner_)return {};
        if(cancelPending_){cancelPending_=false;return {Kind::Cancel,owner_,{}};}
        if(!count_)return {};
        const auto command=queue_[head_];head_=(head_+1)%queue_.size();--count_;
        return {Kind::Command,owner_,command.command,command.queuedAt};
    }
};
}
