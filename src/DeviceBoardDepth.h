#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdint>
#include <atomic>

// The hacking board is a late perspective draw. The player and board use
// different depth projections even on the same depth surface. Do not touch
// generic movies, mask generation or the projections used for pointing.
namespace DeviceBoardDepth {
using Microsoft::WRL::ComPtr;
struct Key {
    uint32_t tag{};
    uint64_t frame{},tracking{};
    bool operator==(const Key&) const = default;
};
struct Projection {float a{},b{};};
struct Scene {
    Key key;
    Projection player[2];
    // One-based, valid only after a successful board depth comparison in
    // this DrawHook scope. Never carried across a scene or eye boundary.
    unsigned boardEye{};
    bool keep{};
};
inline std::atomic<bool> keepRequested{};
inline thread_local Scene scene{};
struct Scope {
    Scene saved=scene;
    explicit Scope(Key key,bool keep=false){scene={key,{},0,keep};}
    ~Scope(){scene=saved;}
};
enum Result : unsigned {
    Inactive, Applied, NoPlayer, WrongProjection, NativeState, NoColor, WrongSurface,
    WrongViewport, Unavailable, NoPlane
};
// A panel can be submitted after its scene has returned. Only a successful
// placement on a live device plane can provide this primitive's depth.
struct Panel {
    Key key{};
    unsigned eye{};
    Result result{Inactive};
};
inline thread_local Panel panel{};
// Can span two primitives, even for a late movie outside the world scope.
inline thread_local Panel pendingReaderMask{};
struct PanelScope {
    Panel saved=panel;
    PanelScope(){panel={};}
    ~PanelScope(){panel=saved;}
};
inline bool compatible(const D3D11_VIEWPORT& a,const D3D11_VIEWPORT& b){
    return a.TopLeftX==b.TopLeftX&&a.TopLeftY==b.TopLeftY&&a.Width==b.Width&&a.Height==b.Height&&
        a.Width>0&&a.Height>0&&a.MinDepth==b.MinDepth&&a.MaxDepth==b.MaxDepth&&a.MaxDepth>a.MinDepth;
}
inline bool viewport(ID3D11DeviceContext* ctx,D3D11_VIEWPORT& out){
    // Request two so a multiple-viewport draw can never look like a single one.
    D3D11_VIEWPORT v[2]{};UINT n=2;
    ctx->RSGetViewports(&n,v);
    if(n!=1)return false;
    out=v[0];return true;
}
// For a perspective draw z/w = a + b/viewZ. Express the board's z/w
// in the player's range by changing only viewport MinDepth and MaxDepth.
// Clip coordinates (including the near plane), XY and W stay untouched.
inline bool align(Projection player,Projection board,D3D11_VIEWPORT& vp){
    if(!(std::abs(player.a-.1f)<.001f&&player.b<0&&std::abs(board.a-1.f)<.001f&&board.b<0))return false;
    const float ratio=player.b/board.b,shift=player.a-ratio*board.a;
    const float span=vp.MaxDepth-vp.MinDepth;
    const float lo=vp.MinDepth+span*shift,hi=lo+span*ratio;
    if(!(ratio>0&&shift>=0&&lo>=0&&hi<=1&&lo<hi))return false;
    vp.MinDepth=lo;vp.MaxDepth=hi;
    return true;
}
inline bool keep(const D3D11_DEPTH_STENCILOP_DESC& f){
    return f.StencilFailOp==D3D11_STENCIL_OP_KEEP&&f.StencilDepthFailOp==D3D11_STENCIL_OP_KEEP&&
        f.StencilPassOp==D3D11_STENCIL_OP_KEEP;
}
inline bool colorPass(const D3D11_DEPTH_STENCIL_DESC& d){
    return d.DepthEnable&&d.DepthFunc==D3D11_COMPARISON_ALWAYS&&d.DepthWriteMask==D3D11_DEPTH_WRITE_MASK_ZERO&&
        (!d.StencilEnable||(keep(d.FrontFace)&&keep(d.BackFace)));
}
struct Surface {
    // Comparison token only, valid within one builder frame. Do not hold
    // references to the game's depth textures across resize or device exit.
    uintptr_t token{};
    UINT mip{},slice{};
    bool operator==(const Surface&) const = default;
    bool read(ID3D11DeviceContext* ctx,bool board,const char** reason=nullptr){
        ComPtr<ID3D11DepthStencilView> ds;
        ComPtr<ID3D11RenderTargetView> rt;
        ctx->OMGetRenderTargets(1,&rt,&ds);
        if(!ds||!rt){
            if(reason)*reason=!ds?"no-write-depth":"no-write-colour";
            return false;
        }
        return view(ds.Get(),board?D3D11_DSV_READ_ONLY_DEPTH:0u,reason);
    }
    bool view(ID3D11DepthStencilView* ds,unsigned flags,const char** reason=nullptr){
        if(!ds)return false;
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};ds->GetDesc(&d);
        if(d.Format!=DXGI_FORMAT_D24_UNORM_S8_UINT||d.Flags!=flags){
            if(reason)*reason=d.Flags!=flags?"write-depth-flags":"write-depth-format";
            return false;
        }
        if(d.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2D){
            mip=d.Texture2D.MipSlice;slice=0;
        }else if(d.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2DARRAY&&d.Texture2DArray.ArraySize==1){
            mip=d.Texture2DArray.MipSlice;slice=d.Texture2DArray.FirstArraySlice;
        }else{
            if(reason)*reason="write-depth-dimension";
            return false;
        }
        ComPtr<ID3D11Resource> resource;
        ds->GetResource(&resource);
        token=reinterpret_cast<uintptr_t>(resource.Get());
        return token!=0;
    }
};
class Renderer {
    struct Sample {
        Key key;
        Projection projection;
        Surface surface;
        D3D11_VIEWPORT viewport;
        ID3D11DeviceContext* context;
        bool readerCleared{};
    } player[2]{};
    struct Entry {ComPtr<ID3D11DepthStencilState> native,test;};
    Entry cache[4]{};
    unsigned next{};
    ID3D11DeviceContext* active{};
    D3D11_VIEWPORT original{};
    ComPtr<ID3D11DepthStencilState> previous;
    UINT reference{};
    ID3D11DepthStencilState* lookup(ID3D11DepthStencilState* state,D3D11_DEPTH_STENCIL_DESC d){
        for(auto& e:cache)if(e.native.Get()==state)return e.test.Get();
        ComPtr<ID3D11Device> device;
        state->GetDevice(&device);
        d.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        ComPtr<ID3D11DepthStencilState> test;
        if(!device||FAILED(device->CreateDepthStencilState(&d,&test)))return nullptr;
        auto& entry=cache[next++%4];
        entry.native=state;entry.test=test;
        return entry.test.Get();
    }
public:
    // Immediate render context only. Restore between submissions as well
    // as on primitive exit. The engine caches its own native state.
    void restore(){
        if(!active)return;
        active->RSSetViewports(1,&original);
        active->OMSetDepthStencilState(previous.Get(),reference);
        previous.Reset();active=nullptr;
    }
    void reset(){
        restore();
        pendingReaderMask={};
        scene.boardEye=0;
        for(auto& s:player)s={};
        for(auto& e:cache)e={};
        next=0;
    }
    // Report the existing state tests to the optional shop recorder.
    // No extra GPU queries. Other screens only use the saved sample.
    const char* observe(ID3D11DeviceContext* ctx,unsigned eye){
        if(!ctx)return "missing-context";
        if(eye>1||!scene.key.tag)return "missing-scene";
        if(!scene.player[eye].a)return "missing-projection";
        auto& s=player[eye];
        if(s.key==scene.key&&s.context==ctx)return nullptr;
        ComPtr<ID3D11DepthStencilState> state;
        ctx->OMGetDepthStencilState(&state,nullptr);
        if(!state)return "no-write-state";
        D3D11_DEPTH_STENCIL_DESC d{};state->GetDesc(&d);
        if(!d.DepthEnable||d.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ALL||
           d.DepthFunc!=D3D11_COMPARISON_LESS_EQUAL)return "no-matching-write";
        Surface target{};
        const char* rejected="invalid-write-target";
        if(!target.read(ctx,false,&rejected))return rejected;
        // The engine may reuse the same texture and slice serially for
        // both eyes. A later write invalidates the other eye's evidence.
        auto& other=player[1-eye];
        if(other.surface==target)other={};
        D3D11_VIEWPORT vp{};
        if(!viewport(ctx,vp))return "invalid-write-viewport";
        s={scene.key,scene.player[eye],target,vp,ctx};
        return nullptr;
    }
    // Trading can draw the hands with the usual first-person projection
    // or the room projection. The recorded room pair (1.0003836, -40.01535)
    // has near = -b/a = 40 game units. Allow the far plane to vary while
    // validating both terms. The shop shader uses the actual per-eye pair.
    static bool shopProjection(Projection p){
        if(!std::isfinite(p.b)||!(p.b<0))return false;
        return std::abs(p.a-.1f)<.001f ||
               (p.a>1.f&&p.a<1.001f&&std::abs(p.b+40.f*p.a)<.001f);
    }
    // Require this eye's depth write and hand colour pass to agree.
    // The depth view can become read-only between the two passes.
    const char* shopPlayerColor(ID3D11DeviceContext* ctx,unsigned eye,Projection& p,D3D11_VIEWPORT& vp,
                                ID3D11Resource** resource,unsigned& slice)const{
        if(!ctx||eye>1||!scene.key.tag)return "missing-scene";
        const auto& s=player[eye];
        if(s.context!=ctx)return "write-context-changed";
        if(s.key!=scene.key)return "write-frame-changed";
        if(s.surface.mip)return "depth-mip";
        if(!shopProjection(s.projection))return "projection";
        if(scene.player[eye].a!=s.projection.a||scene.player[eye].b!=s.projection.b)return "projection-changed";
        ComPtr<ID3D11DepthStencilState> state;
        ctx->OMGetDepthStencilState(&state,nullptr);
        if(!state)return "no-colour-state";
        D3D11_DEPTH_STENCIL_DESC z{};state->GetDesc(&z);
        if(!z.DepthEnable||z.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ZERO||
           (z.DepthFunc!=D3D11_COMPARISON_EQUAL&&z.DepthFunc!=D3D11_COMPARISON_LESS_EQUAL))return "no-hand-colour-pass";
        ComPtr<ID3D11DepthStencilView> ds;
        ComPtr<ID3D11RenderTargetView> rt;
        ctx->OMGetRenderTargets(1,&rt,&ds);
        if(!ds||!rt)return "missing-colour-target";
        if(!viewport(ctx,vp)||!compatible(vp,s.viewport))return "viewport";
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};ds->GetDesc(&d);
        Surface surface{};
        if(!surface.view(ds.Get(),d.Flags))return "unsupported-depth-view";
        if(surface!=s.surface)return "depth-target-changed";
        p=s.projection;slice=surface.slice;ds->GetResource(resource);
        return *resource?nullptr:"no-depth-resource";
    }
    // The overlay transform maps a homogeneous movie position onto a
    // plane in metres. W after projection is eye distance times the
    // original movie W. Recover Z in the player's units without changing
    // X, Y or either W. This must happen before the matrix upload.
    Panel prepare(Key key,unsigned eye,float scale,const float* source,float* projected)const{
        if(!key.tag||eye>1)return {};
        const auto& s=player[eye];
        if(s.key!=key)return {key,eye,NoPlayer};
        const auto p=s.projection;
        if(!(std::abs(p.a-.1f)<.001f&&p.b<0&&scale>0&&std::isfinite(scale)))
            return {key,eye,WrongProjection};
        float z[4]{};
        for(int i=0;i<4;i++){
            z[i]=p.a*projected[4*i+3]+(p.b/scale)*source[4*i+3];
            if(!std::isfinite(z[i]))return {key,eye,WrongProjection};
        }
        for(int i=0;i<4;i++)projected[4*i+2]=z[i];
        return {key,eye,Applied};
    }
    Result apply(ID3D11DeviceContext* ctx,unsigned eye,Projection board){
        auto result=compare(ctx,eye,scene.key,&board);
        if(scene.keep&&result==Applied)scene.boardEye=eye+1;
        return result;
    }
    // Scaleform starts new masks with combined clears between primitives.
    // Keep stencil resets, but don't erase the depth used to protect hands.
    // The clear view may be different from the draw's read-only view.
    bool preserve(ID3D11DeviceContext* ctx,ID3D11DepthStencilView* view,
                  UINT flags,FLOAT depth,UINT8 stencil) const {
        return scene.keep&&scene.boardEye&&scene.boardEye<=2&&
            matchesClear(scene.key,scene.boardEye-1,ctx,view,flags,depth,stencil);
    }
    // The book clears both depth and stencil before its text mask. Only the
    // first matching reset after a depth-tested reader draw needs protection.
    bool needsReaderMask(const Panel& p) const {
        return p.result==Applied&&p.eye<2&&player[p.eye].key==p.key&&!player[p.eye].readerCleared;
    }
    bool preserveReader(uint32_t liveTag,ID3D11DeviceContext* ctx,ID3D11DepthStencilView* view,
                        UINT flags,FLOAT depth,UINT8 stencil){
        const auto p=pendingReaderMask;
        pendingReaderMask={};
        if(p.key.tag!=liveTag||!needsReaderMask(p)||
           !matchesClear(p.key,p.eye,ctx,view,flags,depth,stencil))return false;
        player[p.eye].readerCleared=true;
        return true;
    }
