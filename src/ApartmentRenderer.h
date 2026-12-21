#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include "ApartmentView.h"
#include "ApartmentShaders.h"

namespace Apartment {
using Microsoft::WRL::ComPtr;
inline void check(HRESULT result,const char* message){require(SUCCEEDED(result),message);}
inline ComPtr<ID3DBlob> compile(const char* name,const char* profile){
    ComPtr<ID3DBlob> code,errors;
    check(D3DCompile(shaders,sizeof(shaders)-1,nullptr,nullptr,nullptr,name,profile,
        D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors),name);
    return code;
}
inline ComPtr<ID3D11Buffer> buffer(ID3D11Device* device,const void* bytes,size_t length,UINT bind){
    require(length>0&&length<=128u<<20,"buffer length");
    D3D11_BUFFER_DESC d{};d.ByteWidth=UINT(length);d.BindFlags=bind;
    d.Usage=bytes?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA data{bytes,0,0};ComPtr<ID3D11Buffer> b;
    check(device->CreateBuffer(&d,bytes?&data:nullptr,&b),"buffer");return b;
}
inline ComPtr<ID3D11ShaderResourceView> texture(ID3D11Device* device,Span p){
    require(p.u(0)==0x39444350,"texture header");
    D3D11_TEXTURE2D_DESC d{};d.Width=p.h(16);d.Height=p.h(18);
    d.ArraySize=1;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    d.Usage=D3D11_USAGE_IMMUTABLE;
    UINT block=0;
    switch(p.u(4)){
    case 0x31545844:d.Format=DXGI_FORMAT_BC1_UNORM;block=8;break;
    case 0x35545844:d.Format=DXGI_FORMAT_BC3_UNORM;block=16;break;
    case 21:d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;break;
    default:throw "texture type";
    }
    auto w=d.Width,h=d.Height;
    require(w&&h&&w<=4096&&h<=4096,"texture size");
    Span payload=p.sub(28,p.u(8));
    D3D11_SUBRESOURCE_DATA data[13]{};
    size_t start=0;
    while(d.MipLevels<13){
        UINT row=block?block*((w+3)/4):4*w;
        UINT size=row*(block?(h+3)/4:h);
        if(start+size>payload.size)break;
        data[d.MipLevels++]={payload.data+start,row,size};start+=size;
        if(w==1&&h==1)break;
        w=std::max(w/2,1u);h=std::max(h/2,1u);
    }
    require(d.MipLevels!=0,"empty texture");
    ComPtr<ID3D11Texture2D> t;ComPtr<ID3D11ShaderResourceView> srv;
    check(device->CreateTexture2D(&d,data,&t),"texture");
    check(device->CreateShaderResourceView(t.Get(),nullptr,&srv),"texture view");return srv;
}

// All scene work is recorded once on a private deferred context. The immediate
// context replays the same commands with the current eye and restores its state.
struct Renderer {
    ComPtr<ID3D11CommandList> commands;
    ComPtr<ID3D11Buffer> cameraBuffer;
    ComPtr<ID3D11Texture2D> finished;
    static constexpr unsigned resolution=1440;
    explicit Renderer(ID3D11Device* device,const std::wstring& path,DXGI_FORMAT output,unsigned size=resolution){
        static_assert(sizeof(Camera)==80 && sizeof(Vertex)==32 && sizeof(Light)==32);
        Scene scene(path);
        ComPtr<ID3D11DeviceContext> dc;
        check(device->CreateDeferredContext(0,&dc),"room context");
        D3D11_TEXTURE2D_DESC d{};
        d.Width=d.Height=size;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> color,depth;
        ComPtr<ID3D11RenderTargetView> colorRT,finishRT;
        ComPtr<ID3D11ShaderResourceView> colorView,depthView;
        ComPtr<ID3D11DepthStencilView> depthRT;
        check(device->CreateTexture2D(&d,nullptr,&color),"color texture");
        check(device->CreateRenderTargetView(color.Get(),nullptr,&colorRT),"room color");
        check(device->CreateShaderResourceView(color.Get(),nullptr,&colorView),"color view");
        d.Format=output;d.BindFlags=D3D11_BIND_RENDER_TARGET;
        check(device->CreateTexture2D(&d,nullptr,&finished),"output texture");
        check(device->CreateRenderTargetView(finished.Get(),nullptr,&finishRT),"output view");
        d.Format=DXGI_FORMAT_R32_TYPELESS;d.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        check(device->CreateTexture2D(&d,nullptr,&depth),"room depth");
        D3D11_DEPTH_STENCIL_VIEW_DESC dv{};dv.Format=DXGI_FORMAT_D32_FLOAT;dv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
        check(device->CreateDepthStencilView(depth.Get(),&dv,&depthRT),"depth target");
        D3D11_SHADER_RESOURCE_VIEW_DESC sr{};sr.Format=DXGI_FORMAT_R32_FLOAT;sr.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sr.Texture2D.MipLevels=1;
        check(device->CreateShaderResourceView(depth.Get(),&sr,&depthView),"depth view");

        auto vs=compile("geometry","vs_5_0"),ps=compile("surface","ps_5_0");
        auto quad=compile("full","vs_5_0"),ao=compile("shade","ps_5_0");
        ComPtr<ID3D11VertexShader> mesh,full;
        ComPtr<ID3D11PixelShader> shader,shade;
        check(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&mesh),"room vertex");
        check(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&shader),"room pixel");
        check(device->CreateVertexShader(quad->GetBufferPointer(),quad->GetBufferSize(),nullptr,&full),"post vertex");
        check(device->CreatePixelShader(ao->GetBufferPointer(),ao->GetBufferSize(),nullptr,&shade),"post pixel");
        D3D11_INPUT_ELEMENT_DESC fields[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
        ComPtr<ID3D11InputLayout> layout;
        check(device->CreateInputLayout(fields,3,vs->GetBufferPointer(),vs->GetBufferSize(),&layout),"vertex layout");
        D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
        ComPtr<ID3D11RasterizerState> rs;check(device->CreateRasterizerState(&raster,&rs),"rasterizer");
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_ANISOTROPIC;sd.MaxAnisotropy=4;sd.MaxLOD=16;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
        ComPtr<ID3D11SamplerState> sampler;check(device->CreateSamplerState(&sd,&sampler),"sampler");
        D3D11_DEPTH_STENCIL_DESC dd{};dd.DepthEnable=TRUE;dd.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;dd.DepthFunc=D3D11_COMPARISON_GREATER;
        ComPtr<ID3D11DepthStencilState> ds;check(device->CreateDepthStencilState(&dd,&ds),"depth state");
        D3D11_BLEND_DESC blend{};auto& b=blend.RenderTarget[0];
        b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_SRC_ALPHA;b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        b.BlendOp=b.BlendOpAlpha=D3D11_BLEND_OP_ADD;b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_ZERO;
        b.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        ComPtr<ID3D11BlendState> glass;check(device->CreateBlendState(&blend,&glass),"glass");
        cameraBuffer=buffer(device,nullptr,sizeof(Camera),D3D11_BIND_CONSTANT_BUFFER);
        scene.lights.resize(12);
        auto lights=buffer(device,scene.lights.data(),12*sizeof(Light),D3D11_BIND_CONSTANT_BUFFER);
        D3D11_VIEWPORT vp{0,0,float(size),float(size),0,1};
        float clear[4]={.8f,.63f,.4f,1};
        dc->ClearRenderTargetView(colorRT.Get(),clear);
        dc->ClearDepthStencilView(depthRT.Get(),D3D11_CLEAR_DEPTH,0,0);
        dc->OMSetRenderTargets(1,colorRT.GetAddressOf(),depthRT.Get());
        dc->OMSetDepthStencilState(ds.Get(),0);
        dc->RSSetState(rs.Get());dc->RSSetViewports(1,&vp);
        dc->VSSetShader(mesh.Get(),nullptr,0);dc->PSSetShader(shader.Get(),nullptr,0);
        dc->PSSetSamplers(0,1,sampler.GetAddressOf());
        dc->IASetInputLayout(layout.Get());dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        dc->VSSetConstantBuffers(0,1,cameraBuffer.GetAddressOf());dc->PSSetConstantBuffers(0,1,cameraBuffer.GetAddressOf());
        dc->PSSetConstantBuffers(1,1,lights.GetAddressOf());
        std::map<unsigned,ComPtr<ID3D11ShaderResourceView>> images;
        auto image=[&](unsigned key){
            auto& i=images[key];if(key&&!i)i=texture(device,scene.textures.at(key));return i.Get();
        };
        for(int pass=0;pass<2;++pass){
            if(pass)dc->OMSetBlendState(glass.Get(),nullptr,~0u);
            for(auto& [id,v]:scene.geometry){
                if(v.empty()||bool(pass)!=(id==9087||id==9433))continue;
                auto m=scene.surface(id);
                auto vb=buffer(device,v.data(),v.size()*sizeof(Vertex),D3D11_BIND_VERTEX_BUFFER);
                UINT stride=sizeof(Vertex),offset=0;
                dc->IASetVertexBuffers(0,1,vb.GetAddressOf(),&stride,&offset);
                struct {V3 tint;unsigned id,color,normal,pad[2];} params{m.tint,id,m.color,m.bump,{}};
                auto cb=buffer(device,&params,sizeof(params),D3D11_BIND_CONSTANT_BUFFER);
                dc->PSSetConstantBuffers(2,1,cb.GetAddressOf());dc->VSSetConstantBuffers(2,1,cb.GetAddressOf());
                ID3D11ShaderResourceView* views[]={image(m.color),image(m.bump)};
                dc->PSSetShaderResources(0,2,views);dc->Draw(UINT(v.size()),0);
            }
        }
        dc->OMSetRenderTargets(1,finishRT.GetAddressOf(),nullptr);
        dc->OMSetBlendState(nullptr,nullptr,~0u);dc->OMSetDepthStencilState(nullptr,0);
        dc->IASetInputLayout(nullptr);
        dc->VSSetShader(full.Get(),nullptr,0);dc->PSSetShader(shade.Get(),nullptr,0);
        ID3D11ShaderResourceView* views[]={colorView.Get(),depthView.Get()};
        dc->PSSetShaderResources(0,2,views);dc->Draw(3,0);
        check(dc->FinishCommandList(FALSE,&commands),"room commands");
    }
    void draw(ID3D11DeviceContext* ctx,const Camera& view,ID3D11Texture2D* destination,UINT slice)const{
        ctx->UpdateSubresource(cameraBuffer.Get(),0,nullptr,&view,0,0);
        ctx->ExecuteCommandList(commands.Get(),TRUE);
        ctx->CopySubresourceRegion(destination,slice,0,0,0,finished.Get(),0,nullptr);
    }
};
}
