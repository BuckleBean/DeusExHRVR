#pragma once
// Lens scope step 2b (December 6, 2026; [VR] ScopeLens=1, default 0): keeps the picture
// the extra replay drew from the gun's scope, then draws it as a round lens into both
// eyes of the image sent to the headset (the shared copy, never the game's own image).
// The mapping is ScopeLens::LensUv; its CPU mirror is checked in tools/ScopeLensChecks.cpp.
// Runs on the game's render thread and restores every state it touches.
#include "ScopeLens.h"
#include "DrawStateStack.h"
#include "ScopeLensBlobs.h" // shaders/ScopeLens.hlsl
#include <d3d11.h>
#include <wrl/client.h>

class ScopeLensDraw {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Constants {ScopeLens::LensMap map;float offsetY,width,height,pad;};
    static_assert(sizeof(ScopeLens::LensMap)==96&&sizeof(Constants)==112);
    Ptr<ID3D11Device> device;
    Ptr<ID3D11Texture2D> picture;Ptr<ID3D11ShaderResourceView> pictureView;
    Ptr<ID3D11VertexShader> vs;Ptr<ID3D11PixelShader> ps;Ptr<ID3D11Buffer> constants;
    Ptr<ID3D11SamplerState> sampler;Ptr<ID3D11RasterizerState> raster;
    ID3D11Texture2D* targetTexture{};Ptr<ID3D11RenderTargetView> targetView;
    const char* failure{};
    static bool Plain(DXGI_FORMAT f){return f==DXGI_FORMAT_R8G8B8A8_UNORM||f==DXGI_FORMAT_B8G8R8A8_UNORM;}
    bool Fail(const char* why){failure=why;return false;}
    bool Init(ID3D11Device* dev) {
        if(FAILED(dev->CreateVertexShader(ScopeLensBlobs::Vertex,sizeof(ScopeLensBlobs::Vertex),nullptr,&vs))||
           FAILED(dev->CreatePixelShader(ScopeLensBlobs::Pixel,sizeof(ScopeLensBlobs::Pixel),nullptr,&ps)))return Fail("shader create failed");
        D3D11_BUFFER_DESC b{};b.ByteWidth=sizeof(Constants);b.Usage=D3D11_USAGE_DYNAMIC;
        b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(FAILED(dev->CreateBuffer(&b,nullptr,&constants)))return Fail("constant buffer failed");
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;sd.MaxLOD=D3D11_FLOAT32_MAX;
        if(FAILED(dev->CreateSamplerState(&sd,&sampler)))return Fail("sampler failed");
        D3D11_RASTERIZER_DESC r{};r.FillMode=D3D11_FILL_SOLID;r.CullMode=D3D11_CULL_NONE;r.DepthClipEnable=TRUE;
        if(FAILED(dev->CreateRasterizerState(&r,&raster)))return Fail("rasterizer failed");
        device=dev;return true;
    }
public:
    // Why the lens could not be drawn (null if it could); for one log line.
    const char* Failure() const {return failure;}
    void Reset(){device.Reset();picture.Reset();pictureView.Reset();vs.Reset();ps.Reset();constants.Reset();sampler.Reset();raster.Reset();targetTexture=nullptr;targetView.Reset();}
    // Copies what the extra replay drew (the eye texture, top-left width x height).
    bool Keep(ID3D11DeviceContext* ctx,ID3D11Resource* drawn) {
        if(failure)return false;
        Ptr<ID3D11Texture2D> source;if(FAILED(drawn->QueryInterface(IID_PPV_ARGS(&source))))return Fail("eye target is not a 2D texture");
        D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
        if(!Plain(d.Format)||d.SampleDesc.Count!=1)return Fail("eye target format not supported");
        Ptr<ID3D11Device> dev;source->GetDevice(&dev);
        if(device.Get()!=dev.Get()){Reset();if(!Init(dev.Get())){Reset();return false;}}
        D3D11_TEXTURE2D_DESC have{};if(picture)picture->GetDesc(&have);
        if(!picture||have.Width!=d.Width||have.Height!=d.Height||have.Format!=d.Format) {
            pictureView.Reset();picture.Reset();
            D3D11_TEXTURE2D_DESC n{};n.Width=d.Width;n.Height=d.Height;n.MipLevels=n.ArraySize=1;n.Format=d.Format;
            n.SampleDesc.Count=1;n.Usage=D3D11_USAGE_DEFAULT;n.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            if(FAILED(dev->CreateTexture2D(&n,nullptr,&picture))||FAILED(dev->CreateShaderResourceView(picture.Get(),nullptr,&pictureView)))return Fail("picture texture failed");
        }
        ctx->CopySubresourceRegion(picture.Get(),0,0,0,0,source.Get(),0,nullptr);
        return true;
    }
    // Draws the lens into the eye image held in rows [half*eyeHeight, (half+1)*eyeHeight).
    bool Draw(ID3D11DeviceContext* ctx,ID3D11Texture2D* target,UINT eyeHeight,UINT half,const ScopeLens::LensMap& map) {
        if(failure||!picture)return false;
        Ptr<ID3D11Device> dev;target->GetDevice(&dev);if(dev.Get()!=device.Get())return false;
        D3D11_TEXTURE2D_DESC d{};target->GetDesc(&d);
        if(!Plain(d.Format)||!(d.BindFlags&D3D11_BIND_RENDER_TARGET)||d.Height<eyeHeight*2)return Fail("headset image format not supported");
        if(targetTexture!=target){targetView.Reset();targetTexture=nullptr;
            if(FAILED(dev->CreateRenderTargetView(target,nullptr,&targetView)))return Fail("headset image view failed");
            targetTexture=target;}
        D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(ctx->Map(constants.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)))return Fail("constant map failed");
        *static_cast<Constants*>(m.pData)={map,float(half*eyeHeight),float(d.Width),float(eyeHeight),0};
        ctx->Unmap(constants.Get(),0);
        DrawStateStack saved;saved.Cache(ctx,0);
        Ptr<ID3D11GeometryShader> gs;Ptr<ID3D11HullShader> hs;Ptr<ID3D11DomainShader> ds;
        ctx->GSGetShader(&gs,nullptr,nullptr);ctx->HSGetShader(&hs,nullptr,nullptr);ctx->DSGetShader(&ds,nullptr,nullptr);
        auto* output=targetView.Get();auto* input=pictureView.Get();auto* buffer=constants.Get();auto* filter=sampler.Get();
        ctx->OMSetRenderTargets(1,&output,nullptr);ctx->OMSetBlendState(nullptr,nullptr,0xffffffff);ctx->OMSetDepthStencilState(nullptr,0);
        D3D11_VIEWPORT viewport{0,float(half*eyeHeight),float(d.Width),float(eyeHeight),0,1};
        ctx->RSSetViewports(1,&viewport);ctx->RSSetState(raster.Get());
        ctx->IASetInputLayout(nullptr);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->GSSetShader(nullptr,nullptr,0);ctx->HSSetShader(nullptr,nullptr,0);ctx->DSSetShader(nullptr,nullptr,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);ctx->PSSetShaderResources(0,1,&input);ctx->PSSetConstantBuffers(0,1,&buffer);ctx->PSSetSamplers(0,1,&filter);
        ctx->Draw(3,0);
        input=nullptr;ctx->PSSetShaderResources(0,1,&input);
        ctx->GSSetShader(gs.Get(),nullptr,0);ctx->HSSetShader(hs.Get(),nullptr,0);ctx->DSSetShader(ds.Get(),nullptr,0);
        saved.Restore(ctx);
        return true;
    }
};
