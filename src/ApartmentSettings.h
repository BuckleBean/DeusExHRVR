#pragma once
#include <windows.h>
#include <cstdint>
#include <cwchar>

namespace ApartmentSettings {
inline constexpr wchar_t resolutionKey[]=L"MainMenuApartmentResolution",msaaKey[]=L"MainMenuApartmentMSAA";
inline constexpr wchar_t raysKey[]=L"MainMenuApartmentGodRays";
inline constexpr uint8_t raysOff=1,raysOn=2;
inline constexpr int minimum=50,maximum=100,step=5;
constexpr bool validPercent(unsigned p){return p>=minimum&&p<=maximum&&p%step==0;}
constexpr bool validSamples(unsigned n){return n==1||n==2||n==4;}

// Zero on the wire means unavailable or unchanged. Off is one sample in
// the renderer and on the wire, and zero in the INI.
struct Values {
    uint8_t percent{};
    // Keep the original two-byte layout. The low six bits still hold
    // 1, 2 or 4 samples. Zero in the new high bits means unavailable/keep.
    uint8_t samples:6{},rays:2{};
    bool operator==(const Values&)const=default;
    bool present()const{return percent||samples||rays;}
    bool available()const{return validPercent(percent)&&validSamples(samples);}
    bool hasRaysControl()const{return available()&&(rays==raysOff||rays==raysOn);}
    bool validRequest()const{return rays<=raysOn&&(!percent||validPercent(percent))&&(!samples||validSamples(samples));}
    void apply(Values change){
        if(change.percent)percent=change.percent;
        if(change.samples)samples=change.samples;
        if(change.rays)rays=change.rays;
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
    const auto rays=GetPrivateProfileIntW(L"VR",raysKey,1,path);
    return {uint8_t(validPercent(p)?p:100),uint8_t(n==0?1:n==2?2:4),rays?raysOn:raysOff};
}
inline bool Save(const wchar_t* path,Values change){
    if(!change.validRequest())return false;
    auto write=[&](const wchar_t* key,unsigned n){
        wchar_t text[12]{};swprintf_s(text,L"%u",n);
        return WritePrivateProfileStringW(L"VR",key,text,path)&&GetPrivateProfileIntW(L"VR",key,999,path)==n;
    };
    return (!change.percent||write(resolutionKey,change.percent))&&
           (!change.samples||write(msaaKey,change.samples==1?0:change.samples))&&
           (!change.rays||write(raysKey,change.rays==raysOn?1:0));
}
}
