#pragma once
#include "../src/PocketSecretary/PickupNativeHooks.h"
#include <stdexcept>
namespace PickupHookChecks {
namespace H=SecretaryExperiment::PickupNativeHooks;
inline int instance;
inline unsigned calls{},entries{},exits{},aborted{};
inline bool throwing{};
inline bool repair{};inline unsigned repairChecks{};
inline bool Complete(void* self)noexcept{++repairChecks;return repair&&self==&instance;}
inline H::Notice last{};
inline void Observe(const H::Notice& n,bool entering)noexcept{
    SetLastError(999);if(entering)++entries;else{++exits;if(!n.completed)++aborted;}
    last=n;
}
inline H::Word __fastcall Fake0(void* self,void*){
    ++calls;Check(self==&instance,"pickup zero-argument this preserved");
    if(throwing)throw std::runtime_error("fake pickup failure");
    return 0x12340001;
}
inline H::Word __fastcall Fake1(void* self,void*,H::Word data){
    ++calls;Check(self==&instance&&data==0x9988,"enqueue data and this preserved");return 0x12340002;
}
inline H::Word __fastcall Fake4(void* self,void*,H::Word id,H::Word state,H::Word support,H::Word location){
    ++calls;Check(self==&instance&&id==42&&state==2&&support==1&&location==44,"journal arguments preserved through register shim");
    return 0x98760001;
}
inline H::Word __fastcall Fake2(void* self,void*,H::Word a,H::Word b){
    ++calls;Check(self==&instance&&a==11&&b==22,"two-argument input/action original preserved");return 0xaabbccdd;
}
inline H::Word __cdecl FakeCdecl1(H::Word a){++calls;Check(a==11,"cdecl inventory lookup argument preserved");return 0xaabbccdd;}
inline H::Word __cdecl FakeCdecl3(H::Word a,H::Word b,H::Word c){++calls;Check(a==11&&b==22&&c==33,"cdecl event arguments preserved");return 0xaabbccdd;}
inline H::Word __fastcall Fake7(void* self,void*,H::Word id,H::Word quantity,H::Word data,H::Word a,H::Word b,H::Word flags,H::Word c){
    ++calls;Check(self==&instance&&id==1&&quantity==2&&data==3&&a==4&&b==5&&flags==6&&c==7,"inventory seven arguments and this preserved");
    return 0xffff8001;
}
inline void* journalTarget=reinterpret_cast<void*>(&H::Journal);
__declspec(naked) inline H::Word InvokeJournal(){
    __asm {
        push ebp
        push esi
        mov ebp, 7
        mov esi, 12345678h
        push 44
        push 1
        push 2
        push 42
        lea ecx, instance
        mov eax, journalTarget
        call eax
        pop esi
        pop ebp
        ret
    }
}
inline void Run(){
    H::originals[unsigned(H::Kind::Enqueue)]=reinterpret_cast<void*>(Fake1);
    H::originals[unsigned(H::Kind::Flush)]=reinterpret_cast<void*>(Fake0);
    H::originals[unsigned(H::Kind::Journal)]=reinterpret_cast<void*>(Fake4);
    H::originals[unsigned(H::Kind::WorldAcquire)]=reinterpret_cast<void*>(Fake0);
    H::originals[unsigned(H::Kind::InventoryAdd)]=reinterpret_cast<void*>(Fake7);
    H::observe=Observe;
    unsigned before{},after{};
    __asm mov before,esp
    const auto result=InvokeJournal();
    __asm mov after,esp
    Check(result==0x98760001&&before==after&&!entries&&calls==1,"disabled journal shim forwards once with balanced stack and exact EAX");
    H::active=true;SetLastError(123);
    Check(InvokeJournal()==0x98760001&&last.ordinal==7&&last.inventory==0x12345678&&last.caller&&last.completed,"journal reads caller EBP and ESI before prologue");
    Check(GetLastError()==123&&last.args[0]==42&&last.args[3]==44&&last.count==4,"journal observer preserves error state and arguments");
    Check(reinterpret_cast<H::This1>(H::Enqueue)(&instance,0x9988)==0x12340002,"enqueue original return preserved");
    Check(reinterpret_cast<H::This0>(H::Flush)(&instance)==0x12340001,"flush original return preserved");
    Check(reinterpret_cast<H::This0>(H::WorldAcquire)(&instance)==0x12340001,"world result not converted into quantity");
    Check(reinterpret_cast<H::This7>(H::InventoryAdd)(&instance,1,2,3,4,5,6,7)==0xffff8001,"signed AX quantity bits preserved");
    Check(entries==5&&exits==5&&calls==6,"one paired observation around each original");
    throwing=true;bool caught=false;
    try{reinterpret_cast<H::This0>(H::WorldAcquire)(&instance);}catch(const std::runtime_error&){caught=true;}
    Check(caught&&aborted==1&&!last.completed,"exception is not a completed world acquisition");
    throwing=false;
    struct Hook {H::Kind kind;void* detour;};
    const Hook one[]={{H::Kind::Producer,(void*)H::Producer},{H::Kind::SlotUpdate,(void*)H::SlotUpdate},
        {H::Kind::Dispatch,(void*)H::Dispatch},{H::Kind::Pickup,(void*)H::Pickup},
        {H::Kind::ActionSubmit,(void*)H::ActionSubmit},{H::Kind::QueueFront,(void*)H::QueueFront},
        {H::Kind::QueueBack,(void*)H::QueueBack},{H::Kind::ManagerClear,(void*)H::ManagerClear},
        {H::Kind::LootOpen,(void*)H::LootOpen},{H::Kind::LootBind,(void*)H::LootBind},
        {H::Kind::LootTransfer,(void*)H::LootTransfer},{H::Kind::LootCloseEvent,(void*)H::LootCloseEvent}};
    for(auto h:one){H::originals[unsigned(h.kind)]=(void*)Fake1;
        Check(reinterpret_cast<H::This1>(h.detour)(&instance,0x9988)==0x12340002&&last.kind==h.kind&&last.completed,"input/action thiscall one-argument ABI");}
    const Hook two[]={{H::Kind::RingWrite,(void*)H::RingWrite},{H::Kind::Evaluate,(void*)H::Evaluate},{H::Kind::ActionRequest,(void*)H::ActionRequest}};
    for(auto h:two){H::originals[unsigned(h.kind)]=(void*)Fake2;
        Check(reinterpret_cast<H::This2>(h.detour)(&instance,11,22)==0xaabbccdd&&last.kind==h.kind&&last.completed,"input/action thiscall two-argument ABI");}
    const Hook zero[]={{H::Kind::SlotReset,(void*)H::SlotReset},{H::Kind::QueuePop,(void*)H::QueuePop},
        {H::Kind::QueueClear,(void*)H::QueueClear},{H::Kind::Promote,(void*)H::Promote},
        {H::Kind::InventoryCancel,(void*)H::InventoryCancel},{H::Kind::InventoryDestroy,(void*)H::InventoryDestroy},
        {H::Kind::LootUpdate,(void*)H::LootUpdate},{H::Kind::LootClear,(void*)H::LootClear}};
    for(auto h:zero){H::originals[unsigned(h.kind)]=(void*)Fake0;
        Check(reinterpret_cast<H::This0>(h.detour)(&instance)==0x12340001&&last.kind==h.kind&&last.completed,"input/action thiscall zero-argument ABI");}
    H::originals[unsigned(H::Kind::InventoryLookup)]=(void*)FakeCdecl1;
    H::originals[unsigned(H::Kind::EventDispatch)]=(void*)FakeCdecl3;
    Check(H::InventoryLookup(11)==0xaabbccdd&&H::EventDispatch(11,22,33)==0xaabbccdd,"cdecl hooks preserve exact original returns");
    H::completeCached=Complete;repair=true;
    auto prior=calls;
    Check(reinterpret_cast<H::This1>(H::Enqueue)(&instance,0x9988)==0x12340002&&calls==prior+2&&repairChecks==1,
        "cached repair calls original enqueue once then observed flush once and preserves EAX");
    repair=false;prior=calls;
    reinterpret_cast<H::This1>(H::Enqueue)(&instance,0x9988);
    Check(calls==prior+1&&repairChecks==2,"ordinary enqueue has no added native flush");
    H::active=false;repair=true;prior=calls;
    reinterpret_cast<H::This1>(H::Enqueue)(&instance,0x9988);
    Check(calls==prior+1&&repairChecks==2,"off switch suppresses completion repair as well as observation");
    H::completeCached=nullptr;repair=false;
}
}
