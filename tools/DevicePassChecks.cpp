// Standalone x86 test. Run in a scratch folder. Uses WARP, no game or headset.
#include "../src/DevicePass.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
using namespace DevicePass;
struct TestView {
    unsigned deviceTag{},deviceFrame{18},deviceScene{1},handSource{DeviceStatus::ActorRequest};
    bool handsRequested{true},handsQueued{true};
    struct {unsigned id{101};} tracking;
};
int main(){
    _set_error_mode(_OUT_TO_STDERR);
    static_assert(sizeof(void*)==4);
    setvbuf(stdout,nullptr,_IONBF,0);
    TestView s;
    unsigned scene[512]{},list[4]{0,0,44,45};
    scene[0x6c8/4]=unsigned(list);scene[0x6cc/4]=46;scene[0xf0/4]=47;
    DeviceScreen::session.begin();s.deviceTag=DeviceScreen::session.pointer();
    DevicePass::begin(false);
    {SceneScope a(true,s,scene,1);assert(!current&&!storage);}
    {Mark m(Board);float p[16]{};p[10]=1;p[14]=-40;
     projected(1,p,true);assert(layer.eye==2&&layer.type==2&&layer.b==-40);}
    assert(!layer.type&&!current);
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&device,nullptr,&ctx)));
    D3D11_TEXTURE2D_DESC t{};t.Width=64;t.Height=32;t.MipLevels=1;t.ArraySize=2;t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> color,light,z;
    assert(SUCCEEDED(device->CreateTexture2D(&t,nullptr,&color)));
    assert(SUCCEEDED(device->CreateTexture2D(&t,nullptr,&light)));
    t.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;t.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    assert(SUCCEEDED(device->CreateTexture2D(&t,nullptr,&z)));
    ComPtr<ID3D11ShaderResourceView> input;
    assert(SUCCEEDED(device->CreateShaderResourceView(light.Get(),nullptr,&input)));
    ComPtr<ID3D11RenderTargetView> lightRT;
    assert(SUCCEEDED(device->CreateRenderTargetView(light.Get(),nullptr,&lightRT)));
    auto d=CD3D11_DEPTH_STENCIL_DESC(D3D11_DEFAULT);
    d.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;d.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    d.StencilEnable=TRUE;d.FrontFace.StencilFunc=D3D11_COMPARISON_EQUAL;
    d.BackFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
    ComPtr<ID3D11DepthStencilState> state;
    assert(SUCCEEDED(device->CreateDepthStencilState(&d,&state)));
    D3D11_VIEWPORT vp{0,0,64,32,0,.98f};ctx->RSSetViewports(1,&vp);
    DevicePass::begin(true);assert(storage&&visit);
    {SceneScope a(false,s,scene,1);assert(!current);}
    auto record=[]()->Row{return storage[(sequence-1)%capacity];};
    const uint64_t shader=0x2fad84570c584d4dull;
    for(unsigned eye:{0u,1u}){
        SceneScope sc(true,s,scene,1);
        assert(current&&record().kind==Scene&&record().vs==46&&record().ps==44&&record().input0==45&&record().shader==47);
        const auto sample=record().sample;
        float matrix[16]{};matrix[10]=1.001f;matrix[14]=-40;
        DevicePass::stereo(eye,matrix);
        ctx->PSSetShaderResources(6,1,ComPtr<ID3D11ShaderResourceView>().GetAddressOf());
        ctx->OMSetRenderTargets(1,lightRT.GetAddressOf(),nullptr);
        ctx->OMSetDepthStencilState(nullptr,0);
        bound(ctx.Get(),eye,shader,false);
        auto l=record();
        assert(l.kind==Light&&l.light==0x944c549du&&l.shaderHigh==unsigned(shader>>32)&&l.sample==sample);
        assert(l.depth==0&&l.test==0x23&&l.eye==eye+1&&l.color&&l.colorWrites==15);
        auto r=CD3D11_RENDER_TARGET_VIEW_DESC(D3D11_RTV_DIMENSION_TEXTURE2DARRAY,DXGI_FORMAT_R8G8B8A8_UNORM,0,eye,1);
        auto a=CD3D11_DEPTH_STENCIL_VIEW_DESC(D3D11_DSV_DIMENSION_TEXTURE2DARRAY,DXGI_FORMAT_D24_UNORM_S8_UINT,0,eye,1,D3D11_DSV_READ_ONLY_DEPTH);
        ComPtr<ID3D11RenderTargetView> rt;ComPtr<ID3D11DepthStencilView> ds;
        assert(SUCCEEDED(device->CreateRenderTargetView(color.Get(),&r,&rt)));
        assert(SUCCEEDED(device->CreateDepthStencilView(z.Get(),&a,&ds)));
        ctx->OMSetRenderTargets(1,rt.GetAddressOf(),ds.Get());ctx->OMSetDepthStencilState(state.Get(),7);
        ctx->PSSetShaderResources(3,1,input.GetAddressOf());
        {Mark m(Hand);bound(ctx.Get(),eye,0,false);assert(!record().input6);}
        ctx->PSSetShaderResources(3,1,ComPtr<ID3D11ShaderResourceView>().GetAddressOf());
        ctx->PSSetShaderResources(6,1,input.GetAddressOf());
        {
            Mark m(Body,list);
            bound(ctx.Get(),eye,0x12345678,false);
            auto p=record();
            assert(p.version==2&&p.order>l.order&&p.input6==l.color&&p.color!=l.color&&p.kind==Body&&p.piece);
            assert(p.projection==1&&p.projectionEye==eye+1&&p.depthOffset==-40);
            assert(p.depth&&p.depthSlice==eye&&p.colorSlice==eye&&p.test==0x10141);
            assert(p.colorFormat==28&&p.depthFormat==45&&p.samples==1&&p.size==(64|(32<<16)));
            assert(p.front==0x1113&&p.back==0x3118&&p.stencil==0xffff07&&p.maxDepth==.98f);
            {
                Mark nested(Hand);bound(ctx.Get(),eye,0,false);assert(record().kind==Hand);
                SceneScope skip(false,s,scene,0);assert(!current);
            }
            assert(current==&sc.row&&category==Body);
        }
        ComPtr<ID3D11RenderTargetView> afterRT;ComPtr<ID3D11DepthStencilView> afterDS;
        ComPtr<ID3D11DepthStencilState> afterState;UINT afterRef{};
        ctx->OMGetRenderTargets(1,&afterRT,&afterDS);ctx->OMGetDepthStencilState(&afterState,&afterRef);
        assert(rt==afterRT&&ds==afterDS&&state==afterState&&afterRef==7);
        s.deviceScene=8;s.handsQueued=false;s.handsRequested=false;s.handSource=DeviceStatus::Suppressed;
        {
            SceneScope overlay(true,s,scene,2);assert(record().source==DeviceStatus::Suppressed);
            ctx->OMSetRenderTargets(1,rt.GetAddressOf(),nullptr);
            Mark m(Board);DevicePass::projected(eye,matrix,true);bound(ctx.Get(),eye,0,false,3);
            assert(record().piece==3);
            assert(record().projection==2&&record().depthScale==matrix[10]);
            assert(record().kind==Board&&!record().depth&&record().order>l.order);
            auto before=sequence;
            for(int i=0;i<5000;++i)bound(ctx.Get(),eye,0,false);
            assert(sequence-before==11);
        }
        assert(current==&sc.row);
        s.deviceScene=1;s.handsQueued=s.handsRequested=true;s.handSource=DeviceStatus::ActorRequest;
    }
    assert(!current&&record().kind==Finish&&record().input6>10000);
    {Late late(s);assert(current);Mark m(Notice);float flat[16]{};
     DevicePass::projected(1,flat,false);bound(ctx.Get(),1,0,false);
     assert(record().scene==0&&record().kind==Notice&&record().projection==3);}
    ++s.deviceFrame;
    {Late late(s);assert(!current);}
    {SceneScope sc(true,s,scene,0);assert(!current);}
    DeviceScreen::session.advance();
    {SceneScope stale(true,s,scene,0);assert(!current);}
    s.deviceTag=DeviceScreen::session.pointer();
    {SceneScope sc(true,s,scene,1);assert(current);Mark m(Monitor);bound(nullptr,0,0,false);assert(record().detail>>31);}
    DevicePass::end();DeviceScreen::session.live=false;
    {SceneScope stale(true,s,scene,0);assert(!current);}
    s.deviceTag=0;
    {SceneScope ref(true,s,scene,1);assert(current&&!record().tag);}
    ++s.tracking.id;
    {SceneScope ref(true,s,scene,1);assert(!current);}
    resumeUntil=GetTickCount64()-1;
    {SceneScope expired(true,s,scene,1);assert(!current&&!visit);}
    auto before=sequence;DevicePass::begin(false);
    {SceneScope off(true,s,scene,1);assert(!current&&sequence==before);}
    printf("PASS depth, stencil, target, eye slices, t6 lighting, t3 ignored, order, caps and restored state. %ld records.\n",sequence);
    if(__argc>1){
        DevicePass::begin(true);
        Row row{};row.visit=visit;row.version=2;row.kind=Scene;
        for(unsigned i=0;i<capacity+49;i++){row.detail=i;emit(row);}
        DevicePass::begin(false);emit(row);assert(sequence==before+capacity+49);
        puts("PASS wraparound and stale writer");
    }
}
