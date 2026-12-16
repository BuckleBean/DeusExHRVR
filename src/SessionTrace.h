#pragma once
#include "LogState.h"
#include <cstdarg>

namespace SessionTrace {
constexpr unsigned Quick=22,Crash=23;
inline std::atomic<bool> quick{},crash{};
inline std::atomic<unsigned> lines[2]{};
inline std::atomic<int> camera{-1};
inline unsigned observers{},gateObservers{},ownerObservers{};
inline std::atomic<unsigned> quickTap{},quickEpoch{};
inline void write(unsigned id,const char* format,...){
    if(!(id==Quick?quick:crash).load())return;
    constexpr unsigned limit=24000;
    auto& count=lines[id-Quick];
    if(count.load()>=limit)return;
    unsigned n=count.fetch_add(1);
    if(n>=limit)return;
    char message[360]{};
    va_list args;va_start(args,format);vsnprintf(message,sizeof(message),format,args);va_end(args);
    FILE* f{};
    if(LogState::open(id,&f,id==Quick?"DeusExHRVR-quicksave.log":"DeusExHRVR-crash.log","a"))return;
    fprintf(f,"[%llu] pid=%lu tid=%lu %s\n",GetTickCount64(),GetCurrentProcessId(),GetCurrentThreadId(),message);
    LogState::close(id,f,n+1==limit);
}

// A file-backed ring survives abrupt process exit. No CRT, locks, allocation,
// stack walking or synchronous file calls from the exception callback.
struct Fault {
    LONG serial;
    DWORD tick,thread,code,pc,operation,address,pid;
};
static_assert(sizeof(Fault)==32);
inline Fault* ring{};
inline LONG serial{};
inline void* handler{};
inline bool relevant(DWORD code){
    switch(code){
    case EXCEPTION_ACCESS_VIOLATION: case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_ILLEGAL_INSTRUCTION: case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_STACK_OVERFLOW: case 0xc0000374: case 0xc0000409:
    case 0xc0000017: case 0xe06d7363:return true;
    default:return false;
    }
}
inline LONG CALLBACK observe(EXCEPTION_POINTERS* info){
    if(!crash.load()||!ring||!info||!info->ExceptionRecord)return EXCEPTION_CONTINUE_SEARCH;
    const auto& e=*info->ExceptionRecord;
    if(!relevant(e.ExceptionCode))return EXCEPTION_CONTINUE_SEARCH;
    const bool access=(e.ExceptionCode==EXCEPTION_ACCESS_VIOLATION||e.ExceptionCode==EXCEPTION_IN_PAGE_ERROR)&&e.NumberParameters>=2;
    LONG seq=InterlockedIncrement(&serial);
    Fault& f=ring[(unsigned(seq)-1)%256];
    InterlockedExchange(&f.serial,0);
    f.tick=GetTickCount();f.thread=GetCurrentThreadId();f.code=e.ExceptionCode;
    f.pc=DWORD(uintptr_t(e.ExceptionAddress));f.pid=GetCurrentProcessId();
    f.operation=access?DWORD(e.ExceptionInformation[0]):0;
    f.address=access?DWORD(e.ExceptionInformation[1]):0;
    InterlockedExchange(&f.serial,seq);
    return EXCEPTION_CONTINUE_SEARCH;
}
inline bool prepare(){
    if(!ring){
        wchar_t name[96];swprintf_s(name,L"DeusExHRVR-faults-%lu-%llu.bin",GetCurrentProcessId(),GetTickCount64());
        HANDLE file=CreateFileW(name,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(Fault)*256,nullptr);
        CloseHandle(file);
        if(!map)return false;
        ring=static_cast<Fault*>(MapViewOfFile(map,FILE_MAP_WRITE,0,0,0));
        CloseHandle(map);
        if(!ring)return false;
        // Keep the view valid for in-flight callbacks until process teardown.
        ZeroMemory(ring,sizeof(Fault)*256);
    }
    if(!handler)handler=AddVectoredExceptionHandler(0,observe);
    return handler!=nullptr;
}
inline void configure(unsigned changed,unsigned saved){
    if(changed&(1u<<Quick)){
        quick=(saved&(1u<<Quick))!=0;
        ++quickEpoch;
        if(quick&&(observers!=4||gateObservers!=6||ownerObservers!=2))LogState::error(Quick);
        write(Quick,"enabled observers=%u/4 gates=%u/6 owners=%u/2 tick=ms UI events do not confirm disk writes",observers,gateObservers,ownerObservers);
    }
    if(changed&(1u<<Crash)){
        crash=(saved&(1u<<Crash))!=0;
        if(crash){
            if(!prepare())LogState::error(Crash);
            HMODULE mod{};
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&observe),&mod);
            write(Crash,"enabled game=%p mod=%p exceptions=%d first-chance includes handled faults",
                (void*)GetModuleHandleW(nullptr),(void*)mod,handler!=nullptr);
        }else if(handler&&RemoveVectoredExceptionHandler(handler))handler=nullptr;
    }
}
inline void heartbeat(uint64_t frame,unsigned screens){
    if(!crash)return;
    static uint64_t last{};
    const auto now=GetTickCount64();
    if(now-last<1000)return;
    MEMORYSTATUSEX m{};m.dwLength=sizeof(m);GlobalMemoryStatusEx(&m);
    write(Crash,"frame=%llu gapMs=%llu camera=%d screens=%x freeVirtualMB=%llu freeCommitMB=%llu faults=%ld",
        frame,last?now-last:0,camera.load(),screens,m.ullAvailVirtual>>20,m.ullAvailPageFile>>20,InterlockedCompareExchange(&serial,0,0));
    last=now;
}
}
