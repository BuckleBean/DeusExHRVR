// Standalone x86 D3D11. No game or runtime. Run with --hardware for the local adapter.
#include "SlowFrameGpu.h"
#include "EyeStages.h"
#include <cassert>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <thread>
using Microsoft::WRL::ComPtr;
using namespace SlowFrame;
namespace W=SlowFrame::World;
namespace E=SlowFrame::Eyes;
static constexpr U ao=0xe95458130a0a8383ull,light=0x2fad84570c584d4dull,
    otherLight=0xd60f04e26fce2af3ull,bloom=0x0bc8c75a0fbf2ad3ull;
int main(int argc,char**){
    const bool hw=argc>1;
    static File data{};
    file=&data;
    data.header={0x31465253,1,GetCurrentProcessId(),sizeof(Row),frequency(),Capacity,Good,0,0,now(),0,0,0};
    wchar_t ini[MAX_PATH]{};assert(GetFullPathNameW(L"combined-test.ini",MAX_PATH,ini,nullptr));
    auto set=[&](const wchar_t* value){
        assert(WritePrivateProfileStringW(L"VR",L"RenderPrepLog",value,ini));
        init(ini);
    };
    set(L"0");assert(!live());
    set(L"4");const auto old=live();assert(eyeMode(old)&&!passMode(old));
    set(L"5");assert(live()!=old&&passMode(live())&&eyeMode(live())&&loopMode(live())&&targeted(live()));
    assert(!W::classify(0)&&!W::classify(light^1)&&W::classify(ao)==1&&W::classify(otherLight)==2&&W::classify(bloom)==3);
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,hw?D3D_DRIVER_TYPE_HARDWARE:D3D_DRIVER_TYPE_WARP,
        nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&c)));
    gpu.attach(d.Get(),c.Get());
    E::coverage=31;Loop::coverage=8191;E::observe(live(),c.Get(),false);
    bool foreign=false;
    std::thread t([&]{foreign=gpu.beginDraw(6,7,false);});t.join();assert(!foreign&&!W::active);
    const char program[]=
        "float4 vs(uint i:SV_VertexID):SV_Position {return float4(i==1?3:-1,i==2?-3:1,0,1);}"
        "float4 ps():SV_Target {return float4(0.5,0.2,1,1);}";
    auto compile=[&](const char* name,const char* profile){
        ComPtr<ID3DBlob> b;
        assert(SUCCEEDED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,name,profile,0,0,&b,nullptr)));
        return b;
    };
    auto v=compile("vs","vs_5_0"),p=compile("ps","ps_5_0");
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    assert(SUCCEEDED(d->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs)));
    assert(SUCCEEDED(d->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps)));
    c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ComPtr<ID3D11RenderTargetView> targets[2];
    for(unsigned i=0;i<2;++i){
        D3D11_TEXTURE2D_DESC desc{};desc.Width=64u<<i;desc.Height=32u<<i;
        desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> tex;
        assert(SUCCEEDED(d->CreateTexture2D(&desc,nullptr,&tex)));
        assert(SUCCEEDED(d->CreateRenderTargetView(tex.Get(),nullptr,&targets[i])));
    }
    auto emit=[&](U shader,unsigned eye,bool excluded=false){
        auto* s=W::active;
        unsigned part=s?s->before(shader,eye,excluded):0;
        unsigned index=shader!=ao;
        {
            E::Scope state(E::StateHook);
            c->OMSetRenderTargets(1,targets[index].GetAddressOf(),nullptr);
            D3D11_VIEWPORT vp{0,0,float(64u<<index),float(32u<<index),0,1};
            c->RSSetViewports(1,&vp);
        }
        if(part)s->after(part,eye);
        c->Draw(3,0);
    };
    for(unsigned q=1;q<=78;++q){
        Loop::nextCamera();Span cam(Camera,q,q);cam.end(1);
        Loop::arm(live(),q,q,1);
        for(int i=0;i<8;++i){Span scene(SceneCreate,q,q);scene.end();Loop::created(live(),q);}
        for(unsigned i=0;i<16;++i){
            const unsigned eye=i<8?1:2;
            Span lock(SceneLock,q,q);lock.end();
            Span draw(SceneDraw,q,q);
            const bool on=gpu.beginDraw(q-1,q,false);
            if(on)assert(bool(W::active)==(W::select(q)!=W::Control));
            Loop::Eye resources(draw);E::Eye stage(draw);
            if(i%8==0){
                emit(ao,eye);emit(light,eye);emit(otherLight,eye);emit(light,eye,true);emit(light,eye);
            }
            if(i%8==6)emit(bloom,eye);
            stage.stop();if(on)gpu.endDraw(eye);
            assert(!W::active);
            draw.end(eye);resources.finish(eye);stage.finish(eye);
        }
        Span offer(Offer,q,q);gpu.arrive(q,live());
        if(gpu.startCopy())gpu.endCopy();
        offer.end(259);
        // Test harness only. The game already flushes after the offer.
        c->Flush();Sleep(2);
    }
    unsigned totals[3]{},runs=0,cold=0;
    for(auto& r:data.bank[0]){
        if(r.kind==PassRun){
            assert(r.frame==r.sequence&&r.start<=r.end&&r.b&&r.cycles0&&r.cycles0<=2);
            const unsigned width=(r.flags>>2&3)==1?64:128;
            assert(r.cycles1==(width|(U(width/2)<<16)|(U(1)<<32)));
            if(W::select(r.frame)==W::Statistics){
                assert(r.cpu0>=U(width)*width/2*r.cycles0&&r.cpu1==r.cycles0);
            }else assert(!r.cpu0&&!r.cpu1&&W::select(r.frame)==W::Timestamps);
            ++runs;
        }
        if(r.kind==PassSummary){
            assert((r.flags&255)==W::select(r.frame)&&r.cycles1==16);
            assert((r.flags>>8)==0||(r.flags>>8)==W::Cold);
            cold+=bool(r.flags>>8);
            assert(r.cycles0==((r.flags&255)?8u:0u));
            ++totals[r.flags&255];
        }
    }
    assert(totals[0]>30&&totals[1]>=9&&totals[2]>=9&&runs==(totals[1]+totals[2])*8);
    printf("Rows %u saved %u\n",serial,detector.saved);
    assert(serial<Capacity);
    FILE* out{};assert(!fopen_s(&out,hw?"hardware.bin":"warp.bin","wb")&&fwrite(file,sizeof(File),1,out)==1&&!fclose(out));
    printf("PASS %s controls %u timestamps %u statistics %u first allocations %u matched runs %u\n",
        hw?"adapter":"WARP",totals[0],totals[1],totals[2],cold,runs);
    gpu.reset();gpu.attach(d.Get(),c.Get());
    assert(gpu.beginDraw(6,7,false));emit(ao,1);gpu.endDraw(2);
    assert(gpu.open->passes.status&W::EyeMismatch);gpu.close();
    assert(gpu.beginDraw(9,10,false));
    for(unsigned i=0;i<18;++i)emit(i%2?ao:bloom,1);
    gpu.endDraw(1);assert(gpu.open->passes.status&W::Excess);gpu.close();
    assert(gpu.beginDraw(13,14,false));c->OMSetRenderTargets(0,nullptr,nullptr);
    W::active->after(W::Lighting,1);assert(W::active->status&W::Target);gpu.endDraw(1);gpu.close();
    assert(gpu.beginDraw(16,17,false));emit(light,1);
    set(L"0");gpu.arrive(17,0);assert(!live()&&!W::active&&!gpu.open&&!gpu.slots[0].passes.runs[0].first);
    set(L"4");assert(!passMode(live())&&gpu.beginDraw(6,7,false)&&!W::active);gpu.endDraw(1);
    gpu.reset();set(L"0");
    puts("PASS controls, both eyes, split lighting, excluded state, late scene, wrong thread, invalid eye, excess, missing target, live disable and mode 4");
}
