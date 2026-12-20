#pragma once
#include "DeviceTraceNative.h"
#include "DeviceLighting.h"

// Render worker companion to DeviceStatusLog. Fixed storage is opened at device
// entry, never recycled during the process and never allocated by a draw. No
// GPU readback, changes to draw state or persistent COM references.
namespace DevicePass {
using Microsoft::WRL::ComPtr;
enum Kind : unsigned { Scene=1,Hand,Body,Board,Monitor,Panel,Notice,Light,Shadow,Finish,Count };
struct Row {
    LONG serial;
    unsigned version,visit,tick,tag,pages,builder,tracking,sample,scene,pass,eye,source,kind,order;
    unsigned color,depth,colorView,depthView,colorSlice,depthSlice,colorFormat,depthFormat;
    unsigned size,samples,colorWrites,test,stencil,front,back;
    float minDepth,maxDepth,width,height;
    unsigned shader,vs,ps,input0,input6,detail;
    unsigned shaderHigh,light,piece,projected;
    unsigned projection,projectionEye;
    float depthScale,depthOffset;
};
static_assert(sizeof(Row)==192);
constexpr unsigned capacity=16384;
inline Row* storage{};
inline std::atomic<unsigned> visit{};
inline std::atomic<ULONGLONG> resumeUntil{};
inline LONG sequence{},groups{};
inline void begin(bool enabled){
    visit=0;resumeUntil=0;
    if(!enabled)return;
    if(!storage){
        wchar_t name[96];
        swprintf_s(name,L"DeusExHRVR-devicePass-%lu-%llu.bin",GetCurrentProcessId(),GetTickCount64());
        HANDLE f=CreateFileW(name,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return;
        HANDLE map=CreateFileMappingW(f,nullptr,PAGE_READWRITE,0,sizeof(Row)*capacity,nullptr);
        CloseHandle(f);
        if(!map)return;
        storage=static_cast<Row*>(MapViewOfFile(map,FILE_MAP_WRITE,0,0,0));
        CloseHandle(map);
    }
    static unsigned next{}; // entry and exit serialized under stateMutex
    if(storage)visit=++next;
}
inline void end(){
    if(visit.load())resumeUntil=GetTickCount64()+2000;
}
inline void emit(Row row){
    if(!row.visit||visit.load()!=row.visit)return;
    LONG seq=InterlockedIncrement(&sequence);
    auto& r=storage[(DWORD(seq)-1)%capacity];
    InterlockedExchange(&r.serial,0);
    memcpy(&r.version,&row.version,sizeof row-sizeof(LONG));
    InterlockedExchange(&r.serial,seq);
}
// Identity is local to one stereo sample. Pointers are never serialized.
// A full table returns an explicit "unknown", distinct from unbound.
struct Group {
    unsigned token{},tag{},sample{},builder{},tracking{},order{},scenes{};
    ULONGLONG next{};
    unsigned calls[2][Count]{},kept[2][Count]{};
    const void* ids[512]{};
    unsigned used{};
    unsigned id(const void* p){
        if(!p)return 0;
        for(unsigned i=0;i<used;i++)if(ids[i]==p)return i+1;
        if(used==512)return ~0u;
        ids[used]=p;
        return ++used;
    }
    bool select(unsigned v,unsigned t,unsigned frame,unsigned pose,ULONGLONG now){
        if(token==v&&tag==t){
            if(builder==frame&&tracking==pose)return true;
            if(!t||now<next)return false;
        }
        token=v;tag=t;builder=frame;tracking=pose;
        sample=InterlockedIncrement(&groups);next=now+1000;
        used=order=scenes=0;
        memset(calls,0,sizeof calls);memset(kept,0,sizeof kept);
        return true;
    }
};
inline thread_local Group group;
inline thread_local Row* current{};
inline thread_local Kind category{};
inline thread_local unsigned piece{};
struct Projection {
    unsigned type,eye;
    float a,b;
};
inline thread_local Projection layer{};
inline void projected(unsigned eye,const float* m,bool board){
    // The live board depth test uses the primitive's projection even with
    // diagnostics off. Mark scopes this value to that primitive.
    if(!current&&!board)return;
    // Only store depth coefficients of a perspective board. For generic UI
    // retain a zero/nonzero classification, never movie transforms.
    if(board)layer={2,eye+1,m[10],m[14]};
    else layer={m[2]==0&&m[6]==0&&m[10]==0&&m[14]==0?3u:4u,eye+1,0,0};
}
inline void stereo(unsigned eye,const float* m){
    if(!current)return;
    current->projection=1;current->projectionEye=eye+1;
    current->depthScale=m[10];current->depthOffset=m[14];
}
struct Mark {
    Kind saved;
    unsigned prior;
    Projection previous;
    explicit Mark(Kind k,const void* materialGroup=nullptr):saved(category),prior(piece),previous(layer){
        category=k;piece=current?group.id(materialGroup):0;layer={};
    }
    ~Mark(){category=saved;piece=prior;layer=previous;}
};
struct SceneScope {
    Row row{};
    Row* saved=current;
    Kind previous=category;
    template<class Snapshot>
    SceneScope(bool eligible,const Snapshot& s,void* scene,unsigned pass){
        current=nullptr;category=Kind{};
        if(!eligible)return;
        unsigned v=visit.load();
        if(!v)return;
        auto now=GetTickCount64(),until=resumeUntil.load();
        if(until&&now>until){
            // The next begin invalidates this visit. A stale worker cannot stop a new one.
            visit.compare_exchange_strong(v,0u);return;
        }
        if(until?s.deviceTag!=0:s.deviceTag==0)return;
        if(s.deviceTag&&DeviceScreen::session.pointer()!=s.deviceTag)return;
        const unsigned builder=s.deviceTag?unsigned(s.deviceFrame):0u;
        if(!group.select(v,s.deviceTag,builder,unsigned(s.tracking.id),now)||group.scenes>=48)return;
        ++group.scenes;
        row.version=2;row.visit=v;row.tick=DWORD(now);row.tag=s.deviceTag;
        row.pages=DeviceStatus::owners();row.builder=builder;row.tracking=unsigned(s.tracking.id);
        row.sample=group.sample;row.scene=s.deviceScene;row.pass=pass;row.source=s.handSource;
        row.kind=Scene;row.order=++group.order;
        using namespace DeviceTrace;
        row.color=group.id(link(scene,0x3f0));row.depth=group.id(link(scene,0x3f4));
        row.colorView=group.id(scene);row.depthView=group.id(link(scene,0x404));
        row.shader=at<unsigned>(scene,0xf0);row.vs=at<unsigned>(scene,0x6cc);
        auto list=link(scene,0x6c8);
        row.ps=at<unsigned>(list,8);row.input0=at<unsigned>(list,12);
        row.detail=unsigned(s.handsQueued)|(unsigned(s.handsRequested)<<1);
        emit(row);current=&row;
    }
    ~SceneScope(){
        if(current&&row.sample==group.sample){
            row.kind=Finish;row.order=++group.order;
            unsigned total=0,kept=0;
            for(int eye=0;eye<2;++eye)for(unsigned k=Hand;k<Finish;k++){
                total+=group.calls[eye][k];kept+=group.kept[eye][k];
            }
            row.input6=total;row.detail=kept;
            emit(row);
        }
        current=saved;category=previous;
    }
};

// Some movies borrow lastWorld after DrawHook has returned. Keep their actual
// draw order but never attribute them to that snapshot's scene.
struct Late {
    Row row{};
    Row* saved=current;
    template<class Snapshot> explicit Late(const Snapshot& s){
        if(current||!s.deviceTag||!group.sample||group.token!=visit.load()||group.tag!=s.deviceTag||
           group.builder!=unsigned(s.deviceFrame)||group.tracking!=unsigned(s.tracking.id)||
           DeviceScreen::session.pointer()!=s.deviceTag)return;
        row.version=2;row.visit=group.token;row.tick=GetTickCount();row.tag=group.tag;
        row.pages=DeviceStatus::owners();row.builder=group.builder;row.tracking=group.tracking;
        row.sample=group.sample;current=&row;
    }
    ~Late(){current=saved;}
};
inline unsigned ops(const D3D11_DEPTH_STENCILOP_DESC& o){
    return o.StencilFunc|(o.StencilFailOp<<4)|(o.StencilDepthFailOp<<8)|(o.StencilPassOp<<12);
}
inline unsigned resource(ID3D11View* view,Row* row=nullptr){
    if(!view)return 0;
    ComPtr<ID3D11Resource> p;
    view->GetResource(&p);
    if(p&&row){
        ComPtr<ID3D11Texture2D> tex;
        if(SUCCEEDED(p.As(&tex))){
            D3D11_TEXTURE2D_DESC desc{};tex->GetDesc(&desc);
            row->size=desc.Width|(desc.Height<<16);row->samples=desc.SampleDesc.Count;
        }
    }
    return group.id(p.Get());
}
inline unsigned slice(const D3D11_RENDER_TARGET_VIEW_DESC& d){
    switch(d.ViewDimension){
    case D3D11_RTV_DIMENSION_TEXTURE2DARRAY:return d.Texture2DArray.FirstArraySlice|(d.Texture2DArray.MipSlice<<16);
    case D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY:return d.Texture2DMSArray.FirstArraySlice;
    case D3D11_RTV_DIMENSION_TEXTURE2D:return d.Texture2D.MipSlice<<16;
    case D3D11_RTV_DIMENSION_TEXTURE2DMS:return 0;
    default:return ~0u;
    }
}
inline unsigned slice(const D3D11_DEPTH_STENCIL_VIEW_DESC& d){
    switch(d.ViewDimension){
    case D3D11_DSV_DIMENSION_TEXTURE2DARRAY:return d.Texture2DArray.FirstArraySlice|(d.Texture2DArray.MipSlice<<16);
    case D3D11_DSV_DIMENSION_TEXTURE2DMSARRAY:return d.Texture2DMSArray.FirstArraySlice;
    case D3D11_DSV_DIMENSION_TEXTURE2D:return d.Texture2D.MipSlice<<16;
    case D3D11_DSV_DIMENSION_TEXTURE2DMS:return 0;
    default:return ~0u;
    }
}
inline void bound(ID3D11DeviceContext* ctx,unsigned eye,uint64_t hash,bool projected,unsigned boardResult=0){
    if(!current||current->sample!=group.sample||eye>1)return;
    unsigned order=++group.order;
    Kind kind=category;
    if(!kind){
        if(DeviceLighting::identify(hash))kind=Light;
        else if(projected)kind=Shadow;
        else return;
    }
    // Limit getter work, including on heavily subdivided Scaleform screens.
    const unsigned n=++group.calls[eye][kind];
    const unsigned limit=(kind==Body||kind==Hand)?32:12;
    if(group.kept[eye][kind]>=limit||(n>limit/2&&n%4))return;
    ++group.kept[eye][kind];
    Row r=*current;
    r.kind=kind;r.order=order;r.eye=eye+1;
    if(kind==Board||kind==Monitor||kind==Panel||kind==Notice){
        r.projection=layer.type;r.projectionEye=layer.eye;
        r.depthScale=layer.a;r.depthOffset=layer.b;
    }
    r.color=r.depth=r.colorView=r.depthView=r.vs=r.ps=r.input0=r.input6=0;
    r.shader=unsigned(hash);r.shaderHigh=unsigned(hash>>32);r.light=DeviceLighting::identify(hash);
    r.piece=(kind==Board||kind==Panel||kind==Notice)?boardResult:piece;r.projected=projected;r.detail=n;
    if(!ctx){r.detail|=0x80000000u;emit(r);return;}
    ComPtr<ID3D11RenderTargetView> rt;
    ComPtr<ID3D11DepthStencilView> ds;
    ctx->OMGetRenderTargets(1,&rt,&ds);
    r.color=resource(rt.Get(),&r);r.depth=resource(ds.Get(),rt?nullptr:&r);
    r.colorView=group.id(rt.Get());r.depthView=group.id(ds.Get());
    if(rt){
        D3D11_RENDER_TARGET_VIEW_DESC d{};rt->GetDesc(&d);
        r.colorFormat=d.Format;r.colorSlice=slice(d);
    }
    if(ds){
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};ds->GetDesc(&d);
        r.depthFormat=d.Format;r.depthSlice=slice(d);r.test=d.Flags<<16;
    }
    ComPtr<ID3D11DepthStencilState> state;UINT ref{};
    ctx->OMGetDepthStencilState(&state,&ref);
    D3D11_DEPTH_STENCIL_DESC z=CD3D11_DEPTH_STENCIL_DESC(D3D11_DEFAULT);
    if(state)state->GetDesc(&z);
    r.test|=unsigned(z.DepthEnable)|(unsigned(z.DepthWriteMask)<<1)|(unsigned(z.DepthFunc)<<4)|
            (unsigned(z.StencilEnable)<<8);
    r.stencil=(ref&255u)|(unsigned(z.StencilReadMask)<<8)|(unsigned(z.StencilWriteMask)<<16);
    r.front=ops(z.FrontFace);r.back=ops(z.BackFace);
    ComPtr<ID3D11BlendState> blend;UINT coverage{};
    ctx->OMGetBlendState(&blend,nullptr,&coverage);
    D3D11_BLEND_DESC b=CD3D11_BLEND_DESC(D3D11_DEFAULT);
    if(blend)blend->GetDesc(&b);
    r.colorWrites=b.RenderTarget[0].RenderTargetWriteMask|(unsigned(b.RenderTarget[0].BlendEnable)<<8)|
                  (unsigned(coverage==0)<<9);
    D3D11_VIEWPORT vp{};UINT count=1;
    ctx->RSGetViewports(&count,&vp);
    if(count){r.minDepth=vp.MinDepth;r.maxDepth=vp.MaxDepth;r.width=vp.Width;r.height=vp.Height;}
    ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11VertexShader> vs;
    ctx->PSGetShader(&ps,nullptr,nullptr);ctx->VSGetShader(&vs,nullptr,nullptr);
    r.ps=group.id(ps.Get());r.vs=group.id(vs.Get());
    ComPtr<ID3D11ShaderResourceView> tex,lighting;
    // The five observed player color shaders declare DeferredBufferTexture at t6.
    ctx->PSGetShaderResources(0,1,&tex);ctx->PSGetShaderResources(6,1,&lighting);
    r.input0=resource(tex.Get());r.input6=resource(lighting.Get());
    emit(r);
}
}
