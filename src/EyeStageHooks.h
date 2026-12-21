#pragma once
#include "EyeStages.h"
#include "ScenePrepHooks.h"
#if defined(_M_IX86)
#include <intrin.h>

namespace SlowFrame::Eyes::Native {
using Setup=unsigned char(__thiscall*)(void*,unsigned,unsigned,unsigned);
using Ground=unsigned char(__thiscall*)(void*,unsigned);
using Submit=unsigned(__thiscall*)(void*,unsigned,unsigned,unsigned);
inline Setup model{};
inline Ground ground{};
inline Submit submit{};
inline unsigned char __fastcall modelHook(void* p,void*,unsigned a,unsigned b,unsigned c){
    if(!active)return model(p,a,b,c);
    Scope s(ModelPrep,p,caller(uintptr_t(_ReturnAddress())));
    return model(p,a,b,c);
}
inline unsigned char __fastcall groundHook(void* p,void*,unsigned a){
    if(!active)return ground(p,a);
    Scope s(TerrainPrep,p,caller(uintptr_t(_ReturnAddress())));
    return ground(p,a);
}
inline unsigned __fastcall submitHook(void* p,void*,unsigned a,unsigned b,unsigned c){
    if(!active)return submit(p,a,b,c);
    Scope s(TerrainSubmit,p,caller(uintptr_t(_ReturnAddress())));
    return submit(p,a,b,c);
}
struct Sites : Scene::Native::Image {
    bool calls(unsigned ret,unsigned target)const{
        unsigned relative{};
        memcpy(&relative,at(ret-4),4);
        return matches(ret-5,"\xe8")&&ret+relative==target;
    }
    bool valid()const{
        if(!matches(0x5402c0,"\x51\x53\x56\x8b\x74\x24\x14\x57\x8b\xf9\x85\xf6")||
           !matches(0x54042f,"\xc2\x0c\x00")||!matches(0x540438,"\xc2\x0c\x00")||
           !matches(0x5428d0,"\x8b\x44\x24\x04\x57\x8b\xf9\x85\xc0\x74\x0e")||
           !matches(0x5428e6,"\xc2\x04\x00")||!matches(0x54295c,"\xc2\x04\x00")||
           !matches(0x5429b0,"\x83\xec\x20\x83\x7c\x24\x24\x00\x53\x8b\xd9")||
           !matches(0x5429c7,"\xc2\x0c\x00")||!matches(0x542b5d,"\xc2\x0c\x00"))return false;
        constexpr unsigned sites[]={0x540507,0x5405b7,0x54068a,0x54075a,0x540848,0x5408e7,
                                   0x542bb2,0x542c13,0x542c93,0x542d04,0x542d77,0x542e24};
        for(auto s:sites){
            const bool m=s<0x542000;
            if(!calls(s,m?0x5402c0:0x5428d0)||!partner(s)||!calls(partner(s),m?0x540150:0x5429b0))return false;
        }
        return true;
    }
    void start()const{
        if(!valid())return;
        using Scene::Native::attach;
        if(attach(at(0x5402c0),(void*)&modelHook,(void**)&model))coverage.fetch_or(ModelSetup);
        if(attach(at(0x5428d0),(void*)&groundHook,(void**)&ground))coverage.fetch_or(GroundSetup);
        if(attach(at(0x5429b0),(void*)&submitHook,(void**)&submit))coverage.fetch_or(GroundDraw);
    }
};
inline std::atomic<bool> attempted{};
inline void ensure(uintptr_t base){
    if(attempted.load(std::memory_order_relaxed)||!eyeMode(live())||
       !Scene::Native::initialized.load()||attempted.exchange(true))return;
    Loop::Errors guard;Sites{{base}}.start();
}
}
#endif
