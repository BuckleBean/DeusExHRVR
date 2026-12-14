#pragma once
#include <windows.h>
#include <cwchar>
#include <cstdint>
#include "RenderScale.h"

// Optional render scale, in percent. 0 keeps the current setting.
// Preserve any custom INI value that cannot be represented in this menu.
namespace ImagePresets {
inline constexpr uint8_t Custom=255;
struct Options {
    uint8_t scale{};
    bool Changed()const{return scale!=0;}
    bool Valid()const{return !scale||(scale>=100&&scale<=125&&scale%5==0);}
    bool Allows(Options change)const{
        return change.Valid()&&(!change.scale||(scale&&scale!=Custom));
    }
};
inline Options Read(const wchar_t* path) {
    if(GetPrivateProfileIntW(L"VR",L"ExperimentalImageControls",0,path)!=1)return {};
    wchar_t text[64]{};
    GetPrivateProfileStringW(L"VR",L"ExperimentalRenderScale",L"1",text,64,path);
    wchar_t* end{};
    const auto scale=wcstof(text,&end);
    if(end!=text&&!*end)for(int p=100;p<=125;p+=5)if(scale==p/100.f)return {uint8_t(p)};
    return {Custom};
}
inline bool Save(const wchar_t* path,Options next) {
    if(!next.Changed())return true;
    if(!Read(path).Allows(next))return false;
    wchar_t text[16]{};
    swprintf_s(text,L"1.%02d",int(next.scale)-100);
    return WritePrivateProfileStringW(L"VR",L"ExperimentalRenderScale",text,path)&&Read(path).scale==next.scale;
}
}
