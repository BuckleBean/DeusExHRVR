#pragma once
#include <windows.h>
#include <cwchar>
#include <cstdint>
#include "RenderScale.h"
#include "PlayerPages.h"
#include "WheelSettings.h"
#include "ShopSettings.h"
#include "WristSettings.h"
#include "ApartmentSettings.h"

// Optional render scale, in percent. 0 keeps the current setting.
// Preserve any custom INI value that cannot be represented in this menu.
namespace ImagePresets {
inline constexpr uint8_t Custom=255;
struct Options {
    uint8_t scale{};
    PlayerPages::Edit pages{};
    WheelSettings::Values wheel{};
    uint8_t wrist{};
    ApartmentSettings::Values apartment{};
    ShopSettings::Values shop{};
    bool Changed()const{return scale!=0||pages.after.present()||wheel.present()||wrist||apartment.present()||shop.present();}
    bool Valid()const{return pages.valid()&&wheel.validRequest()&&shop.validRequest()&&apartment.validRequest()&&wrist<=WristSettings::Ends&&(!scale||(scale>=100&&scale<=125&&scale%5==0));}
    bool Allows(Options change)const{
        return change.Valid()&&(!change.shop.present()||shop.available())&&
            (!change.apartment.present()||apartment.available())&&
            (!change.apartment.rays||apartment.hasRaysControl())&&
            (!change.wrist||WristSettings::Available(wrist))&&
            (!change.wheel.present()||wheel.available())&&(!change.scale||(scale&&scale!=Custom));
    }
};
inline Options Read(const wchar_t* path) {
    wchar_t text[64]{};
    GetPrivateProfileStringW(L"VR",L"ExperimentalRenderScale",L"1",text,64,path);
    wchar_t* end{};
    const auto scale=wcstof(text,&end);
    Options result{Custom,{},WheelSettings::Read(path),WristSettings::Read(path),ApartmentSettings::Read(path),ShopSettings::Read(path)};
    if(end!=text&&!*end)for(int p=100;p<=125;p+=5)if(scale==p/100.f)result.scale=uint8_t(p);
    return result;
}
inline bool Save(const wchar_t* path,Options next) {
    if(!next.Valid())return false;
    if(!Read(path).Allows(next))return false;
    if(!next.pages.save(path))return false;
    if(!WheelSettings::Save(path,next.wheel))return false;
    if(!WristSettings::Save(path,next.wrist))return false;
    if(!ApartmentSettings::Save(path,next.apartment))return false;
    if(!ShopSettings::Save(path,next.shop))return false;
    if(!next.scale)return true;
    wchar_t text[16]{};
    swprintf_s(text,L"1.%02d",int(next.scale)-100);
    return WritePrivateProfileStringW(L"VR",L"ExperimentalRenderScale",text,path)&&Read(path).scale==next.scale;
}
}
