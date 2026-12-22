#pragma once
#include "DeviceTrace.h"
#include "DeviceScreen.h"
#include "DeviceStatus.h"
#include "ShopLog.h"
#include "DeviceSurface.h"
#include "CameraMath.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <MinHook.h>
#include <intrin.h>

namespace DeviceTrace {
inline unsigned owners(){
    unsigned mask=0;
    for(unsigned i=0;i<unsigned(DeviceScreen::Page::Count);++i)
        if(DeviceScreen::session.owners[i].load())mask|=1u<<i;
    return mask;
}
inline bool enabled(const wchar_t* path){
    return path && *path && GetPrivateProfileIntW(L"VR",L"DeviceTrace",0,path)==1;
}
inline void camera(const float* native,const float* base,const float* previous,float scale,
                   unsigned mode,unsigned reasons,const void* player){
    auto id=active.load();
    if(!reserve(id,Camera))return;
    auto r=make(Camera);r.k[0]=mode;r.k[1]=reasons;r.k[2]=owners();r.k[3]=key(player);
    memcpy(r.v,native,64);memcpy(r.v+16,base,64);memcpy(r.v+32,previous,64);
    r.v[48]=scale;emit(id,r);
}
template<class View>
inline void scene(const View& s,const float* v,const void* ptr,unsigned pass){
    auto id=active.load();
    if(!id||!s.deviceTag||!reserve(id,Scene))return;
    auto r=make(Scene);r.k[0]=unsigned(s.tracking.id);r.k[1]=key(ptr);r.k[2]=pass;r.k[3]=s.deviceTag;
    r.k[4]=unsigned(s.tracking.tick);r.k[5]=s.tracking.valid;r.k[6]=s.tracking.reserved&14u;
    memcpy(r.v,s.originalWorld.m,64);memcpy(r.v+16,s.world.m,64);
    memcpy(r.v+32,s.tracking.eyes,sizeof(s.tracking.eyes));
    memcpy(r.v+54,&s.tracking.head,28);memcpy(r.v+61,&s.menuAnchor,28);
    memcpy(r.v+68,v+12,64);r.v[84]=v[6];r.v[85]=v[7];r.v[86]=v[8];r.v[87]=s.scale;
    if(!sensitive()&&s.tracking.rightController.valid){memcpy(r.v+88,&s.tracking.rightController.aim,28);r.k[7]=1;}
    emit(id,r);
}
inline void eyeView(unsigned eye,unsigned sample,unsigned serial,const unsigned char* scene,const unsigned char* state){
    const auto id=active.load();if(!serial||!reserve(id,View,eye))return;
    auto r=make(View);r.k[0]=eye;r.k[1]=sample;r.k[2]=serial;r.k[3]=key(scene);
    memcpy(r.v,scene+0x2b0,64);memcpy(r.v+16,state+0x480,64);memcpy(r.v+32,scene+0x40,64);
    emit(id,r);
}
inline void projection(unsigned eye,unsigned sample,unsigned serial,bool separated,const float* before,const float* after){
    const auto id=active.load();if(!serial||!reserve(id,Eye,eye))return;
    auto r=make(Eye);r.k[0]=eye;r.k[1]=sample;r.k[2]=serial;r.k[3]=separated;
    memcpy(r.v,before,64);memcpy(r.v+16,after,64);emit(id,r);
}
inline void pair(unsigned current,const Transport::RenderInfo& p,unsigned reasons){
    auto id=active.load();if(!id)return;
    static unsigned last{};
    unsigned status=p.mode|(p.eyeMask<<8);
    bool changed=last!=status;last=status;
    if(!reserve(id,Pair,0,changed?0:8))return;
    auto r=make(Pair);r.k[0]=current;r.k[1]=unsigned(p.tracking.id);r.k[2]=p.mode;
    r.k[3]=p.eyeMask;r.k[4]=p.coverState;r.k[5]=reasons;r.k[6]=applied.load();r.k[7]=hidden.load();
    r.k[8]=unsigned(p.tracking.tick);r.k[9]=owners();emit(id,r);
}
#if defined(_M_IX86)
// Shared by device placement and the optional recorder. Only inspect game
// objects during their own callbacks. Deferred draws use numeric copies.
inline uintptr_t image{};
inline bool read(const void* p,size_t offset,void* to,size_t n){
    uintptr_t a=uintptr_t(p);
    if(a<0x10000||a>UINTPTR_MAX-offset-n)return false;
    __try{memcpy(to,static_cast<const unsigned char*>(p)+offset,n);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
template<class T>inline T at(const void* p,size_t offset){
    T value{};return read(p,offset,&value,sizeof value)?value:T{};
}
inline void* link(const void* p,size_t offset){return at<void*>(p,offset);}
inline unsigned va(const void* p){return unsigned(uintptr_t(p)-image+0x400000);}
struct Origin {
    unsigned visit,serial,frame,wrapper,resource,flags,call;
};
inline thread_local Origin producer{};
// Also try to associate a movie with geometry during an automatic capture.
// Only reuse the numeric binding cache. This does not start DeviceTrace.
inline std::atomic<bool> interfaceBindings{};
inline Origin origin(unsigned id,void* movie,unsigned caller){
    auto desc=link(movie,8);
    unsigned flags=(at<unsigned char>(movie,0x1bd)?1u:0u)|(link(movie,0x2f8)?2u:0u)|
        (at<unsigned>(desc,0xa4)?4u:0u)|(at<unsigned char>(movie,0x39)?8u:0u)|
        (link(movie,0x10)?16u:0u);
    return {id,tag.load(),frame.load(),key(movie),at<unsigned>(desc,0x94),flags,caller};
}
inline void inspect(void* movie,Origin o){
    if(!reserve(o.visit,Movie,o.wrapper^o.flags))return;
    auto r=make(Movie);
    auto desc=link(movie,8),component=link(movie,0x2f8);
    r.k[0]=o.wrapper;r.k[1]=o.resource;r.k[2]=o.flags;r.k[3]=o.call;
    r.k[4]=key(link(movie,0x8c));r.k[5]=key(component);
    r.k[6]=at<unsigned>(desc,0xa8);r.k[7]=at<unsigned>(desc,0xac);
    r.k[8]=at<unsigned>(movie,0x1b0);r.k[9]=at<unsigned>(movie,0x1b4);
    r.k[10]=key(link(movie,0x4c));
    if(o.flags&1u)read(movie,0x1c0,r.v,48);
    read(movie,0x190,r.v+12,16);
    // Only read an instance when both the component and the back-reference match.
    if(component&&link(component,4)==movie&&va(link(component,0))==0xaaebe0){
        auto draw=link(component,8);
        if(draw && va(link(draw,0))==0xaafa64 && uintptr_t(draw)+0x7c==uintptr_t(component)){
            auto instance=link(draw,8);
            r.k[11]=at<unsigned>(instance,0xc);
            read(instance,0x20,r.v+16,12);read(instance,0x30,r.v+19,12);
        }
    }
    emit(o.visit,r);
}
using MovieFn=unsigned(__thiscall*)(void*,unsigned,unsigned);
using RowFn=unsigned(__thiscall*)(void*,unsigned,const void*);
using HitFn=unsigned(__thiscall*)(void*,float*,float*,float*);
inline MovieFn originalMovie{};
inline RowFn originalRow{};
inline HitFn originalBoard{},originalSurface{};
// Set by the game-thread HUD hook. The token exists only for this call
// to the live movie. No wrapper is retained by the renderer.
inline bool (*moveLogger)(void*,double&){};
inline void (*restoreLogger)(void*,double){};
struct Rotation {
    char path[224]{};double home{};
    char position[224]{};double y{};
};
inline void (*beforeCard)(void*,const Origin&,Rotation&){};
inline void (*restoreCard)(void*,const Rotation&){};
inline bool monitor(void* component,void* movie){
    if(!component||link(component,4)!=movie||va(link(component,0))!=0xaaebe0)return false;
    auto draw=link(component,8);
    return draw&&va(link(draw,0))==0xaafa64&&uintptr_t(draw)+0x7c==uintptr_t(component)&&
        va(link(link(draw,0),0x3c))==0x60ce10;
}
inline void observeMovie(void* movie,const Origin& o){
    using namespace DeviceSurface;
    const unsigned serial=DeviceScreen::session.pointer();
    auto desc=link(movie,8);
    auto kind=identify(o.resource,o.flags,o.call,at<unsigned>(desc,0xa8),at<unsigned>(desc,0xac),owners());
    if(o.resource==ShopPanel::movie&&ShopLog::live()){
        static thread_local ShopLog::Change change;
        if(change.take(serial,o.flags,unsigned(kind)))ShopLog::event(kind==DeviceSurface::Kind::Monitor?"movie-identified":"movie-rejected",
            serial,o.frame,o.flags,at<unsigned>(desc,0xa8)|(at<unsigned>(desc,0xac)<<16));
    }
    if(!serial||kind==DeviceSurface::Kind::Other)return;
    Source s{serial,o.wrapper,o.resource,kind,GetTickCount64()};
    if(kind==DeviceSurface::Kind::Monitor){
        s.displayOnly=s.resource==alarmMovie&&!(o.flags&16u);
        const auto component=link(movie,0x2f8);
        if(!monitor(component,movie)){
            if(s.resource==ShopPanel::movie&&ShopLog::live()){
                static thread_local ShopLog::Change missing;
                if(missing.take(serial,1,0))ShopLog::event("movie-not-monitor",serial,o.frame);
            }
            return;
        }
        if(s.resource==ShopPanel::movie){observe(s);return;}
        const auto instance=link(link(component,8),8);
        float pos[3],angles[3];
        if(read(instance,0x20,pos,sizeof pos)&&read(instance,0x30,angles,sizeof angles)){
            if(smallDisplay(s.resource))smallInstance(pos,angles,s.axes,s.resource);
            else monitorAxes(pos,angles,s.axes);
        }
    }else if(!read(movie,0x1c0,s.axes,sizeof s.axes)||!(s.axes[3]==1&&s.axes[7]>0&&s.axes[11]>0))return;
    observe(s);
}
inline bool monitorTarget(ID3D11DeviceContext* context,unsigned movieId,ID3D11Texture2D** shop=nullptr,
                          const char** reason=nullptr){
    if(reason)*reason="no-movie-context";
    if(!context)return false;
    const auto size=DeviceSurface::textureSize(movieId);
    D3D11_VIEWPORT vp{};UINT count=1;context->RSGetViewports(&count,&vp);
    if(reason)*reason="movie-viewport";
    if(count!=1||vp.TopLeftX||vp.TopLeftY||vp.Width!=size||vp.Height!=size)return false;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rt;
    context->OMGetRenderTargets(1,rt.GetAddressOf(),nullptr);
    if(reason)*reason="no-movie-target";
    if(!rt)return false;
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    rt->GetResource(resource.GetAddressOf());
    if(!resource||FAILED(resource.As(&texture)))return false;
    D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
    if(reason)*reason="movie-format-or-size";
    if(d.Width!=size||d.Height!=size||d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM)return false;
    if(reason)*reason="movie-samples-or-array";
    if(shop&&d.SampleDesc.Count==1&&d.ArraySize==1)*shop=texture.Detach();
    return true;
}
inline unsigned __fastcall movieHook(void* self,void*,unsigned a,unsigned b){
    const auto id=active.load();
    const auto caller=va(_ReturnAddress());
    const bool place=DeviceSurface::enabled&&(caller==0x701fda||caller==0x72d79c);
    const bool status=DeviceStatus::live()&&caller==0x701fda;
    const bool binding=interfaceBindings.load(std::memory_order_relaxed)||DeviceScreen::session.shopVisit;
    if(!id&&!place&&!status&&!binding)return originalMovie(self,a,b);
    const auto o=origin(id,self,caller);
    if(place)observeMovie(self,o);
    Rotation card{};
    if((place||status)&&beforeCard&&restoreCard)beforeCard(self,o,card);
    double home{};
    const bool moved=place&&moveLogger&&restoreLogger&&moveLogger(self,home);
    const auto saved=producer;
    if(id||binding)producer=o;
    const unsigned result=originalMovie(self,a,b);
    if(moved)restoreLogger(self,home);
    if(card.path[0])restoreCard(self,card);
    const auto current=producer;producer=saved;
    if(!id)return result;
    inspect(self,current);
    return result;
}
struct Binding {
    Origin o;
    unsigned storage,count,source;
    float values[12];
};
inline SRWLOCK bindingLock=SRWLOCK_INIT;
inline Binding bindings[4096]{};
inline void upload(void* builder,unsigned index,unsigned caller,unsigned id){
    if(index>2)return;
    const auto data=link(link(builder,0),0x20);if(!data)return;
    const auto owner=producer;
    // Invalidate on the first row, including unrelated reuse of the same memory.
    const auto address=key(data);const auto bucket=address%4096;
    Binding record{};record.storage=address;
    if((index||(owner.resource==ShopPanel::movie&&DeviceScreen::session.shopVisit))&&owner.wrapper&&owner.visit==id){
        record.o=owner;record.count=index+1;record.source=caller;
        if(!read(data,0,record.values,16*record.count))return;
    }
    if(!TryAcquireSRWLockExclusive(&bindingLock)){++drops;return;}
    bindings[bucket]=record;
    ReleaseSRWLockExclusive(&bindingLock);
    if(record.count&&owner.resource==ShopPanel::movie&&ShopLog::live()){
        static thread_local ShopLog::Change uploaded;
        const auto visit=DeviceScreen::session.shopVisit.load();
        if(uploaded.take(visit,1,0))ShopLog::event("movie-rows",visit,owner.frame,index+1);
    }
    if(!id||!record.count||!reserve(id,Upload,owner.wrapper^caller,10))return;
    auto r=make(Upload);r.k[0]=owner.wrapper;r.k[1]=owner.resource;r.k[2]=owner.flags;
    r.k[3]=address;r.k[4]=record.count;r.k[5]=caller;r.k[6]=owner.call;
    memcpy(r.v,record.values,sizeof(record.values));emit(id,r);
}
inline unsigned __fastcall rowHook(void* self,void*,unsigned index,const void* src){
    const auto result=originalRow(self,index,src);
    if(const auto id=active.load();id||interfaceBindings.load(std::memory_order_relaxed)||DeviceScreen::session.shopVisit)
        upload(self,index,va(_ReturnAddress()),id);
    return result;
}
inline Binding lookup(const void* data,unsigned id){
    Binding rec{};
    const unsigned address=key(data);
    if(!data||!TryAcquireSRWLockShared(&bindingLock))return {};
    rec=bindings[address%4096];
    ReleaseSRWLockShared(&bindingLock);
    if(rec.storage!=address||!rec.count||rec.o.visit!=id||frame.load()-rec.o.frame>4)return {};
    float values[12]{};
    if(!read(data,0,values,16*rec.count)||memcmp(values,rec.values,16*rec.count))return {};
    return rec;
}
inline void rayCamera(uintptr_t caller,const void* matrix){
    const unsigned site=unsigned(caller-image+0x400000),id=active.load();
    if((site!=0x72ebfb&&site!=0x701e2f)||!reserve(id,RayCamera,site,5))return;
    auto r=make(RayCamera);r.k[0]=site;r.k[1]=read(matrix,0,r.v,64);emit(id,r);
}
inline void hit(void* movie,unsigned kind,float* x,float* y,float* distance,unsigned caller){
    const auto id=active.load();
    if(!id||!reserve(id,Ray,key(movie)^kind,5))return;
    const auto o=origin(id,movie,caller);
    auto r=make(Ray);r.k[0]=o.wrapper;r.k[1]=o.resource;r.k[2]=kind;r.k[3]=caller;r.k[4]=o.flags;
    if(!sensitive()&&o.resource!=9580&&o.resource!=9622){
        r.k[5]=read(x,0,r.v,4)&&read(y,0,r.v+1,4)&&read(distance,0,r.v+2,4);
    }
    emit(id,r);
}
// 0x701f53 passes the instance matrix, two aligned float4 rows (origin,
// unit direction), then an output point followed by texture coordinates.
// Reuse those live arguments only in the game's own monitor query.
using MeshFn=unsigned(__thiscall*)(void*,const float*,const float*,float*);
inline MeshFn originalMesh{};
struct Query {
    void* drawable;
    DeviceSurface::Aim aim;
    DeviceSurface::Contact hit;
    DeviceSurface::Source display{};
};
inline thread_local Query* query{};
inline unsigned __fastcall meshHook(void* self,void*,const float* matrix,const float* ray,float* output){
    auto q=query;
    if(q&&q->drawable==self&&va(_ReturnAddress())==0x701f55){
        if(q->display.tag)DeviceSurface::meshPlacement(q->display,matrix);
        if(!q->aim.tag)return originalMesh(self,matrix,ray,output);
        alignas(16) float result[8]{};
        const auto& r=q->aim.ray;
        if(originalMesh(self,matrix,r.origin,result)&0xff){
            for(int i=0;i<3;i++)result[i]-=r.origin[i];
            q->hit={result[4],result[5],DeviceSurface::dot(result,r.direction)};
        }
    }
    return originalMesh(self,matrix,ray,output);
}
inline DeviceSurface::Source sourceFor(void* movie,DeviceSurface::Kind kind){
    if(!DeviceSurface::enabled||!movie)return {};
    const auto s=DeviceSurface::current(DeviceScreen::session.pointer(),GetTickCount64());
    if(s.kind!=kind||s.wrapper!=key(movie)||s.resource!=at<unsigned>(link(movie,8),0x94))return {};
    return s;
}
inline void useContact(DeviceSurface::Contact hit,float* x,float* y,float* distance){
    if(hit.valid()&&x&&y&&distance){*x=hit.x;*y=hit.y;*distance=hit.distance;}
}
inline unsigned __fastcall boardHook(void* self,void*,float* x,float* y,float* distance){
    const auto result=originalBoard(self,x,y,distance);
    if(va(_ReturnAddress())==0x730747){
        if(live())hit(self,1,x,y,distance,0x730747);
        const auto s=sourceFor(self,DeviceSurface::Kind::Board);
        if(s.tag){
            const auto a=DeviceSurface::pointing(s,GetTickCount64());
            const auto h=DeviceSurface::board(s.axes,a.ray);
            useContact(DeviceSurface::publish(s,a,h,GetTickCount64()),x,y,distance);
        }
    }
    return result;
}
inline unsigned __fastcall surfaceHook(void* self,void*,float* x,float* y,float* distance){
    if(va(_ReturnAddress())!=0x730767||(!DeviceSurface::enabled&&!live()))
        return originalSurface(self,x,y,distance);
    auto movie=link(self,4);
    const auto s=sourceFor(movie,DeviceSurface::Kind::Monitor);
    Query request{};
    auto previous=query;
    if(s.tag&&!s.displayOnly&&link(movie,0x2f8)==self&&monitor(self,movie)){
        request.aim=DeviceSurface::pointing(s,GetTickCount64());
        if(s.resource==ShopPanel::movie){
            const auto result=originalSurface(self,x,y,distance);
            if(s.meshPose){
                const auto h=DeviceSurface::board(s.axes,request.aim.ray);
                useContact(DeviceSurface::publish(s,request.aim,h,GetTickCount64()),x,y,distance);
            }
            return result;
        }
        if(DeviceSurface::smallDisplay(s.resource)||(DeviceSurface::computerTouch&&DeviceSurface::computer(s.resource)))request.display=s;
        if(request.aim.tag||request.display.tag)request.drawable=link(self,8);
    }
    query=request.drawable?&request:nullptr;
    const auto result=originalSurface(self,x,y,distance);
    query=previous;
    if(live())hit(movie,2,x,y,distance,0x730767);
    if(s.tag)useContact(DeviceSurface::publish(s,request.aim,request.hit,GetTickCount64()),x,y,distance);
    return result;
}
// Sample one representative primitive per owner, eye and path. Keep the
// actual matrices even if the draw has no matching producer or no HUD pass.
struct Probe;
inline thread_local Probe* currentProbe{};
struct Probe {
    Probe* prior;
    unsigned id;
    Row r;
    bool watching;
    Probe(void* state,bool adjusted,unsigned sample,unsigned serial,bool stream):id(0),watching(live()){
        if(!watching)return;
        prior=currentProbe;currentProbe=nullptr;
        if(!state)return;
        auto data=link(state,0x20);if(!data)return;
        const auto visit=active.load();
        const auto rec=lookup(data,visit);
        auto owner=rec.o;
        const unsigned source=rec.count?1u:(producer.visit==visit?2u:0u);
        if(source==2)owner=producer;
        unsigned eye=2;
        // Same engine state used by PrimitiveHook. Only sample the eye
        // selector from the current renderer. The actual target is read later.
        if(image){
            auto renderer=link((void*)(image+0x12ab940-0x400000),0);
            auto renderState=link(renderer,0x150);
            if(renderState)eye=at<unsigned char>(renderState,0x5ea)?0:1;
        }
        auto kind=adjusted?Draw:Pass;
        const auto path=owner.wrapper^hash(eye+source*8+rec.count*32+owner.flags*128+unsigned(stream)*4096);
        if(!reserve(visit,kind,path,8))return;
        id=visit;r=make(kind);
        r.k[0]=owner.wrapper;r.k[1]=owner.resource;r.k[2]=owner.flags;r.k[3]=key(data);
        r.k[4]=source;r.k[5]=rec.count;r.k[6]=owner.frame;r.k[7]=owner.serial;
        r.k[8]=sample;r.k[9]=serial;r.k[10]=eye;
        read(data,0,r.v+80,rec.count==3?48:32);
        read(link(state,0x1c),0,r.v+92,32);
        r.v[109]=float(stream);
        currentProbe=this;
    }
    void matrices(const float* source,const float* final,const float* transform,const unsigned char* state){
        memcpy(r.v,source,64);memcpy(r.v+16,final,64);memcpy(r.v+32,transform,64);
        memcpy(r.v+48,state+0x480,64);memcpy(r.v+64,state+0x500,64);
        r.k[10]=(state[0x5ea]?0u:1u)|4u;
    }
    void bound(const unsigned char* state,ID3D11DeviceContext* context){
        if(!id)return;
        const auto proj=link(state,0x540);
        if(!(r.k[10]&4u)){
            read(proj?proj:state+0x440,0,r.v,64);memcpy(r.v+16,r.v,64);
        }
        read(state,0x480,r.v+48,64);read(state,0x500,r.v+64,64);
        r.k[10]=(r.k[10]&4u)|(state[0x5ea]?0u:1u)|8u|(unsigned(state[0x5e9])<<8);
        if(context){
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rt;
            context->OMGetRenderTargets(1,rt.GetAddressOf(),nullptr);
            if(rt){
                Microsoft::WRL::ComPtr<ID3D11Resource> resource;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
                rt->GetResource(resource.GetAddressOf());r.k[11]=key(resource.Get());
                if(resource&&SUCCEEDED(resource.As(&texture))){
                    D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
                    r.v[100]=float(d.Width);r.v[101]=float(d.Height);r.v[102]=float(d.Format);
                }
            }
            D3D11_VIEWPORT vp{};UINT n=1;
            context->RSGetViewports(&n,&vp);
            if(n)memcpy(r.v+103,&vp,sizeof vp);
        }
        finish();
    }
    void finish(){
        if(id){emit(id,r);id=0;currentProbe=nullptr;}
    }
    ~Probe(){if(watching){finish();currentProbe=prior;}}
};
inline unsigned install(uintptr_t base){
    static unsigned status{};
    if(status)return status;
    image=base;
    struct Site {uintptr_t addr;void* detour;void** original;const char* bytes;size_t len;};
    Site sites[]{
        {0x730b60,(void*)&movieHook,(void**)&originalMovie,"\x53\x33\xdb\x56\x8b\xf1\x8b\x46\x48",9},
        {0x51c8b0,(void*)&rowHook,(void**)&originalRow,"\x53\x8b\xd9\x80\x7b\x12\x00\x56",8},
        {0x72eb30,(void*)&boardHook,(void**)&originalBoard,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x84\x00\x00\x00",12},
        {0x701d20,(void*)&surfaceHook,(void**)&originalSurface,"\x55\x8b\xec\x83\xe4\xf0\x81\xec\xc4\x00\x00\x00",12},
        {0x60ce10,(void*)&meshHook,(void**)&originalMesh,"\x83\xec\x08\x57\x8b\xf9\x8b\x47\x08",9}
    };
    auto target=[base](const Site& s){return reinterpret_cast<void*>(base+s.addr-0x400000);};
    for(auto& s:sites)if(memcmp(target(s),s.bytes,s.len))return status=2;
    unsigned created=0;
    for(auto& s:sites){
        if(MH_CreateHook(target(s),s.detour,s.original)!=MH_OK)break;
        ++created;
    }
    bool ok=created==sizeof(sites)/sizeof(*sites);
    if(ok)for(auto& s:sites)if(MH_QueueEnableHook(target(s))!=MH_OK)ok=false;
    if(ok)ok=MH_ApplyQueued()==MH_OK;
    if(!ok)for(unsigned i=0;i<created;i++){
        MH_DisableHook(target(sites[i]));MH_RemoveHook(target(sites[i]));
    }
    return status=ok?1u:3u;
}
#endif
}
