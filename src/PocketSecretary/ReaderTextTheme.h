#pragma once
#include "ReaderColorAccess.h"

namespace SecretaryExperiment {
// One styling attempt per owner. Caller guarantees wrapper lifetime and serialized
// mutation safety for the entire operation, including injected Get/Set callbacks.
class ReaderTextTheme {
public:
    enum class Result { Refused, NotReadable, Applied, Unchanged, Restored, RestoreFailed };
    static constexpr const char* paths[2]={"_root.IReader_mc.m_title_txt.textColor",
        "_root.IReader_mc.mainText_mc.text_txt.textColor"};
private:
    void* wrapper_{};
    std::uint64_t session_{};
    std::uint32_t original_[2]{};
    bool attempted_{},busy_{},pending_{};
    bool(*guard_)(void*,std::uint64_t){};
    bool live()const{return !guard_||guard_(wrapper_,session_);}
    bool restoreValues(const ColorApi& api){
        bool good=true;
        // Attempt BOTH restorations even if the first fails. A false setter may
        // have mutated the property, so always perform the subsequent readback.
        for(unsigned i=0;i<2;++i){
            if(!live())return false;
            const bool wrote=WriteRGB(api,wrapper_,paths[i],original_[i]);
            std::uint32_t value{};
            const bool read=live()&&ReadRGB(api,wrapper_,paths[i],value);
            good=(wrote&&read&&value==original_[i])&&good;
        }
        pending_=!good;return good;
    }
    static bool valid(const ColorApi& api){return api.get&&api.set&&api.drop;}
public:
    ReaderTextTheme()=default;
    ReaderTextTheme(const ReaderTextTheme&)=delete;
    ReaderTextTheme& operator=(const ReaderTextTheme&)=delete;
    Result apply(const ColorApi& api,void* wrapper,std::uint64_t session,
                 std::uint32_t rgb,bool mutationSafe){
        return apply(api,wrapper,session,rgb,rgb,mutationSafe);
    }
    Result apply(const ColorApi& api,void* wrapper,std::uint64_t session,
                 std::uint32_t title,std::uint32_t body,bool mutationSafe,bool(*guard)(void*,std::uint64_t)=nullptr){
        const std::uint32_t colors[2]={title,body};
        if(attempted_||busy_||!wrapper||!session||!mutationSafe||title>0xFFFFFF||body>0xFFFFFF||!valid(api))return Result::Refused;
        attempted_=busy_=true;wrapper_=wrapper;session_=session;guard_=guard;
        // No mutation until both originals have been captured.
        for(unsigned i=0;i<2;++i){
            if(!live()||!ReadRGB(api,wrapper_,paths[i],original_[i])){busy_=false;return Result::NotReadable;}
        }
        if(original_[0]==title&&original_[1]==body){busy_=false;return Result::Unchanged;}
        pending_=true;
        bool good=true;
        for(unsigned i=0;i<2;++i){
            if(!live()){good=false;break;}
            if(original_[i]!=colors[i]&&!WriteRGB(api,wrapper_,paths[i],colors[i])){good=false;break;}
        }
        // Verify the pair after writing; do not report success from only one field.
        if(good)for(unsigned i=0;i<2;++i){
            std::uint32_t value{};
            if(!live()||!ReadRGB(api,wrapper_,paths[i],value)||value!=colors[i]){good=false;break;}
        }
        Result result=Result::Applied;
        if(!good)result=restoreValues(api)?Result::Restored:Result::RestoreFailed;
        busy_=false;return result;
    }
    Result restore(const ColorApi& api,void* wrapper,std::uint64_t session,bool mutationSafe){
        if(busy_||!pending_||!mutationSafe||!valid(api)||wrapper!=wrapper_||session!=session_)return Result::Refused;
        busy_=true;const bool ok=restoreValues(api);busy_=false;
        return ok?Result::Restored:Result::RestoreFailed;
    }
    bool pendingRestoration()const{return pending_;}
    // No destructor-side native calls. Never restore through a destroyed wrapper.
};
}
