#pragma once
// One-shot native page owner. Runtime adapter supplies validated APIs and boundaries.
#include "CachedAssetLease.h"
#include "ReaderTextDelivery.h"
#include "PageCommandDelivery.h"
#include <cstring>

namespace SecretaryExperiment {
using PageCallback=int(__cdecl*)(void*,const char*,const MovieValue*,unsigned,void*);
struct PageApi {
    using Factory=void*(__thiscall*)(void*,void*,std::uint32_t,unsigned,PageCallback,void*,void*);
    using Shutdown=void(__thiscall*)(void*,unsigned);
    Factory factory{};
    Shutdown shutdown{};
    unsigned(*thread)(){};
    TextApi text{};
};
struct FactoryContext {
    void* manager{};
    void* descriptor{};
    std::uint32_t actorKey{};
    unsigned flag{};
    void* context{};
    bool verified{}; // Caller must validate these real native arguments separately.
};
class NativePageOwner {
public:
    enum class State { Idle, Constructing, Waiting, Delivering, Open, Closing, Retired, Blocked };
    enum class CommandResult { Refused, Accepted, Stop };
private:
    PageApi api_;
    CachedAssetLease& lease_;
    OwnedMessage message_;
    State state_=State::Idle;
    void* movie_{};
    void* resource_{};
    unsigned thread_{};
    unsigned depth_{};
    std::uint64_t commandSession_{};
    bool returned_{},ready_{},cancel_{},gone_{},resourceGone_{},accepted_{};
    bool rightHand_{};
    bool onThread() const {return api_.thread && api_.thread()==thread_;}
    void settle() {
        if(gone_ && returned_ && !depth_ && state_!=State::Blocked){
            state_=State::Retired;
            message_={};
        }
    }
public:
    NativePageOwner(PageApi api,CachedAssetLease& lease):api_(api),lease_(lease){}
    NativePageOwner(const NativePageOwner&)=delete;
    NativePageOwner& operator=(const NativePageOwner&)=delete;
    // No destructor-side native calls. External storage must outlive all native
    // callbacks and the resource observer; this object is never reused for a page.
    static int __cdecl Callback(void* movie,const char* name,const MovieValue*,unsigned,void* token){
        auto* owner=static_cast<NativePageOwner*>(token);
        if(!owner || !name || !owner->onThread() || owner->movie_!=movie || !movie ||
           owner->state_==State::Idle || owner->state_==State::Retired)return -1;
        if(std::strcmp(name,"IReader_onASAPIReady")==0){owner->ready_=true;return 0;}
        if(std::strcmp(name,"IReader_StopInteracting")==0){owner->cancel_=true;return 0;}
        return -1;
    }
    bool begin(const FactoryContext& ctx,OwnedMessage message,bool rightHand,
               bool enabled,bool mutationSafe,unsigned thread){
        if(state_!=State::Idle || !enabled || !mutationSafe || !thread ||
           !ctx.verified || !ctx.manager || !ctx.descriptor || !api_.factory ||
           !api_.shutdown || !api_.thread || api_.thread()!=thread ||
           !lease_.owns() || !lease_.settled(thread))return false;
        thread_=thread;rightHand_=rightHand;message_=std::move(message);
        state_=State::Constructing;
        ++depth_;
        void* result=api_.factory(ctx.manager,ctx.descriptor,ctx.actorKey,ctx.flag,Callback,this,ctx.context);
        --depth_;returned_=true;
        if(state_==State::Blocked)return false;
        if(!movie_ && !result){gone_=true;settle();return false;}
        if(!movie_ || result!=movie_){state_=State::Blocked;return false;}
        state_=State::Waiting;settle();
        return state_!=State::Retired;
    }
    // Constructor entry already receives resource as argument 4. Claim using the
    // arguments, without reading uninitialized movie fields, before calling original.
    bool claim(void* movie,void* resource,PageCallback callback,void* token){
        if(state_!=State::Constructing || movie_ || !movie || !resource ||
           callback!=Callback || token!=this || !onThread() ||
           !lease_.attachMovie(thread_))return false;
        movie_=movie;resource_=resource;return true;
    }
    bool omitControllers(void* movie)const {
        return state_==State::Constructing && movie_==movie && movie && onThread();
    }
    void cancel(){cancel_=true;}
    // An incomplete native lifetime operation cannot be repaired with guessed
    // shutdown/release calls. Retain storage and disable subsequent mutation.
    void invalidate(){state_=State::Blocked;}
    // Bind exactly once to the mailbox/input session, after text acceptance.
    // Consumer must serialize this with native owner lifecycle transitions.
    bool bindCommandSession(std::uint64_t session){
        if(!onThread() || depth_ || state_!=State::Open || cancel_ || gone_ ||
           resourceGone_ || !session || commandSession_)return false;
        commandSession_=session;return true;
    }
    CommandResult command(std::uint64_t session,PageCommand action,
                          bool gameplayAllowed,bool mutationSafe){
        if(!onThread() || depth_ || state_!=State::Open || cancel_ || gone_ ||
           resourceGone_ || !session || session!=commandSession_)return CommandResult::Refused;
        if(action!=PageCommand::Previous && action!=PageCommand::Next &&
           action!=PageCommand::Close)return CommandResult::Refused;
        if(!gameplayAllowed){cancel_=true;return CommandResult::Stop;}
        if(!mutationSafe)return CommandResult::Refused;
        ++depth_;
        const bool ok=DeliverPageCommand(api_.text,movie_,action);
        --depth_;
        // Close requests deferred cancellation even if script omits its callback.
        // Failure can already have produced side effects; never retry it.
        if(!ok || action==PageCommand::Close)cancel_=true;
        settle();
        return cancel_ || gone_ || state_!=State::Open ? CommandResult::Stop : CommandResult::Accepted;
    }
    void tick(bool gameplayAllowed,bool mutationSafe){
        if(!onThread() || depth_ || !returned_ || gone_ || state_==State::Blocked ||
           state_==State::Retired || state_==State::Closing)return;
        if(!gameplayAllowed)cancel_=true;
        if(!mutationSafe)return;
        if(cancel_){
            state_=State::Closing;++depth_;api_.shutdown(movie_,1);--depth_;settle();return;
        }
        if(ready_ && state_==State::Waiting){
            state_=State::Delivering;++depth_;
            const bool ok=DeliverText(api_.text,movie_,message_);
            --depth_;
            if(state_!=State::Blocked && !gone_){
                accepted_=ok;state_=ok?State::Open:State::Waiting;
                if(!ok)cancel_=true;
            }
            settle();
        }
    }
    bool unregistered(void* movie,bool inputCleared,bool gfxCleared){
        if(!movie || movie_!=movie || !onThread() || gone_)return false;
        if(!inputCleared || !gfxCleared){state_=State::Blocked;return false;}
        gone_=true;lease_.movieUnregistered(thread_);settle();return true;
    }
    bool resourceDestroyed(void* resource){
        if(!resource || resource_!=resource || !onThread() || resourceGone_)return false;
        // Verified completion should follow this movie's unregister. If the
        // adapter reports otherwise, do not invoke/shut down a possibly invalid
        // wrapper or let a later event turn the anomaly into apparent success.
        if(!gone_)state_=State::Blocked;
        resourceGone_=true;lease_.resourceDestroyed(thread_);return true;
    }
    bool releaseLease(bool mutationSafe){
        if(!onThread() || depth_ || state_!=State::Retired || !mutationSafe)return false;
        return lease_.release(thread_,true);
    }
    State state()const{return state_;}
    void* movie()const{return movie_;} // only while alive(), on the owning thread
    bool alive()const{return movie_&&!gone_&&!resourceGone_&&state_!=State::Blocked;}
    bool cancelling()const{return cancel_;}
    bool readyToDeliver()const{return ready_&&state_==State::Waiting&&!cancel_;}
    bool textAccepted()const{return accepted_;} // Not a rendering claim.
    bool rightHand()const{return rightHand_;}
    bool retainsText()const{return !message_.title.empty() || !message_.body.empty();}
};
}