private:
    bool matchesClear(Key key,unsigned eye,ID3D11DeviceContext* ctx,ID3D11DepthStencilView* view,
                      UINT flags,FLOAT depth,UINT8 stencil) const {
        if(!key.tag||!view||
           flags!=(D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL)||depth!=1.f||stencil)return false;
        const auto& s=player[eye];
        if(s.context!=ctx||s.key!=key)return false;
        D3D11_DEPTH_STENCIL_VIEW_DESC desc{};view->GetDesc(&desc);
        if(desc.Flags!=0&&desc.Flags!=D3D11_DSV_READ_ONLY_DEPTH)return false;
        Surface target{};
        return target.view(view,desc.Flags)&&target==s.surface;
    }
public:
    Result applyPanel(ID3D11DeviceContext* ctx,unsigned eye,const Panel& p){
        if(p.result!=Applied)return p.result;
        if(eye!=p.eye)return WrongProjection;
        return compare(ctx,eye,p.key,nullptr);
    }
private:
    Result compare(ID3D11DeviceContext* ctx,unsigned eye,Key key,const Projection* board){
        if(!key.tag||eye>1)return Inactive;
        if(!ctx||active)return Unavailable;
        const auto& s=player[eye];
        if(s.key!=key||s.context!=ctx)return NoPlayer;
        ComPtr<ID3D11DepthStencilState> state;
        UINT ref{};
        ctx->OMGetDepthStencilState(&state,&ref);
        if(!state)return NativeState;
        D3D11_DEPTH_STENCIL_DESC d{};state->GetDesc(&d);
        if(!colorPass(d))return NativeState;
        ComPtr<ID3D11BlendState> blend;UINT mask{};
        ctx->OMGetBlendState(&blend,nullptr,&mask);
        D3D11_BLEND_DESC b=CD3D11_BLEND_DESC(D3D11_DEFAULT);
        if(blend)blend->GetDesc(&b);
        if(!mask||!(b.RenderTarget[0].RenderTargetWriteMask&7u))return NoColor;
        Surface target{};
        if(!target.read(ctx,true)||target!=s.surface)return WrongSurface;
        D3D11_VIEWPORT vp{};
        if(!viewport(ctx,vp)||!compatible(s.viewport,vp))return WrongViewport;
        original=vp;
        if(board&&!align(s.projection,*board,vp))return WrongProjection;
        auto test=lookup(state.Get(),d);
        if(!test)return Unavailable;
        previous=state;reference=ref;active=ctx;
        ctx->OMSetDepthStencilState(test,ref);
        if(board)ctx->RSSetViewports(1,&vp);
        return Applied;
    }
};
inline Renderer renderer;
}
