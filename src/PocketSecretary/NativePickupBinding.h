#pragma once
#include "SecretaryCapture.h"
namespace SecretaryExperiment {
struct NativePickupBinding {
    SecretaryCapture reader;
    bool isPickup(uint32_t action,uint32_t expression=0)const{
        uint32_t desc{},name{},type{},group{},kind{},count{},children{};
        if(!reader.field(action,4,4,desc)||!reader.field(desc,0,4,name)||
           (expression&&uint64_t(desc)+4!=expression)||!reader.field(desc,4,4,type)||type!=2||
           !reader.field(desc,8,4,group)||!reader.field(group,0,4,kind)||kind!=1||
           !reader.field(group,4,4,count)||count!=2||!reader.field(group,8,4,children))return false;
        std::string text;if(!CopyEngineString(name,reader.read,32,text)||text!="pickupitem")return false;
        for(unsigned i=0;i<2;++i){uint32_t leaf{},source{},code{},edge{};
            if(!reader.field(children,i*12,4,type)||type||!reader.field(children,i*12+4,4,leaf)||
               !reader.field(leaf,0,4,source)||source!=(i?4u:0u)||
               !reader.field(leaf,4,4,code)||code!=(i?36u:1u)||!reader.field(leaf,8,4,edge)||edge)return false;
        }
        return true;
    }
    bool uncached(uint32_t action)const{
        uint32_t forced{},cached{};return reader.field(action,0,1,forced)&&!forced&&reader.field(action,1,1,cached)&&!cached;
    }
};
}
