#pragma once
#include <windows.h>
#include <cstdint>
#include <cwchar>

namespace ApartmentSettings {
inline constexpr wchar_t resolutionKey[]=L"MainMenuApartmentResolution",msaaKey[]=L"MainMenuApartmentMSAA";
inline constexpr int minimum=50,maximum=100,step=5;
constexpr bool validPercent(unsigned p){return p>=minimum&&p<=maximum&&p%step==0;}
constexpr bool validSamples(unsigned n){return n==1||n==2||n==4;}

// Zero on the wire means unavailable or unchanged. Off is one sample in
// the renderer and on the wire, and zero in the INI.
struct Values {
    uint8_t percent{},samples{};
    bool operator==(const Values&)const=default;
    bool present()const{return percent||samples;}
    bool available()const{return validPercent(percent)&&validSamples(samples);}
    bool validRequest()const{return (!percent||validPercent(percent))&&(!samples||validSamples(samples));}
    void apply(Values change){
        if(change.percent)percent=change.percent;
        if(change.samples)samples=change.samples;
    }
    unsigned dimension(unsigned recommended)const{
        return unsigned((uint64_t(recommended)*percent+50)/100);
    }
};
static_assert(sizeof(Values)==2);
inline Values Read(const wchar_t* path){
    if(!GetPrivateProfileIntW(L"VR",L"MainMenuApartment",1,path)||
       !GetPrivateProfileIntW(L"VR",L"MainMenuApartmentQuality",1,path))return {};
    const auto p=GetPrivateProfileIntW(L"VR",resolutionKey,100,path);
    const auto n=GetPrivateProfileIntW(L"VR",msaaKey,4,path);
    return {uint8_t(validPercent(p)?p:100),uint8_t(n==0?1:n==2?2:4)};
}
inline bool Save(const wchar_t* path,Values change){
    if(!change.validRequest())return false;
    auto write=[&](const wchar_t* key,unsigned n){
        wchar_t text[12]{};swprintf_s(text,L"%u",n);
        return WritePrivateProfileStringW(L"VR",key,text,path)&&GetPrivateProfileIntW(L"VR",key,999,path)==n;
    };
    return (!change.percent||write(resolutionKey,change.percent))&&
           (!change.samples||write(msaaKey,change.samples==1?0:change.samples));
}
}
