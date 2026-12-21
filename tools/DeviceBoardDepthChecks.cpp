// Standalone D3D11 WARP checks. No hooks, game or headset.
#include "../src/DeviceBoardDepth.h"
#include "../src/CameraMath.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <initializer_list>

using namespace DeviceBoardDepth;
constexpr Projection hand{.10000025481f,-.80001032352f},board{1.0000025034f,-40.000102997f};
constexpr D3D11_VIEWPORT vp{0,0,64,32,0,.98f};
constexpr Key key{1024,2035,2659};
static float depth(Projection p,float inches){return p.a+p.b/(316*.0254f*inches);}
static void math(){
    auto mapped=vp;
    assert(align(hand,board,mapped));
    unsigned comparisons=0;
    for(int i=8;i<=48;i++)for(int j=8;j<=48;j++)if(i!=j){
        float a=vp.MaxDepth*depth(hand,float(i));
        float b=mapped.MinDepth+(mapped.MaxDepth-mapped.MinDepth)*depth(board,float(j));
        assert((a<b)==(i<j));comparisons++;
    }
    assert(comparisons==1640&&!align(hand,hand,mapped)&&!align(board,board,mapped));
    assert(!align(hand,{1,NAN},mapped)&&!align({.1f,0},board,mapped)&&!align(hand,{1,-1},mapped));
    printf("PASS %u distances, board depth %.8f to %.8f\n",comparisons,mapped.MinDepth,mapped.MaxDepth);
}
// The newspaper uses a tilted grip and the movie may have a non-unit W.
// The same plane must win the comparison on both sides of the pinch.
static void newspaper(unsigned eye){
    Transport::Tracking t{};t.head.orientation.w=1;
    auto& e=t.eyes[eye];e.pose.orientation.w=1;e.pose.position.x=eye?.032f:-.032f;
    e.left=e.down=-.72f;e.right=e.up=.75f;
    for(bool left:{false,true}){
        Transport::Pose grip{};grip.position={left?-.28f:.28f,-.25f,-.54f};
        grip.orientation={std::sin(.64f),0,0,std::cos(.64f)};
        CameraMath::Matrix page;
        assert(CameraMath::HandPageClipTransform(t,eye,grip,left,-.8f,-2.3f,.8f,.9f,.42f,
            {-.0841f,-.049f,-.0179f},.025f,page));
        auto movie=CameraMath::Rotation({0,0,0,1});
        movie.m[11]=-1;movie.m[15]=10635;
        auto projected=CameraMath::Multiply(movie,page);
        auto before=projected;
        assert(renderer.prepare(key,eye,316,movie.m,projected.m).result==Applied);
        for(int i=0;i<16;i++)if(i%4!=2)assert(before.m[i]==projected.m[i]);
        for(float y:{-2.3f,.9f})for(float z:{0.f,160.f}){
            const auto m=projected.m;
            float w=10635-z,distance=y*page.m[7]+page.m[15];
            float depthZ=(y*w*m[6]+z*m[10]+m[14])/(y*w*m[7]+z*m[11]+m[15]);
            assert(depth(hand,(distance-.002f)/.0254f)<depthZ);
            assert(depth(hand,(distance+.002f)/.0254f)>depthZ);
        }
    }
}
int main(){
    _set_error_mode(_OUT_TO_STDERR);
    setvbuf(stdout,nullptr,_IONBF,0);
    math();
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&dev,nullptr,&ctx)));
    D3D11_TEXTURE2D_DESC t{};t.Width=64;t.Height=32;t.MipLevels=1;t.ArraySize=1;t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color,copy,z,other;
    assert(SUCCEEDED(dev->CreateTexture2D(&t,nullptr,&color)));
    ComPtr<ID3D11RenderTargetView> rt;
    assert(SUCCEEDED(dev->CreateRenderTargetView(color.Get(),nullptr,&rt)));
    t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(dev->CreateTexture2D(&t,nullptr,&copy)));
    t.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;t.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    t.ArraySize=2;t.Usage=D3D11_USAGE_DEFAULT;t.CPUAccessFlags=0;
    assert(SUCCEEDED(dev->CreateTexture2D(&t,nullptr,&z)));
    assert(SUCCEEDED(dev->CreateTexture2D(&t,nullptr,&other)));
    auto view=[&](ID3D11Texture2D* tex,UINT slice,UINT flags){
        CD3D11_DEPTH_STENCIL_VIEW_DESC d(D3D11_DSV_DIMENSION_TEXTURE2DARRAY,t.Format,0,slice,1,flags);
        ComPtr<ID3D11DepthStencilView> ds;
        assert(SUCCEEDED(dev->CreateDepthStencilView(tex,&d,&ds)));return ds;
    };
    const char* source=R"(
        cbuffer Plane : register(b0){float nearZ,farZ,midZ,layer;}
        float4 vs(uint id:SV_VertexID):SV_Position {
            return float4(id==2?3:-1,id==1?3:-1,layer==0?nearZ:layer==1?farZ:midZ,1);
        }
        float4 ps():SV_Target {return layer<2?float4(1,0,0,1):float4(0,1,0,1);}
    )";
    ComPtr<ID3DBlob> v,p;ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    assert(SUCCEEDED(D3DCompile(source,strlen(source),nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,&v,nullptr)));
    assert(SUCCEEDED(D3DCompile(source,strlen(source),nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,&p,nullptr)));
    assert(SUCCEEDED(dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs)));
    assert(SUCCEEDED(dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps)));
    ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ComPtr<ID3D11Buffer> cb;CD3D11_BUFFER_DESC bd(16,D3D11_BIND_CONSTANT_BUFFER);
    assert(SUCCEEDED(dev->CreateBuffer(&bd,nullptr,&cb)));
    ctx->VSSetConstantBuffers(0,1,cb.GetAddressOf());ctx->PSSetConstantBuffers(0,1,cb.GetAddressOf());
    CD3D11_RASTERIZER_DESC rs(D3D11_DEFAULT);rs.ScissorEnable=TRUE;rs.CullMode=D3D11_CULL_NONE;
    ComPtr<ID3D11RasterizerState> raster;
    assert(SUCCEEDED(dev->CreateRasterizerState(&rs,&raster)));ctx->RSSetState(raster.Get());
    ctx->RSSetViewports(1,&vp);
    float mapZ=depth(board,21);
    auto draw=[&](float layer,LONG x,LONG y,LONG right,LONG bottom){
        float data[]={depth(hand,12),depth(hand,32),mapZ,layer};
        ctx->UpdateSubresource(cb.Get(),0,nullptr,data,0,0);
        D3D11_RECT r{x,y,right,bottom};ctx->RSSetScissorRects(1,&r);ctx->Draw(3,0);
    };
    auto state=[&](bool player,bool stencil,bool write){
        CD3D11_DEPTH_STENCIL_DESC d(D3D11_DEFAULT);
        d.DepthFunc=player?D3D11_COMPARISON_LESS_EQUAL:D3D11_COMPARISON_ALWAYS;
        if(!player)d.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        d.StencilEnable=stencil;
        if(write)d.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
        else if(stencil)d.FrontFace.StencilFunc=D3D11_COMPARISON_EQUAL;
        d.BackFace=d.FrontFace;
        ComPtr<ID3D11DepthStencilState> st;
        assert(SUCCEEDED(dev->CreateDepthStencilState(&d,&st)));return st;
    };
    auto fill=state(true,false,false),mask=state(false,true,true);
    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);blend.RenderTarget[0].RenderTargetWriteMask=0;
    ComPtr<ID3D11BlendState> hidden;assert(SUCCEEDED(dev->CreateBlendState(&blend,&hidden)));
    auto bind=[&](ID3D11DepthStencilView* ds){ctx->OMSetRenderTargets(1,rt.GetAddressOf(),ds);};
    for(bool late:{false,true})for(unsigned eye:{0u,1u})for(bool masked:{false,true})for(bool enabled:{false,true}){
        renderer.reset();
        auto writable=view(z.Get(),eye,0),ro=view(z.Get(),eye,D3D11_DSV_READ_ONLY_DEPTH);
        auto native=state(false,masked,false);
        bind(writable.Get());ctx->ClearDepthStencilView(writable.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
        ctx->OMSetDepthStencilState(fill.Get(),0);
        {
            Scope player(key);scene.player[eye]=hand;
            renderer.observe(ctx.Get(),eye);draw(0,0,0,32,32);draw(1,32,0,64,32);
        }
        assert(!scene.key.tag);
        newspaper(eye);
        Scope boardScope(key);
        auto apply=[&](){return renderer.apply(ctx.Get(),eye,board);};
        ctx->OMSetDepthStencilState(native.Get(),1);
        assert(apply()==WrongSurface);
        bind(view(other.Get(),eye,D3D11_DSV_READ_ONLY_DEPTH).Get());assert(apply()==WrongSurface);
        bind(view(z.Get(),1-eye,D3D11_DSV_READ_ONLY_DEPTH).Get());assert(apply()==WrongSurface);
        bind(ro.Get());
        assert(renderer.apply(ctx.Get(),1-eye,board)==NoPlayer);
        assert(renderer.apply(ctx.Get(),eye,{})==WrongProjection);
        for(auto k:{Key{key.tag+256,key.frame,key.tracking},Key{key.tag,key.frame+1,key.tracking},
                    Key{key.tag,key.frame,key.tracking+1},Key{key.tag,key.frame+(1ull<<32),key.tracking}}){
            Scope stale(k);assert(apply()==NoPlayer);
        }
        auto shifted=vp;shifted.TopLeftX=1;ctx->RSSetViewports(1,&shifted);
        assert(apply()==WrongViewport);ctx->RSSetViewports(1,&vp);
        const D3D11_VIEWPORT two[]{vp,shifted};ctx->RSSetViewports(2,two);
        assert(apply()==WrongViewport);ctx->RSSetViewports(1,&vp);
        ctx->OMSetBlendState(hidden.Get(),nullptr,~0u);assert(apply()==NoColor);
        ctx->OMSetDepthStencilState(mask.Get(),1);assert(apply()==NativeState);
        draw(2,0,0,64,16);
        ctx->OMSetDepthStencilState(native.Get(),1);ctx->OMSetBlendState(nullptr,nullptr,~0u);
        {
            // Late UI has no live scene. Reconstruct depth from the snapshot
            // and the original movie W, independently of the board switch.
            Scope active(enabled&&!late?key:Key{},true);
            PanelScope guard;
            auto protect=[&](ID3D11DepthStencilView* ds,UINT flags=3,float z=1,UINT8 stencil=0){
                return renderer.preserve(ctx.Get(),ds,flags,z,stencil);
            };
            assert(!protect(writable.Get()));
            mapZ=depth(board,21);
            if(late){
                float source[16]{},flat[16]{};
                source[11]=-1;flat[11]=-.0254f*21;
                source[15]=10635;flat[15]=10635*.0254f*21;
                flat[0]=1;flat[5]=2;
                assert(renderer.prepare(key,eye,0,source,flat).result==WrongProjection);
                assert(renderer.prepare({key.tag,key.frame+1,key.tracking},eye,316,source,flat).result==NoPlayer);
                assert(!flat[10]&&!flat[14]);
                if(enabled)panel=renderer.prepare(key,eye,316,source,flat);
                assert(panel.result==(enabled?Applied:Inactive));
                assert(flat[0]==1&&flat[5]==2&&flat[11]==-.0254f*21&&flat[15]==10635*.0254f*21);
                mapZ=flat[14]/flat[15];
                assert(std::abs(mapZ-(enabled?depth(hand,21):0.f))<1e-6f);
                if(enabled){
                    assert(renderer.applyPanel(ctx.Get(),1-eye,panel)==WrongProjection);
                    // A late e-reader needs the first mask clear only, even
                    // if the game submits more of its colors afterward.
                    auto readerClear=[&](unsigned tag,ID3D11DepthStencilView* view,UINT flags=3){
                        pendingReaderMask=panel;
                        const bool kept=renderer.preserveReader(tag,ctx.Get(),view,flags,1.f,0);
                        assert(!pendingReaderMask.key.tag);
                        return kept;
                    };
                    assert(!readerClear(key.tag+2,writable.Get()));
                    assert(!readerClear(key.tag,view(z.Get(),1-eye,0).Get()));
                    assert(!readerClear(key.tag,view(other.Get(),eye,0).Get()));
                    assert(!readerClear(key.tag,writable.Get(),1));
                    assert(renderer.needsReaderMask(panel));
                    assert(readerClear(key.tag,writable.Get()));
                    assert(!renderer.needsReaderMask(panel));
                    assert(!readerClear(key.tag,writable.Get()));
                    PanelScope nested;assert(panel.result==Inactive);
                }
            }
            for(int i=0;i<2;++i){
                auto result=late?renderer.applyPanel(ctx.Get(),eye,panel):apply();
                assert(result==(enabled?Applied:Inactive));
                assert(protect(writable.Get())==(enabled&&!late));
                assert(protect(ro.Get())==(enabled&&!late));
                assert(!protect(writable.Get(),1)&&!protect(writable.Get(),2)&&
                    !protect(writable.Get(),3,0)&&!protect(writable.Get(),3,1,1));
                assert(!protect(view(other.Get(),eye,0).Get())&&!protect(view(z.Get(),1-eye,0).Get()));
                {Scope nested(key);assert(!protect(writable.Get()));}
                if(late){D3D11_VIEWPORT v{};assert(viewport(ctx.Get(),v)&&compatible(v,vp));}
                draw(2,0,0,64,32);renderer.restore();
                ComPtr<ID3D11DepthStencilState> after;UINT ref{},n=1;D3D11_VIEWPORT restored{};
                ctx->OMGetDepthStencilState(&after,&ref);ctx->RSGetViewports(&n,&restored);
                assert(ref==1&&after==native&&n==1&&compatible(vp,restored));
            }
        }
        bind(nullptr);ctx->OMSetRenderTargets(0,nullptr,nullptr);ctx->CopyResource(copy.Get(),color.Get());
        D3D11_MAPPED_SUBRESOURCE m{};assert(SUCCEEDED(ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&m)));
        for(unsigned y=0;y<32;y++)for(unsigned x=0;x<64;x++){
            auto pixel=static_cast<unsigned char*>(m.pData)+y*m.RowPitch+x*4;
            bool green=(!masked||y<16)&&(!enabled||x>=32);
            assert(pixel[green?1:0]==255&&pixel[green?0:1]==0);
        }
        ctx->Unmap(copy.Get(),0);
        bind(writable.Get());ctx->OMSetDepthStencilState(fill.Get(),0);
        scene.player[1-eye]=hand;renderer.observe(ctx.Get(),1-eye);
        bind(ro.Get());ctx->OMSetDepthStencilState(native.Get(),1);
        assert(apply()==NoPlayer&&renderer.apply(ctx.Get(),1-eye,board)==Applied);
        renderer.reset();assert(renderer.apply(ctx.Get(),1-eye,board)==NoPlayer);
    }
    renderer.reset();
    puts("PASS 20 mm pinch, both grips and eyes, perspective movie, 2 mm nearer and farther, one e-reader mask clear");
    puts("PASS WARP 32768 pixels, board and late panels, both eyes, front/behind, stencil, on/off, state restoration and rejection cases");
}
