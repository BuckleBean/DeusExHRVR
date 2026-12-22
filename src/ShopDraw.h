#pragma once
#include "DeviceSurface.h"
#include "DeviceBoardDepth.h"
#include "DrawStateStack.h"
#include "ShopPanelBlobs.h"

// Immediate render thread only. Retain the game's resources only through
// this pair. Reuse the mod's own depth copies until the visit ends.
namespace ShopDraw {
using Microsoft::WRL::ComPtr;
using DeviceBoardDepth::Key;
using DeviceBoardDepth::Projection;
struct Depth {
    Key key{};
    Projection p{};
    D3D11_VIEWPORT vp{};
    DeviceBoardDepth::Surface surface{};
    ID3D11DeviceContext* context{};
    ComPtr<ID3D11Resource> source;
    ComPtr<ID3D11Texture2D> copy;
    ComPtr<ID3D11ShaderResourceView> view;
    bool ready{};
    void finish(){source.Reset();key={};ready=false;context=nullptr;}
    void remember(ID3D11DeviceContext* ctx,Key k,Projection projection){
        if(!ctx||!(std::abs(projection.a-.1f)<.001f&&projection.b<0))return;
        ComPtr<ID3D11DepthStencilView> ds;
        ctx->OMGetRenderTargets(0,nullptr,&ds);
        if(!surface.view(ds.Get(),0)||surface.mip||!DeviceBoardDepth::viewport(ctx,vp))return;
        ds->GetResource(source.ReleaseAndGetAddressOf());
        key=k;p=projection;context=ctx;ready=false;
    }
    void save(ID3D11DeviceContext* ctx){
        if(!source||ctx!=context)return;
        ComPtr<ID3D11Texture2D> texture;
        if(FAILED(source.As(&texture)))return;
        source.Reset();
        D3D11_TEXTURE2D_DESC d{},have{};texture->GetDesc(&d);
        if(d.SampleDesc.Count!=1||surface.slice>=d.ArraySize||
           !(vp.Width>0&&vp.Height>0&&vp.TopLeftX>=0&&vp.TopLeftY>=0&&
             vp.Width+vp.TopLeftX<=d.Width&&vp.Height+vp.TopLeftY<=d.Height))return;
        if(copy)copy->GetDesc(&have);
        if(!view||have.Width!=d.Width||have.Height!=d.Height){
            view.Reset();copy.Reset();
            ComPtr<ID3D11Device> dev;ctx->GetDevice(&dev);
            D3D11_TEXTURE2D_DESC t{};
            t.Width=d.Width;t.Height=d.Height;t.Format=DXGI_FORMAT_R24G8_TYPELESS;
            t.SampleDesc.Count=t.ArraySize=t.MipLevels=1;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            D3D11_SHADER_RESOURCE_VIEW_DESC s{};
            s.Format=DXGI_FORMAT_R24_UNORM_X8_TYPELESS;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
            s.Texture2D.MipLevels=1;
            if(FAILED(dev->CreateTexture2D(&t,nullptr,&copy))||
               FAILED(dev->CreateShaderResourceView(copy.Get(),&s,&view)))return;
        }
        ctx->CopySubresourceRegion(copy.Get(),0,0,0,0,texture.Get(),surface.slice*d.MipLevels,nullptr);
        ready=true;
    }
};
struct Constants {
    CameraMath::Matrix clip;
    float uv[4]{},range[4]{};
};
struct Pipeline {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Buffer> buffer;
    bool init(ID3D11Device* dev){
        if(device.Get()==dev)return true;
        *this={};
        D3D11_BUFFER_DESC b{};b.ByteWidth=sizeof(Constants);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SAMPLER_DESC s{};s.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;s.MaxLOD=D3D11_FLOAT32_MAX;
        D3D11_RASTERIZER_DESC r{};r.FillMode=D3D11_FILL_SOLID;r.CullMode=D3D11_CULL_NONE;r.DepthClipEnable=TRUE;
        if(FAILED(dev->CreateVertexShader(ShopPanelBlobs::VS,sizeof ShopPanelBlobs::VS,nullptr,&vs))||
           FAILED(dev->CreatePixelShader(ShopPanelBlobs::PS,sizeof ShopPanelBlobs::PS,nullptr,&ps))||
           FAILED(dev->CreateSamplerState(&s,&sampler))||FAILED(dev->CreateRasterizerState(&r,&raster))||
           FAILED(dev->CreateBuffer(&b,nullptr,&buffer)))return false;
        device=dev;return true;
    }
};
struct Renderer {
    Pipeline pipe;
    Depth depth[2];
    ComPtr<ID3D11Texture2D> movie;
    DeviceSurface::Source page{};
    Key key{};
    CameraMath::Matrix world{};
    Transport::Tracking tracking{};
    float scale{};
    void finish(){
        movie.Reset();key={};page={};
        for(auto& d:depth)d.finish();
        if(!DeviceScreen::session.shopVisit){pipe={};depth[0]={};depth[1]={};}
    }
    void remember(Key k,const CameraMath::Matrix& head,const Transport::Tracking& live,float units){
        key=k;world=head;tracking=live;scale=units;
    }
    void target(const DeviceSurface::Source& s,ID3D11Texture2D* acquired){
        movie.Attach(acquired);page=s;
    }
    // A single depth texture may be reused for the second eye. Preserve
    // completed hand depth before its first clear. Never change that clear.
    void clear(ID3D11DeviceContext* ctx,ID3D11DepthStencilView* ds){
        if(!depth[0].source&&!depth[1].source)return;
        DeviceBoardDepth::Surface cleared{};
        if(!cleared.view(ds,0))return;
        for(auto& d:depth)if(d.source&&d.surface==cleared)d.save(ctx);
    }
    bool draw(ID3D11DeviceContext* ctx,ID3D11Texture2D* pair,UINT h,bool swap,
              unsigned tag,uint64_t pose,uint64_t now){
        if(!ctx||!pair||!h||!movie||!tag||tag!=DeviceScreen::session.shopVisit||
           key.tag!=tag||key.tracking!=pose||tracking.id!=pose||page.tag!=tag)return false;
        const auto anchored=DeviceSurface::current(tag,now);
        if(!DeviceSurface::same(page,anchored)||anchored.resource!=ShopPanel::movie)return false;
        ComPtr<ID3D11Device> dev,owner;ctx->GetDevice(&dev);movie->GetDevice(&owner);
        if(owner.Get()!=dev.Get()||!pipe.init(dev.Get()))return false;
        D3D11_TEXTURE2D_DESC d{};pair->GetDesc(&d);
        if(!d.Width||d.Height<2*h||!(d.BindFlags&D3D11_BIND_RENDER_TARGET))return false;
        ComPtr<ID3D11RenderTargetView> output;
        ComPtr<ID3D11ShaderResourceView> image;
        if(FAILED(dev->CreateRenderTargetView(pair,nullptr,&output))||
           FAILED(dev->CreateShaderResourceView(movie.Get(),nullptr,&image)))return false;
        Constants c[2]{};
        for(auto& z:depth)if(z.key==key)z.save(ctx);
        const bool mask=depth[0].ready&&depth[1].ready&&depth[0].key==key&&depth[1].key==key;
        for(unsigned half=0;half<2;half++){
            const unsigned eye=swap?1-half:half;
            auto& k=c[half];
            if(!DeviceSurface::overlay(anchored,world,tracking,eye,scale,k.clip))return false;
            if(!mask)continue;
            const auto& z=depth[eye];const auto& v=z.vp;
            k.uv[0]=v.Width/d.Width;k.uv[1]=v.Height/h;
            k.uv[2]=v.TopLeftX;k.uv[3]=v.TopLeftY-half*v.Height;
            const float span=v.MaxDepth-v.MinDepth;
            k.range[0]=v.MinDepth+span*z.p.a;k.range[1]=span*z.p.b/scale;k.range[3]=1;
        }
        DrawStateStack saved;saved.Cache(ctx,0);
        ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
        ctx->GSGetShader(&gs,nullptr,nullptr);ctx->HSGetShader(&hs,nullptr,nullptr);ctx->DSGetShader(&ds,nullptr,nullptr);
        ctx->OMSetRenderTargets(1,output.GetAddressOf(),nullptr);ctx->OMSetBlendState(nullptr,nullptr,~0u);
        ctx->OMSetDepthStencilState(nullptr,0);ctx->RSSetState(pipe.raster.Get());
        ctx->IASetInputLayout(nullptr);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->GSSetShader(nullptr,nullptr,0);ctx->HSSetShader(nullptr,nullptr,0);ctx->DSSetShader(nullptr,nullptr,0);
        ctx->VSSetShader(pipe.vs.Get(),nullptr,0);ctx->PSSetShader(pipe.ps.Get(),nullptr,0);
        ctx->VSSetConstantBuffers(0,1,pipe.buffer.GetAddressOf());ctx->PSSetConstantBuffers(0,1,pipe.buffer.GetAddressOf());
        ctx->PSSetSamplers(0,1,pipe.sampler.GetAddressOf());
        for(unsigned half=0;half<2;half++){
            D3D11_VIEWPORT v{0,float(half*h),float(d.Width),float(h),0,1};
            ctx->RSSetViewports(1,&v);
            ctx->UpdateSubresource(pipe.buffer.Get(),0,nullptr,&c[half],0,0);
            ID3D11ShaderResourceView* inputs[]={image.Get(),mask?depth[swap?1-half:half].view.Get():nullptr};
            ctx->PSSetShaderResources(0,2,inputs);ctx->Draw(4,0);
        }
        ID3D11ShaderResourceView* none[2]{};ctx->PSSetShaderResources(0,2,none);
        ctx->GSSetShader(gs.Get(),nullptr,0);ctx->HSSetShader(hs.Get(),nullptr,0);ctx->DSSetShader(ds.Get(),nullptr,0);
        saved.Restore(ctx);
        DeviceSurface::shown(page,now);
        return true;
    }
};
inline thread_local Renderer* watching{};
inline Renderer& frame(){
    static thread_local Renderer renderer;
    watching=&renderer;return renderer;
}
struct PairScope {
    ~PairScope(){
        if(watching){watching->finish();if(!DeviceScreen::session.shopVisit)watching=nullptr;}
    }
};
}
