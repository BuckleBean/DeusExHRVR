#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#endif

// Diagnostic indices follow DeveloperSettings::Diagnostics. The menu distinguishes
// enabled observation from evidence that the recorder has actually written data.
namespace LogState {
inline std::atomic<int> displayOverride{-1};
inline std::atomic<uint32_t> full{},errors{},recorded{};
inline void note(unsigned id,bool capped=false){
    const auto bit=1u<<id;
    if(!(recorded.load()&bit))recorded.fetch_or(bit);
    if(capped)full.fetch_or(bit);
}
inline void error(unsigned id){errors.fetch_or(1u<<id);}
inline int open(unsigned id,FILE** file,const char* path,const char* mode){
    const int result=fopen_s(file,path,mode);
    if(result)error(id);
    return result;
}
inline int close(unsigned id,FILE* file,bool capped=false){
    const bool failed=ferror(file)!=0;
    const int result=fclose(file);
    if(failed||result)error(id);
    else note(id,capped);
    return result;
}
inline void clear(unsigned changed){errors.fetch_and(~changed);recorded.fetch_and(~changed);}
inline bool rotate(const char* path,const char* previous){
#ifdef _WIN32
    return MoveFileExA(path,previous,MOVEFILE_REPLACE_EXISTING)!=0;
#else
    return std::rename(path,previous)==0;
#endif
}
}
