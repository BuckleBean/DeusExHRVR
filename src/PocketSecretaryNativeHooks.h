#pragma once
// Typed lifecycle adapters, not an installer or a mutation-safety decision.
// Native ABI evidence: pocket-secretary/constructor-contract.md and native dumps.
// Original EAX is forwarded mechanically; it is not assumed to be a success flag.
#include <atomic>
#include <windows.h>
#include <cstdint>
#include <initializer_list>
#include "LoopTiming.h"

namespace PocketSecretaryNativeHooks {
#if defined(_M_IX86)
using Word=std::uint32_t;
enum class Kind : unsigned { Constructor, Attach, Unregister, ResourceDestroy,
    ManagerUpdate, ManagerRender, Deferred, ResourcePass, Callback, MovieUpdate,
    OuterUpdate, FrameBegin, Submit, Count };
struct Notice {
    Kind kind;void* self{};Word args[7]{};unsigned count{};
    Word result{};bool completed{},skipped{};
};
struct Callbacks {
    void (*observe)(const Notice&,bool entering) noexcept{};
    bool (*omitAttachment)(void*) noexcept{};
};
// Set callbacks once BEFORE publishing active=true, after the entire shared
// install succeeds. Keep callbacks/storage alive after disable or startup failure.
inline Callbacks callbacks{};
inline std::atomic<bool> active{};
inline void* originals[static_cast<unsigned>(Kind::Count)]{};
template<class F> F original(Kind kind){return reinterpret_cast<F>(originals[static_cast<unsigned>(kind)]);}
class Scope {
    Callbacks events_{};
public:
    Notice notice;
    Scope(Kind kind,void* self,std::initializer_list<Word> args):notice{kind,self}{
        for(const auto value:args)notice.args[notice.count++]=value;
        if(active.load(std::memory_order_acquire))events_=callbacks;
        if(events_.observe){const DWORD error=GetLastError();events_.observe(notice,true);SetLastError(error);}
    }
    ~Scope(){if(events_.observe){const DWORD error=GetLastError();events_.observe(notice,false);SetLastError(error);}}
    Word complete(Word result,bool skipped=false){notice.result=result;notice.completed=true;notice.skipped=skipped;return result;}
    bool omitAttachment()const{
        if(!events_.omitAttachment)return false;
        const DWORD error=GetLastError();const bool omit=events_.omitAttachment(notice.self);SetLastError(error);return omit;
    }
};
using This0=Word(__thiscall*)(void*);
using This1=Word(__thiscall*)(void*,Word);
using This2=Word(__thiscall*)(void*,Word,Word);
using This3=Word(__thiscall*)(void*,Word,Word,Word);
using This4=Word(__thiscall*)(void*,Word,Word,Word,Word);
using This7=Word(__thiscall*)(void*,Word,Word,Word,Word,Word,Word,Word);
using Cdecl0=Word(__cdecl*)();
using Cdecl2=Word(__cdecl*)(Word,Word);

inline Word __fastcall Constructor(void* self,void*,Word a,Word b,Word c,Word resource,Word callback,Word token,Word context){
    Scope scope(Kind::Constructor,self,{a,b,c,resource,callback,token,context});
    return scope.complete(original<This7>(Kind::Constructor)(self,a,b,c,resource,callback,token,context));
}
inline Word __fastcall Attach(void* self,void*,Word a,Word b){
    Scope scope(Kind::Attach,self,{a,b});
    if(scope.omitAttachment())return scope.complete(0,true);
    return scope.complete(original<This2>(Kind::Attach)(self,a,b));
}
inline Word __fastcall Unregister(void* self,void*,Word movie){
    Scope scope(Kind::Unregister,self,{movie});
    return scope.complete(original<This1>(Kind::Unregister)(self,movie));
}
#define SECRETARY_THIS0(name) \
inline Word __fastcall name(void* self,void*){ \
    Scope scope(Kind::name,self,{}); \
    return scope.complete(original<This0>(Kind::name)(self)); }
SECRETARY_THIS0(ResourceDestroy)
SECRETARY_THIS0(ManagerUpdate)
SECRETARY_THIS0(Deferred)
SECRETARY_THIS0(MovieUpdate)
inline Word __fastcall Submit(void* self,void*){
    Scope scope(Kind::Submit,self,{});
    SlowFrame::Loop::Timed time(SlowFrame::Loop::Submit);
    return scope.complete(original<This0>(Kind::Submit)(self));
}
#undef SECRETARY_THIS0
inline Word __fastcall ManagerRender(void* self,void*,Word a,Word b){
    Scope scope(Kind::ManagerRender,self,{a,b});
    return scope.complete(original<This2>(Kind::ManagerRender)(self,a,b));
}
inline Word __fastcall ResourcePass(void* self,void*,Word a,Word b,Word c){
    Scope scope(Kind::ResourcePass,self,{a,b,c});
    return scope.complete(original<This3>(Kind::ResourcePass)(self,a,b,c));
}
inline Word __fastcall Callback(void* self,void*,Word a,Word b,Word c,Word d){
    Scope scope(Kind::Callback,self,{a,b,c,d});
    return scope.complete(original<This4>(Kind::Callback)(self,a,b,c,d));
}
inline Word __cdecl OuterUpdate(){
    SlowFrame::Scene::Phase timing(SlowFrame::Scene::UI);
    Scope scope(Kind::OuterUpdate,nullptr,{});
    return scope.complete(original<Cdecl0>(Kind::OuterUpdate)());
}
inline Word __cdecl FrameBegin(Word a,Word b){
    SlowFrame::Scene::assembly();
    Scope scope(Kind::FrameBegin,nullptr,{a,b});
    return scope.complete(original<Cdecl2>(Kind::FrameBegin)(a,b));
}
#endif
}
