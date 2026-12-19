#pragma once
#include "CameraMath.h"
#include "DeviceScreen.h"
#include <atomic>
#include <mutex>

// A device page can have multiple other Scaleform movies. Match the producer
// and its draw independently. Never dereference a movie outside its callback.
namespace DeviceSurface {
using CameraMath::Matrix;
enum class Kind {Other,Monitor,Board};
struct Source {
    unsigned tag{},wrapper{},resource{};
    Kind kind{};
    uint64_t tick{};
    float axes[12]{};
};
inline bool recent(uint64_t time,uint64_t now){return time&&now>=time&&now-time<120;}
inline bool same(const Source& a,const Source& b){
    return a.tag&&a.tag==b.tag&&a.wrapper==b.wrapper&&a.resource==b.resource&&a.kind==b.kind;
}
inline Kind identify(unsigned id,unsigned flags,unsigned caller,unsigned w,unsigned h,unsigned pages){
    using DeviceScreen::Page;
    if(w!=1024||h!=1024)return Kind::Other;
    if(id==9581&&flags==25&&caller==0x72d79c&&pages==(1u<<unsigned(Page::Hacking)))return Kind::Board;
    if(flags!=30||caller!=0x701fda)return Kind::Other;
    // The desktop can draw before the login page opens.
    if((id==9583&&(!pages||pages==(1u<<unsigned(Page::Terminal))))||
       (id==9580&&pages==(1u<<unsigned(Page::Login)))||
       (id==9582&&pages==(1u<<unsigned(Page::Emails)))||
       (id==22558&&pages==(1u<<unsigned(Page::Security))))return Kind::Monitor;
    return Kind::Other;
}
inline Kind classify(const Source& src,unsigned tag,uint64_t now,const float* rows,
                     const Matrix& p,const Matrix& view,const Matrix& world){
    if(!tag||tag!=src.tag||!recent(src.tick,now)||!rows)return Kind::Other;
    // Inverting a flat view produces negative zeros in its translation.
    const auto identity=[](const Matrix& m){
        for(int i=0;i<16;++i)if(m.m[i]!=(i%5==0?1.f:0.f))return false;
        return true;
    };
    if(!identity(world))return Kind::Other;
    if(src.kind==Kind::Board&&p.m[11]==1&&p.m[15]==0&&
       !memcmp(rows,src.axes,32))return Kind::Board;
    constexpr float ortho[]={1,0,0,0,0,1,0,0,0,0,1.f/3980,0,0,0,20.f/3980,1};
    if(src.kind==Kind::Monitor&&identity(view)){
        for(int i=0;i<16;i++)if(!(std::abs(p.m[i]-ortho[i])<1e-7f))return Kind::Other;
        return Kind::Monitor;
    }
    return Kind::Other;
}
inline Matrix boardProjection(const Matrix& p,const Transport::Tracking& t,unsigned eye,float scale,bool separated){
    // UniformsHook usually supplies the eye offset in View. Apply it once.
    return separated?CameraMath::EyeFrustum(p,t,eye):CameraMath::EyeProjection(p,t,eye,scale);
}

struct alignas(16) Ray {float origin[4]{},direction[4]{};};
struct Aim {Ray ray{};unsigned tag{};uint64_t tick{};};
struct Contact {
    float x{},y{},distance{};
    bool valid()const{
        return x>=0&&x<1&&y>=0&&y<1&&distance>0&&std::isfinite(distance);
    }
};
inline float dot(const float* a,const float* b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Aim controller(unsigned tag,const Transport::Tracking& t,const Matrix& world,float scale){
    constexpr auto tracked=Transport::HeadTracked|Transport::RightTracked;
    if(!tag||!t.valid||!t.rightController.valid||(t.reserved&tracked)!=tracked||!(scale>0))return {};
    const auto& hand=t.rightController.aim;
    const auto h=t.head.position,a=hand.position;
    const auto inv=CameraMath::Inverse(t.head.orientation);
    const auto o=CameraMath::Rotate(inv,{a.x-h.x,a.y-h.y,a.z-h.z});
    const auto d=CameraMath::Rotate(inv,CameraMath::Rotate(hand.orientation,{0,0,-1}));
    Aim result{};auto& r=result.ray;
    for(int j=0;j<3;++j){
        // The camera basis is right, down, forward. OpenXR is right, up, back.
        auto m=world.m+j;
        r.origin[j]=m[12]+scale*(o.x*m[0]-o.y*m[4]-o.z*m[8]);
        r.direction[j]=d.x*m[0]-d.y*m[4]-d.z*m[8];
        if(!std::isfinite(r.origin[j]))return {};
    }
    const float len=std::sqrt(dot(r.direction,r.direction));
    if(!(len>.99f&&len<1.01f))return {};
    for(int j=0;j<3;++j)r.direction[j]/=len;
    r.origin[3]=1;result.tag=tag;result.tick=t.tick;
    return result;
}
inline Contact board(const float* axes,const Ray& r){
    const float *u=axes+4,*v=axes+8;
    const float n[]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
    const float uu=dot(u,u),vv=dot(v,v),denom=dot(n,r.direction);
    if(!(uu>0&&vv>0&&std::abs(dot(u,v))<.001f*std::sqrt(uu*vv)&&
         denom<-.0001f*std::sqrt(uu*vv)))return {};
    float p[3];for(int j=0;j<3;++j)p[j]=r.origin[j]-axes[j];
    float distance=-dot(n,p)/denom;
    for(int j=0;j<3;++j)p[j]+=distance*r.direction[j];
    Contact hit{.5f+.5f*dot(p,u)/uu,.5f-.5f*dot(p,v)/vv,distance};
    return hit.valid()?hit:Contact{};
}

struct Sample {Source source{};Contact hit{};uint64_t tick{};};
inline std::atomic<bool> enabled{};
inline std::mutex guard;
inline Source page;
inline Aim aim;
inline Sample latest,driven;
inline void reset(bool on){
    std::lock_guard lock(guard);
    page={};aim={};latest={};driven={};enabled=on;
}
inline void observe(const Source& s){
    std::lock_guard lock(guard);
    if(!enabled||!s.tag||s.tag!=DeviceScreen::session.pointer())return;
    if(!same(s,page)){latest={};driven={};}
    page=s;
}
inline Source current(unsigned tag,uint64_t now){
    if(!enabled||!tag||tag!=DeviceScreen::session.pointer())return {};
    std::lock_guard lock(guard);
    return tag==page.tag&&recent(page.tick,now)?page:Source{};
}
inline void track(const Aim& a){
    std::lock_guard lock(guard);
    aim=a;
    if(!a.tag){latest={};driven={};}
}
inline Aim pointing(const Source& s,uint64_t now){
    std::lock_guard lock(guard);
    return same(s,page)&&aim.tag==s.tag&&recent(aim.tick,now)?aim:Aim{};
}
// Native mouse dispatch is also where the game supplies the current mesh.
// Collect the next contact independently of whether the mouse owns input.
// Only substitute the position accepted by the foreground cursor pump.
inline Contact publish(const Source& s,const Aim& a,Contact hit,uint64_t now){
    std::lock_guard lock(guard);
    if(!same(s,page)||!enabled||s.tag!=DeviceScreen::session.pointer())return {};
    if(a.tag!=s.tag||aim.tag!=s.tag||!recent(a.tick,now)||!hit.valid()){
        latest={};driven={};return {};
    }
    latest={s,hit,a.tick};
    return same(driven.source,s)&&recent(driven.tick,now)?driven.hit:Contact{};
}
inline unsigned request(unsigned tag,uint64_t now,Sample& sample){
    if(!tag||!enabled)return 0;
    std::lock_guard lock(guard);
    if(tag!=page.tag||tag!=DeviceScreen::session.pointer())return 0;
    // A miss stays on the native route, never arming the inventory plane.
    if(!same(latest.source,page)||!recent(latest.tick,now)||!recent(page.tick,now))return DeviceScreen::Surface;
    sample=latest;
    return DeviceScreen::Surface|DeviceScreen::Hit;
}
inline void engage(const Sample& s,bool active){
    std::lock_guard lock(guard);
    driven=active&&same(page,s.source)&&same(page,latest.source)?s:Sample{};
}
}
