#pragma once
#include "ReaderTextDelivery.h"

namespace SecretaryExperiment {
// Guarded byte reads reproduce 5A4C80 and 4CCBA0's table layout without invoking
// game code. Caller must establish the email-record context and loader lifetime.
struct SecretaryCapture {
    uint32_t image{};
    ReadByte read{};
    static constexpr size_t limit=65536;
    struct Message {uint32_t id{};std::string sender,recipient;OwnedMessage text;};
    bool word(uint32_t address,unsigned bytes,uint32_t& out)const{
        if(!read||!address||bytes>4||!bytes||address>UINT32_MAX-(bytes-1))return false;
        uint32_t value=0;
        for(unsigned i=0;i<bytes;++i){char c{};if(!read(address+i,c))return false;
            value|=uint32_t(static_cast<unsigned char>(c))<<(i*8);}
        out=value;return true;
    }
    bool global(uint32_t preferred,uint32_t& out)const{
        const auto address=uint64_t(image)+preferred-0x400000u;
        return image&&address<=UINT32_MAX-3&&word(uint32_t(address),4,out);
    }
    bool field(uint32_t object,unsigned offset,unsigned bytes,uint32_t& out)const{
        return object&&uint64_t(object)+offset<=UINT32_MAX&&word(object+offset,bytes,out);
    }
    bool localized(int16_t id,bool optional,std::string& out)const{
        if(id<0){if(optional){out.clear();return true;}return false;}
        uint32_t table{},header{},count{},address{};
        if(!global(0xb243fc,table)||!global(0xb243f8,header)||!table||
           !field(header,4,4,count)||uint32_t(id)>=count||
           !field(table,uint32_t(id)*4,4,address))return false;
        return CopyEngineString(address,read,limit,out);
    }
    bool capture(uint32_t id,Message& out)const{
        if(id>=0x18000)return false;
        uint32_t entry{},flags{},sender{},recipient{},subject{},body{};
        if(!global(0x19806e8+id*4,entry)||!entry||!field(entry,4,1,flags)||flags||
           !field(entry,0x10,2,sender)||!field(entry,0x12,2,recipient)||
           !field(entry,0x14,2,subject)||!field(entry,0x16,2,body))return false;
        Message next;next.id=id;
        if(!localized(int16_t(sender),true,next.sender)||!localized(int16_t(recipient),true,next.recipient)||
           !localized(int16_t(subject),false,next.text.title)||!localized(int16_t(body),false,next.text.body))return false;
        // One aggregate cap, including metadata; never truncate or partially publish.
        if(next.sender.size()+next.recipient.size()+next.text.title.size()+next.text.body.size()>limit)return false;
        out=std::move(next);return true;
    }
};
}
