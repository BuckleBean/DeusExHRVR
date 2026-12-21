// Standalone Win32 executable, run from scratch space with d3d11.lib.
// No game, headset or mod installation required.
#include "InstanceBuffer.h"
#include <array>
#include <cassert>
#include <cstring>
#include <wrl/client.h>
using namespace InstanceBuffer;
using Microsoft::WRL::ComPtr;
static_assert(sizeof(void*)==4);
static unsigned count,called[7],passthrough,maps;
static Buffer wrappers[7]{};
static void __fastcall upload(Buffer* b,void*,Context* ctx){
    called[count++]=unsigned(b-wrappers);
    if(b!=wrappers+4&&!(b==wrappers+3&&b->bytes==2688))return;
    D3D11_BUFFER_DESC desc{};
    b->gpu->GetDesc(&desc);assert(desc.Usage==D3D11_USAGE_DYNAMIC);
    D3D11_MAPPED_SUBRESOURCE m{};
    auto hr=ctx->Map(b->gpu,0,D3D11_MAP_WRITE_DISCARD,0,&m);
    assert(SUCCEEDED(hr)&&m.pData);
    memcpy(m.pData,b->cpu,b->bytes);ctx->Unmap(b->gpu,0);++maps;
}
static void __fastcall original(void*,void*){++passthrough;}
static HRESULT fail(Context*,bool,const void*,ID3D11Buffer**){return E_OUTOFMEMORY;}
static void verify(Context* ctx,ID3D11Buffer* gpu,ID3D11Buffer* staging,const void* data,bool want,unsigned bytes=128){
    D3D11_BUFFER_DESC d{};gpu->GetDesc(&d);
    assert(d.Usage==(want?D3D11_USAGE_DEFAULT:D3D11_USAGE_DYNAMIC));
    assert(d.ByteWidth==bytes&&d.BindFlags==4&&d.CPUAccessFlags==(want?0u:0x10000u));
    ctx->CopyResource(staging,gpu);
    D3D11_MAPPED_SUBRESOURCE out{};
    HRESULT status=ctx->Map(staging,0,D3D11_MAP_READ,0,&out);
    assert(SUCCEEDED(status)&&!memcmp(out.pData,data,bytes));ctx->Unmap(staging,0);
}
static void bindings(Context* ctx,ID3D11Buffer* v,ID3D11Buffer* p){
    ComPtr<ID3D11Buffer> vs,ps;
    ctx->VSGetConstantBuffers(5,1,&vs);ctx->PSGetConstantBuffers(5,1,&ps);
    assert(vs.Get()==v&&ps.Get()==p);
}
static void settings(){
    wchar_t temp[MAX_PATH]{},file[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH,temp)&&GetTempFileNameW(temp,L"buf",0,file));
    start(file);assert(requested&&animationRequested&&!BufferTrace::active);
    for(unsigned mode:{0u,1u,2u,3u}){
        assert(WritePrivateProfileStringW(L"VR",L"AnimationBufferUpdate",mode&1?L"1":L"0",file));
        assert(WritePrivateProfileStringW(L"VR",L"InstanceBufferUpdate",mode&2?L"1":L"0",file));
        reload(true);
        assert(animationRequested==bool(mode&1)&&requested==bool(mode&2)&&!BufferTrace::active);
    }
    assert(DeleteFileW(file));
    puts("PASS independent VR settings, both enabled by default, trace remains off");
}
int main(){
    ComPtr<ID3D11Device> device;
    ComPtr<Context> context;
    auto result=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context);
    assert(SUCCEEDED(result));
    auto ctx=context.Get();
    D3D11_BUFFER_DESC d{};d.ByteWidth=128;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    result=device->CreateBuffer(&d,nullptr,&staging);
    assert(SUCCEEDED(result));
    alignas(16) unsigned char state[0x600]{};
    unsigned data[32]{};
    *reinterpret_cast<Context**>(state+0x10)=ctx;
    auto ptrs=reinterpret_cast<Buffer**>(state+0x5a8);
    auto dirty=state+0x5c4;
    expectedVtable=123;
    for(unsigned i=0;i<7;++i){ptrs[i]=&wrappers[i];wrappers[i]={123,nullptr,data,8,128};}
    auto& b=wrappers[4];
    nativeUpload=reinterpret_cast<Upload>(&upload);
    nativeFlush=reinterpret_cast<Flush>(&original);
    BufferTrace::Row log[256]{};
    BufferTrace::active=log;
    requested=true;
    flush(state,0,0);assert(passthrough==1);
    dirty[4]=1;
    for(auto bad:{Buffer{0,nullptr,data,8,128},Buffer{123,nullptr,nullptr,8,128},
                  Buffer{123,nullptr,data,7,128},Buffer{123,nullptr,data,8,112}}){
        auto save=b;b=bad;flush(state,0,0);b=save;
    }
    assert(passthrough==5&&count==0&&dirty[4]&&!b.gpu);
    assert(update(ctx,b,true,fail).stage==BufferTrace::Retry&&!b.gpu&&!maps);
    puts("PASS only dirty index four with verified shape, no null map after failed creation");
    state[0x1c]=1;
    memset(dirty,1,7);data[31]=0xdeadbeef;
    flush(state,1,9);
    assert(count==6&&!state[0x1c]);
    for(unsigned i=0;i<7;++i){assert(!dirty[i]);if(i!=4)assert(called[i-(i>4)]==i);}
    verify(ctx,b.gpu,staging.Get(),data,true);
    assert(log[0].stage==BufferTrace::Before&&log[1].stage==BufferTrace::Created&&log[1].draw==9);
    assert(log[1].map==0&&log[1].copy==0&&!(log[1].flags&2));
    puts("PASS all seven dirty flags, original order of other six, software trace without private reads");
    ctx->VSSetConstantBuffers(5,1,&b.gpu);ctx->PSSetConstantBuffers(5,1,&b.gpu);
    auto old=b.gpu;
    ++data[7];auto failed=update(ctx,b,false,fail);
    assert(failed.stage==BufferTrace::Updated&&FAILED(failed.status)&&old==b.gpu);
    verify(ctx,b.gpu,staging.Get(),data,true);
    ComPtr<ID3D11Buffer> other;
    result=allocate(ctx,false,data,&other);assert(SUCCEEDED(result));
    for(unsigned i=0;i<2048;++i){
        bool want=(i%4)>=2;
        requested=want;data[i%32]+=i;
        state[0x1c]=1;dirty[4]=1;count=0;
        flush(state,i+2,1);assert(!dirty[4]&&!state[0x1c]);
        bindings(ctx,b.gpu,b.gpu);
        verify(ctx,b.gpu,staging.Get(),data,want);
        if(i==0){
            auto prior=b.gpu;count=0;
            auto r=update(ctx,b,true,fail);
            assert(r.stage==BufferTrace::Native&&FAILED(r.status)&&prior==b.gpu);
        }
    }
    assert(maps==513);
    assert(BufferTrace::serial==4098&&log[(4098-1)%255].serial==4098&&!log[255].serial);
    puts("PASS 2048 live changes and updates, failed switches in both directions, exact full readback, bounded trace");
    BufferTrace::configure(false);
    ctx->PSSetConstantBuffers(5,1,other.GetAddressOf());
    requested=false;dirty[4]=1;flush(state,0,0);
    bindings(ctx,b.gpu,other.Get());
    assert(BufferTrace::serial==4098);
    ctx->ClearState();b.gpu->Release();b.gpu=nullptr;
    requested=true;dirty[4]=1;flush(state,0,0);
    verify(ctx,b.gpu,staging.Get(),data,true);
    bindings(ctx,nullptr,nullptr);
    puts("PASS unrelated b5 untouched, independent trace off, teardown and fresh allocation");
    auto& a=wrappers[3];
    unsigned pose[672]{};
    a={123,nullptr,pose,168,2688};d.ByteWidth=2688;
    ComPtr<ID3D11Buffer> readPose;
    assert(SUCCEEDED(device->CreateBuffer(&d,nullptr,&readPose)));
    assert(valid<Slot::Animation>(&a)&&!valid<Slot::Animation>(&b)&&!valid(&a));
    animationRequested=true;BufferTrace::active=log;
    auto sequence=BufferTrace::serial;
    state[0x1c]=dirty[3]=dirty[4]=1;
    data[12]++;pose[671]=0x12345678;
    flush<fail>(state,5001,2);
    assert(!a.gpu&&dirty[3]&&!dirty[4]&&state[0x1c]&&BufferTrace::serial==sequence+2);
    verify(ctx,b.gpu,staging.Get(),data,true);
    flush(state,5002,2);
    assert(a.gpu&&!dirty[3]&&!state[0x1c]&&BufferTrace::serial==sequence+2);
    verify(ctx,a.gpu,readPose.Get(),pose,true,2688);
    ctx->VSSetConstantBuffers(1,1,&a.gpu);ctx->PSSetConstantBuffers(1,1,other.GetAddressOf());
    ctx->VSSetConstantBuffers(5,1,&b.gpu);ctx->PSSetConstantBuffers(5,1,&b.gpu);
    for(unsigned step=0;step<64;++step){
        const bool skin=bool(step&1),inst=bool(step&2);
        animationRequested=skin;requested=inst;
        pose[671-step]++;data[step%32]++;count=0;
        dirty[3]=dirty[4]=state[0x1c]=1;
        flush(state,5003+step,2);
        assert(!dirty[3]&&!dirty[4]&&!state[0x1c]);
        verify(ctx,a.gpu,readPose.Get(),pose,skin,2688);
        verify(ctx,b.gpu,staging.Get(),data,inst);
        ComPtr<ID3D11Buffer> vs,ps;
        ctx->VSGetConstantBuffers(1,1,&vs);ctx->PSGetConstantBuffers(1,1,&ps);
        assert(vs.Get()==a.gpu&&ps.Get()==other.Get());
        bindings(ctx,b.gpu,b.gpu);
    }
    assert(BufferTrace::serial==sequence+130);
    BufferTrace::configure(false);
    animationRequested=false;pose[0]++;dirty[3]=state[0x1c]=1;
    flush<fail>(state,5100,2);verify(ctx,a.gpu,readPose.Get(),pose,true,2688);
    dirty[3]=state[0x1c]=1;
    flush(state,5101,2);verify(ctx,a.gpu,readPose.Get(),pose,false,2688);
    assert(!dirty[3]&&!state[0x1c]);
    ctx->ClearState();a.gpu->Release();b.gpu->Release();a.gpu=b.gpu=nullptr;
    assert(device->GetDeviceRemovedReason()==S_OK);
    puts("PASS animation creation and restoration failures, mixed updates, independent b1 and b5, trace remains instance-only");
    settings();
}
