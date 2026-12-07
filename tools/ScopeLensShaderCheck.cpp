// Runs the lens scope's drawing (src/ScopeLensDraw.h with the compiled shaders in
// src/ScopeLensBlobs.h) on Windows' software graphics device (WARP): keeps a test
// picture, draws it into both eyes of a two-eye image, and compares every pixel with the
// CPU mirror ScopeLens::LensUv (inside the lens: the picture there, rim darkened;
// outside: untouched). Also checks that the state bound before the draw is bound after.
// This checks the shader and the class, not the game: the poses are stand-ins.
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "ScopeLensDraw.h"
using Microsoft::WRL::ComPtr;

static int failures=0;
static void Check(bool ok,const char* what){std::printf("%s %s\n",ok?"PASS":"FAIL",what);if(!ok)++failures;}
static Transport::Quaternion Q(float x,float y,float z,float w){const float n=std::sqrt(x*x+y*y+z*z+w*w);return {x/n,y/n,z/n,w/n};}

int main() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0,got{};
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,D3D11_SDK_VERSION,&device,&got,&context))){std::printf("FAIL no WARP device\n");return 1;}
    // The "eye target" the extra replay drew: a gradient picture, as the game's is (render target + shader resource).
    constexpr UINT PW=64,PH=64;std::vector<unsigned char> pic(PW*PH*4);
    for(UINT y=0;y<PH;y++)for(UINT x=0;x<PW;x++){auto* p=&pic[(y*PW+x)*4];p[0]=(unsigned char)(x*4);p[1]=(unsigned char)(y*4);p[2]=128;p[3]=255;}
    D3D11_TEXTURE2D_DESC sd{};sd.Width=PW;sd.Height=PH;sd.MipLevels=sd.ArraySize=1;sd.Format=DXGI_FORMAT_R8G8B8A8_UNORM;sd.SampleDesc.Count=1;
    sd.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{pic.data(),PW*4,0};ComPtr<ID3D11Texture2D> eyeTarget;
    if(FAILED(device->CreateTexture2D(&sd,&init,&eyeTarget))){std::printf("FAIL picture texture\n");return 1;}
    // The headset's copy of the pair: two eyes stacked, filled with a marker colour.
    constexpr UINT W=96,H=80;
    D3D11_TEXTURE2D_DESC td{};td.Width=W;td.Height=2*H;td.MipLevels=td.ArraySize=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.SampleDesc.Count=1;
    td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> pair;ComPtr<ID3D11RenderTargetView> pairView;
    device->CreateTexture2D(&td,nullptr,&pair);device->CreateRenderTargetView(pair.Get(),nullptr,&pairView);
    const float marker[4]={10/255.f,200/255.f,30/255.f,1};context->ClearRenderTargetView(pairView.Get(),marker);
    // State the game might have bound: another target and a viewport.
    ComPtr<ID3D11Texture2D> other;ComPtr<ID3D11RenderTargetView> otherView;td.Height=8;td.Width=8;
    device->CreateTexture2D(&td,nullptr,&other);device->CreateRenderTargetView(other.Get(),nullptr,&otherView);
    auto* ov=otherView.Get();context->OMSetRenderTargets(1,&ov,nullptr);
    D3D11_VIEWPORT before{1,2,3,4,0,1};context->RSSetViewports(1,&before);

    // Eyes with uneven fields and slightly different directions; the scope turned a little.
    Transport::Eye eyes[2]{};
    for(int e=0;e<2;e++){eyes[e].pose.orientation=Q(0,e?-.01f:.01f,0,1);eyes[e].left=-.35f;eyes[e].right=.3f;eyes[e].up=.3f;eyes[e].down=-.33f;}
    const float magnification=4,tanHalf=ScopeLens::TanHalf(20,magnification);
    Transport::Eye scope{};scope.pose.orientation=Q(.02f,.03f,.01f,1);
    ScopeLensDraw lens;
    Check(lens.Keep(context.Get(),eyeTarget.Get()),"keeps the eye target's picture");
    ScopeLens::LensMap maps[2];
    for(UINT half=0;half<2;half++){maps[half]=ScopeLens::Map(eyes[half],scope,20,magnification,tanHalf);Check(lens.Draw(context.Get(),pair.Get(),H,half,maps[half]),"draws one eye");}
    Check(lens.Failure()==nullptr,"no failure reported");
    ID3D11RenderTargetView* bound{};context->OMGetRenderTargets(1,&bound,nullptr);
    Check(bound==otherView.Get(),"the game's render target is bound again afterwards");if(bound)bound->Release();
    UINT count=1;D3D11_VIEWPORT after{};context->RSGetViewports(&count,&after);
    Check(count==1&&after.TopLeftX==1&&after.TopLeftY==2&&after.Width==3&&after.Height==4,"the game's viewport is set again afterwards");

    D3D11_TEXTURE2D_DESC rd{};pair->GetDesc(&rd);rd.Usage=D3D11_USAGE_STAGING;rd.BindFlags=0;rd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;device->CreateTexture2D(&rd,nullptr,&staging);
    auto Texel=[&](int x,int y,int c)->float{if(x<0||y<0||x>=int(PW)||y>=int(PH))return 0;return pic[(y*PW+x)*4+c];};
    auto Bilinear=[&](float u,float v,int c){float x=u*PW-.5f,y=v*PH-.5f;int x0=int(std::floor(x)),y0=int(std::floor(y));float fx=x-x0,fy=y-y0;
        return (Texel(x0,y0,c)*(1-fx)+Texel(x0+1,y0,c)*fx)*(1-fy)+(Texel(x0,y0+1,c)*(1-fx)+Texel(x0+1,y0+1,c)*fx)*fy;};
    // Compares both eyes of the pair with the CPU mirror for these maps.
    auto Compare=[&](const ScopeLens::LensMap* maps,const char* name,unsigned least) {
    context->CopyResource(staging.Get(),pair.Get());
    D3D11_MAPPED_SUBRESOURCE m{};if(FAILED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&m))){std::printf("FAIL readback\n");++failures;return;}
    for(UINT half=0;half<2;half++) {
        unsigned inside=0,outside=0,wrong=0,skipped=0;
        for(UINT y=0;y<H;y++)for(UINT x=0;x<W;x++) {
            const auto* px=static_cast<const unsigned char*>(m.pData)+(half*H+y)*m.RowPitch+x*4;
            float su,sv,edge;const bool in=ScopeLens::LensUv(maps[half],(x+.5f)/W,(y+.5f)/H,su,sv,edge);
            if(in&&edge>.97f){++skipped;continue;} // pixels on the rim: the GPU's rounding may fall either side
            if(!in) {
                ++outside;if(px[0]!=10||px[1]!=200||px[2]!=30){
                    // Just outside the rim, for the same reason: recheck with a slightly larger lens.
                    auto big=maps[half];big.lensTan*=1.03f;big.window[3]*=1.03f;if(ScopeLens::LensUv(big,(x+.5f)/W,(y+.5f)/H,su,sv,edge)){--outside;++skipped;continue;}
                    ++wrong;}
                continue;
            }
            ++inside;
            const float dark=1-(edge<=.9f?0.f:edge>=1?1.f:[&]{float t=(edge-.9f)/.1f;return t*t*(3-2*t);}());
            for(int c=0;c<3;c++)if(std::abs(px[c]-Bilinear(su,sv,c)*dark)>3.f){++wrong;break;}
        }
        char what[240];std::snprintf(what,sizeof(what),"%s, eye %u: %u pixels inside the lens and %u outside as the CPU mirror says, %u wrong (%u on the rim not compared)",name,half,inside,outside,wrong,skipped);
        Check(wrong==0&&inside>least&&outside>500,what);
    }
    context->Unmap(staging.Get(),0);
    };
    Compare(maps,"lens on the scope's axis",500);
    // Step 2c: the lens in an eyepiece 12 cm in front, a little right and below, radius
    // 1.5 cm; eyes 6.4 cm apart. Rays outside the scope picture read black (border).
    {
        for(int e=0;e<2;e++)eyes[e].pose.position={e?.032f:-.032f,0,0};
        ScopeLens::Window w{{.005f,-.01f,-.12f},.015f};
        const Transport::Vector rel=CameraMath::Rotate(CameraMath::Inverse(scope.pose.orientation),w.centre);
        const float degrees=ScopeLens::CoverDegrees(rel,w.radius),tan2=ScopeLens::TanHalf(degrees,magnification);
        context->ClearRenderTargetView(pairView.Get(),marker);
        ScopeLens::LensMap windowMaps[2];
        for(UINT half=0;half<2;half++){windowMaps[half]=ScopeLens::Map(eyes[half],scope,degrees,magnification,tan2,w);Check(lens.Draw(context.Get(),pair.Get(),H,half,windowMaps[half]),"draws one eye (eyepiece)");}
        Compare(windowMaps,"lens in the eyepiece",300);
        // The same with the scope shadow off (December 7).
        context->ClearRenderTargetView(pairView.Get(),marker);
        for(UINT half=0;half<2;half++){windowMaps[half]=ScopeLens::Map(eyes[half],scope,degrees,magnification,tan2,w,0);Check(lens.Draw(context.Get(),pair.Get(),H,half,windowMaps[half]),"draws one eye (eyepiece, no shadow)");}
        Compare(windowMaps,"lens in the eyepiece, scope shadow off",300);
    }
    // The rocket launcher's rectangle (December 7): 30 degrees wide, half as tall, on the scope's axis.
    {
        ScopeLens::Window w{};w.rect=.5f;
        const float tan3=ScopeLens::TanHalf(30,magnification);
        context->ClearRenderTargetView(pairView.Get(),marker);
        ScopeLens::LensMap rectMaps[2];
        for(UINT half=0;half<2;half++){rectMaps[half]=ScopeLens::Map(eyes[half],scope,30,magnification,tan3,w);Check(lens.Draw(context.Get(),pair.Get(),H,half,rectMaps[half]),"draws one eye (rectangle)");}
        Compare(rectMaps,"rocket launcher rectangle",300);
    }
    // An unsupported picture format is refused and reported, not drawn.
    ScopeLensDraw refused;sd.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;ComPtr<ID3D11Texture2D> wide;device->CreateTexture2D(&sd,nullptr,&wide);
    Check(!refused.Keep(context.Get(),wide.Get())&&refused.Failure()!=nullptr&&!refused.Draw(context.Get(),pair.Get(),H,0,maps[0]),"an unsupported picture format is refused and reported");
    return failures?1:0;
}
