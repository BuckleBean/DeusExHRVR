#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>

namespace WristSettings {
// Zero means unavailable in a menu snapshot or unchanged in a request.
enum : uint8_t { Keep, Auto, Stacked, SideBySide, Ends };
inline constexpr bool Available(unsigned value){return value>=Auto&&value<=Ends;}
inline constexpr bool Wrap(unsigned value){return value==Stacked||value==SideBySide;}
inline std::atomic<uint8_t> current{Auto};
inline constexpr auto key=L"HandHudLayout";

inline uint8_t Read(const wchar_t* path){
    wchar_t text[16]{};
    if(!GetPrivateProfileStringW(L"VR",key,L"",text,16,path))
        return GetPrivateProfileIntW(L"VR",L"HandHudWristBand",1,path)?Auto:Ends;
    return text[0]>=L'0'&&text[0]<=L'3'&&!text[1]?uint8_t(Auto+text[0]-L'0'):uint8_t(Auto);
}
inline bool Save(const wchar_t* path,uint8_t layout){
    if(layout==Keep)return true;
    if(!Available(layout))return false;
    const wchar_t value[]{wchar_t(L'0'+layout-Auto),0};
    return WritePrivateProfileStringW(L"VR",key,value,path)&&Read(path)==layout;
}
}
