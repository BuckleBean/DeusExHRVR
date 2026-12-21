#pragma once
#include "ApartmentRenderer.h"
#include "ApartmentLighting.h"
#include "ApartmentVisibility.h"
#include <cfloat>

namespace Apartment {
// Session cache contains only the data needed to rebuild the room. No
// graphics resources, archive handles or pointers into the original Scene.
struct RoomData {
    struct Mesh {
        unsigned id;
        Material material;
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        UINT count()const{return UINT(indices.empty()?vertices.size():indices.size());}
        const Vertex& at(size_t i)const{return vertices[indices.empty()?i:indices[i]];}
    };
    const bool optimized;
    std::vector<Vertex> occluders;
    Visibility::LampGrid grid;
    std::vector<Mesh> meshes;
    std::map<unsigned,Bytes> textures;
    std::array<Light,12> lights{};
    ComPtr<ID3DBlob> vertex,pixel,sun,up,screen,floor,nightPixel;
    static ComPtr<ID3DBlob> shader(const char* entry,const char* profile,bool optimize=false){
        const D3D_SHADER_MACRO defines[]={{"ROOM_OPTIMIZE","1"},{nullptr,nullptr}};
        ComPtr<ID3DBlob> result,errors;
        check(D3DCompile(roomLighting,sizeof(roomLighting)-1,nullptr,optimize?defines:nullptr,nullptr,entry,profile,
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&result,&errors),entry);
        return result;
    }
    explicit RoomData(const std::wstring& folder,bool optimize=true):optimized(optimize){
        Scene scene(folder);
        std::copy_n(scene.lights.begin(),std::min(lights.size(),scene.lights.size()),lights.begin());
        if(optimized)grid.build(lights);
        for(auto& [id,v]:scene.geometry){
            if(v.empty())continue;
            auto m=scene.surface(id);
            for(auto key:{m.color,m.bump})if(key&&!textures.count(key)){
                auto span=scene.textures.at(key);
                textures[key].assign(span.data,span.data+span.size);
            }
            std::vector<uint32_t> indices;
            if(optimized){
                Visibility::collect(occluders,id,v);
                indices=Visibility::indexMesh(v);
            }
            v.shrink_to_fit();
            meshes.push_back({id,m,std::move(v),std::move(indices)});
        }
        vertex=shader("geometry","vs_5_0");
        pixel=shader("surface","ps_5_0",optimized);
        sun=shader("shadowVS","vs_5_0");
        up=shader("upwardVS","vs_5_0");
        screen=compile("full","vs_5_0");
        floor=shader("occlude","ps_5_0");
        // A missing optional shader must not disable the daytime title.
        try{nightPixel=shader("dusk","ps_5_0",optimized);}
        catch(const char*){}
    }
};

struct QualityRenderer {
    struct Target {
        UINT w{},h{};
        ComPtr<ID3D11Texture2D> resource;
        ComPtr<ID3D11RenderTargetView> color;
        ComPtr<ID3D11DepthStencilView> depth;
        ComPtr<ID3D11ShaderResourceView> read;
        void create(ID3D11Device* device,UINT x,UINT y,bool z=false,UINT samples=1,
                    DXGI_FORMAT format=DXGI_FORMAT_R8G8B8A8_UNORM){
            w=x;h=y;
            D3D11_TEXTURE2D_DESC d{};
            d.Width=w;d.Height=h;d.ArraySize=d.MipLevels=1;d.SampleDesc.Count=samples;
            d.Format=z?DXGI_FORMAT_R32_TYPELESS:format;
            d.BindFlags=z?D3D11_BIND_DEPTH_STENCIL:D3D11_BIND_RENDER_TARGET;
            if(samples==1)d.BindFlags|=D3D11_BIND_SHADER_RESOURCE;
            check(device->CreateTexture2D(&d,nullptr,&resource),"room texture");
            if(z){
                D3D11_DEPTH_STENCIL_VIEW_DESC dd{};dd.Format=DXGI_FORMAT_D32_FLOAT;
                dd.ViewDimension=samples>1?D3D11_DSV_DIMENSION_TEXTURE2DMS:D3D11_DSV_DIMENSION_TEXTURE2D;
                check(device->CreateDepthStencilView(resource.Get(),&dd,&depth),"room depth");
            }else check(device->CreateRenderTargetView(resource.Get(),nullptr,&color),"room target");
            if(samples==1){
                D3D11_SHADER_RESOURCE_VIEW_DESC rd{};rd.Format=z?DXGI_FORMAT_R32_FLOAT:format;
                rd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;rd.Texture2D.MipLevels=1;
                check(device->CreateShaderResourceView(resource.Get(),&rd,&read),"room surface");
            }
        }
    };
    struct Group {
        unsigned id,count;
        ComPtr<ID3D11Buffer> vertices,material,indices;
        ID3D11ShaderResourceView* maps[2];
    };
    ComPtr<ID3D11Buffer> view;
    // Only the floor, windows and coffee table sample reflections. Bound
    // entire receiver triangles, including any that straddle a shader cut.
    struct Bounds {
        V3 low{FLT_MAX,FLT_MAX,FLT_MAX},high{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        void include(V3 p){
            low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
            high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
        }
        bool visible(const Camera& c)const{
            if(low.x>high.x)return true;
            // Match geometry() including asymmetric FOV. Reject only if
            // every corner lies outside the same plane, with a safety margin.
            unsigned outside=31;
            for(float x:{low.x,high.x})for(float y:{low.y,high.y})for(float z:{low.z,high.z}){
                const V3 d=V3{x,y,z}-c.eye;
                const float depth=dot(d,c.forward);
                const float u=dot(d,c.right)*c.sx+c.ox*depth,v=dot(d,c.up)*c.sy+c.oy*depth;
                const float edge=depth+2.f;
                outside&=(depth<6.f?1u:0u)|(u>edge?2u:0u)|(u<-edge?4u:0u)|(v>edge?8u:0u)|(v<-edge?16u:0u);
                if(!outside)return true;
            }
            return false;
        }
    };
    Bounds receivers[3];
    struct Passes {
        ComPtr<ID3D11CommandList> commands,reflections[3];
    };
    ComPtr<ID3D11CommandList> bake;
    Passes day,night;
    ComPtr<ID3D11Texture2D> resolved;
    const UINT w,h,sampleCount;
    QualityRenderer(ID3D11Device* device,const RoomData& data,DXGI_FORMAT output,UINT x,UINT y,UINT samples=4)
        :w(x),h(y),sampleCount(samples){
        require(ApartmentSettings::validSamples(samples),"room sample count");
        static_assert(sizeof(Camera)==80&&sizeof(Vertex)==32&&sizeof(Light)==32);
        for(auto format:{output,DXGI_FORMAT_D32_FLOAT}){
            UINT levels{};
            check(device->CheckMultisampleQualityLevels(format,sampleCount,&levels),"MSAA");
            require(levels!=0,"room MSAA unsupported");
        }
        UINT support{};
        check(device->CheckFormatSupport(output,&support),"output support");
        require(sampleCount==1||(support&D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE)!=0,"room resolve");
        // Reuse one color/depth pair for both eyes. XR images
        // stay single-sampled and sRGB. Resolve into a matching UNORM
        // temporary to keep the already tone-mapped output byte-for-byte.
        Target color,depth,shadow,under,contact,mirror[3],mirrorDepth;
        color.create(device,w,h,false,sampleCount,output);
        depth.create(device,w,h,true,sampleCount);
        shadow.create(device,4096,2560,true);
        under.create(device,1024,1024,true);
        contact.create(device,1024,1024);
        for(auto& t:mirror)t.create(device,736,736);
        mirrorDepth.create(device,736,736,true);
        D3D11_TEXTURE2D_DESC desc{};color.resource->GetDesc(&desc);
        desc.SampleDesc.Count=1;
        if(sampleCount==1)resolved=color.resource;
        else check(device->CreateTexture2D(&desc,nullptr,&resolved),"room resolve target");

        ComPtr<ID3D11ShaderResourceView> lampGrid;
        if(data.optimized){
            using Grid=Visibility::LampGrid;
            D3D11_TEXTURE3D_DESC d{};
            d.Width=Grid::width;d.Height=Grid::height;d.Depth=Grid::depth;d.MipLevels=1;
            d.Format=DXGI_FORMAT_R32_UINT;d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA init{data.grid.masks.data(),Grid::width*4,Grid::width*Grid::height*4};
            ComPtr<ID3D11Texture3D> tex;
            check(device->CreateTexture3D(&d,&init,&tex),"room lamp grid");
            check(device->CreateShaderResourceView(tex.Get(),nullptr,&lampGrid),"lamp grid view");
        }
        auto lights=buffer(device,data.lights.data(),sizeof(data.lights),D3D11_BIND_CONSTANT_BUFFER);
        view=buffer(device,nullptr,sizeof(Camera),D3D11_BIND_CONSTANT_BUFFER);
        std::map<unsigned,ComPtr<ID3D11ShaderResourceView>> images;
        for(auto& [id,bytes]:data.textures)images[id]=texture(device,{bytes.data(),bytes.size()});
        std::vector<Group> groups;
        for(const auto& g:data.meshes){
            if(g.id==9409||g.id==9433||g.id==9087){
                for(size_t k=0;k+2<g.count();k+=3){
                    Bounds triangle;
                    for(size_t i=k;i<k+3;++i)triangle.include(g.at(i).p);
                    // See ApartmentLighting.h surface(). Keep a margin at each cut.
                    if((g.id==9409&&triangle.low.z>4442)||
                       (g.id==9433&&triangle.high.x<6598)||
                       (g.id==9087&&(triangle.low.z>4533||triangle.high.z<4518||triangle.high.x<4398)))continue;
                    auto& b=receivers[g.id==9409?0:g.id==9433?1:2];
                    b.include(triangle.low);b.include(triangle.high);
                }
            }
            auto m=g.material;
            struct {V3 tint;unsigned id,color,normal,padding[2];} p{m.tint,g.id,m.color,m.bump,{}};
            ComPtr<ID3D11Buffer> indices;
            if(!g.indices.empty())indices=buffer(device,g.indices.data(),g.indices.size()*sizeof(uint32_t),D3D11_BIND_INDEX_BUFFER);
            groups.push_back({g.id,g.count(),
                buffer(device,g.vertices.data(),g.vertices.size()*sizeof(Vertex),D3D11_BIND_VERTEX_BUFFER),
                buffer(device,&p,sizeof(p),D3D11_BIND_CONSTANT_BUFFER),indices,
                {images[m.color].Get(),images[m.bump].Get()}});
        }
        auto vertex=[&](ID3DBlob* b){
            ComPtr<ID3D11VertexShader> v;
            check(device->CreateVertexShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&v),"room vertex shader");
            return v;
        };
        auto pixel=[&](ID3DBlob* b){
            ComPtr<ID3D11PixelShader> p;
            check(device->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&p),"room pixel shader");
            return p;
        };
        auto mesh=vertex(data.vertex.Get()),sun=vertex(data.sun.Get()),up=vertex(data.up.Get()),full=vertex(data.screen.Get());
        auto shader=pixel(data.pixel.Get()),coverage=pixel(data.floor.Get());
        const auto& vs=data.vertex;
        D3D11_INPUT_ELEMENT_DESC fields[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
        ComPtr<ID3D11InputLayout> layout;
        check(device->CreateInputLayout(fields,3,vs->GetBufferPointer(),vs->GetBufferSize(),&layout),"vertex layout");
        D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;raster.MultisampleEnable=TRUE;
        ComPtr<ID3D11RasterizerState> rs;check(device->CreateRasterizerState(&raster,&rs),"rasterizer");
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_ANISOTROPIC;sd.MaxAnisotropy=8;sd.MaxLOD=16;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
        ComPtr<ID3D11SamplerState> sampler;check(device->CreateSamplerState(&sd,&sampler),"sampler");
        ComPtr<ID3D11SamplerState> comparison,linear;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        check(device->CreateSamplerState(&sd,&linear),"room linear sampler");
        sd.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        sd.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
        check(device->CreateSamplerState(&sd,&comparison),"room shadow sampler");
        D3D11_DEPTH_STENCIL_DESC dd{};dd.DepthEnable=TRUE;dd.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;dd.DepthFunc=D3D11_COMPARISON_GREATER;
        ComPtr<ID3D11DepthStencilState> ds;check(device->CreateDepthStencilState(&dd,&ds),"depth state");
        D3D11_BLEND_DESC blend{};auto& b=blend.RenderTarget[0];
        b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_SRC_ALPHA;b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        b.BlendOp=b.BlendOpAlpha=D3D11_BLEND_OP_ADD;b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_ZERO;
        b.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        ComPtr<ID3D11BlendState> glass;check(device->CreateBlendState(&blend,&glass),"glass");
        ComPtr<ID3D11DeviceContext> dc;
        check(device->CreateDeferredContext(0,&dc),"room context");
        auto setup=[&](const Target& t){
            D3D11_VIEWPORT vp{0,0,float(t.w),float(t.h),0,1};
            dc->RSSetState(rs.Get());dc->RSSetViewports(1,&vp);
            dc->IASetInputLayout(layout.Get());
            dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        };
        auto meshes=[&](bool shadowOnly){
            for(int pass=0;pass<(shadowOnly?1:2);++pass){
                if(!shadowOnly)dc->OMSetBlendState(pass?glass.Get():nullptr,nullptr,~0u);
                for(const auto& g:groups){
                    if(bool(pass)!=Visibility::glass(g.id))continue;
                    if(shadowOnly&&g.id==9680)continue; // sky
                    UINT stride=sizeof(Vertex),offset=0;
                    dc->IASetVertexBuffers(0,1,g.vertices.GetAddressOf(),&stride,&offset);
                    if(!shadowOnly){
                        dc->PSSetConstantBuffers(2,1,g.material.GetAddressOf());
                        dc->VSSetConstantBuffers(2,1,g.material.GetAddressOf());
                        dc->PSSetShaderResources(0,2,g.maps);
                    }
                    if(g.indices){
                        dc->IASetIndexBuffer(g.indices.Get(),DXGI_FORMAT_R32_UINT,0);
                        dc->DrawIndexed(g.count,0,0);
                    }else dc->Draw(g.count,0);
                }
            }
        };
        // Fixed at load time. Neither map depends on the viewer's pose.
        auto cast=[&](Target& map,ID3D11VertexShader* transform){
            setup(map);
            dc->ClearDepthStencilView(map.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
            dc->OMSetRenderTargets(0,nullptr,map.depth.Get());
            dc->VSSetShader(transform,nullptr,0);
            meshes(true);
        };
        cast(shadow,sun.Get());
        cast(under,up.Get());
        dc->OMSetRenderTargets(1,contact.color.GetAddressOf(),nullptr);
        dc->VSSetShader(full.Get(),nullptr,0);dc->PSSetShader(coverage.Get(),nullptr,0);
        dc->PSSetShaderResources(8,1,under.read.GetAddressOf());
        dc->PSSetSamplers(2,1,linear.GetAddressOf());
        dc->IASetInputLayout(nullptr);dc->Draw(3,0);
        check(dc->FinishCommandList(FALSE,&bake),"shadow list");

        auto bind=[&](){
            dc->VSSetShader(mesh.Get(),nullptr,0);dc->PSSetShader(shader.Get(),nullptr,0);
            ID3D11SamplerState* ss[]={sampler.Get(),comparison.Get(),linear.Get()};
            dc->PSSetSamplers(0,3,ss);
            dc->VSSetConstantBuffers(0,1,view.GetAddressOf());
            dc->PSSetConstantBuffers(0,1,view.GetAddressOf());
            dc->PSSetConstantBuffers(1,1,lights.GetAddressOf());
            dc->OMSetDepthStencilState(ds.Get(),0);
            dc->PSSetShaderResources(2,1,shadow.read.GetAddressOf());
            if(lampGrid)dc->PSSetShaderResources(6,1,lampGrid.GetAddressOf());
            dc->PSSetShaderResources(9,1,contact.read.GetAddressOf());
        };
        ComPtr<ID3D11Buffer> occluders;
        ComPtr<ID3D11RasterizerState> bias;
        if(!data.occluders.empty()){
            occluders=buffer(device,data.occluders.data(),data.occluders.size()*sizeof(Vertex),D3D11_BIND_VERTEX_BUFFER);
            // Leave a conservative gap behind the surface in floating-point
            // reverse-Z. A bias of just a few ULPs left black pixels on WARP
            // when depth-only and shaded draws rounded differently.
            raster.DepthBias=-32768;
            check(device->CreateRasterizerState(&raster,&bias),"room depth bias");
        }
        auto paint=[&](unsigned stage,Target& rgb,Target& z){
            setup(rgb);
            struct {unsigned stage;float x,y;unsigned pad;} p{stage,1.f/rgb.w,1.f/rgb.h,0};
            auto cb=buffer(device,&p,sizeof(p),D3D11_BIND_CONSTANT_BUFFER);
            dc->VSSetConstantBuffers(3,1,cb.GetAddressOf());dc->PSSetConstantBuffers(3,1,cb.GetAddressOf());
            float clear[4]={0,0,0,1};
            dc->ClearRenderTargetView(rgb.color.Get(),clear);
            dc->ClearDepthStencilView(z.depth.Get(),D3D11_CLEAR_DEPTH,0,0);
            if(!stage&&occluders){
                // Same eye, projection, triangle positions and MSAA coverage as
                // the main draw. Material only affects UVs in this vertex shader.
                const UINT stride=sizeof(Vertex),offset=0;
                dc->OMSetRenderTargets(0,nullptr,z.depth.Get());
                dc->RSSetState(bias.Get());
                dc->PSSetShader(nullptr,nullptr,0);
                dc->VSSetConstantBuffers(2,1,groups.front().material.GetAddressOf());
                dc->IASetVertexBuffers(0,1,occluders.GetAddressOf(),&stride,&offset);
                dc->Draw(UINT(data.occluders.size()),0);
                dc->RSSetState(rs.Get());
                dc->PSSetShader(shader.Get(),nullptr,0);
            }
            dc->OMSetRenderTargets(1,rgb.color.GetAddressOf(),z.depth.Get());
            meshes(false);
        };
        // Share geometry, maps and render targets. Record both pixel shaders on
        // the worker so switching at either end of dawn costs no frame-thread setup.
        auto record=[&](Passes& passes){
            for(unsigned i=0;i<3;++i){
                bind();paint(i+1,mirror[i],mirrorDepth);
                check(dc->FinishCommandList(FALSE,&passes.reflections[i]),"room reflection commands");
            }
            bind();
            ID3D11ShaderResourceView* ref[]={mirror[0].read.Get(),mirror[1].read.Get(),mirror[2].read.Get()};
            dc->PSSetShaderResources(3,3,ref);
            paint(0,color,depth);
            dc->OMSetRenderTargets(0,nullptr,nullptr);
            if(sampleCount>1)dc->ResolveSubresource(resolved.Get(),0,color.resource.Get(),0,output);
            check(dc->FinishCommandList(FALSE,&passes.commands),"room commands");
        };
        record(day);
        if(data.nightPixel){
            try{
                shader=pixel(data.nightPixel.Get());
                record(night);
            }catch(const char*){night={};}
        }
    }
    void prepare(ID3D11DeviceContext* ctx){
        if(bake){ctx->ExecuteCommandList(bake.Get(),TRUE);bake.Reset();}
    }
    void draw(ID3D11DeviceContext* ctx,Camera eye,ID3D11Texture2D* destination,UINT slice,float brightness,
              bool cullReflections=true,bool rays=true,bool dim=true,ID3D11Query* reflectionDone=nullptr)const{
        eye.lighting={brightness,rays?1.f:0.f,dim?1.f:0.f};
        ctx->UpdateSubresource(view.Get(),0,nullptr,&eye,0,0);
        const auto& passes=eye.night>0?night:day;
        for(unsigned i=0;i<3;++i)if(!cullReflections||receivers[i].visible(eye))
            ctx->ExecuteCommandList(passes.reflections[i].Get(),TRUE);
        if(reflectionDone)ctx->End(reflectionDone);
        ctx->ExecuteCommandList(passes.commands.Get(),TRUE);
        ctx->CopySubresourceRegion(destination,slice,0,0,0,resolved.Get(),0,nullptr);
    }
};
}
