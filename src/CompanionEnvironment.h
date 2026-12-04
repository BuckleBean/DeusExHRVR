#pragma once
#include <string>
#include <cwchar>
#include <cwctype>
#include <windows.h>
// Separate SteamVR identity for the companion (Mark, December 4: "Build the separate-identity test").
// The game is started by Steam, and the companion inherits its environment. SteamVR filed
// the companion under steam.app.238010, the same key as Steam's desktop-game window, which it
// then docks into the dashboard when the companion starts (vrwebhelper_systemui.txt, December 4).
// [VR] CompanionSeparateSteamVRApp=1 (default; 0 = inherit everything, as before) starts the
// companion without the variables below. Untested guess: SteamVR takes the key from them.
// Read at each companion start.
namespace CompanionEnvironment {
inline constexpr const wchar_t* Removed[]={L"SteamAppId",L"SteamGameId",L"SteamOverlayGameId"};
inline bool IsRemoved(const wchar_t* entry) {
    const wchar_t* equals=wcschr(entry+(entry[0]==L'='?1:0),L'='); // "=C:=C:\..." entries start with '='
    if(!equals)return false;
    const size_t length=size_t(equals-entry);
    for(const wchar_t* name:Removed)
        if(wcslen(name)==length&&!_wcsnicmp(entry,name,length))return true;
    return false;
}
// block: a Windows environment block (entries ending in NUL, then a final NUL).
// Returns the same block without the Removed variables; names lists what was removed (name=value; ...).
inline std::wstring Without(const wchar_t* block,std::wstring* names=nullptr) {
    std::wstring out;
    for(const wchar_t* entry=block;entry&&*entry;entry+=wcslen(entry)+1) {
        if(IsRemoved(entry)){if(names){if(!names->empty())*names+=L"; ";*names+=entry;}continue;}
        out.append(entry);out.push_back(L'\0');
    }
    if(out.empty())out.push_back(L'\0');
    out.push_back(L'\0');
    return out;
}
inline bool Enabled() {
    wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    return GetPrivateProfileIntW(L"VR",L"CompanionSeparateSteamVRApp",1,config)!=0;
}
// Starts the companion; with the setting on, without the Removed variables.
// removed receives what was left out ("" when nothing was, or when the setting is off).
inline BOOL Start(const std::wstring& exe,wchar_t* cmd,const std::wstring& dir,PROCESS_INFORMATION& pi,bool& separate,std::wstring& removed) {
    STARTUPINFOW si{};si.cb=sizeof(si);
    separate=Enabled();removed.clear();
    std::wstring environment;
    if(separate) {
        wchar_t* current=GetEnvironmentStringsW();
        if(current){environment=Without(current,&removed);FreeEnvironmentStringsW(current);}
    }
    void* block=environment.empty()?nullptr:environment.data();
    return CreateProcessW(exe.c_str(),cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW|(block?CREATE_UNICODE_ENVIRONMENT:0),block,dir.c_str(),&si,&pi);
}
}
