#pragma once
#include "SecretaryCapture.h"
#include "../GamepadBridge.h"
#include <array>
#include <optional>

namespace SecretaryExperiment {
// Native-layout checks for the XInput producer and accepted slot ring. Hook
// scopes must supply genuine producer completion and ring-write boundaries.
// This does NOT prove which action consumed the ring; action binding and queued
// request correlation remain separate. No game writes or native calls.
class NativeInputProvenance {
public:
    struct Press {uint64_t sequence{},epoch{};bool left{};};
    struct Write {
        uint32_t slot{},serial{},address{},previousSerial{},source{};
        std::optional<Press> press;
    };
private:
    struct Producer {uint32_t object{};uint64_t sequence{};unsigned sources{};};
    struct Entry {bool valid{};uint32_t serial{};std::optional<Press> press;};
    SecretaryCapture reader_;uint64_t epoch_{},consumed_{};uint32_t slot_{};
    Producer producer_;std::array<Entry,16> ring_{};
    bool byte(uint32_t object,unsigned offset,uint32_t& out)const{return reader_.field(object,offset,1,out);}
    bool ringAddress(uint32_t slot,uint32_t serial,uint32_t& address)const{
        const uint64_t value=uint64_t(slot)+0x24+uint64_t(serial&15)*0x70;
        if(!slot||value>UINT32_MAX-0x6f)return false;address=uint32_t(value);return true;
    }
    std::optional<Press> merged(uint32_t slot,uint32_t source)const{
        if(!producer_.object||!producer_.sequence||!epoch_)return {};
        uint32_t count{},devices{},value{},alternative{};unsigned matched{};
        // Actual 4AD6A0 layout: +4 COUNT, +0C pointer to attached devices.
        if(!reader_.field(slot,4,4,count)||!count||count>16||!reader_.field(slot,12,4,devices))return {};
        for(uint32_t i=0;i<count;++i){uint32_t device{},button{},other{};
            if(!reader_.field(devices,i*4,4,device)||!device||!byte(device,6,button)||!byte(device,4+36,other)||other)return {};
            if(device==producer_.object){if(++matched!=1||!button||button>127)return {};}
            else if(button)return {};
        }
        if(matched!=1||!byte(source,2,value)||!value||value>127||!byte(source,36,alternative)||alternative)return {};
        return Press{producer_.sequence,epoch_,producer_.sources==1};
    }
public:
    explicit NativeInputProvenance(SecretaryCapture reader):reader_(reader){}
    void changeWorld(uint64_t epoch){epoch_=epoch;producer_={};slot_=0;ring_={};}
    void resetSlot(uint32_t slot){if(slot==slot_){slot_=0;ring_={};}producer_={};}
    bool producerCompleted(uint32_t object,uint64_t beforeSequence,bool completed,
                           const GamepadBridge::PickupInputDelivery& delivery){
        uint32_t index{},buttons{},converted{},conversionDisabled{};
        // 4AC680 updates ALL devices before it merges any input slot. A failed
        // or inactive controller 1-3 must not erase controller zero's sample.
        // Failure of the tracked device itself still invalidates its old proof.
        if(!reader_.field(object,0x88,4,index)){producer_={};return false;}
        if(index){if(producer_.object==object)producer_={};return false;}
        producer_={};
        if(!epoch_||!completed||!delivery.success||delivery.sequence<=beforeSequence||delivery.index||
           delivery.output!=uint64_t(object)+0x90||delivery.physicalInteract||
           (delivery.sources!=1&&delivery.sources!=2)||!(delivery.buttons&0x4000)||
           !reader_.global(0xe514cc,conversionDisabled)||(conversionDisabled&255)||
           !reader_.field(object,0x94,2,buttons)||buttons!=delivery.buttons||
           !byte(object,6,converted)||!converted||converted>127)return false;
        producer_={object,delivery.sequence,delivery.sources};return true;
    }
    std::optional<Write> beforeWrite(uint32_t slot,uint32_t serial,uint32_t source,bool recognizedSlotUpdate){
        uint32_t address{},old{};
        if(!epoch_||!ringAddress(slot,serial,address)||!reader_.field(address,0x68,4,old))return {};
        if(slot_!=slot){slot_=slot;ring_={};}
        return Write{slot,serial,address,old,source,recognizedSlotUpdate?merged(slot,source):std::optional<Press>{}};
    }
    bool afterWrite(const Write& write,bool completed){
        if(write.slot!=slot_)return false;
        auto& entry=ring_[write.serial&15];uint32_t serial{},button{},other{};
        if(!completed||!reader_.field(write.address,0x68,4,serial)||serial!=write.serial){entry={};return false;}
        // Native skipped an already admitted serial: retain its old provenance,
        // never replace it with a newer poll. Unknown old contents remain unknown.
        if(write.previousSerial==write.serial)return entry.valid&&entry.serial==serial;
        entry={true,serial,{}};
        if(write.press&&byte(write.address,2,button)&&button&&button<=127&&byte(write.address,36,other)&&!other)
            entry.press=write.press;
        return true;
    }
    std::optional<Press> rising(uint32_t slot){
        uint32_t current{},previous{},serial{},previousSerial{},button{},oldButton{},other{},oldOther{},expected{},oldExpected{};
        if(!epoch_||slot!=slot_||!reader_.field(slot,0x10,4,current)||!reader_.field(slot,0x14,4,previous)||
           !reader_.field(current,0x68,4,serial)||!reader_.field(previous,0x68,4,previousSerial)||
           !ringAddress(slot,serial,expected)||!ringAddress(slot,previousSerial,oldExpected)||expected!=current||oldExpected!=previous||
           !byte(current,2,button)||!button||button>127||!byte(previous,2,oldButton)||oldButton||
           !byte(current,36,other)||other||!byte(previous,36,oldOther)||oldOther)return {};
        const auto& entry=ring_[serial&15];
        if(!entry.valid||entry.serial!=serial||!entry.press||entry.press->epoch!=epoch_||entry.press->sequence<=consumed_)return {};
        consumed_=entry.press->sequence;return entry.press;
    }
};
}
