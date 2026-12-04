#pragma once
#include <windows.h>
#include "ButtonBindings.h"
#include <cwchar>
// Settings-menu button names follow the controller SteamVR reports in use.
template<class Check> void ControllerNamesChecks(Check& check) {
    using namespace ButtonBindings;
    auto is=[](const wchar_t* a,const wchar_t* b){return !wcscmp(a,b);};
    check(is(SourceLabel(1,Names::Touch),L"RIGHT B")&&is(SourceLabel(2,Names::Touch),L"LEFT X")&&is(SourceLabel(3,Names::Touch),L"LEFT Y"),"Quest names are unchanged");
    check(is(SourceLabel(1,Names::Frame),L"RIGHT Y")&&is(SourceLabel(2,Names::Frame),L"RIGHT X")&&is(SourceLabel(3,Names::Frame),L"RIGHT B")&&is(SourceLabel(0,Names::Frame),L"RIGHT A"),"Steam Frame names match the buttons its layout binds");
    check(is(SourceLabel(2,Names::Index),L"LEFT A")&&is(SourceLabel(3,Names::Index),L"LEFT B")&&is(SourceLabel(1,Names::Index),L"RIGHT B"),"Index names match the buttons its layout binds");
    check(is(SourceLabel(4,Names::Frame),L"LEFT GRIP")&&is(SourceLabel(9,Names::Index),L"RIGHT TRIGGER")&&is(SourceLabel(10,Names::Frame),L""),"grips, sticks and triggers keep their names; out of range is empty");
    check(names==Names::Touch&&is(SourceLabel(2),L"LEFT X"),"Quest names until SteamVR reports another controller");
}
