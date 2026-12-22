#pragma once
#include <windows.h>
#include <cstdio>

namespace HostFailureLog {
inline constexpr char Adapter[]="no matching graphics adapter";
inline constexpr char Device[]="D3D11 device creation failed";
inline constexpr char Shared[]="shared texture open failed";
inline constexpr char Mutex[]="shared texture keyed mutex unavailable";
inline constexpr char Layout[]="shared texture dimensions, format or layout mismatch";
inline constexpr char Texture[]="private texture creation failed";
inline constexpr char Acquire[]="frame transfer acquire failed";
inline constexpr char Release[]="frame transfer release failed";

struct Reporter {
    DWORD gamePid;
    const wchar_t* ini=L"DeusExHRVR.ini";
    const wchar_t* log=L"DeusExHRVR-host-exit.log";
    void record(LONG generation,const char* reason,HRESULT status=S_OK)const noexcept {
        // Some failures precede XR initialization and the first settings sync.
        // Read only at a fatal exit, including changes saved during play.
        wchar_t path[MAX_PATH]{};
        const auto n=GetFullPathNameW(ini,MAX_PATH,path,nullptr);
        if(!n||n>=MAX_PATH||!GetPrivateProfileIntW(L"VR",L"RuntimeDiagnosticLog",0,path))return;
        FILE* file{};
        if(_wfopen_s(&file,log,L"a"))return;
        char code[40]{};
        if(status!=S_OK)std::snprintf(code,sizeof(code)," status=0x%08lX",static_cast<unsigned long>(status));
        std::fprintf(file,"[%llu] companion exit pid=%lu gamePid=%lu generation=%ld reason=%s%s\n",
            GetTickCount64(),GetCurrentProcessId(),gamePid,generation,reason,code);
        std::fclose(file);
    }
};
}
