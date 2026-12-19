// Standalone MSVC check. Link d3d11.lib d3dcompiler.lib. Optional arguments
// are triples of shader capture folder, expected left and right draw (-1 for none).
#include "MenuBorder.h"
#include "ShaderHash.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <limits>
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
static void Check(bool ok,const char* what) {
    if(!ok){std::fprintf(stderr,"FAIL %s\n",what);std::exit(1);}
}
static void Guards() {
    for(unsigned reasons=0;reasons<256;++reasons) {
        Check(!MenuBorder::Eligible(false,reasons),"off switch");
        Check(MenuBorder::Eligible(true,reasons)==(reasons==32),"only standalone in-game menu");
    }
    const MenuBorder::Shaders full{0x44E5EEB5u,0x9CB44B83u};
    float c[20]={2.09241f,0,0,0,0,2.09241f};
    c[19]=1;
    auto shaders=[&]{return full;};
    Check(MenuBorder::Match(c,5,shaders),"reference frame");
    Check(!MenuBorder::Match(nullptr,5,shaders) && !MenuBorder::Match(c,4,shaders),"missing rows");
    Check(!MenuBorder::Match(c,5,[&]{return MenuBorder::Shaders{0,full.ps};}),"unknown VS");
    Check(!MenuBorder::Match(c,5,[&]{return MenuBorder::Shaders{full.vs,0};}),"unknown PS");
    for(int i=0;i<20;++i) {
        if(i>=8 && i<16)continue;
        const float old=c[i];
        for(float v:{old+.01f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
            c[i]=v;
            Check(!MenuBorder::Match(c,5,shaders),"changed or invalid transform or color");
        }
        c[i]=old;
    }
    std::puts("PASS menu reasons, opt-out, shaders, missing and malformed constants");
}

static uint32_t Shader(const fs::path& file) {
    std::ifstream f(file,std::ios::binary);
    std::vector<uint8_t> blob(std::istreambuf_iterator<char>(f),{});
    Check(blob.size()>=32,"captured shader file");
    const auto crc=ShaderHash::Crc32(blob.data(),blob.size());
#ifdef _M_IX86
    // Exercise the same lookup used in the 32-bit game with the real bytecode.
    uint32_t fields[20]={};
    fields[0]=reinterpret_cast<uintptr_t>(blob.data());
    Check(ShaderHash::ForEngineShader(reinterpret_cast<uintptr_t>(fields))==crc,"shader lookup");
#endif
    return crc;
}
static void Replay(const fs::path& folder,int left,int right) {
    const int expected[]={left,right};
    int matches[]={0,0},count=0;
    std::ifstream f(folder/"draws.csv");
    std::string line;
    Check(bool(std::getline(f,line)) && line.starts_with("draw,eye,tracked,ps,vs,cb0,cb1,cb2,cb3,cb4,"),"capture header");
    while(std::getline(f,line)) {
        std::istringstream row(line);
        std::string fields[5];
        for(auto& v:fields)Check(bool(std::getline(row,v,',')),"capture fields");
        const int draw=std::stoi(fields[0]),eye=std::stoi(fields[1]);
        Check(draw==count++ && (eye==0||eye==1),"capture order");
        // cb4 is the last quoted field in these recordings.
        Check(std::count(line.begin(),line.end(),'"')==10,"five constant buffers");
        const auto end=line.rfind('"'),start=line.rfind('"',end-1);
        std::istringstream constants(line.substr(start+1,end-start-1));
        float c[20]{};unsigned read=0;
        while(read<20 && constants>>c[read])++read;
        const bool hit=MenuBorder::Match(c,read/4,[&] {
            return MenuBorder::Shaders{Shader(folder/("vs-"+fields[4]+".dxbc")),Shader(folder/("ps-"+fields[3]+".dxbc"))};
        });
        Check(hit==(expected[eye]==draw),"wrong draw in archived frame");
        if(hit)++matches[eye];
    }
    Check(count>0 && matches[0]==(left>=0) && matches[1]==(right>=0),"matches per eye");
    std::printf("PASS %s draws=%d left=%d right=%d\n",folder.filename().string().c_str(),count,matches[0],matches[1]);
}

static void Warp() {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    Check(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
          D3D11_SDK_VERSION,&device,nullptr,&ctx)),"WARP");
    const char code[]=R"(
        float4 vs(uint n:SV_VertexID):SV_Position {
            return float4(n==2?3:-1,n==1?3:-1,0,1);
        }
        float4 ps():SV_Target { return float4(0,1,0,1); }
    )";
    ComPtr<ID3DBlob> vb,pb;
    Check(SUCCEEDED(D3DCompile(code,sizeof(code),nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,&vb,nullptr)) &&
          SUCCEEDED(D3DCompile(code,sizeof(code),nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,&pb,nullptr)),"test shaders");
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    Check(SUCCEEDED(device->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,&vs)) &&
          SUCCEEDED(device->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,&ps)),"create shaders");
    D3D11_TEXTURE2D_DESC d{};
    d.Width=d.Height=4;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,staging;
    ComPtr<ID3D11RenderTargetView> view;
    Check(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&target)) &&
          SUCCEEDED(device->CreateRenderTargetView(target.Get(),nullptr,&view)),"target");
    d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    Check(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&staging)),"staging");
    D3D11_VIEWPORT viewport{0,0,4,4,0,1};
    ctx->RSSetViewports(1,&viewport);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
    ctx->OMSetRenderTargets(1,view.GetAddressOf(),nullptr);
    auto draw=[&](uint32_t wanted) {
        ctx->Draw(3,0);
        ctx->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        Check(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)),"read pixels");
        for(UINT y=0;y<4;++y)for(UINT x=0;x<4;++x)
            Check(reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(m.pData)+y*m.RowPitch)[x]==wanted,"target pixel");
        ctx->Unmap(staging.Get(),0);
    };
    MenuBorder::ColorMask mask;
    Check(!mask.Apply(),"no device");
    mask.SetDevice(device.Get());
    CD3D11_BLEND_DESC desc(D3D11_DEFAULT);
    desc.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_GREEN;
    ComPtr<ID3D11BlendState> custom;
    Check(SUCCEEDED(device->CreateBlendState(&desc,&custom)),"custom blend");
    const float red[]={1,0,0,1},factors[]={.125f,.5f,.75f,1};
    for(int i=0;i<8;++i) {
        auto prior=i%2?custom.Get():nullptr;
        ctx->OMSetBlendState(prior,factors,0x55555555);
        ctx->ClearRenderTargetView(view.Get(),red);
        Check(mask.Apply() && !mask.Apply(),"mask applied once");
        draw(0xff0000ff);
        mask.Restore();mask.Restore();
        ComPtr<ID3D11BlendState> restored;float actual[4]{};UINT samples{};
        ctx->OMGetBlendState(&restored,actual,&samples);
        Check(restored.Get()==prior && samples==0x55555555 && !memcmp(actual,factors,sizeof(actual)),"restore exact blend state");
        draw(prior?0xff00ffff:0xff00ff00);
    }
    Check(mask.Apply(),"device loss setup");
    mask.SetDevice(nullptr);
    Check(!mask.Apply(),"device released");
    ctx->ClearRenderTargetView(view.Get(),red);
    draw(0xff00ffff);
    std::puts("PASS WARP masked draw, following draw, default and custom blend, factors, sample mask, device release");
}
int wmain(int argc,wchar_t** argv) {
    Check((argc-1)%3==0,"usage: [capture-folder expected-left expected-right] ...");
    Guards();
    Warp();
    for(int i=1;i<argc;i+=3)Replay(argv[i],std::stoi(argv[i+1]),std::stoi(argv[i+2]));
}
