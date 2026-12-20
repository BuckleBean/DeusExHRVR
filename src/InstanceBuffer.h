#pragma once
#include "BufferTrace.h"
#include <cstddef>

// DXHRDC x86. Only the eight-row instance buffer in the seven-buffer flush
// uses the alternate path. The game still owns the wrapper, CPU copy and
// current COM reference, including destruction on device teardown.
namespace InstanceBuffer {
struct Buffer {
    uintptr_t vtable;
    ID3D11Buffer* gpu;
    const void* cpu;
    unsigned rows,bytes;
};
static_assert(sizeof(Buffer)==20&&offsetof(Buffer,bytes)==16);
using Context=ID3D11DeviceContext;
using Upload=void(__thiscall*)(Buffer*,Context*);
using Flush=void(__thiscall*)(void*);
inline Upload nativeUpload{};
inline Flush nativeFlush{};
inline uintptr_t expectedVtable{};
inline std::atomic<bool> requested{},alternateAllocated{};
inline wchar_t ini[MAX_PATH]{};
inline std::atomic<bool> watching{};
inline void reload(bool startup=false){
    static ULONGLONG last{};
    static FILETIME modified{};
    if((!startup&&!watching.load(std::memory_order_acquire))||!*ini)return;
    const auto now=GetTickCount64();
    if(!startup&&now-last<1000)return;
    last=now;
    WIN32_FILE_ATTRIBUTE_DATA file{};
    if(!GetFileAttributesExW(ini,GetFileExInfoStandard,&file)){
        // A new profile may not exist yet. Keep a saved opt-out through a transient file swap.
        if(startup&&GetLastError()==ERROR_FILE_NOT_FOUND)requested=true;
        return;
    }
    if(!startup&&!CompareFileTime(&modified,&file.ftLastWriteTime))return;
    modified=file.ftLastWriteTime;
    requested=GetPrivateProfileIntW(L"VR",L"InstanceBufferUpdate",1,ini)==1;
    BufferTrace::configure(GetPrivateProfileIntW(L"VR",L"InstanceBufferTrace",0,ini)==1);
}
inline void start(const wchar_t* path){
    wcscpy_s(ini,path);
    reload(true);
    watching.store(true,std::memory_order_release);
}

// Check the entire loop and upload, including calling convention, before
// installing this independent optional hook. Neither contains relocations.
inline bool supported(const void* loop,const void* upload){
    static constexpr char loopBytes[]=
        "\x53\x55\x56\x8b\xd9\x57\x8d\xb3\xc4\x05\x00\x00\x8d\xbb\xa8\x05\x00\x00\xbd\x07\x00\x00\x00"
        "\x80\x3e\x00\x74\x0e\x8b\x43\x10\x8b\x0f\x50\xe8\x99\x10\xfe\xff\xc6\x06\x00\x83\xc7\x04\x46"
        "\x83\xed\x01\x75\xe4\x5f\x5e\x5d\xc6\x43\x1c\x00\x5b\xc3";
    static constexpr char uploadBytes[]=
        "\x83\xec\x0c\x56\x57\x8b\xf1\xe8\x94\xff\xff\xff\x8b\x7c\x24\x18\x8b\x56\x04\x8b\x07\x8b\x40"
        "\x38\x8d\x4c\x24\x08\x51\x6a\x00\x6a\x04\x6a\x00\x52\x57\xff\xd0\x8b\x4e\x10\x8b\x56\x08\x8b"
        "\x44\x24\x08\x51\x52\x50\xe8\x17\x46\x50\x00\x8b\x56\x04\x8b\x0f\x8b\x41\x3c\x83\xc4\x0c\x6a"
        "\x00\x52\x57\xff\xd0\x5f\x5e\x83\xc4\x0c\xc2\x04\x00";
    return !memcmp(loop,loopBytes,sizeof(loopBytes)-1)&&!memcmp(upload,uploadBytes,sizeof(uploadBytes)-1);
}

inline bool valid(const Buffer* b){
    return b&&b->vtable==expectedVtable&&b->cpu&&b->rows==8&&b->bytes==128;
}
inline HRESULT allocate(Context* ctx,bool alternate,const void* data,ID3D11Buffer** out){
    ID3D11Device* device{};
    ctx->GetDevice(&device);
    if(!device)return E_FAIL;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=128;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    desc.Usage=alternate?D3D11_USAGE_DEFAULT:D3D11_USAGE_DYNAMIC;
    if(!alternate)desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    const D3D11_SUBRESOURCE_DATA initial{data,0,0};
    const HRESULT hr=device->CreateBuffer(&desc,&initial,out);
    device->Release();
    return hr;
}
inline void replace(Context* ctx,Buffer& b,ID3D11Buffer* fresh){
    auto old=b.gpu;
    b.gpu=fresh;
    if(!old)return;
    // Cache keys in the game are wrapper addresses. If b5 still contains
    // the old resource, update it in place. Leave unrelated bindings alone.
    ID3D11Buffer *vs{},*ps{};
    ctx->VSGetConstantBuffers(5,1,&vs);
    ctx->PSGetConstantBuffers(5,1,&ps);
    if(vs==old)ctx->VSSetConstantBuffers(5,1,&fresh);
    if(ps==old)ctx->PSSetConstantBuffers(5,1,&fresh);
    if(vs)vs->Release();
    if(ps)ps->Release();
    old->Release();
}
struct Result { BufferTrace::Stage stage; HRESULT status; };
using Allocate=HRESULT(*)(Context*,bool,const void*,ID3D11Buffer**);
inline Result update(Context* ctx,Buffer& b,bool want,Allocate create=allocate){
    bool alternate=false;
    if(b.gpu){
        D3D11_BUFFER_DESC d{};
        b.gpu->GetDesc(&d);
        alternate=d.Usage==D3D11_USAGE_DEFAULT;
        if(d.ByteWidth!=128||d.BindFlags!=D3D11_BIND_CONSTANT_BUFFER||
           (!alternate&&d.Usage!=D3D11_USAGE_DYNAMIC)||d.MiscFlags||d.StructureByteStride||
           d.CPUAccessFlags!=(alternate?0u:unsigned(D3D11_CPU_ACCESS_WRITE)))return {BufferTrace::Retry,E_INVALIDARG};
    }
    HRESULT hr=S_OK;
    if(want!=alternate){
        ID3D11Buffer* fresh{};
        hr=create(ctx,want,b.cpu,&fresh);
        if(SUCCEEDED(hr)&&fresh){
            if(want)alternateAllocated.store(true,std::memory_order_relaxed);
            replace(ctx,b,fresh);
            return {want?BufferTrace::Created:BufferTrace::Restored,S_OK};
        }
        // Keep any existing resource valid, including on a failed live switch.
        // With no usable buffer retry on the next flush, never Map null.
        if(!b.gpu)return {BufferTrace::Retry,FAILED(hr)?hr:E_FAIL};
    }
    if(alternate){
        ctx->UpdateSubresource(b.gpu,0,nullptr,b.cpu,0,0);
        return {BufferTrace::Updated,hr};
    }
    nativeUpload(&b,ctx);
    return {BufferTrace::Native,hr};
}
inline void flush(unsigned char* state,DWORD frame,DWORD draw){
    auto dirty=state+0x5c4;
    auto buffers=reinterpret_cast<Buffer**>(state+0x5a8);
    if(!dirty[4]||!valid(buffers[4])){nativeFlush(state);return;}
    const bool want=requested.load(std::memory_order_relaxed);
    auto trace=BufferTrace::active.load();
    if(!want&&!trace){
        auto gpu=buffers[4]->gpu;
        if(!gpu||!alternateAllocated.load(std::memory_order_relaxed)){nativeFlush(state);return;}
        D3D11_BUFFER_DESC d{};gpu->GetDesc(&d);
        if(d.Usage==D3D11_USAGE_DYNAMIC){nativeFlush(state);return;}
    }
    auto ctx=*reinterpret_cast<Context**>(state+0x10);
    if(!ctx){nativeFlush(state);return;}
    // Preserve the game's order, including any preceding larger upload.
    bool retry=false;
    for(unsigned i=0;i<7;++i){
        if(!dirty[i])continue;
        auto b=buffers[i];
        if(i!=4)nativeUpload(b,ctx);
        else {
            if(trace)BufferTrace::record(trace,ctx,b->gpu,frame,draw,want,BufferTrace::Before);
            const auto result=update(ctx,*b,want);
            if(trace)BufferTrace::record(trace,ctx,b->gpu,frame,draw,want,result.stage,result.status);
            if(result.stage==BufferTrace::Retry){retry=true;continue;}
        }
        dirty[i]=0;
    }
    state[0x1c]=retry?1:0;
}
}
