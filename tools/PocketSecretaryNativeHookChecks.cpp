// Calls the actual typed adapters against fake originals, never native game code.
#include "PocketSecretaryNativeHooks.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <stdexcept>
#if defined(_M_IX86)
using namespace PocketSecretaryNativeHooks;
unsigned checks{},events{},calls{},attachCalls{},constructorDepth{},aborted{};
void* claimed{};int instance{},other{};
bool throwOriginal{};
std::vector<Word> seen;
std::vector<unsigned> order;
void Check(bool ok,const char* text){++checks;if(!ok){std::printf("FAIL %s\n",text);std::exit(1);}}
void Observe(const Notice& n,bool entering) noexcept {
    SetLastError(9876); // Observer must not leak its Win32 error state into the original/caller.
    ++events;order.push_back((entering?100u:200u)+static_cast<unsigned>(n.kind));
    if(n.kind==Kind::Constructor){
        if(entering){++constructorDepth;if(n.args[5]==606)claimed=n.self;}
        else {--constructorDepth;claimed=nullptr;}
    }
    if(!entering&&!n.completed)++aborted;
    if(!entering&&n.kind==Kind::ResourceDestroy)Check(n.completed==!throwOriginal,"resource completion distinguishes original exception");
}
bool Omit(void* self) noexcept{SetLastError(8765);return constructorDepth&&self==claimed;}
Word __fastcall FakeAttach(void* self,void*,Word a,Word b){
    ++attachCalls;Check(self==&instance||self==&other,"attachment preserves self");
    Check((a==101&&b==102)||(a==201&&b==202),"two attachment arguments forwarded");return 0x12345678;
}
Word __fastcall FakeCtor(void* self,void*,Word a,Word b,Word c,Word r,Word cb,Word token,Word ctx){
    ++calls;seen={a,b,c,r,cb,token,ctx};Check(self==&instance,"constructor preserves this");
    const auto attach=reinterpret_cast<This2>(&Attach);
    attach(self,101,102);attach(&other,201,202);return 0x9abcdef1;
}
Word __fastcall Fake0(void* self,void*){
    ++calls;Check(self==&instance,"zero-argument thiscall preserves this");
    if(throwOriginal)throw std::runtime_error("synthetic native failure");return 0xabcdef12;
}
Word __fastcall Fake1(void* self,void*,Word a){++calls;Check(self==&instance&&a==11,"one argument preserved");return 0xabcdef12;}
Word __fastcall Fake2(void* self,void*,Word a,Word b){++calls;Check(self==&instance&&a==11&&b==22,"two arguments preserved");return 0xabcdef12;}
Word __fastcall Fake3(void* self,void*,Word a,Word b,Word c){++calls;Check(self==&instance&&a==11&&b==22&&c==33,"three arguments preserved");return 0xabcdef12;}
Word __fastcall Fake4(void* self,void*,Word a,Word b,Word c,Word d){++calls;Check(self==&instance&&a==11&&b==22&&c==33&&d==44,"four arguments preserved");return 0xabcdef12;}
Word __cdecl FakeOuter(){++calls;return 0xabcdef12;}
Word __cdecl FakeFrame(Word a,Word b){++calls;Check(a==11&&b==22,"frame arguments preserved");return 0xabcdef12;}
void bind(Kind k,void* fn){originals[static_cast<unsigned>(k)]=fn;}
int main(){
    callbacks={&Observe,&Omit};bind(Kind::Constructor,reinterpret_cast<void*>(&FakeCtor));bind(Kind::Attach,reinterpret_cast<void*>(&FakeAttach));
    auto ctor=reinterpret_cast<This7>(&Constructor);
    unsigned before{},after{};
    __asm mov before,esp
    const auto result=ctor(&instance,101,202,303,404,505,606,707);
    __asm mov after,esp
    Check(before==after&&result==0x9abcdef1,"constructor consumes seven stack arguments and preserves EAX");
    Check(events==0&&calls==1&&attachCalls==2,"inactive adapters pass originals through without observing or bypassing");
    active=true;calls=attachCalls=0;order.clear();
    Check(ctor(&instance,101,202,303,404,505,606,707)==0x9abcdef1,"active constructor result preserved");
    Check(seen==std::vector<Word>({101,202,303,404,505,606,707}),"constructor forwards all seven distinct arguments");
    Check(calls==1&&attachCalls==1&&constructorDepth==0&&!claimed,"only claimed constructor attachment bypassed; unrelated attachment forwarded");
    Check(order.front()==100&&order.back()==200,"constructor observation encloses original and nested attachment calls");
    const auto old=attachCalls;
    Check(reinterpret_cast<This2>(&Attach)(&instance,101,102)==0x12345678&&attachCalls==old+1,
          "same instance outside constructor never bypassed");
    calls=0;order.clear();
    struct Zero {Kind kind;void* hook;};
    const Zero zero[]={{Kind::ResourceDestroy,reinterpret_cast<void*>(&ResourceDestroy)},
        {Kind::ManagerUpdate,reinterpret_cast<void*>(&ManagerUpdate)},{Kind::Deferred,reinterpret_cast<void*>(&Deferred)},
        {Kind::MovieUpdate,reinterpret_cast<void*>(&MovieUpdate)},{Kind::Submit,reinterpret_cast<void*>(&Submit)}};
    for(auto z:zero){bind(z.kind,reinterpret_cast<void*>(&Fake0));
        Check(reinterpret_cast<This0>(z.hook)(&instance)==0xabcdef12,"no-argument scope preserves EAX");}
    bind(Kind::Unregister,reinterpret_cast<void*>(&Fake1));
    bind(Kind::ManagerRender,reinterpret_cast<void*>(&Fake2));
    bind(Kind::ResourcePass,reinterpret_cast<void*>(&Fake3));
    bind(Kind::Callback,reinterpret_cast<void*>(&Fake4));
    bind(Kind::OuterUpdate,reinterpret_cast<void*>(&FakeOuter));
    bind(Kind::FrameBegin,reinterpret_cast<void*>(&FakeFrame));
    Check(reinterpret_cast<This1>(&Unregister)(&instance,11)==0xabcdef12,"unregister result preserved");
    Check(reinterpret_cast<This2>(&ManagerRender)(&instance,11,22)==0xabcdef12,"render scope result preserved");
    Check(reinterpret_cast<This3>(&ResourcePass)(&instance,11,22,33)==0xabcdef12,"resource pass consumes three arguments");
    Check(reinterpret_cast<This4>(&Callback)(&instance,11,22,33,44)==0xabcdef12,"native dispatcher consumes four arguments");
    SetLastError(1234);
    Check(OuterUpdate()==0xabcdef12&&FrameBegin(11,22)==0xabcdef12,"cdecl frame/update wrappers forward once");
    Check(GetLastError()==1234,"lifecycle observers preserve last error");
    Check(calls==11&&order.size()==22,"one entry and completion for every original call");
    for(size_t i=0;i<order.size();i+=2)Check(order[i+1]==order[i]+100,"completion paired with correct scope");
    throwOriginal=true;bool caught=false;
    try{reinterpret_cast<This0>(&ResourceDestroy)(&instance);}catch(const std::runtime_error&){caught=true;}
    Check(caught&&aborted==1,"exception unwinds scope without claiming completed destruction");
    std::printf("PASS %u actual native lifecycle adapter checks\n",checks);return 0;
}
#else
int main(){puts("PASS native lifecycle adapters excluded from x64");return 0;}
#endif
