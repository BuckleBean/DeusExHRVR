#pragma once
#include "DeviceSurface.h"
#include "DeviceBoardDepth.h"
#include "DrawStateStack.h"
#include "ShopPanelBlobs.h"
#include "ShopLog.h"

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
    ComPtr<ID3D11Texture2D> copy;
    ID3D11Device* owner{}; // identity only, kept alive by copy
    ComPtr<ID3D11ShaderResourceView> view;
    bool ready{};
    const char* issue{"no-hand-draw"};
    const char* writeFailure{};
    Projection observed{};
    void finish(){key={};ready=false;writeFailure=nullptr;issue="no-hand-draw";observed={};}
    // Capture once at the first hand colour draw, after the eye's depth
    // pass and before any UI mask reset or reuse by the other eye.
    void capture(ID3D11DeviceContext* ctx,unsigned eye,const char* prepass=nullptr){
        const auto k=DeviceBoardDepth::scene.key;
        if(!k.tag||k.tag!=DeviceScreen::session.shopVisit||ready)return;
        ComPtr<ID3D11Resource> source;
        unsigned slice{};
        if(eye>1)return;
        observed=DeviceBoardDepth::scene.player[eye];
        // A later colour pass without a matching write must not erase
        // the reason we rejected the preceding depth target.
        if(ShopLog::live()&&(!prepass||!writeFailure||strcmp(prepass,"no-matching-write")))writeFailure=prepass;
        issue=DeviceBoardDepth::renderer.shopPlayerColor(ctx,eye,p,vp,source.GetAddressOf(),slice);
        if(issue){
            if(writeFailure&&(!strcmp(issue,"write-context-changed")||!strcmp(issue,"write-frame-changed")))issue=writeFailure;
            return;
        }
        ComPtr<ID3D11Texture2D> texture;
        if(FAILED(source.As(&texture))){issue="no-depth-texture";return;}
        D3D11_TEXTURE2D_DESC d{},have{};texture->GetDesc(&d);
        issue=d.SampleDesc.Count!=1?"multisampled-depth":slice>=d.ArraySize?"depth-slice":"depth-extent";
        if(d.SampleDesc.Count!=1||slice>=d.ArraySize||
           !(vp.Width>0&&vp.Height>0&&vp.TopLeftX>=0&&vp.TopLeftY>=0&&
             vp.Width+vp.TopLeftX<=d.Width&&vp.Height+vp.TopLeftY<=d.Height))return;
        if(copy)copy->GetDesc(&have);
        ComPtr<ID3D11Device> dev;ctx->GetDevice(&dev);
        if(!view||owner!=dev.Get()||have.Width!=d.Width||have.Height!=d.Height){
            view.Reset();copy.Reset();
            D3D11_TEXTURE2D_DESC t{};
            t.Width=d.Width;t.Height=d.Height;t.Format=DXGI_FORMAT_R24G8_TYPELESS;
            t.SampleDesc.Count=t.ArraySize=t.MipLevels=1;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            D3D11_SHADER_RESOURCE_VIEW_DESC s{};
            s.Format=DXGI_FORMAT_R24_UNORM_X8_TYPELESS;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
            s.Texture2D.MipLevels=1;
            if(FAILED(dev->CreateTexture2D(&t,nullptr,&copy))){issue="depth-copy-allocation";return;}
            if(FAILED(dev->CreateShaderResourceView(copy.Get(),&s,&view))){issue="depth-copy-view";return;}
            owner=dev.Get();
        }
        ctx->CopySubresourceRegion(copy.Get(),0,0,0,0,texture.Get(),slice*d.MipLevels,nullptr);
        key=k;ready=true;issue="captured";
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
    const char* failure{};
    const char* source{"no-shop-texture"};
    uint64_t sampledTick{};
    bool reject(const char* why){failure=why;return false;}
    void finish(){
        failure=nullptr;source="no-shop-texture";sampledTick=0;
        movie.Reset();key={};page={};
        for(auto& d:depth)d.finish();
        if(!DeviceScreen::session.shopVisit){pipe={};depth[0]={};depth[1]={};}
    }
    void remember(Key k,const CameraMath::Matrix& head,const Transport::Tracking& live,float units){
        key=k;world=head;tracking=live;scale=units;
    }
    void target(const DeviceSurface::Source& s,ID3D11Texture2D* acquired){
        movie.Attach(acquired);page=s;source="bound";
    }
    bool protectedPair()const{
        return key.tag&&depth[0].ready&&depth[1].ready&&depth[0].key==key&&depth[1].key==key;
    }
    bool draw(ID3D11DeviceContext* ctx,ID3D11Texture2D* pair,UINT h,bool swap,
              unsigned tag,uint64_t pose,uint64_t now){
        failure=nullptr;
        if(!ctx||!pair||!h)return reject("invalid-output");
        if(!movie)return reject("no-shop-texture");
        if(!key.tag)return reject("no-player-scene");
        if(!depth[0].ready||!depth[1].ready)return reject("missing-eye-depth");
        if(!protectedPair())return reject("depth-frame-mismatch");
        if(tag!=DeviceScreen::session.shopVisit||key.tag!=tag||page.tag!=tag)return reject("visit-mismatch");
        if(key.tracking!=pose||tracking.id!=pose)return reject("tracking-mismatch");
        const auto anchored=DeviceSurface::current(tag,now,false,&sampledTick);
        if(!anchored.tag)return reject(!sampledTick?"missing-source":now<sampledTick?"future-source":
            !DeviceSurface::recent(sampledTick,now)?"stale-shop-source":"inactive-source");
        if(!DeviceSurface::same(page,anchored)||anchored.resource!=ShopPanel::movie)return reject("shop-source-changed");
        ComPtr<ID3D11Device> dev,owner;ctx->GetDevice(&dev);movie->GetDevice(&owner);
        if(owner.Get()!=dev.Get()||depth[0].owner!=dev.Get()||depth[1].owner!=dev.Get())return reject("device-mismatch");
        if(!pipe.init(dev.Get()))return reject("shader-setup");
        D3D11_TEXTURE2D_DESC d{};pair->GetDesc(&d);
        if(!d.Width||d.Height<2*h||!(d.BindFlags&D3D11_BIND_RENDER_TARGET))return reject("invalid-pair");
        ComPtr<ID3D11RenderTargetView> output;
        ComPtr<ID3D11ShaderResourceView> image;
        if(FAILED(dev->CreateRenderTargetView(pair,nullptr,&output)))return reject("pair-view");
        if(FAILED(dev->CreateShaderResourceView(movie.Get(),nullptr,&image)))return reject("texture-view");
        Constants c[2]{};
        for(unsigned half=0;half<2;half++){
            const unsigned eye=swap?1-half:half;
            auto& k=c[half];
            if(!DeviceSurface::overlay(anchored,world,tracking,eye,scale,k.clip))return reject(eye?"right-placement":"left-placement");
            const auto& z=depth[eye];const auto& v=z.vp;
            k.uv[0]=v.Width/d.Width;k.uv[1]=v.Height/h;
            k.uv[2]=v.TopLeftX;k.uv[3]=v.TopLeftY-half*v.Height;
            const float span=v.MaxDepth-v.MinDepth;
            k.range[0]=v.MinDepth+span*z.p.a;k.range[1]=span*z.p.b/scale;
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
            ID3D11ShaderResourceView* inputs[]={image.Get(),depth[swap?1-half:half].view.Get()};
            ctx->PSSetShaderResources(0,2,inputs);ctx->Draw(4,0);
        }
        ID3D11ShaderResourceView* none[2]{};ctx->PSSetShaderResources(0,2,none);
        ctx->GSSetShader(gs.Get(),nullptr,0);ctx->HSSetShader(hs.Get(),nullptr,0);ctx->DSSetShader(ds.Get(),nullptr,0);
        saved.Restore(ctx);
        return true;
    }
};
inline thread_local Renderer* watching{};
inline Renderer& frame(){
    static thread_local Renderer renderer;
    watching=&renderer;return renderer;
}
// Publish only once per attempted transfer. The source and both depth
// copies still belong to this presentation until PairScope finishes.
inline void report(unsigned tag,unsigned frameId,unsigned flags,const char* result,const char* transfer){
    if(!ShopLog::live())return;
    ShopLog::Row row{};
    row.frame=frameId;row.flags=flags;
    ShopLog::label(row.transfer,transfer);
    if(auto* r=watching){
        row.scene=unsigned(r->key.frame);
        row.left=unsigned(r->depth[0].key.frame);row.right=unsigned(r->depth[1].key.frame);
        row.tracking=unsigned(r->key.tracking);
        ShopLog::label(row.source,r->source);
        const auto now=GetTickCount64();
        const auto tick=r->sampledTick?r->sampledTick:r->page.tick;
        row.age=tick&&now>=tick?DWORD(now-tick):~0u;
        for(unsigned i=0;i<2;i++){
            const auto& d=r->depth[i];
            ShopLog::label(row.eye[i],d.ready&&d.key!=r->key?"different-frame-or-pose":d.issue);
            row.projection[2*i]=d.observed.a;row.projection[2*i+1]=d.observed.b;
        }
    }
    ShopLog::emit(row,result,tag);
}
struct PairScope {
    ~PairScope(){
        if(watching){watching->finish();if(!DeviceScreen::session.shopVisit)watching=nullptr;}
    }
};
}
