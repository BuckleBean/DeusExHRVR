#pragma once
#include <windows.h>
#include <cstdint>
#include <cwchar>

namespace WheelSettings {
inline constexpr int minInches=14,defaultInches=18,maxInches=30,step=2;
inline constexpr wchar_t sizeKey[]=L"HandWheelSizeInches";
constexpr bool validSize(unsigned n){
    return n>=minInches&&n<=maxInches&&n%step==0;
}
// Round to whole centimeters so the default is the original 46 cm.
constexpr float meters(unsigned inches){
    return float((inches*254+50)/100)/100.f;
}

// Zero means unavailable in a snapshot or unchanged in a request.
struct Values {
    uint8_t mode{},inches{};
    static constexpr uint8_t off=1,on=2;
    bool operator==(const Values&)const=default;
    bool present()const{return mode||inches;}
    bool available()const{return (mode==on||mode==off)&&validSize(inches);}
    bool validRequest()const{return mode<=on&&(!inches||validSize(inches));}
    void apply(Values change){
        if(change.mode)mode=change.mode;
        if(change.inches)inches=change.inches;
    }
};
static_assert(sizeof(Values)==2);

inline Values Read(const wchar_t* path){
    if(!GetPrivateProfileIntW(L"VR",L"WheelHands",1,path))return {};
    const auto size=GetPrivateProfileIntW(L"VR",sizeKey,defaultInches,path);
    return {GetPrivateProfileIntW(L"VR",L"HandWheel",1,path)?Values::on:Values::off,
            uint8_t(validSize(size)?size:defaultInches)};
}
inline bool Save(const wchar_t* path,Values change){
    if(!change.validRequest())return false;
    auto write=[&](const wchar_t* key,unsigned n){
        wchar_t text[12]{};swprintf_s(text,L"%u",n);
        return WritePrivateProfileStringW(L"VR",key,text,path)&&GetPrivateProfileIntW(L"VR",key,999,path)==n;
    };
    return (!change.inches||write(sizeKey,change.inches))&&
           (!change.mode||write(L"HandWheel",change.mode==Values::on?1u:0u));
}
}
