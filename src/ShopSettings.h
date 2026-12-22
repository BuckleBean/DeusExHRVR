#pragma once
#include <windows.h>
#include <cstdint>
#include <cwchar>

namespace ShopSettings {
inline constexpr int minInches=14,defaultInches=19,maxInches=30;
inline constexpr wchar_t distanceKey[]=L"DeviceShopDistanceInches",scrollKey[]=L"DeviceShopScroll";
constexpr bool validDistance(unsigned n){return n>=minInches&&n<=maxInches;}

// Zero means unavailable in a snapshot or unchanged in a save request.
struct Values {
    uint8_t inches{},scroll{};
    static constexpr uint8_t off=1,on=2;
    bool operator==(const Values&)const=default;
    bool present()const{return inches||scroll;}
    bool available()const{return validDistance(inches)&&(scroll==off||scroll==on);}
    bool validRequest()const{return (!inches||validDistance(inches))&&scroll<=on;}
    void apply(Values change){
        if(change.inches)inches=change.inches;
        if(change.scroll)scroll=change.scroll;
    }
};
static_assert(sizeof(Values)==2);

inline Values Read(const wchar_t* path){
    if(!GetPrivateProfileIntW(L"VR",L"DeviceShopTouch",1,path))return {};
    const auto inches=GetPrivateProfileIntW(L"VR",distanceKey,defaultInches,path);
    return {uint8_t(validDistance(inches)?inches:defaultInches),
            GetPrivateProfileIntW(L"VR",scrollKey,1,path)?Values::on:Values::off};
}
inline bool Save(const wchar_t* path,Values change){
    if(!change.validRequest())return false;
    auto write=[&](const wchar_t* key,unsigned n){
        wchar_t text[12]{};swprintf_s(text,L"%u",n);
        return WritePrivateProfileStringW(L"VR",key,text,path)&&GetPrivateProfileIntW(L"VR",key,999,path)==n;
    };
    return (!change.inches||write(distanceKey,change.inches))&&
           (!change.scroll||write(scrollKey,change.scroll==Values::on?1u:0u));
}
}
