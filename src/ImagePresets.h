#pragma once
#include <windows.h>
#include <cwchar>
#include <cstdint>
#include "RenderScale.h"

// HUD inset and opt-in render scale. Only scale requires restart. 0 means hidden/unchanged, 255 means
// an existing custom INI value which this menu must not silently round.
namespace ImagePresets {
inline constexpr uint8_t Custom=255;
struct Options {
    uint8_t scale{},inset{}; // percent; native HUD units plus one
    bool Changed()const{return scale||inset;}
    bool Valid()const{
        return (!scale||(scale>=100&&scale<=125&&scale%5==0)) &&
               (!inset||(inset<=241&&(inset-1)%40==0));
    }
    bool Allows(Options change)const{
        return change.Valid()&&(!change.scale||(scale&&scale!=Custom))&&
               (!change.inset||(inset&&inset!=Custom));
    }
};
inline Options Read(const wchar_t* path) {
    const bool showScale=GetPrivateProfileIntW(L"VR",L"ExperimentalImageControls",0,path)==1;
    wchar_t text[64]{};
    GetPrivateProfileStringW(L"VR",L"ExperimentalRenderScale",L"1",text,64,path);
    Options result{Custom,Custom};
    wchar_t* end{};
    const auto scale=wcstof(text,&end);
    if(end!=text&&!*end)for(int p=100;p<=125;p+=5)if(scale==p/100.f)result.scale=uint8_t(p);
    if(!showScale)result.scale=0;
    const auto inset=GetPrivateProfileIntW(L"VR",L"HudInset",0,path);
    if(inset<=240&&inset%40==0)result.inset=uint8_t(inset+1);
    return result;
}
inline bool Save(const wchar_t* path,Options next) {
    if(!next.Changed())return true;
    if(!Read(path).Allows(next))return false;
    wchar_t text[16]{};
    if(next.scale) {
        swprintf_s(text,L"1.%02d",int(next.scale)-100);
        if(!WritePrivateProfileStringW(L"VR",L"ExperimentalRenderScale",text,path))return false;
    }
    if(next.inset) {
        swprintf_s(text,L"%d",int(next.inset)-1);
        if(!WritePrivateProfileStringW(L"VR",L"HudInset",text,path))return false;
    }
    const auto saved=Read(path);
    return (!next.scale||saved.scale==next.scale)&&(!next.inset||saved.inset==next.inset);
}
}
