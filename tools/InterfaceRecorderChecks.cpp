#include "../src/InterfaceRecorder.h"
#include <d3dcompiler.h>
#include <cassert>
#include <cstdlib>
#include <chrono>

using namespace InterfaceRecorder;
static void boardExit(){
    using namespace DeviceSurface;
    auto& session=DeviceScreen::session;
    session.reset();
    int owner{};
    session.movie(DeviceScreen::Page::Hacking,true,&owner);
    for(bool retain:{false,true})for(bool verified:{false,true})for(bool recent:{false,true}){
        session.begin();reset(true);
        Source b{session.pointer(),17,9581,Kind::Board,100};
        b.axes[3]=1;b.axes[7]=100;observe(b);
        if(verified)confirmedBoard=b.tag;
        session.live=false;reset(false,retain,recent?110:350);
        auto other=b;other.axes[7]+=1;
        assert(!hideOutgoing(other.axes,1200));
        assert(hideOutgoing(b.axes,1200)==(retain&&verified&&recent));
        if(retain&&verified&&recent){
            assert(hideOutgoing(b.axes,14000));
            session.advance();assert(!hideOutgoing(b.axes,14010));
        }
        forgetBoard();assert(!pendingBoard);
    }
    session.begin();reset(true);
    Source b{session.pointer(),17,9581,Kind::Board,100};
    observe(b);confirmedBoard=b.tag;session.live=false;reset(false,true,110);
    assert(!hideOutgoing(b.axes,2111));
    session.reset();reset(false);
}
int main(int argc,char**){
    _set_error_mode(_OUT_TO_STDERR);setvbuf(stdout,nullptr,_IONBF,0);
    boardExit();
    Plan p;
    for(unsigned n=0;n<30;++n){
        for(unsigned t=0;t<=22000;t+=50)p.next(n*30000+t,1,16,t<3500?296:220);
        p.next(n*30000+22100,32,0,0);p.next(n*30000+22800,32,0,0);p.next(n*30000+24100,32,0,0);
        p.next(n*30000+25000,0,0,0);
        p.next(n*30000+26000,1,2,0);p.next(n*30000+27000,1,2,0);
        p.next(n*30000+28000,64,0,0);p.next(n*30000+29000,64,0,0);
    }
    assert(p.used==limit&&p.hacks==10&&p.menus==4&&p.devices==5&&p.other==5);
    const unsigned paper=64|newspaper;
    assert(!p.next(910000,64,0,0)&&!p.next(911000,64,0,0)&&!p.news);
    assert(!p.next(912000,paper,0,0)&&!p.next(912649,paper,0,0));
    assert(p.next(912650,paper,0,0)==50&&!p.next(914049,paper,0,0));
    assert(p.next(914050,paper,0,0)==51&&!p.next(916100,paper,0,0));
    assert(p.news==2&&p.used==limit&&p.other==5);
    Plan early;
    assert(!early.next(0,paper,0,0)&&early.next(670,paper,0,0)==50);
    assert(!early.next(700,0,0,0)&&!early.next(800,paper,0,0));
    assert(early.next(1450,paper,0,0)==51&&!early.used&&!early.other);
    ComPtr<ID3D11Device> dev;ComPtr<Context> c;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&dev,nullptr,&c)));
    const char hlsl[]=R"(
        float4 vs(uint id:SV_VertexID):SV_Position{
            return float4(id==2?3:-1,id==1?3:-1,0,1);
        }
        float4 ps():SV_Target{return float4(0,0,0,1);}
    )";
    ComPtr<ID3DBlob> v,pixel;
    assert(SUCCEEDED(D3DCompile(hlsl,sizeof hlsl-1,nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,&v,nullptr)));
    assert(SUCCEEDED(D3DCompile(hlsl,sizeof hlsl-1,nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,&pixel,nullptr)));
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    assert(SUCCEEDED(dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs)));
    assert(SUCCEEDED(dev->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,&ps)));
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
    D3D11_TEXTURE2D_DESC d{};d.Width=320;d.Height=48;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> a,b,z;ComPtr<ID3D11RenderTargetView> r;ComPtr<ID3D11DepthStencilView> ds;
    assert(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&a))&&SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&b)));
    assert(SUCCEEDED(dev->CreateRenderTargetView(a.Get(),nullptr,&r)));
    d.Format=DXGI_FORMAT_R10G10B10A2_UNORM;
    ComPtr<ID3D11Texture2D> light;ComPtr<ID3D11RenderTargetView> lightView;
    assert(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&light))&&SUCCEEDED(dev->CreateRenderTargetView(light.Get(),nullptr,&lightView)));
    D3D11_BUFFER_DESC index{};index.ByteWidth=12;index.BindFlags=D3D11_BIND_INDEX_BUFFER;
    unsigned indices[]={0,1,2};D3D11_SUBRESOURCE_DATA initial{indices};
    ComPtr<ID3D11Buffer> ib;assert(SUCCEEDED(dev->CreateBuffer(&index,&initial,&ib)));
    c->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R32_UINT,0);
    d.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    assert(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&z))&&SUCCEEDED(dev->CreateDepthStencilView(z.Get(),nullptr,&ds)));
    c->OMSetRenderTargets(1,r.GetAddressOf(),ds.Get());
    D3D11_VIEWPORT view{0,0,320,48,0,1};c->RSSetViewports(1,&view);
    auto frame=[&](unsigned id,unsigned now,unsigned flags,bool on){
        Resume resume;
        return present(c.Get(),id,flags,flags==1?16:0,259,887,0,now,on);
    };
    assert(!frame(1,1,1,false)&&!recorder.log);
    namespace Detail=SlowFrame::Detail;
    if(argc>1){
        assert(observeIndexed(c.Get()));
        Detail::begin(5,1,c.Get(),false);
        c->DrawIndexed(3,0,0);
        assert(Detail::active->n[Detail::Indexed]==1&&!recorder.log&&!recorder.active);
        Detail::finish(5,0,0);
    }
    assert(frame(198,100,1,true)==armed);
    assert(recorder.hooks==0x7ffff&&observeIndexed(c.Get()));
    const float red[]={1,0,0,1};
    auto loop=[&]{
        auto start=std::chrono::steady_clock::now();
        for(unsigned eye=0;eye<2;++eye){
            c->ClearRenderTargetView(r.Get(),red);c->ClearDepthStencilView(ds.Get(),3,1,0);
            Scene s(8,3);
            {
                DevicePass::Mark board(DevicePass::Board);
                movie=1;
                for(int i=0;i<162;++i){
                    label(eye,0x9edfb21965de5442ull,1,6);
                    if(i==149)c->DrawIndexed(3,0,0);else c->Draw(0,0);
                }
                movie=0;
            }
            c->Draw(0,0);
            c->CopyResource(b.Get(),a.Get());
            D3D11_BOX box{0,0,0,128,16,1};c->CopySubresourceRegion(b.Get(),0,0,0,0,a.Get(),0,&box);
            {
                DevicePass::Mark body(DevicePass::Body);
                label(eye,0,32,0);c->DrawInstanced(0,2,0,0);
            }
            c->OMSetRenderTargets(1,lightView.GetAddressOf(),ds.Get());
            c->ClearRenderTargetView(lightView.Get(),red);
            label(eye,0x1995e4ceb0d05816ull,0,0);c->Draw(0,0);
            c->OMSetRenderTargets(1,r.GetAddressOf(),ds.Get());
        }
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    };
    loop();const auto baseline=loop();
    assert(frame(199,210,1,true)==armed&&live());
    Detail::begin(9,1,c.Get(),true);
    auto elapsed=loop();
    assert(Detail::active->n[Detail::Indexed]==2&&Detail::active->n[Detail::Indices]==6);
    Detail::finish(9,0,0);
    assert(!Detail::active);
    auto h=recorder.active->shot->header.word;
    assert(h[13]==340&&!h[14]&&h[15]>=326&&!h[16]&&h[26]==4);
    assert(frame(200,260,1,true)==armed+1&&!live());
    c->Flush();
    for(unsigned i=0;i<100&&recorder.slots[0].shot;++i){Sleep(1);frame(201+i,265+i,1,true);}
    assert(!recorder.slots[0].shot);
    assert(frame(301,400,32,true)==armed+25&&live());
    for(unsigned i=0;i<rows+5;++i)c->CopyResource(b.Get(),a.Get());
    assert(recorder.active->shot->header.word[14]==5);
    assert(frame(302,450,32,true)==armed+2&&!live());
    assert(frame(303,800,32,true)==armed&&live());
    assert(frame(304,850,32,false)==0&&!live()&&!recorder.slots[0].staging);
    assert(frame(305,900,paper,true)==armed&&!live());
    for(unsigned i=0;i<2;++i){
        auto at=1550+1400*i;
        assert(frame(306+i*2,at,paper,true)==armed&&live());
        auto header=recorder.active->shot->header.word;
        assert(header[3]==firstNews+i&&header[6]==50+i);
        label(i,0,5,DeviceBoardDepth::Applied);
        c->Draw(3,0);
        assert(recorder.active->shot->events[0].decision==DeviceBoardDepth::Applied);
        assert(frame(307+i*2,at+10,paper,true)==armed+firstNews+i&&!live());
    }
    assert(!frame(310,3100,paper,false)&&!live());
    printf("PASS 19 methods, 340 events, 2 eyes, unlabelled, copies, late indexed draw, 24 ordinary and 2 newspaper shots, overflow, off. WARP CPU %.3f -> %.3f ms\n",baseline,elapsed);
}
