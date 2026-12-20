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
inline bool identity(const Matrix& m){
    for(int i=0;i<16;++i)if(m.m[i]!=(i%5==0?1.f:0.f))return false;
    return true;
}
inline Kind classify(const Source& src,unsigned tag,uint64_t now,const float* rows,
                     const Matrix& p,const Matrix& view,const Matrix& world){
    if(!tag||tag!=src.tag||!recent(src.tick,now)||!rows)return Kind::Other;
    // Inverting a flat view produces negative zeros in its translation.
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
// The computer, security hub and white room monitors share mesh 9578's
// screen geometry. Fit its texture coordinates, including the inset at the
// bezel, to centre / half-right / half-up in the board movie's convention.
// Only yaw is established for these instances. Never change the native
// texture or the game's collision query if the overlay fit is unavailable.
inline void monitorAxes(const float* pos,const float* angles,float* axes){
    for(int i=0;i<3;++i)if(!std::isfinite(pos[i])||!std::isfinite(angles[i]))return;
    if(std::abs(angles[0])>.0001f||std::abs(angles[1])>.0001f)return;
    const float c=std::cos(angles[2]),s=std::sin(angles[2]);
    const float fit[]={
        pos[0]-.589255f*c-54.0371f*s,pos[1]-.589255f*s+54.0371f*c,pos[2]+132.34707f,1,
        133.21055f*c,133.21055f*s,0,133.21055f,
        -38.61437f*s,38.61437f*c,64.43830f,75.12235f};
    memcpy(axes,fit,sizeof fit);
}
// Secondary Scaleform movies use the same 1280 x 720 stage (20 units per
// pixel) with different projections. Preserve each movie's own subrectangle
// inside the image. Exclude native textures, world geometry and other views.
inline bool stage(const Matrix& p,const Matrix& view,const Matrix& world){
    if(p.m[11]!=-1||p.m[15]!=0||!identity(world))return false;
    constexpr float expected[]={1,0,0,0,0,-1,0,0,0,0,-1,0,-12800,7200};
    for(int i=0;i<14;++i)if(view.m[i]!=expected[i])return false;
    return view.m[14]<0&&view.m[15]==1;
}
inline bool overlay(const Source& page,const Matrix& world,const Transport::Tracking& t,
                    unsigned eye,float scale,Matrix& clip){
    const auto a=page.axes;
    if(!page.tag||page.kind==Kind::Other||!t.valid||!(scale>0)||
       !(a[3]==1&&a[7]>0&&a[11]>0))return false;
    // Subtract the camera position before rotating to avoid cancellation
    // in large maps. The camera is right/down/forward, EyeProjection uses up.
    const float delta[]={a[0]-world.m[12],a[1]-world.m[13],a[2]-world.m[14]};
    Matrix plane{};
    for(int j=0;j<3;++j){
        const auto axis=world.m+4*j;
        const float k=(j==1?-1.f:1.f)/scale;
        plane.m[j]=k*dot(a+4,axis);
        plane.m[4+j]=k*dot(a+8,axis);
        plane.m[12+j]=k*dot(delta,axis);
    }
    plane.m[15]=1;
    auto projected=CameraMath::Multiply(plane,CameraMath::EyeProjection({},t,eye,1.f));
    for(float v:projected.m)if(!std::isfinite(v))return false;
    // Retain the existing near-depth stencil ordering, with real stereo W.
    for(int i=0;i<4;++i)projected.m[i*4+2]=0;
    clip=projected;
    return true;
}
// Only the tagged MainLogger clip takes this path. Its authored content
// ends at y=498 on the 720px stage. Leave a gap above the monitor.
inline constexpr float noticeShift=12000.f;
inline constexpr float noticeUnits=20.f*noticeShift;
inline bool noticeRow(float y){return std::abs(y-noticeUnits)<30000.f;}
inline Matrix above(const Matrix& clip){
    Matrix remap{};
    remap.m[0]=remap.m[5]=.8f;
    remap.m[10]=remap.m[15]=1;
    remap.m[13]=1.46f;
    return CameraMath::Multiply(remap,clip);
}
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
// The game can keep issuing the old board for the entire tabbed menu.
// Carry only geometry from a verified live board, never a pointer or hit.
struct Outgoing {
    unsigned tag{};
    float rows[8]{};
    uint64_t ended{};
    bool inMenu{};
};
inline Outgoing outgoing;
inline std::atomic<unsigned> confirmedBoard{},pendingBoard{};
inline void forgetBoard(){
    std::lock_guard lock(guard);
    pendingBoard=0;outgoing={};
}
inline void reset(bool on,bool retain=false,uint64_t now=0){
    std::lock_guard lock(guard);
    pendingBoard=0;outgoing={};
    const unsigned confirmed=confirmedBoard.exchange(0);
    if(!on&&retain&&enabled&&confirmed&&confirmed==page.tag&&page.resource==9581&&
       page.kind==Kind::Board&&page.wrapper&&recent(page.tick,now)&&
       page.tag==DeviceScreen::session.serial.load()&&!DeviceScreen::session.live){
        outgoing.tag=page.tag;outgoing.ended=now;
        memcpy(outgoing.rows,page.axes,sizeof outgoing.rows);
        pendingBoard=page.tag;
    }
    page={};aim={};latest={};driven={};enabled=on;
}
inline bool hideOutgoing(const float* rows,uint64_t now){
    if(!rows||!pendingBoard.load(std::memory_order_relaxed))return false;
    std::lock_guard lock(guard);
    const auto& session=DeviceScreen::session;
    if(!outgoing.tag||enabled||session.live||session.serial.load()!=outgoing.tag||
       !session.owners[unsigned(DeviceScreen::Page::Hacking)].load()||session.blocked()||
       now<outgoing.ended||(!outgoing.inMenu&&now-outgoing.ended>2000)||
       memcmp(rows,outgoing.rows,sizeof outgoing.rows))return false;
    outgoing.inMenu=true;
    return true;
}
inline void observe(const Source& s){
    std::lock_guard lock(guard);
    if(!enabled||!s.tag||s.tag!=DeviceScreen::session.pointer())return;
    if(!same(s,page)){latest={};driven={};confirmedBoard=0;}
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
    if(a.tag!=s.tag||aim.tag!=s.tag||!recent(a.tick,now)){
        latest={};driven={};return {};
    }
    latest={s,hit,a.tick};
    if(!hit.valid()){driven={};return {};}
    return same(driven.source,s)&&recent(driven.tick,now)?driven.hit:Contact{};
}
inline unsigned request(unsigned tag,uint64_t now,Sample& sample){
    if(!tag||!enabled)return 0;
    std::lock_guard lock(guard);
    if(tag!=page.tag||tag!=DeviceScreen::session.pointer())return 0;
    // A miss stays on the native route, never arming the inventory plane.
    if(!same(latest.source,page)||!recent(latest.tick,now)||!recent(page.tick,now))return DeviceScreen::Surface;
    sample=latest;
    return DeviceScreen::Surface|(page.kind==Kind::Board?DeviceScreen::Board:0u)|
        (sample.hit.valid()?DeviceScreen::Hit:DeviceScreen::Miss);
}
inline void engage(const Sample& s,bool active){
    std::lock_guard lock(guard);
    driven=active&&s.hit.valid()&&same(page,s.source)&&same(page,latest.source)?s:Sample{};
}
}
