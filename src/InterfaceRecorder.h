#pragma once
#include "InterfaceCapture.h"
#include "SlowFrameDetail.h"
#include "EyeStages.h"
#include "DevicePass.h"
#include "DeviceBoardDepth.h"
#include "ReaderSession.h"
#include "ShopDraw.h"
#include <atomic>
#include <mutex>
#include <tuple>
#include <intrin.h>

// Selected intervals between two native Presents. The game renderer supplies
// labels only. The immediate context supplies the order, including calls with
// no corresponding game label. No deferred commands are replayed.
namespace InterfaceRecorder {
using namespace InterfaceCapture;
using Microsoft::WRL::ComPtr;
using Context=ID3D11DeviceContext;
struct Event {
    unsigned op,count,instances,kind,eye,scene,pass,flags,shader,high,ps,vs;
    unsigned color[8],depth,sub,format,size,test,stencil,front,back,blend,coverage;
    unsigned input[8],vp,extent,clip,clipEnd,before,after,primitive,movie,transform,decision;
    unsigned minDepth,maxDepth,light,projection;
};
static_assert(sizeof(Event)==208);
struct Shot {Header header;Event events[rows];unsigned pixels[lines][points];};
struct Interval {unsigned frame,tick,flags,pages,boards,mask,tracking,tag,ticket,reason;};
struct Timeline {Header header;Interval changes[2048];};
struct Hint {unsigned eye,flags,decision;uint64_t shader;};
inline thread_local Hint hint{};
inline thread_local unsigned scene{},pass{},primitive{},movie{},transform{};
inline std::atomic<Context*> watching{};
inline std::atomic<bool> enabled{};
inline std::atomic<unsigned> boardCount{};
inline bool live(){return watching.load(std::memory_order_relaxed)!=nullptr;}
inline unsigned token(const void* p){
    if(!p)return 0;
    auto x=unsigned(uintptr_t(p));x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;
    return x^(x>>16);
}
inline unsigned pair16(unsigned x,unsigned y){return (x&65535u)|(y<<16);}
struct Scene {
    unsigned s=scene,p=pass;
    Scene(unsigned id,unsigned n){scene=id;pass=n;}
    ~Scene(){scene=s;pass=p;hint={};}
};
struct Primitive {
    unsigned old=primitive,prior=movie,t=transform;
    Primitive(const void* item,const unsigned char* state,bool ui){
        primitive=movie=transform=0;
        if(!live()||!state)return;
        primitive=token(item);
        const auto data=DeviceTrace::link(state,0x20);
        if(!data)return;
        // Geometry signature. Never record game strings or buffer contents.
        unsigned block[8]{};
        if(DeviceTrace::read(data,0,block,sizeof block)){
            for(auto v:block)transform=(transform^v)*16777619u;
        }
        const auto b=DeviceTrace::lookup(data,DeviceTrace::active.load());
        movie=(ui?1:2)|(b.o.resource<<2);
    }
    ~Primitive(){primitive=old;movie=prior;transform=t;hint={};}
};
inline void label(unsigned eye,uint64_t shader,unsigned flags,unsigned result){
    if(!enabled.load(std::memory_order_relaxed))return;
    if(DevicePass::category==DevicePass::Board)boardCount.fetch_add(1,std::memory_order_relaxed);
    if(live())hint={eye+1,flags,result,shader};
}
inline unsigned resource(ID3D11View* v){
    if(!v)return 0;
    ComPtr<ID3D11Resource> r;v->GetResource(&r);return token(r.Get());
}
inline unsigned bits(float f){unsigned i;memcpy(&i,&f,4);return i;}
inline unsigned factors(const D3D11_RENDER_TARGET_BLEND_DESC& b){
    return b.RenderTargetWriteMask|(!!b.BlendEnable<<4)|(b.SrcBlend<<5)|(b.DestBlend<<10)|
        (b.BlendOp<<15)|(b.SrcBlendAlpha<<18)|(b.DestBlendAlpha<<23)|(unsigned(b.BlendOpAlpha)<<28);
}
constexpr unsigned stripWidth=4096;
struct Pending {
    Mapping file;
    Shot* shot{};
    ComPtr<ID3D11Texture2D> staging,lighting;
    Context* owner{};
    unsigned submitted{};
    void close(unsigned status){
        if(shot)shot->header.word[17]=status;
        shot=nullptr;file.close();owner=nullptr;
    }
    bool read(Context* c,bool light){
        auto h=shot->header.word;
        auto surface=light?lighting.Get():staging.Get();
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=c->Map(surface,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return false;
        if(FAILED(hr)){h[18]=hr;close(4);return false;}
        for(unsigned k=0;k<h[13];++k){
            auto& e=shot->events[k];
            if(bool(e.light)!=light)continue;
            for(auto line:{e.before,e.after})if(line){
                auto index=light?lines-line:line-1;
                auto src=reinterpret_cast<const unsigned*>(static_cast<const BYTE*>(m.pData)+index*m.RowPitch);
                unsigned w=(std::min)(stripWidth,e.extent&65535u);
                for(unsigned x=0;x<points;++x)shot->pixels[line-1][x]=src[(2*x+1)*w/(2*points)];
            }
        }
        c->Unmap(surface,0);return true;
    }
    void poll(Context* c,unsigned frame){
        if(!shot)return;
        auto h=shot->header.word;
        if(owner!=c||!c||frame-submitted>120){close(3);return;}
        if(h[15]&&!h[27]){
            if(!read(c,false))return;
            h[27]=1;
        }
        if(h[26]&&!read(c,true))return;
        close(1);
    }
    void init(Context* c){
        if(staging){
            ComPtr<ID3D11Device> a,b;staging->GetDevice(&a);c->GetDevice(&b);
            if(a.Get()!=b.Get()){staging.Reset();lighting.Reset();}
        }
        if(!staging){
            ComPtr<ID3D11Device> dev;c->GetDevice(&dev);
            D3D11_TEXTURE2D_DESC d{};
            d.Width=stripWidth;d.Height=lines;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            const auto hr=dev->CreateTexture2D(&d,nullptr,&staging);
            if(FAILED(hr))shot->header.word[18]=hr;
            d.Height=64;d.Format=DXGI_FORMAT_R10G10B10A2_UNORM;
            if(staging)dev->CreateTexture2D(&d,nullptr,&lighting);
        }
    }
};
inline thread_local bool internal{};
struct Recorder {
    Pending slots[2],*active{};
    Plan plan;
    Mapping timeline;
    Timeline* log{};
    unsigned lastFlags=~0u,lastPages{},lastBoards{},hooks{},firstMenu{};
    ULONGLONG check{};
    bool configured{};
    // Reuse the immediately preceding sample only if nothing intervened and
    // resource, slice and viewport all match. Otherwise take a fresh baseline.
    unsigned output{},sub{},vp{},extent{},prior{},actor[2]{};
    Event* event(unsigned op){
        auto& s=*active->shot;
        auto h=s.header.word;
        if(h[13]>=rows){++h[14];return nullptr;}
        auto& e=s.events[h[13]++];
        e.op=op;e.kind=DevicePass::category;e.scene=scene;e.pass=pass;
        e.primitive=primitive;e.movie=movie;e.transform=transform;
        return &e;
    }
    unsigned strip(Context* c,ID3D11Resource* target,const Event& e){
        auto h=active->shot->header.word;
        auto surface=e.light?active->lighting.Get():active->staging.Get();
        if(!surface||h[15]+h[26]>=lines||(e.light&&h[26]>=64)){++h[16];return 0;}
        const auto w=(std::min)(stripWidth,e.extent&65535u);
        const auto x=(e.vp&65535u)+((e.extent&65535u)-w)/2;
        const auto y=(e.vp>>16)+(e.extent>>16)*3/5;
        D3D11_BOX box{x,y,0,x+w,y+1,1};
        internal=true;
        c->CopySubresourceRegion(surface,0,0,e.light?h[26]:h[15],0,target,e.sub,&box);
        internal=false;
        return e.light?lines-h[26]++:++h[15];
    }
    template<class Invoke> void draw(Context* c,unsigned op,unsigned count,unsigned instances,Invoke run){
        auto e=event(op);
        if(!e){hint={};run();return;}
        e->count=count;e->instances=instances;
        e->eye=hint.eye;e->flags=hint.flags;e->decision=hint.decision;
        e->shader=unsigned(hint.shader);e->high=unsigned(hint.shader>>32);
        if(!e->kind&&DeviceLighting::identify(hint.shader))e->kind=DevicePass::Light;
        hint={};
        ID3D11RenderTargetView* rt[8]{};
        ComPtr<ID3D11DepthStencilView> depth;
        c->OMGetRenderTargets(8,rt,&depth);
        ComPtr<ID3D11RenderTargetView> first;first.Attach(rt[0]);
        for(unsigned i=1;i<8;++i)if(rt[i]){e->color[i]=resource(rt[i]);rt[i]->Release();}
        ComPtr<ID3D11Resource> target;
        D3D11_RENDER_TARGET_VIEW_DESC view{};
        if(first){first->GetResource(&target);first->GetDesc(&view);}
        e->color[0]=token(target.Get());e->depth=resource(depth.Get());
        D3D11_DEPTH_STENCIL_VIEW_DESC ds{};
        if(depth)depth->GetDesc(&ds);
        e->format=pair16(view.Format,ds.Format);
        ComPtr<ID3D11DepthStencilState> state;UINT ref{};
        c->OMGetDepthStencilState(&state,&ref);
        D3D11_DEPTH_STENCIL_DESC z=CD3D11_DEPTH_STENCIL_DESC(D3D11_DEFAULT);
        if(state)state->GetDesc(&z);
        e->test=unsigned(z.DepthEnable)|(z.DepthWriteMask<<1)|(z.DepthFunc<<4)|
            (z.StencilEnable<<8)|(ds.Flags<<10)|(depth?((DevicePass::slice(ds)&65535u)<<16):0);
        e->stencil=(ref&255u)|(z.StencilReadMask<<8)|(unsigned(z.StencilWriteMask)<<16);
        e->front=DevicePass::ops(z.FrontFace);e->back=DevicePass::ops(z.BackFace);
        ComPtr<ID3D11BlendState> blend;
        c->OMGetBlendState(&blend,nullptr,&e->coverage);
        D3D11_BLEND_DESC b=CD3D11_BLEND_DESC(D3D11_DEFAULT);
        if(blend)blend->GetDesc(&b);
        e->blend=factors(b.RenderTarget[0]);
        D3D11_VIEWPORT v{};UINT n=1;c->RSGetViewports(&n,&v);
        e->minDepth=bits(v.MinDepth);e->maxDepth=bits(v.MaxDepth);
        e->projection=DevicePass::layer.type|(DevicePass::layer.eye<<8);
        e->vp=pair16(int(v.TopLeftX),int(v.TopLeftY));e->extent=pair16(unsigned(v.Width),unsigned(v.Height));
        ComPtr<ID3D11RasterizerState> rs;c->RSGetState(&rs);
        if(rs){
            D3D11_RASTERIZER_DESC d{};rs->GetDesc(&d);
            if(d.ScissorEnable){
                D3D11_RECT r{};n=1;c->RSGetScissorRects(&n,&r);
                e->flags|=0x80000000u;e->clip=pair16(r.left,r.top);e->clipEnd=pair16(r.right,r.bottom);
            }
        }
        ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11VertexShader> vs;
        c->PSGetShader(&ps,nullptr,nullptr);c->VSGetShader(&vs,nullptr,nullptr);
        e->ps=token(ps.Get());e->vs=token(vs.Get());
        ID3D11ShaderResourceView* inputs[8]{};c->PSGetShaderResources(0,8,inputs);
        for(unsigned i=0;i<8;++i)if(inputs[i]){e->input[i]=resource(inputs[i]);inputs[i]->Release();}
        D3D11_TEXTURE2D_DESC d{};
        if(target){
            ComPtr<ID3D11Texture2D> tex;
            if(SUCCEEDED(target.As(&tex))){
                tex->GetDesc(&d);e->size=pair16(d.Width,d.Height);
                auto part=DevicePass::slice(view);e->sub=D3D11CalcSubresource(part>>16,part&65535u,d.MipLevels);
            }
        }
        const bool player=e->kind==DevicePass::Hand||e->kind==DevicePass::Body;
        if(player&&e->eye&&e->eye<=2&&target&&(e->blend&15))actor[e->eye-1]=e->color[0];
        const bool relevant=player||e->movie||e->kind||
            (target&&(e->color[0]==actor[0]||e->color[0]==actor[1]));
        e->light=unsigned(e->kind==DevicePass::Light&&d.Format==DXGI_FORMAT_R10G10B10A2_UNORM);
        const bool read=relevant&&(e->movie||player||e->light||active->shot->header.word[15]<192)&&
            target&&d.SampleDesc.Count==1&&d.MipLevels==1&&e->sub<d.ArraySize&&
            (e->light||d.Format==DXGI_FORMAT_R8G8B8A8_UNORM||d.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS||
             d.Format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)&&
            v.TopLeftX>=0&&v.TopLeftY>=0&&v.Width>=1&&v.Height>=1&&
            v.TopLeftX+v.Width<=d.Width&&v.TopLeftY+v.Height<=d.Height;
        if(!read&&relevant)e->flags|=0x40000000u;
        if(read)e->before=prior&&output==e->color[0]&&sub==e->sub&&vp==e->vp&&extent==e->extent?
            prior:strip(c,target.Get(),*e);
        prior=0;
        run();
        if(read){
            e->after=prior=strip(c,target.Get(),*e);
            output=e->color[0];sub=e->sub;vp=e->vp;extent=e->extent;
        }
    }
};
inline Recorder recorder;

// ID3D11DeviceContext base methods. Install only on explicit opt-in. Do not
// replace another hook, modify the vtable, or record any other context.
inline std::mutex gate;
inline void hiddenBoard(unsigned eye){
    if(!live()||eye>1)return;
    std::unique_lock lock(gate,std::try_to_lock);
    if(lock&&recorder.active)++recorder.active->shot->header.word[28+eye];
}
inline std::atomic<unsigned> missed{};
inline void details(Event& e,ID3D11RenderTargetView* v,const FLOAT* color){
    e.color[0]=resource(v);if(color)memcpy(e.input,color,16);
}
inline void details(Event& e,ID3D11DepthStencilView* v,UINT mask,FLOAT depth,UINT8 stencil){
    e.depth=resource(v);e.test=mask;e.stencil=stencil;e.input[0]=bits(depth);
    if(v){
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};v->GetDesc(&d);
        e.format=unsigned(d.Format)<<16;e.sub=DevicePass::slice(d);e.flags=d.Flags;
    }
}
inline void details(Event& e,ID3D11Resource* dest,ID3D11Resource* src){
    e.color[0]=token(dest);e.input[0]=token(src);
}
inline void details(Event& e,ID3D11Resource* dest,UINT part,UINT x,UINT y,UINT z,
                    ID3D11Resource* src,UINT srcPart,const D3D11_BOX* box){
    details(e,dest,src);e.sub=part;e.input[1]=srcPart;e.vp=pair16(x,y);
    if(box){e.clip=pair16(box->left,box->top);e.clipEnd=pair16(box->right,box->bottom);}
}
inline void details(Event& e,ID3D11Resource* dest,UINT part,ID3D11Resource* src,UINT srcPart,DXGI_FORMAT fmt){
    details(e,dest,src);e.sub=part;e.input[1]=srcPart;e.format=fmt;
}
inline void details(Event& e,ID3D11Resource* dest,UINT part,const D3D11_BOX*,const void*,UINT,UINT){
    e.color[0]=token(dest);e.sub=part;
}
inline void details(Event& e,ID3D11ShaderResourceView* v){e.color[0]=resource(v);}
inline void details(Event& e,ID3D11UnorderedAccessView* v,const void*){e.color[0]=resource(v);}
inline void details(Event& e,UINT x,UINT y,UINT z){e.count=x;e.instances=y;e.input[0]=z;}
inline void details(Event& e,ID3D11Buffer* v,UINT offset){e.input[0]=token(v);e.count=offset;}
inline void details(Event& e,ID3D11CommandList* list,BOOL restore){e.input[0]=token(list);e.count=restore;}
// The recorder, reader and board share the one immediate-context clear
// hook. Apply the live rule before any capture gate, including lock misses.
inline UINT boardClear(Context* c,ID3D11DepthStencilView* v,UINT& mask,FLOAT depth,UINT8 stencil){
    const UINT requested=mask;
    const auto& scene=DeviceBoardDepth::scene;
    if(DeviceBoardDepth::pendingReaderMask.key.tag&&
       DeviceBoardDepth::renderer.preserveReader(ReaderSession::depthTag.load(),c,v,mask,depth,stencil))
        mask=D3D11_CLEAR_STENCIL;
    else if(scene.boardEye&&scene.keep&&scene.key.tag==DeviceScreen::session.pointer()&&
       DeviceScreen::session.boardPages(DeviceStatus::owners())&&
       DeviceBoardDepth::renderer.preserve(c,v,mask,depth,stencil))
        mask=D3D11_CLEAR_STENCIL;
    return requested;
}
template<unsigned index,class... Args> struct Tap {
    using Fn=void(STDMETHODCALLTYPE*)(Context*,Args...);
    static inline Fn next{};
    static inline void* indexedTarget{};
    static void STDMETHODCALLTYPE call(Context* ctx,Args... args){
        uintptr_t caller=0;
        if constexpr(index==12)caller=uintptr_t(_ReturnAddress());
        auto run=[&]{
            if constexpr(index==12){
                if(SlowFrame::Eyes::active&&ctx==SlowFrame::Eyes::context){
                    SlowFrame::Eyes::Scope timing(SlowFrame::Eyes::Indexed,nullptr,std::get<0>(std::tie(args...)));
                    next(ctx,args...);return;
                }
                SlowFrame::Detail::indexed(ctx,std::get<0>(std::tie(args...)),[&]{next(ctx,args...);},caller);
            }else next(ctx,args...);
        };
        if(internal||watching.load(std::memory_order_acquire)!=ctx){run();return;}
        std::unique_lock lock(gate,std::try_to_lock);
        if(!lock||!recorder.active||watching.load()!=ctx){++missed;run();return;}
        if constexpr(index<=40){
            UINT count=0,instances=0;
            if constexpr(index<=21){
                auto values=std::make_tuple(args...);count=std::get<0>(values);
                if constexpr(index>=20)instances=std::get<1>(values);else instances=1;
            }
            recorder.draw(ctx,index,count,instances,run);
        }else{
            recorder.prior=0;
            if(auto e=recorder.event(index))details(*e,args...);
            run();
        }
    }
    static bool add(void** table,bool immediate=false){
        auto target=table[index];
        // Reuse the same DrawIndexed trampoline whichever log is armed first.
        // A different runtime entry point must not overwrite a live original.
        if constexpr(index==12)if(indexedTarget)return indexedTarget==target;
        if(MH_CreateHook(target,reinterpret_cast<void*>(&call),reinterpret_cast<void**>(&next))!=MH_OK)return false;
        const auto status=immediate?MH_EnableHook(target):MH_QueueEnableHook(target);
        if(status==MH_OK){
            if constexpr(index==12)indexedTarget=target;
            return true;
        }
        MH_RemoveHook(target);return false;
    }
};
// Only the existing immediate-context DrawIndexed observer. Arming slowdown
// timing alone never starts interface capture or initializes its image resources.
inline bool observeIndexed(Context* c){
    if(!c)return false;
    using Hook=Tap<12,UINT,UINT,INT>;
    auto table=*reinterpret_cast<void***>(c);
    static void* attempted{};
    if(Hook::indexedTarget)return Hook::indexedTarget==table[12];
    if(attempted==table[12])return false;
    attempted=table[12];
    const auto status=MH_Initialize();
    return (status==MH_OK||status==MH_ERROR_ALREADY_INITIALIZED)&&Hook::add(table,true);
}
// Some contexts switch clear entry points between an idle Present and
// rendering. Each needs its own original. Never overwrite a live trampoline.
using ClearFn=void(STDMETHODCALLTYPE*)(Context*,ID3D11DepthStencilView*,UINT,FLOAT,UINT8);
struct ClearMethod {void* target{};ClearFn next{};};
inline ClearMethod clearMethods[2]{};
inline thread_local bool clearing{};
template<unsigned slot>
inline void STDMETHODCALLTYPE clearCall(Context* c,ID3D11DepthStencilView* v,UINT mask,FLOAT depth,UINT8 stencil){
    auto run=[&]{clearMethods[slot].next(c,v,mask,depth,stencil);};
    if(clearing||internal){run();return;}
    if(ShopDraw::watching&&(mask&D3D11_CLEAR_DEPTH))ShopDraw::watching->clear(c,v);
    const auto requested=boardClear(c,v,mask,depth,stencil);
    if(watching.load(std::memory_order_acquire)==c){
        std::unique_lock lock(gate,std::try_to_lock);
        if(!lock||!recorder.active||watching.load()!=c)++missed;
        else{
            recorder.prior=0;
            if(auto e=recorder.event(53)){
                details(*e,v,mask,depth,stencil);
                e->count=requested;e->decision=unsigned(requested!=mask);
            }
        }
    }
    clearing=true;run();clearing=false;
}
inline bool installClear(Context* c){
    if(!c)return false;
    static std::mutex registration;
    std::lock_guard lock(registration);
    auto target=(*reinterpret_cast<void***>(c))[53];
    for(auto& method:clearMethods)if(method.target==target)return true;
    unsigned slot=clearMethods[0].target?1:0;
    auto& method=clearMethods[slot];
    if(method.target||!target)return false;
    auto status=MH_Initialize();
    if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return false;
    auto call=slot?&clearCall<1>:&clearCall<0>;
    if(MH_CreateHook(target,reinterpret_cast<void*>(call),
            reinterpret_cast<void**>(&method.next))!=MH_OK)return false;
    if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);return false;}
    method.target=target;
    return true;
}
inline unsigned install(Context* c){
    static unsigned result{};
    if(result)return result;
    auto table=*reinterpret_cast<void***>(c);
    const auto status=MH_Initialize();
    if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return result=0x40000000u;
    // Record partial availability in every header. Do not call a null trampoline.
    bool methods[]={
        Tap<12,UINT,UINT,INT>::add(table),Tap<13,UINT,UINT>::add(table),
        Tap<20,UINT,UINT,UINT,INT,UINT>::add(table),Tap<21,UINT,UINT,UINT,UINT>::add(table),
        Tap<38>::add(table),Tap<39,ID3D11Buffer*,UINT>::add(table),Tap<40,ID3D11Buffer*,UINT>::add(table),
        Tap<41,UINT,UINT,UINT>::add(table),Tap<42,ID3D11Buffer*,UINT>::add(table),
        Tap<46,ID3D11Resource*,UINT,UINT,UINT,UINT,ID3D11Resource*,UINT,const D3D11_BOX*>::add(table),
        Tap<47,ID3D11Resource*,ID3D11Resource*>::add(table),
        Tap<48,ID3D11Resource*,UINT,const D3D11_BOX*,const void*,UINT,UINT>::add(table),
        Tap<50,ID3D11RenderTargetView*,const FLOAT*>::add(table),
        Tap<51,ID3D11UnorderedAccessView*,const UINT*>::add(table),
        Tap<52,ID3D11UnorderedAccessView*,const FLOAT*>::add(table),
        installClear(c),
        Tap<54,ID3D11ShaderResourceView*>::add(table),
        Tap<57,ID3D11Resource*,UINT,ID3D11Resource*,UINT,DXGI_FORMAT>::add(table),
        Tap<58,ID3D11CommandList*,BOOL>::add(table)};
    for(unsigned i=0;i<sizeof methods/sizeof methods[0];++i)if(methods[i])result|=1u<<i;
    if(MH_ApplyQueued()!=MH_OK)result|=0x80000000u;
    return result;
}
inline unsigned present(Context* c,unsigned frame,unsigned flags,unsigned pages,unsigned modeMask,
                        unsigned tracking,unsigned tag,ULONGLONG now,bool on){
    auto& r=recorder;
    watching.store(nullptr);
    DeviceTrace::interfaceBindings=false;
    std::lock_guard lock(gate);
    enabled=on;
    const unsigned boards=boardCount.exchange(0);
    unsigned ticket=0;
    for(auto& slot:r.slots)if(slot.shot && &slot!=r.active)slot.poll(c,frame);
    if(r.active){
        auto& a=*r.active;auto h=a.shot->header.word;
        h[2]=frame;h[12]=GetTickCount();h[19]=missed.exchange(0);h[20]=flags;h[21]=pages;
        h[22]=modeMask;h[23]=tracking;h[24]=tag;h[25]=boards;
        if(on&&a.owner==c)ticket=h[3];
        a.submitted=frame;r.active=nullptr;
        if(!on||a.owner!=c)a.close(5);
        else if(!h[15]&&!h[26])a.close(2);
    }
    if(!on||!c){
        for(auto& slot:r.slots){if(slot.shot)slot.close(5);slot.staging.Reset();slot.lighting.Reset();}
        r.plan.previous=~0u;return 0;
    }
    if(!r.hooks){
        r.hooks=install(c);
        r.log=reinterpret_cast<Timeline*>(r.timeline.open(L"time",GetCurrentProcessId(),frame,0,sizeof(Timeline)));
        if(r.log)r.log->header.word[6]=r.hooks;
    }
    const auto reason=r.plan.next(now,flags,pages,boards);
    if(reason){
        for(auto& a:r.slots)if(!a.shot){
            const unsigned id=reason>=50?firstNews+reason-50:r.plan.used;
            auto h=a.file.open(L"draw",GetCurrentProcessId(),frame+1,id,sizeof(Shot));
            if(!h)break;
            a.shot=reinterpret_cast<Shot*>(h);a.owner=c;
            h->word[6]=reason;h->word[7]=flags;h->word[8]=pages;h->word[9]=r.hooks;
            h->word[10]=boards;h->word[11]=unsigned(now-r.plan.start);
            a.init(c);
            r.active=&a;r.prior=r.actor[0]=r.actor[1]=0;hint={};
            break;
        }
    }
    // A separate image of the very first Inventory pair catches one-frame
    // handoff errors before the next complete draw trace can start.
    if((flags&32)&&!(r.lastFlags&32)&&!ticket&&r.firstMenu<2)ticket=limit+(++r.firstMenu);
    if(r.log&&(r.lastFlags!=flags||r.lastPages!=pages||ticket||reason||
            (boards&&(!r.lastBoards||boards>r.lastBoards+12||boards+12<r.lastBoards)))){
        auto h=r.log->header.word;
        if(h[7]<2048)r.log->changes[h[7]++]={frame,DWORD(now),flags,pages,boards,modeMask,tracking,tag,ticket,reason};
        else ++h[8];
        if(reason&&!r.active)++h[9];
        r.lastBoards=boards;
    }
    r.lastFlags=flags;r.lastPages=pages;

    return armed|ticket;
}
struct Resume {
    ~Resume(){
        if(recorder.active){
            DeviceTrace::interfaceBindings=true;
            watching.store(recorder.active->owner,std::memory_order_release);
        }
    }
};
inline bool requested(){
    auto& r=recorder;
    const auto now=GetTickCount64();
    if(now>=r.check){
        wchar_t config[MAX_PATH]{};
        const auto size=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
        r.configured=size&&size<MAX_PATH&&GetPrivateProfileIntW(L"VR",L"InterfaceCapture",0,config)==1;
        r.check=now+1000;
    }
    return r.configured||enabled.load();
}
inline unsigned tick(Context* c,unsigned frame,unsigned flags,unsigned pages,unsigned modeMask,unsigned tracking,unsigned tag){
    DeviceTrace::frame=frame;
    return present(c,frame,flags,pages,modeMask,tracking,tag,GetTickCount64(),recorder.configured);
}
}
