#pragma once
#include "DeveloperSettings.h"
#include <atomic>
#include <cstdio>
#include <cstring>

namespace QuickBarRule {
inline bool Save(const wchar_t* path,bool autoHide){
    FILE* f{};if(_wfopen_s(&f,path,L"rb")||!f)return false;
    unsigned char start[4]{};const auto n=fread(start,1,4,f);fclose(f);
    if(n!=4||memcmp(start,"[VR]",4))return false;
    return WritePrivateProfileStringW(L"VR",L"QuickBarAutoHide",autoHide?L"1":L"0",path)&&
        GetPrivateProfileIntW(L"VR",L"QuickBarAutoHide",2,path)==unsigned(autoHide);
}

// Only the HUD frame updates retryAt. Keep the visible tilde choice separate
// from the remembered preference until the file write has been verified.
struct Tilde {
    std::atomic<int> pending{-1};
    ULONGLONG retryAt{};
    int visible(int preference)const{
        const auto value=pending.load();
        return value<0?preference:value;
    }
    void cancel(){pending=-1;}
    template<class Write>
    void update(std::atomic<int>& preference,int previous,int live,ULONGLONG now,Write write){
        if(previous<0||live<0)return;
        const int prior=pending.load();
        if(prior<0&&live==previous)return;
        if(prior==live&&now<retryAt)return;
        pending=live;retryAt=now+1000;
        // Never wait behind the menu writer. A newer explicit menu save wins.
        std::unique_lock lock(DeveloperSettings::FileMutex(),std::try_to_lock);
        if(!lock||preference.load()!=previous||pending.load()!=live||!write(live!=0))return;
        int expected=live;
        if(pending.compare_exchange_strong(expected,-1))preference.compare_exchange_strong(previous,live);
    }
};
}
