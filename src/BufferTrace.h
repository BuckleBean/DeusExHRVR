#pragma once
#include <windows.h>
#include <d3d11.h>
#include <atomic>
#include <cstdint>
#include <cstdio>

// Optional 16 KiB rolling file. No screenshot, absolute pointer, crash handler,
// allocations or file calls in the draw hook. Windows owns the mapping until exit.
namespace BufferTrace {
static_assert(sizeof(void*)==4);
enum Stage : unsigned { Before=1, Native=2, Updated=3, Created=4, Restored=5, Retry=6 };
struct Row {
    LONG serial;
    DWORD tick, thread, frame, draw, context, generation, stage;
    DWORD map, copy, initialMap, initialCopy, flags, result, calls, magic;
};
static_assert(sizeof(Row)==64);
inline std::atomic<Row*> active{};
inline Row* storage{};
inline std::atomic_flag publishing=ATOMIC_FLAG_INIT;
inline LONG serial{},nextContext{},nextGeneration{};
inline void configure(bool enabled) {
    if(enabled&&!storage){
        wchar_t path[96];
        swprintf_s(path,L"DeusExHRVR-buffer-%lu-%llu.bin",GetCurrentProcessId(),GetTickCount64());
        HANDLE file=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return;
        HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(Row)*256,nullptr);
        CloseHandle(file);
        if(!map)return;
        storage=static_cast<Row*>(MapViewOfFile(map,FILE_MAP_WRITE,0,0,0));
        CloseHandle(map);
        if(storage)ZeroMemory(storage,sizeof(Row)*256);
    }
    active.store(enabled?storage:nullptr);
}
inline bool matches(HMODULE module,DWORD stamp,DWORD image) {
    if(!module)return false;
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    auto nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(uintptr_t(module)+dos->e_lfanew);
    return nt->FileHeader.TimeDateStamp==stamp&&nt->OptionalHeader.SizeOfImage==image;
}

// Diagnostic only. Restrict inspection to the exact x86 runtime entry, driver
// images and context layout used by the four dumps. Unknown versions still get
// upload events. Never modify or call anything through the private table.
struct Observer {
    ID3D11DeviceContext* context{};
    ID3D11Buffer* buffer{};
    uintptr_t mapEntry{},nv{};
    DWORD id{},generation{},firstMap{},firstCopy{},calls{};
    void identify(ID3D11DeviceContext* ctx,uintptr_t entry) {
        *this={};
        context=ctx;mapEntry=entry;id=InterlockedIncrement(&nextContext);
        HMODULE rt{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(entry),&rt)||entry!=uintptr_t(rt)+0x1b11e0||
                !matches(rt,0x221d24cf,0x1ea000))return;
        auto driver=GetModuleHandleW(L"nvwgf2um.dll");
        if(!matches(driver,0x6b00e45d,0x3cda000))return;
        MEMORY_BASIC_INFORMATION page{};
        if(!VirtualQuery(ctx,&page,sizeof(page))||page.State!=MEM_COMMIT||
           (page.Protect&(PAGE_GUARD|PAGE_NOACCESS))||
           uintptr_t(ctx)+0x2fc>uintptr_t(page.BaseAddress)+page.RegionSize)return;
        nv=uintptr_t(driver);
    }
    DWORD offset(uintptr_t p)const {return p>=nv&&p-nv<0x3cda000?DWORD(p-nv):0;}
    void sample(Row& r) {
        if(!nv)return;
        // Public context = internal context + 0x70. Private slots +0x2f8 and +0x368.
        auto p=reinterpret_cast<uintptr_t>(context);
        __try {
            r.map=offset(*reinterpret_cast<const volatile uintptr_t*>(p+0x288));
            r.copy=offset(*reinterpret_cast<const volatile uintptr_t*>(p+0x2f8));
        } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
            nv=0;return;
        }
        if(calls==1&&r.stage==Before){firstMap=r.map;firstCopy=r.copy;}
        r.initialMap=firstMap;r.initialCopy=firstCopy;r.flags|=2;
        if(r.map!=firstMap||r.copy!=firstCopy)r.flags|=4;
        if(r.map==0x5642f0||(r.map&&r.map==r.copy))r.flags|=8;
    }
};
inline void publish(Row& dest,const Row& row,LONG sequence){
    InterlockedExchange(&dest.serial,0);
    memcpy(&dest.tick,&row.tick,sizeof(Row)-sizeof(LONG));
    InterlockedExchange(&dest.serial,sequence);
}
inline void record(Row* ring,ID3D11DeviceContext* ctx,ID3D11Buffer* buffer,DWORD frame,DWORD draw,
                   bool requested,Stage stage,HRESULT result=S_OK) {
    static thread_local Observer obs{};
    const auto entry=(*reinterpret_cast<const uintptr_t* const*>(ctx))[14];
    if(obs.context!=ctx||obs.mapEntry!=entry)obs.identify(ctx,entry);
    if(obs.buffer!=buffer||stage==Created||stage==Restored){
        obs.buffer=buffer;obs.generation=InterlockedIncrement(&nextGeneration);
    }
    if(stage==Before)++obs.calls;
    Row r{};
    r.magic=0x31464249; // IBF1
    r.tick=GetTickCount();r.thread=GetCurrentThreadId();r.frame=frame;r.draw=draw;
    r.context=obs.id;r.generation=obs.generation;r.stage=stage;r.calls=obs.calls;
    r.flags=requested?1:0;r.result=DWORD(result);obs.sample(r);
    if(publishing.test_and_set(std::memory_order_acquire))return;
    const LONG seq=InterlockedIncrement(&serial);
    publish(ring[(DWORD(seq)-1)%255],r,seq);
    // Pin the first unexpected sample even if the rolling window advances.
    if((r.flags&12)&&!ring[255].serial)publish(ring[255],r,seq);
    publishing.clear(std::memory_order_release);
}
}
