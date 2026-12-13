#pragma once
#include <windows.h>
#include <cwchar>
#include "SharedPair.h"
namespace DirectionConfig {
enum class Source {Mouse,Headset,Controller,LeftController};
inline bool MotionEnabled(const wchar_t* config) {
    return GetPrivateProfileIntW(L"VR",L"MotionControls",1,config)!=0;
}
inline Source Parse(const wchar_t* value,Source fallback) {
    if(!_wcsicmp(value,L"Mouse"))return Source::Mouse;
    if(!_wcsicmp(value,L"Headset"))return Source::Headset;
    if(!_wcsicmp(value,L"Controller")||!_wcsicmp(value,L"RightController"))return Source::Controller;
    if(!_wcsicmp(value,L"LeftController"))return Source::LeftController;
    return fallback;
}
inline Source Read(const wchar_t* config,const wchar_t* key,Source fallback=Source::Mouse) {
    wchar_t value[32]{};GetPrivateProfileStringW(L"VR",key,L"",value,32,config);
    return Parse(value,fallback);
}
inline const Transport::Controller* Aim(Source source,const Transport::Tracking& t) {
    const auto* aim=source==Source::LeftController?&t.leftController:source==Source::Controller?&t.rightController:nullptr;
    return aim&&aim->valid?aim:nullptr;
}
inline const wchar_t* Value(unsigned source) {
    return source==1?L"Headset":source==2?L"Controller":source==3?L"LeftController":L"Mouse";
}
// Menu values 0-3 preserve existing direction IDs. Both uses the right
// controller as primary and adds the independent left selection path.
namespace Interaction {
inline constexpr unsigned Head=1,Right=2,Both=4;
inline constexpr Source Primary(unsigned method) {
    return method==Both?Source::Controller:static_cast<Source>(method);
}
inline constexpr bool Allowed(unsigned current,unsigned next) {
    return next==Head||next==Right||next==Both||(next==current&&(next==0||next==3));
}
inline constexpr unsigned Next(unsigned method) {
    return method==Head?Right:method==Right?Both:Head;
}
inline const wchar_t* Label(unsigned method) {
    return method==Head?L"HEAD":method==Right?L"RIGHT HAND":method==Both?L"BOTH HANDS":L"FROM CONFIG";
}
inline unsigned ReadMethod(const wchar_t* path) {
    const auto source=Read(path,L"InteractionAim");
    return source==Source::Controller&&GetPrivateProfileIntW(L"VR",L"LeftHandInteract",1,path)!=0?Both:unsigned(source);
}
inline bool WriteMethod(const wchar_t* path,unsigned method) {
    const auto current=ReadMethod(path);
    if(!Allowed(current,method))return false;
    if(current==method)return true;
    if((method==Both||method==Right)&&
       !WritePrivateProfileStringW(L"VR",L"LeftHandInteract",method==Both?L"1":L"0",path))return false;
    return WritePrivateProfileStringW(L"VR",L"InteractionAim",Value(unsigned(Primary(method))),path)!=0;
}
}
// Sprint direction, as the menu sends it: Source + 1 (1 the game's own, 2 head, 3 right hand,
// 4 left hand), or 5, as walking.
inline constexpr unsigned SprintWalking=5;
inline unsigned ReadSprint(const wchar_t* config) {
    wchar_t value[32]{};GetPrivateProfileStringW(L"VR",L"SprintDirection",L"",value,32,config);
    if(!value[0]||!_wcsicmp(value,L"Walking"))return SprintWalking;
    return unsigned(Parse(value,Source::Mouse))+1;
}
inline const wchar_t* SprintValue(unsigned mode) {return mode==SprintWalking?L"Walking":Value(mode-1);}
inline constexpr unsigned NextSprint(unsigned mode) {return mode==5?2:mode==2?4:mode==4?3:mode==3?1:5;}
inline const wchar_t* SprintLabel(unsigned mode) {
    return mode==2?L"HEAD":mode==3?L"RIGHT HAND":mode==4?L"LEFT HAND":mode==1?L"DEFAULT":L"SAME AS MOVEMENT";
}
inline const char* Name(Source source) {
    return source==Source::Headset?"Headset":source==Source::Controller?"Controller":source==Source::LeftController?"LeftController":"Mouse";
}
}
