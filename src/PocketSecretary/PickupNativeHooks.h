#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <intrin.h>

namespace SecretaryExperiment::PickupNativeHooks {
#if defined(_M_IX86)
using Word=uint32_t;
enum class Kind : unsigned { Enqueue, Flush, Journal, WorldAcquire, InventoryAdd,
    Producer, SlotUpdate, RingWrite, SlotReset, Dispatch, Evaluate, Pickup,
    InventoryLookup, ActionRequest, ActionSubmit, EventDispatch, QueueFront, QueueBack,
    QueuePop, QueueClear, ManagerClear, Promote, InventoryCancel, InventoryDestroy, LootOpen, LootBind, LootTransfer, LootUpdate, LootCloseEvent, LootClear, Count };
struct Notice {
    Kind kind;void* self{};Word args[7]{};unsigned count{};
    uintptr_t caller{};Word ordinal{},inventory{},result{};bool completed{};
};
using Observe=void(*)(const Notice&,bool) noexcept;
// Not an installer. Publish callback once before enabling; storage must survive
// disable. All originals always run, including when observation is disabled.
inline std::atomic<bool> active{};
inline Observe observe{};
// Opt-in continuation for an observed cached callback that arrived before the
// original Enqueue published its loader. Original return and observation scope
// survive the completion; ordinary/disabled enqueue calls remain unchanged.
inline bool (*completeCached)(void*) noexcept{};
inline void* originals[unsigned(Kind::Count)]{};
template<class F> F original(Kind kind){return reinterpret_cast<F>(originals[unsigned(kind)]);}
using This0=Word(__thiscall*)(void*);
using This1=Word(__thiscall*)(void*,Word);
using This2=Word(__thiscall*)(void*,Word,Word);
using This4=Word(__thiscall*)(void*,Word,Word,Word,Word);
using This7=Word(__thiscall*)(void*,Word,Word,Word,Word,Word,Word,Word);
using Cdecl1=Word(__cdecl*)(Word);
using Cdecl3=Word(__cdecl*)(Word,Word,Word);
class Scope {
    Observe observer_{};
    void send(bool entering)const noexcept {
        if(observer_){const auto error=GetLastError();observer_(notice,entering);SetLastError(error);}
    }
public:
    Notice notice;
    Scope(Kind kind,void* self,std::initializer_list<Word> args,uintptr_t caller,Word ordinal=0,Word inventory=0)
        :notice{kind,self}{
        for(auto value:args)notice.args[notice.count++]=value;
        notice.caller=caller;notice.ordinal=ordinal;notice.inventory=inventory;
        if(active.load(std::memory_order_acquire))observer_=observe;
        send(true);
    }
    ~Scope(){send(false);}
    Word complete(Word result){notice.result=result;notice.completed=true;return result;}
};
inline Word __fastcall Flush(void* self,void*){
    Scope s(Kind::Flush,self,{},uintptr_t(_ReturnAddress()));
    return s.complete(original<This0>(Kind::Flush)(self));
}
inline Word __fastcall Enqueue(void* self,void*,Word data){
    Scope s(Kind::Enqueue,self,{data},uintptr_t(_ReturnAddress()));
    const Word result=original<This1>(Kind::Enqueue)(self,data);
    const auto error=GetLastError();
    if(active.load(std::memory_order_acquire)&&completeCached&&completeCached(self))Flush(self,nullptr);
    SetLastError(error);
    return s.complete(result);
}
inline Word __fastcall WorldAcquire(void* self,void*){
    Scope s(Kind::WorldAcquire,self,{},uintptr_t(_ReturnAddress()));
    return s.complete(original<This0>(Kind::WorldAcquire)(self));
}
inline Word __fastcall InventoryAdd(void* self,void*,Word id,Word quantity,Word data,Word a,Word b,Word flags,Word c){
    Scope s(Kind::InventoryAdd,self,{id,quantity,data,a,b,flags,c},uintptr_t(_ReturnAddress()));
    return s.complete(original<This7>(Kind::InventoryAdd)(self,id,quantity,data,a,b,flags,c));
}
// Extra stack words were inserted by Journal below BEFORE any C++ prologue.
// Their meaning is valid only for caller 7766CC: EBP is queue ordinal and ESI
// inventory. Other journal callers must be observed as unproven, never decoded.
__declspec(noinline) inline Word __fastcall JournalObserved(void* self,void*,Word ordinal,Word inventory,
                                                              Word id,Word state,Word support,Word location){
    Scope s(Kind::Journal,self,{id,state,support,location},uintptr_t(_ReturnAddress()),ordinal,inventory);
    return s.complete(original<This4>(Kind::Journal)(self,id,state,support,location));
}
__declspec(naked) inline Word Journal(){
    __asm {
        pop eax
        push esi
        push ebp
        push eax
        jmp JournalObserved
    }
}
#define SECRETARY_INPUT_ONE(name) \
inline Word __fastcall name(void* self,void*,Word arg){ \
    Scope s(Kind::name,self,{arg},uintptr_t(_ReturnAddress())); \
    return s.complete(original<This1>(Kind::name)(self,arg)); }
SECRETARY_INPUT_ONE(Producer)
SECRETARY_INPUT_ONE(SlotUpdate)
SECRETARY_INPUT_ONE(Dispatch)
SECRETARY_INPUT_ONE(Pickup)
SECRETARY_INPUT_ONE(ActionSubmit)
SECRETARY_INPUT_ONE(QueueFront)
SECRETARY_INPUT_ONE(QueueBack)
SECRETARY_INPUT_ONE(ManagerClear)
SECRETARY_INPUT_ONE(LootOpen)
SECRETARY_INPUT_ONE(LootBind)
SECRETARY_INPUT_ONE(LootTransfer)
SECRETARY_INPUT_ONE(LootCloseEvent)
#undef SECRETARY_INPUT_ONE
inline Word __fastcall SlotReset(void* self,void*){
    Scope s(Kind::SlotReset,self,{},uintptr_t(_ReturnAddress()));
    return s.complete(original<This0>(Kind::SlotReset)(self));
}
#define SECRETARY_INPUT_TWO(name) \
inline Word __fastcall name(void* self,void*,Word a,Word b){ \
    Scope s(Kind::name,self,{a,b},uintptr_t(_ReturnAddress())); \
    return s.complete(original<This2>(Kind::name)(self,a,b)); }
SECRETARY_INPUT_TWO(RingWrite)
SECRETARY_INPUT_TWO(Evaluate)
SECRETARY_INPUT_TWO(ActionRequest)
#undef SECRETARY_INPUT_TWO
#define SECRETARY_ACTION_ZERO(name) \
inline Word __fastcall name(void* self,void*){ \
    Scope s(Kind::name,self,{},uintptr_t(_ReturnAddress())); \
    return s.complete(original<This0>(Kind::name)(self)); }
SECRETARY_ACTION_ZERO(QueuePop)
SECRETARY_ACTION_ZERO(QueueClear)
SECRETARY_ACTION_ZERO(Promote)
SECRETARY_ACTION_ZERO(InventoryCancel)
SECRETARY_ACTION_ZERO(InventoryDestroy)
SECRETARY_ACTION_ZERO(LootUpdate)
SECRETARY_ACTION_ZERO(LootClear)
#undef SECRETARY_ACTION_ZERO
inline Word __cdecl InventoryLookup(Word actor){
    Scope s(Kind::InventoryLookup,nullptr,{actor},uintptr_t(_ReturnAddress()));
    return s.complete(original<Cdecl1>(Kind::InventoryLookup)(actor));
}
inline Word __cdecl EventDispatch(Word event,Word data,Word actor){
    Scope s(Kind::EventDispatch,nullptr,{event,data,actor},uintptr_t(_ReturnAddress()));
    return s.complete(original<Cdecl3>(Kind::EventDispatch)(event,data,actor));
}
#endif
}
