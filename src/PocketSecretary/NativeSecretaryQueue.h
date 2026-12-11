#pragma once
#include "SecretaryCapture.h"

namespace SecretaryExperiment {
// Read-only decoder for 776610/776900. An ordinal is the native loop index
// (EBP at 7766C7), NOT the number of journal-add callbacks seen so far: the
// native loop skips records that 5A4C80 cannot resolve. This decoder supplies
// no world-pickup or hand provenance and makes no game calls.
struct NativeSecretaryQueue {
    SecretaryCapture memory;
    struct Snapshot {
        uint32_t inventory{},loader{},queue{},count{},data{};
        bool operator==(const Snapshot&)const=default;
    };
    bool snapshot(uint32_t inventory,Snapshot& out)const{
        Snapshot next;next.inventory=inventory;
        if(!memory.field(inventory,0x2814,4,next.loader)||!next.loader||
           !memory.field(inventory,0x2818,4,next.queue)||!next.queue||
           !memory.field(next.queue,0,4,next.count)||
           !memory.field(next.queue,8,4,next.data))return false;
        // Engine capacity at +4 is not needed. Validate the last ID address
        // without count*4 wrapping. Empty queues may have no data allocation.
        if(next.count&&(!next.data||uint64_t(next.data)+uint64_t(next.count)*4-1>UINT32_MAX))return false;
        out=next;return true;
    }
    bool id(const Snapshot& expected,uint32_t ordinal,uint32_t& out)const{
        Snapshot live;
        if(!snapshot(expected.inventory,live)||live!=expected||ordinal>=live.count)return false;
        return memory.field(live.data,ordinal*4,4,out);
    }
    bool capture(const Snapshot& expected,uint32_t nativeOrdinal,uint32_t journalId,
                 uint32_t nativeState,uint32_t support,SecretaryCapture::Message& out)const{
        uint32_t actual{};
        if(nativeState!=2||support!=1||!id(expected,nativeOrdinal,actual)||actual!=journalId)return false;
        return memory.capture(actual,out);
    }
};
}
