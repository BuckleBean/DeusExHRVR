#pragma once
#include "NativePageOwner.h"
#include "../PocketSecretaryRenderFence.h"
#include <cstring>

namespace SecretaryExperiment {
// Live argument validation uses guarded reads only. Descriptor comes from the
// ordinary reader while it is alive, then remains protected by our archive lease.
struct NativeContext {
    uintptr_t image{};
    using Read=bool(*)(uintptr_t,uint32_t&);
    Read read=PocketSecretaryRenderFence::Read32;
    uintptr_t va(uint32_t address)const{return image+address-0x400000u;}
    bool field(uintptr_t object,unsigned offset,uint32_t& value)const{
        return object&&object<=UINT32_MAX-offset-3u&&read(object+offset,value);
    }
    bool string(uintptr_t address,const char* expected)const{
        for(unsigned i=0;i<128;++i){uint32_t word{};
            if(!field(address,i,word)||static_cast<unsigned char>(word)!=static_cast<unsigned char>(expected[i]))return false;
            if(!expected[i])return true;
        }return false;
    }
    struct Identity {uint32_t manager{},player{},actor{},inputIndex{};};
    // Preserve the same short-circuit order and the original guarded reads.
    const char* identityIssue(Identity& out)const{
        uint32_t table{},index{};Identity value;
        if(!image||image>UINT32_MAX-0x1890b03u)return "world image unavailable";
        if(!read(va(0x1c90b00),value.manager)||!value.manager)return "manager unavailable";
        if(!read(va(0x1a07b1c),table)||!field(table,8,index)||index!=0)return "player table or index unavailable";
        if(!field(table,0,value.player)||!value.player)return "player unavailable";
        if(!field(value.player,4,value.actor)||!value.actor)return "actor unavailable";
        // +1C is an input index, not a pointer. Index zero is valid.
        if(!field(value.player,0x1c,value.inputIndex)||value.inputIndex==UINT32_MAX)return "input index unavailable";
        out=value;return nullptr;
    }
    bool identity(Identity& out)const{return !identityIssue(out);}
    static const char* changed(const Identity& a,const Identity& b){
        if(a.manager!=b.manager)return "manager changed";
        if(a.player!=b.player)return "player changed";
        if(a.actor!=b.actor)return "actor changed";
        if(a.inputIndex!=b.inputIndex)return "input index changed";
        return nullptr;
    }
    static bool same(const Identity& a,const Identity& b){
        return a.manager==b.manager&&a.player==b.player&&a.actor==b.actor&&a.inputIndex==b.inputIndex;
    }
    bool descriptor(uintptr_t pointer)const{
        uint32_t name{},movie{},flags{};
        return field(pointer,0,name)&&field(pointer,0x94,movie)&&movie==9729&&
            field(pointer,0x18,flags)&&(flags&255)==0&&
            string(name,"scaleform\\inworld\\readables\\ireader\\ireader");
    }
    bool ordinary(uintptr_t wrapper,uint32_t& desc)const{
        uint32_t resource{},resourceDesc{},definition{},flags{};
        return field(wrapper,4,resource)&&field(wrapper,8,desc)&&descriptor(desc)&&
            field(resource,0x18,resourceDesc)&&resourceDesc==desc&&field(resource,0x20,definition)&&definition&&
            field(wrapper,0x38,flags)&&(flags&255)==0;
    }
    bool prefix()const{return string(va(0xe5b530),"pc-w\\");}
};
}
