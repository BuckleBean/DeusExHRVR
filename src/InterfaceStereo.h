#pragma once
#include "InterfaceCapture.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>

namespace InterfaceCapture {
using Microsoft::WRL::ComPtr;
struct Pair {Header header;unsigned rgba[side][side*2];};
struct Output {
    Mapping file;
    ComPtr<ID3D11Texture2D> readback;
    Header* header{};
    unsigned age{};
    void close(unsigned status){
        if(header)header->word[6]=status;
        header=nullptr;file.close();age=0;
    }
    void poll(ID3D11DeviceContext* c){
        if(!header)return;
        if(++age>120){close(3);return;}
        D3D11_MAPPED_SUBRESOURCE m{};
        auto hr=c->Map(readback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
        if(FAILED(hr)){header->word[7]=hr;close(4);return;}
        auto& pixels=static_cast<Pair*>(file.data)->rgba;
        for(unsigned y=0;y<side;++y)
            memcpy(pixels[y],static_cast<BYTE*>(m.pData)+y*m.RowPitch,sizeof pixels[y]);
        c->Unmap(readback.Get(),0);close(1);
    }
};
// The companion owns this context. Read the actual acquired eye array only
// after both writes and before release. Never hold a swapchain view over XR.
struct Stereo {
    Output queue[3];
    ComPtr<ID3D11ComputeShader> cs;
    ComPtr<ID3D11Texture2D> result;
    ComPtr<ID3D11UnorderedAccessView> uav;
    bool attempted{};
    HRESULT initError{};
    void reset(){
        for(auto& q:queue){q.close(5);q.readback.Reset();}
        uav.Reset();result.Reset();cs.Reset();attempted=false;initError=0;
    }
    HRESULT init(ID3D11Device* dev){
        static_assert(side==512);
        static const char code[]=R"(
            Texture2DArray<float4> eyes:register(t0);
            RWTexture2D<unorm float4> image:register(u0);
            [numthreads(8,8,1)]
            void main(uint3 p:SV_DispatchThreadID){
                uint w,h,n;
                eyes.GetDimensions(w,h,n);
                uint2 xy=uint2(p.x%512,p.y);
                uint2 pos=((2*xy+1)*uint2(w,h))/1024;
                image[p.xy]=eyes.Load(int4(pos,p.x/512,0));
            }
        )";
        ComPtr<ID3DBlob> bytes;
        auto hr=D3DCompile(code,sizeof code-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,&bytes,nullptr);
        if(FAILED(hr))return hr;
        hr=dev->CreateComputeShader(bytes->GetBufferPointer(),bytes->GetBufferSize(),nullptr,&cs);
        if(FAILED(hr))return hr;
        D3D11_TEXTURE2D_DESC d{};d.Width=side*2;d.Height=side;
        d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        if(FAILED(hr=dev->CreateTexture2D(&d,nullptr,&result)))return hr;
        if(FAILED(hr=dev->CreateUnorderedAccessView(result.Get(),nullptr,&uav)))return hr;
        d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.BindFlags=0;
        for(auto& q:queue)if(FAILED(hr=dev->CreateTexture2D(&d,nullptr,&q.readback)))return hr;
        return S_OK;
    }
    Output* begin(ID3D11Device* dev,ID3D11DeviceContext* c,unsigned stamp,unsigned game,unsigned frame){
        for(auto& q:queue)q.poll(c);
        if((stamp&0xffff0000u)!=armed)return nullptr;
        if(!attempted){attempted=true;initError=init(dev);}
        const auto id=stamp&65535u;
        if(!id||id>lastTicket)return nullptr;
        for(auto& q:queue)if(!q.header){
            q.header=q.file.open(L"eyes",game,frame,id,sizeof(Pair));
            return q.header?&q:nullptr;
        }
        return nullptr;
    }
    HRESULT record(Output& q,ID3D11Device* dev,ID3D11DeviceContext* c,ID3D11Texture2D* tex){
        if(FAILED(initError))return initError;
        D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
        auto h=q.header->word;h[8]=d.Width;h[9]=d.Height;h[10]=d.Format;
        if(d.ArraySize!=2||d.SampleDesc.Count!=1||!(d.BindFlags&D3D11_BIND_SHADER_RESOURCE))return E_INVALIDARG;
        D3D11_SHADER_RESOURCE_VIEW_DESC v{};
        v.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        v.Texture2DArray.MipLevels=1;v.Texture2DArray.ArraySize=2;v.Format=d.Format;
        if(d.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS)v.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        if(d.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS)v.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        h[11]=v.Format;
        ComPtr<ID3D11ShaderResourceView> srv;
        auto hr=dev->CreateShaderResourceView(tex,&v,&srv);
        if(FAILED(hr))return hr;
        ComPtr<ID3D11ComputeShader> old;
        ComPtr<ID3D11ShaderResourceView> input;
        ComPtr<ID3D11UnorderedAccessView> output;
        ID3D11ClassInstance* instances[256]{};UINT count=256;
        c->CSGetShader(&old,instances,&count);c->CSGetShaderResources(0,1,&input);
        c->CSGetUnorderedAccessViews(0,1,&output);
        c->CSSetShader(cs.Get(),nullptr,0);c->CSSetShaderResources(0,1,srv.GetAddressOf());
        c->CSSetUnorderedAccessViews(0,1,uav.GetAddressOf(),nullptr);
        c->Dispatch(side*2/8,side/8,1);
        c->CSSetUnorderedAccessViews(0,1,output.GetAddressOf(),nullptr);
        c->CSSetShaderResources(0,1,input.GetAddressOf());
        c->CSSetShader(old.Get(),instances,count);
        for(UINT i=0;i<count;++i)if(instances[i])instances[i]->Release();
        c->CopyResource(q.readback.Get(),result.Get());
        return S_OK;
    }
    static void finish(Output* q,HRESULT sampled,unsigned layers,unsigned mask,unsigned endResult,
                       unsigned mode,unsigned eyes,unsigned tracking,bool swap,unsigned flags){
        if(!q)return;
        auto h=q->header->word;
        h[7]=sampled;h[12]=layers;h[13]=mask;h[14]=endResult;h[15]=mode;h[16]=eyes;
        h[17]=tracking;h[18]=swap;h[19]=flags;
        if(FAILED(sampled))q->close(2);
    }
};
}
