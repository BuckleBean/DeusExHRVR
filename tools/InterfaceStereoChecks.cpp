#include "../src/InterfaceStereo.h"
#include <cassert>
#include <cstdlib>
#include <vector>
using namespace InterfaceCapture;
int main(){
    _set_error_mode(_OUT_TO_STDERR);setvbuf(stdout,nullptr,_IONBF,0);
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> c;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&dev,nullptr,&c)));
    Stereo s;
    auto next=[&](unsigned t){return s.begin(dev.Get(),c.Get(),t,112,200);};
    assert(!next(0)&&!s.attempted&&!next(armed)&&s.attempted&&SUCCEEDED(s.initError));
    assert(!next(armed|(lastTicket+1)));
    for(unsigned i=0;i<4;++i){
        D3D11_TEXTURE2D_DESC d{};
        d.Width=256;d.Height=128;d.MipLevels=d.SampleDesc.Count=1;d.ArraySize=2;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        d.Format=i==0?DXGI_FORMAT_R8G8B8A8_TYPELESS:i==1?DXGI_FORMAT_R8G8B8A8_UNORM:
            i==2?DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:DXGI_FORMAT_B8G8R8A8_UNORM;
        std::vector<unsigned> a(d.Width*d.Height,i==3?0xffff0000:0xff0000ff),b(a.size(),0xff00ff00);
        D3D11_SUBRESOURCE_DATA data[2]={{a.data(),4*d.Width,0},{b.data(),4*d.Width,0}};
        ComPtr<ID3D11Texture2D> tex;
        assert(SUCCEEDED(dev->CreateTexture2D(&d,data,&tex)));
        const auto ticket=i<2?i+1:firstNews+i-2;
        auto q=next(armed|ticket);assert(q&&q->header->word[3]==ticket);
        assert(SUCCEEDED(s.record(*q,dev.Get(),c.Get(),tex.Get())));
        Stereo::finish(q,S_OK,2,17,0,1,3,887,false,0);
        ComPtr<ID3D11ComputeShader> old;c->CSGetShader(&old,nullptr,nullptr);
        ComPtr<ID3D11ShaderResourceView> srv;c->CSGetShaderResources(0,1,&srv);
        ComPtr<ID3D11UnorderedAccessView> uav;c->CSGetUnorderedAccessViews(0,1,&uav);
        assert(!old&&!srv&&!uav);
        c->Flush();
        for(unsigned j=0;j<119&&q->header;++j){Sleep(1);assert(!next(0));}
        assert(!q->header);
        printf("PASS stereo %u format %u, state restored\n",i+1,d.Format);
    }
    auto q=next(armed+25);assert(q);
    Stereo::finish(q,E_PENDING,0,0,0,0,0,0,true,0);
    assert(!q->header);
    s.reset();assert(!s.result&&!s.attempted);
    puts("PASS missing submission, bounds and shutdown");
}
