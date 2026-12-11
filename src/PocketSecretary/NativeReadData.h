#pragma once
#include "SecretaryCapture.h"
#include <vector>
namespace SecretaryExperiment {
struct NativeReadData {
    SecretaryCapture reader;
    struct Identity {uint64_t epoch{};uint32_t player{},actor{},id{};};
    struct Effects {std::vector<uint32_t> discoveries;uint32_t script{};};
    bool journal(const Identity& identity,uint32_t& entry,uint32_t& state)const{
        uint32_t journal{},count{},data{},actor{};
        if(!identity.epoch||!reader.field(identity.player,4,4,actor)||actor!=identity.actor||
           !reader.field(identity.player,0x38,4,journal)||!reader.field(journal,12,4,count)||count>16384||
           !reader.field(journal,20,4,data))return false;
        uint32_t found{},foundState{};
        for(uint32_t i=0;i<count;++i){uint32_t id{},support{},value{};
            const uint64_t address=uint64_t(data)+i*16;
            if(!data||address>UINT32_MAX-15||!reader.word(uint32_t(address),4,id))return false;
            if(id!=identity.id)continue;
            if(found||!reader.field(uint32_t(address),8,4,support)||support!=1||!reader.field(uint32_t(address),4,4,value))return false;
            found=uint32_t(address);foundState=value;
        }
        if(!found)return false;entry=found;state=foundState;return true;
    }
    bool effects(uint32_t id,bool retainedEmailDatabase,Effects& out)const{
        uint32_t entry{},flags{},count{},data{},scriptFlag{},script{};
        if(!retainedEmailDatabase||id>=0x18000||!reader.global(0x19806e8+id*4,entry)||!entry||
           !reader.field(entry,4,1,flags)||flags||!reader.field(entry,0x10+0x1c,4,count)||count>4096||
           !reader.field(entry,0x10+0x20,4,data)||!reader.field(entry,0x10+0x14,1,scriptFlag)||
           !reader.field(entry,0x10+0x18,4,script)||(scriptFlag&&!script))return false;
        Effects next;next.script=scriptFlag?script:0;next.discoveries.reserve(count);
        for(uint32_t i=0;i<count;++i){uint32_t value{};if(!reader.field(data,i*4,4,value))return false;next.discoveries.push_back(value);}
        out=std::move(next);return true;
    }
};
}
