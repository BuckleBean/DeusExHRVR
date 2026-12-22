// Standalone Direct3D 11 WARP check. Build with C++20, /Iworking/src,
// /DNOMINMAX and d3d11.lib. Keep assertions enabled.
// Simulate both eye orders and the prepass, shading and depth resets
// observed on computers. Never access a game process or issue a click.
#include <windows.h>
#include "ShopDraw.h"
#include "KeypadTouch.h"
#include <cstdio>
#include <cassert>
#include <limits>
#include <vector>
using namespace ShopDraw;
int main(){
    _set_error_mode(_OUT_TO_STDERR);setvbuf(stdout,nullptr,_IONBF,0);
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> context;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&context)));
    auto ctx=context.Get();
    constexpr unsigned w=640,h=640;
    auto make=[&](UINT width,UINT height,DXGI_FORMAT fmt,UINT flags,const void* data=nullptr){
        D3D11_TEXTURE2D_DESC d{};d.Width=width;d.Height=height;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=fmt;
        d.BindFlags=flags;if(!flags){d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
        D3D11_SUBRESOURCE_DATA b{data,width*4,0};
        ComPtr<ID3D11Texture2D> t;assert(SUCCEEDED(dev->CreateTexture2D(&d,data?&b:nullptr,&t)));return t;
    };
    const auto rgb=DXGI_FORMAT_R8G8B8A8_UNORM;
    auto pair=make(w,2*h,rgb,D3D11_BIND_RENDER_TARGET);
    auto staging=make(w,2*h,rgb,0);
    std::vector<unsigned> content(1024*1024);
    for(unsigned y=0;y<1024;y++)for(unsigned x=0;x<1024;x++)content[x+1024*y]=0xff000000|(y/4<<8)|x/4;
    auto color=make(1024,1024,rgb,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE,content.data());

    auto& session=DeviceScreen::session;
    int owner=1;session.movie(DeviceScreen::Page::Shop,true,&owner);session.begin(false,true);
    auto tag=session.pointer();assert(tag);
    DeviceSurface::reset(true);DeviceSurface::shopTouch=true;
    auto head=CameraMath::HorizontalDirection({},{});
    Transport::Tracking live{};live.head.orientation.w=1;live.id=138;live.valid=1;
    for(int i=0;i<2;i++){auto& e=live.eyes[i];e.pose.orientation.w=1;e.pose.position.x=(i?1:-1)*.032f;
        e.left=e.down=-1.02f;e.right=e.up=1.02f;}
    Key key{tag,119,138};Renderer r;
    D3D11_VIEWPORT vp{0,0,w,h,0,.98f};
    auto eyeColor=make(w,h,rgb,D3D11_BIND_RENDER_TARGET);
    ComPtr<ID3D11RenderTargetView> eyeTarget;assert(SUCCEEDED(dev->CreateRenderTargetView(eyeColor.Get(),nullptr,&eyeTarget)));
    D3D11_DEPTH_STENCIL_DESC desc{};desc.DepthEnable=true;desc.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;desc.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    ComPtr<ID3D11DepthStencilState> state;assert(SUCCEEDED(dev->CreateDepthStencilState(&desc,&state)));
    desc.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;desc.DepthFunc=D3D11_COMPARISON_EQUAL;
    ComPtr<ID3D11DepthStencilState> colors;assert(SUCCEEDED(dev->CreateDepthStencilState(&desc,&colors)));
    std::vector<unsigned> z(w*h),picture(w*h*2);
    // Flat colour silhouette in front of the screen, background behind it.
    const unsigned foreground=0xff63dbffu,back=0xff352414u;
    auto shape=[](int x,int y,int eye){
        x-=eye? -18:18;
        int dx=abs(x-320)-133;
        return (y>=401&&y<=548&&abs(dx+23)<12)||(y>490&&y<575&&abs(dx)<42)||
            (y>525&&y<=640&&abs(dx-(y-525)/4)<29)||(y>473&&y<531&&abs(dx-5)<12);
    };
    unsigned now=1000,start=now;
    // Recorded in both eyes at the merchant. The board still requires
    // the original player projection. Only the shop can use the room pair.
    constexpr Projection room{1.0003836154937744f,-40.01534652709961f};
    constexpr Projection usual{.1f,-.8f};
    const auto accepts=DeviceBoardDepth::Renderer::shopProjection;
    assert(accepts(room)&&accepts(usual)&&accepts({1.0002f,-40.008f}));
    assert(!accepts({room.a,usual.b})&&!accepts({1.f,usual.b})&&!accepts({1.1f,-44.f}));
    assert(!accepts({room.a,0})&&!accepts({room.a,-room.b})&&!accepts({room.a,-40.f}));
    assert(!accepts({std::numeric_limits<float>::quiet_NaN(),room.b}));
    assert(!accepts({room.a,-std::numeric_limits<float>::infinity()}));
    auto boardVp=vp;
    assert(!DeviceBoardDepth::align(room,{1.f,-40.f},boardVp));
    // Repeat both eye orders and all loss cases with both projections.
    // Modes 9 and 10 change one projection between passes or supply
    // incompatible depth coefficients in just the right eye.
    // Mode 11 probes four depths across the tilted glass. Alternate the
    // strip order by eye so a swapped copy cannot pass the pixel checks.
    auto strip=[](unsigned x,unsigned y,int eye){
        return x>=260&&x<380&&y>=360&&y<540?int((x-260)/30)^(eye?3:0):-1;
    };
    unsigned openPixels{};
    for(auto projection:{usual,room})for(unsigned test=0;test<24;test++){
        bool swap=test&1;int mode=test/2;
        unsigned grips=mode==6?Transport::RightTracked:mode==7?Transport::LeftTracked:Transport::RightTracked|Transport::LeftTracked;
        live.reserved=Transport::HeadTracked|grips;
        key.frame++;DeviceBoardDepth::Scope scope(key,false);
        now+=20;
        DeviceSurface::Source page{tag,42,ShopPanel::movie,DeviceSurface::Kind::Monitor,now};
        DeviceSurface::observe(page);DeviceSurface::anchorShop(tag,head,316);
        page=DeviceSurface::current(tag,now);
        r.remember(key,head,live,316);color->AddRef();r.target(page,color.Get());
        for(int eye=0;eye<2;eye++){
            for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
                bool front=shape(x,y,eye);
                float meters=front?.254f:1.0f;
                const int probe=mode==11?strip(x,y,eye):-1;
                if(probe>=0){
                    // Independent ray intersection in inches with the panel
                    // centred 19 ahead, 10 down, tilted 18 degrees.
                    const float down=(2.f*(y+.5f)/h-1.f)*std::tan(1.02f);
                    const float tilt=std::tan(18.f*3.14159265f/180.f);
                    constexpr float offset[]={-1.f,0.f,.125f,.5f};
                    meters=.0254f*((19.f+10.f*tilt)/(1.f+down*tilt)+offset[probe]);
                    front=true;
                }
                z[x+w*y]=unsigned(.98f*(projection.a+projection.b/(316*meters))*16777215.f+.5f);
                picture[x+w*(y+((swap?1-eye:eye)*h))]=front?foreground:back;
            }
            auto depth=make(w,h,DXGI_FORMAT_D24_UNORM_S8_UINT,D3D11_BIND_DEPTH_STENCIL,z.data());
            ComPtr<ID3D11DepthStencilView> ds,ro;
            assert(SUCCEEDED(dev->CreateDepthStencilView(depth.Get(),nullptr,&ds)));
            D3D11_DEPTH_STENCIL_VIEW_DESC detail{};ds->GetDesc(&detail);detail.Flags=D3D11_DSV_READ_ONLY_DEPTH;
            assert(SUCCEEDED(dev->CreateDepthStencilView(depth.Get(),&detail,&ro)));
            ctx->RSSetViewports(1,&vp);ctx->OMSetRenderTargets(1,eyeTarget.GetAddressOf(),ds.Get());
            ctx->OMSetDepthStencilState(state.Get(),0);
            DeviceBoardDepth::scene.player[eye]=projection;
            if(mode==10&&eye==1)DeviceBoardDepth::scene.player[eye]={room.a,usual.b};
            DeviceBoardDepth::renderer.observe(ctx,eye);
            r.depth[eye].capture(ctx,eye);assert(!r.depth[eye].ready);
            ctx->ClearDepthStencilView(ds.Get(),D3D11_CLEAR_STENCIL,1,0);
            ctx->OMSetRenderTargets(1,eyeTarget.GetAddressOf(),swap?ro.Get():ds.Get());
            ctx->OMSetDepthStencilState(colors.Get(),0);
            if(mode==4&&eye==1){auto changed=vp;changed.Width-=1;ctx->RSSetViewports(1,&changed);}
            if(mode==5&&eye==0)DeviceBoardDepth::scene.key.frame++;
            if(mode==9&&eye==1)DeviceBoardDepth::scene.player[eye]=projection.a==room.a?usual:room;
            DeviceBoardDepth::renderer.observe(ctx,eye);
            if(mode>=3||(mode&(1<<eye)))r.depth[eye].capture(ctx,eye);
            DeviceBoardDepth::scene.key=key;
            ctx->OMSetRenderTargets(0,nullptr,nullptr);
            ctx->ClearDepthStencilView(ds.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
        }
        ctx->UpdateSubresource(pair.Get(),0,nullptr,picture.data(),w*4,0);
        assert(!r.draw(ctx,pair.Get(),h,swap,tag,139,now));
        assert(!r.draw(ctx,pair.Get(),h,swap,tag+256,138,now));
        const bool visible=r.draw(ctx,pair.Get(),h,swap,tag,138,now);
        assert(visible==(mode==3||(mode>=6&&mode<=8)||mode==11));
        if(!visible)assert(r.failure&&!strcmp(r.failure,"missing-eye-depth"));
        if(mode==4)assert(!strcmp(r.depth[1].issue,"viewport"));
        if(mode==5)assert(!strcmp(r.depth[0].issue,"write-frame-changed"));
        if(mode==9)assert(!strcmp(r.depth[1].issue,"projection-changed"));
        if(mode==10)assert(!strcmp(r.depth[1].issue,"projection"));
        const bool released=visible&&mode!=8;
        DeviceSurface::shopPresented(tag,released?page:DeviceSurface::Source{},grips,now);
        page=DeviceSurface::current(tag,now);
        assert(KeypadTouch::accepts(page)==released);
        for(int hand=0;hand<2;hand++){
            KeypadTouch::gesture={};DeviceSurface::engage({},false);
            auto tap=[&](float distance){
                KeypadTouch::latest={page,++now};
                KeypadTouch::latest.tips[hand]={{.5f,.5f,15},distance};
                const auto a=KeypadTouch::read(tag,now,true);
                DeviceSurface::engage(a.sample,a.hand>=0);
                return a.down;
            };
            assert(!tap(.03f)&&!tap(.001f));
            DeviceSurface::publish(page,{},{},now);
            const bool canTap=released&&bool(grips&(hand?Transport::LeftTracked:Transport::RightTracked));
            assert(tap(.001f)==canTap);
            assert(!tap(.001f));
        }
        ctx->CopyResource(staging.Get(),pair.Get());
        D3D11_MAPPED_SUBRESOURCE m{};assert(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)));
        unsigned total=0,covered=0,changed=0,probes[4]{};
        for(int y=0;y<h*2;y++)for(int x=0;x<w;x++){
            auto before=picture[y*w+x],after=((unsigned*)((char*)m.pData+y*m.RowPitch))[x];
            const int probe=mode==11?strip(x,y%h,(y/h)^int(swap)):-1;
            if(probe>=0){
                ++probes[probe];
                // The shader preserves an extra quarter inch at contact.
                assert(before==foreground&&(before==after)==(probe<3));
            }else if(before==foreground){total++;covered+=before!=after;}
            changed+=before!=after;
        }
        if(mode==11)for(auto count:probes)assert(count==2*30*180);
        ctx->Unmap(staging.Get(),0);r.finish();
        // At 19 inches the panel is smaller in projection. All four strips
        // are inside it, clear of the hand silhouettes. Only three block it.
        if(mode==3&&!swap)openPixels=changed;
        assert(total>1000&&!covered);
        if(visible)assert(openPixels>100000&&changed+(mode==11?3*2*30*180:0)==openPixels);
        else assert(!changed);
        printf("PASS %s mode %d swap %d, protected foreground %u/%u, panel pixels %u, input %u\n",
            projection.a==room.a?"room":"first-person",mode,int(swap),total-covered,total,changed,int(released));
    }
    // Exercise the real event layout, including stale and replaced sources
    // and a pair that fails after a valid draw. No configuration file needed.
    static ShopLog::Row records[ShopLog::capacity]{};
    ShopLog::active=records;
    ShopDraw::watching=&r;
    DeviceSurface::Source s{tag,42,ShopPanel::movie,DeviceSurface::Kind::Monitor,now};
    DeviceSurface::observe(s);
    s=DeviceSurface::current(tag,now);
    assert(!strcmp(DeviceSurface::shopPresented(tag,s,0,now),"shown"));
    auto other=s;other.wrapper++;
    assert(!strcmp(DeviceSurface::shopPresented(tag,other,0,now),"handoff-source-changed"));
    assert(!strcmp(DeviceSurface::shopPresented(tag,s,0,now+120),"stale-after-release"));
    assert(!DeviceSurface::shopReady);
    r.depth[0].issue="viewport";r.depth[1].issue="captured";
    ShopDraw::report(tag,123,259,"drawn","release-failed");
    const auto& recorded=records[0];
    assert(recorded.serial==1&&recorded.tag==tag&&recorded.frame==123);
    assert(!strcmp(recorded.result,"drawn")&&!strcmp(recorded.transfer,"release-failed"));
    assert(!strcmp(recorded.eye[0],"viewport")&&!strcmp(recorded.eye[1],"captured"));
    for(unsigned i=0;i<ShopLog::capacity;i++)ShopLog::event("cycle",tag,i);
    assert(records[0].serial==ShopLog::capacity+1&&records[0].frame==ShopLog::capacity-1);
    ShopLog::close(tag);const auto saved=ShopLog::serial;
    ShopLog::event("off",tag);assert(ShopLog::serial==saved);
    ShopDraw::watching=nullptr;
    puts("PASS shop transfer and post-release decisions, eye labels, bounded wrap and off");
    const auto last=DeviceSurface::shopShown;assert(last>start);
    for(unsigned i=0;i<=5000;i+=50){
        DeviceSurface::Source page{tag,42,ShopPanel::movie,DeviceSurface::Kind::Monitor,last+i};
        DeviceSurface::observe(page);DeviceSurface::shopPresented(tag,{},0,last+i);
        assert(DeviceSurface::missingShop(start,last+i)==(i>1500));
    }
    puts("PASS loss cancels immediately, fallback after 1500 ms even with continued texture");
}
