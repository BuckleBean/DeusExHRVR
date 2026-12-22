#pragma once
#include <windows.h>
#include <cstdio>

// Used only by the game's background writer and the companion's exit path.
// Keep the size check and any truncation on the same exclusive write handle.
namespace FailureFile {
inline constexpr LONGLONG Limit=256*1024;
template<class... Args>
inline void append(const wchar_t* path,const char* format,Args... args) noexcept {
    char line[512];
    const int length=std::snprintf(line,sizeof(line),format,args...);
    if(length<=0||size_t(length)>=sizeof(line))return;
    const HANDLE file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return;
    LARGE_INTEGER size{};
    // OPEN_ALWAYS starts at offset zero. Start fresh before a line would cross the cap.
    if(GetFileSizeEx(file,&size)&&(size.QuadPart>Limit-length?SetEndOfFile(file):
        SetFilePointerEx(file,{},nullptr,FILE_END))){
        DWORD written{};
        WriteFile(file,line,DWORD(length),&written,nullptr);
    }
    CloseHandle(file);
}
}
