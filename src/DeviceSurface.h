#pragma once
#include "CameraMath.h"
#include "DeviceScreen.h"
#include "ShopPanel.h"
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
    bool meshPose{},displayOnly{};
};
inline std::atomic<bool> keypadEnabled{};
inline std::atomic<bool> computerTouch{},shopTouch{};
inline constexpr unsigned alarmMovie=25226;
inline bool computer(unsigned id){return id==9580||id==9582||id==9583||id==22558;}
inline bool codeDisplay(unsigned id){return id==9622||id==9621;}
inline bool smallDisplay(unsigned id){return codeDisplay(id)||id==alarmMovie;}
inline unsigned textureSize(unsigned id){return smallDisplay(id)?512u:1024u;}
inline bool recent(uint64_t time,uint64_t now){return time&&now>=time&&now-time<120;}
inline bool same(const Source& a,const Source& b){
    return a.tag&&a.tag==b.tag&&a.wrapper==b.wrapper&&a.resource==b.resource&&a.kind==b.kind&&a.displayOnly==b.displayOnly;
}
inline Kind identify(unsigned id,unsigned flags,unsigned caller,unsigned w,unsigned h,unsigned pages){
    using DeviceScreen::Page;
    if(id==alarmMovie){
        // Visible native target, with or without an input registration.
        // Lockout and the backing panel during hacking can be display-only.
        return DeviceScreen::session.alarmEnabled&&(flags==30||flags==14)&&caller==0x701fda&&
            w==512&&h==512&&(pages==DeviceScreen::alarmMask||pages==(DeviceScreen::alarmMask|DeviceScreen::hackMask))
            ?Kind::Monitor:Kind::Other;
    }
    if(codeDisplay(id)){
        const auto owner=id==9622?Page::Keypad:Page::Terminal;
        return keypadEnabled&&flags==30&&caller==0x701fda&&w==512&&h==512&&
            pages==(1u<<unsigned(owner))?Kind::Monitor:Kind::Other;
    }
    if(w!=1024||h!=1024)return Kind::Other;
    if(id==9581&&flags==25&&caller==0x72d79c&&DeviceScreen::session.boardPages(pages))return Kind::Board;
    if(id==ShopPanel::movie&&DeviceScreen::session.shopVisit&&pages==DeviceScreen::shopMask&&
       (flags==30||flags==14)&&caller==0x701fda)return Kind::Monitor;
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
// Meshes 11460 and 9619 have the same square display. The face is in
// local XY. Fit the full UV span, including the inset around the artwork.
// Secondary panels and keypad fingertips use these axes. Native code textures
// and controller hits stay on the game's mesh.
// Alarm mesh 25224 is taller and farther forward. Its 512 x 625
// artwork occupies a 512 square texture. The game maps UVs to artwork.
inline bool rigid(const float* m){
    for(int i=0;i<16;i++)if(!std::isfinite(m[i]))return false;
    if(m[3]||m[7]||m[11]||m[15]!=1)return false;
    for(int i=0;i<3;++i)for(int j=0;j<=i;++j)
        if(std::abs(dot(m+i*4,m+j*4)-(i==j?1.f:0.f))>.005f)return false;
    return true;
}
// Use the current mesh transform for tilted monitors too. The fitted
// display is inclined relative to the monitor's own vertical axis.
inline bool computerAxes(const float* m,float* axes){
    if(!rigid(m))return false;
    for(int j=0;j<3;++j){
        axes[j]=m[12+j]-.589255f*m[j]+54.0371f*m[4+j]+132.34707f*m[8+j];
        axes[4+j]=133.21055f*m[j];
        axes[8+j]=38.61437f*m[4+j]+64.43830f*m[8+j];
    }
    axes[3]=1;axes[7]=133.21055f;axes[11]=75.12235f;
    return true;
}
inline bool smallAxes(const float* m,float* axes,unsigned resource=9622){
    if(!rigid(m))return false;
    const bool alarm=resource==alarmMovie;
    const float center=alarm?68.34652f:48.34536f,front=alarm?22.03553f:8.68074f;
    const float halfWidth=alarm?44.31875f:39.73045f,halfHeight=alarm?60.39605f:40.3225f;
    for(int j=0;j<3;++j){
        axes[j]=m[12+j]+center*m[4+j]+front*m[8+j];
        axes[4+j]=halfWidth*m[j];
        axes[8+j]=halfHeight*m[4+j];
    }
    axes[3]=1;axes[7]=halfWidth;axes[11]=halfHeight;
    return true;
}
// The game can draw before its first ray query. Use the authored XYZ
// orientation until we see the actual transform passed to the mesh.
inline void smallInstance(const float* pos,const float* a,float* axes,unsigned resource=9622){
    const float x=std::sin(a[0]),y=std::sin(a[1]),z=std::sin(a[2]);
    const float X=std::cos(a[0]),Y=std::cos(a[1]),Z=std::cos(a[2]);
    const float m[]={Y*Z,X*z+x*y*Z,x*z-X*y*Z,0,
                     -Y*z,X*Z-x*y*z,x*Z+X*y*z,0,
                     y,-x*Y,X*Y,0,pos[0],pos[1],pos[2],1};
    smallAxes(m,axes,resource);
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
inline constexpr float codeShift=18000.f,codeUnits=codeShift*20;
inline bool codeRow(float y){return std::abs(y-codeUnits)<30000.f;}
// The keypad code box is about 395 x 148 on a separate 1280 x 720
// stage. Preserve its aspect, level with the keypad, clear of all keys.
inline Matrix codePlacement(bool keypad){
    Matrix m{};
    m.m[0]=1280.f/512.f;m.m[5]=720.f/512.f;
    m.m[10]=m.m[15]=1;
    // The authored keypad box spans x=767..1164, y=437..585.
    // Terminal codes use the same clip at (350,100) instead of (1135,440).
    m.m[12]=1.12f-((keypad?767.f:-18.f)-640.f)/256.f;
    m.m[13]=((keypad?511.f:171.f)-360.f)/256.f;
    return m;
}
inline Matrix beside(const Matrix& clip,bool keypad){
    return CameraMath::Multiply(codePlacement(keypad),clip);
}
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

struct Sample {
    Source source{};
    Contact hit{}; // Wall coordinates, or the HUD button centre for Hack.
    uint64_t tick{};
    bool finger{},delivered{},hack{};
    Contact wallHit()const{
        // Hack uses the code card's mouse handler. Keep the wall movie
        // on its non-interactive display above the keys for the whole tap.
        return hack?Contact{.5f,source.resource==9621?.04f:.125f,hit.distance}:hit;
    }
};
inline std::atomic<bool> enabled{};
inline std::mutex guard;
inline Source page,alarmBackdrop;
inline float shopAxes[12]{};
inline uint64_t shopShown{};
inline unsigned shopHands{}; // physical tracked grips on the last protected pair
inline bool shopReady{};
// A single, short-lived request for the game's own shop update. Keep only
// the visit and numeric movie identity. No movie pointer crosses threads.
struct CategoryRequest {
    unsigned tag{},wrapper{},grip{};
    int direction{};
    uint64_t tick{};
};
inline CategoryRequest pendingCategory; // guard
inline std::atomic<unsigned> categoryTarget{};
inline bool categoryLive(const CategoryRequest& r,uint64_t now){
    return enabled&&shopTouch&&shopReady&&(shopHands&r.grip)&&recent(shopShown,now)&&recent(r.tick,now)&&
        r.tag&&r.tag==DeviceScreen::session.shopVisit&&r.tag==DeviceScreen::session.pointer()&&
        page.tag==r.tag&&page.resource==ShopPanel::movie&&page.wrapper==r.wrapper&&page.meshPose&&
        !page.displayOnly&&recent(page.tick,now);
}
inline void requestCategory(const Sample& s,int hand,int direction,uint64_t now){
    if(!s.finger||s.source.resource!=ShopPanel::movie||hand<0||hand>1||
       (direction!=1&&direction!=-1))return;
    std::lock_guard lock(guard);
    CategoryRequest r{s.source.tag,s.source.wrapper,hand?Transport::LeftTracked:Transport::RightTracked,direction,s.tick};
    if(!categoryLive(r,now))return;
    pendingCategory=r;categoryTarget=r.wrapper;
}
inline CategoryRequest takeCategory(unsigned wrapper,uint64_t now){
    std::lock_guard lock(guard);
    if(!wrapper||categoryTarget!=wrapper)return {};
    categoryTarget=0;
    return categoryLive(pendingCategory,now)?pendingCategory:CategoryRequest{};
}
inline void anchorShop(unsigned tag,const Matrix& head,float scale,unsigned inches=ShopSettings::defaultInches){
    std::lock_guard lock(guard);
    if(!enabled||!tag||tag!=DeviceScreen::session.shopVisit||shopAxes[3]||!rigid(head.m))return;
    if(ShopPanel::place(head,scale,shopAxes,inches)&&page.resource==ShopPanel::movie)
        memcpy(page.axes,shopAxes,sizeof shopAxes);
}
inline Aim aim;
inline Sample latest,driven;
// Authorize contact only after the protected pair has been released to
// the companion. The last success time is separate from permission so
// intermittent misses never renew the fallback timer.
// Return the exact decision made under the same lock as the tap gate.
inline const char* shopPresented(unsigned tag,const Source& s,unsigned hands,uint64_t now){
    std::lock_guard lock(guard);
    if(!enabled||!tag||tag!=DeviceScreen::session.shopVisit||tag!=DeviceScreen::session.pointer())return "handoff-visit-ended";
    const char* failure=!shopAxes[3]?"no-anchor":!same(s,page)?"handoff-source-changed":
        s.resource!=ShopPanel::movie?"handoff-not-shop":!recent(page.tick,now)?"stale-after-release":nullptr;
    shopReady=!failure;
    if(shopReady)shopShown=now;
    else{latest={};driven={};}
    shopHands=shopReady?hands:0;
    if(categoryTarget&&!(shopHands&pendingCategory.grip))categoryTarget=0;
    if(page.resource==ShopPanel::movie)page.meshPose=shopReady;
    return failure?failure:"shown";
}
inline void shopRecenter(){
    std::lock_guard lock(guard);
    auto& session=DeviceScreen::session;
    if(!session.shopVisit||!session.pointer())return;
    session.advance();session.shopVisit=DeviceScreen::tag(session.serial.load());
    categoryTarget=0;shopReady=false;shopHands=0;shopShown=0;shopAxes[3]=0;
    page={};latest={};driven={};aim={};
}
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
inline bool missingShop(uint64_t start,uint64_t now){
    std::lock_guard lock(guard);
    const auto last=shopShown?shopShown:start;
    return now>last&&now-last>1500;
}
inline bool touchSurface(const Source& s){
    if(!s.tag||!s.wrapper||s.displayOnly)return false;
    if(s.kind==Kind::Board)return s.resource==9581&&confirmedBoard==s.tag&&
        s.axes[3]==1&&s.axes[7]>0&&s.axes[11]>0;
    return s.kind==Kind::Monitor&&s.meshPose&&(smallDisplay(s.resource)||computer(s.resource)||
        (s.resource==ShopPanel::movie&&s.tag==DeviceScreen::session.shopVisit));
}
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
    categoryTarget=0;shopAxes[3]=0;shopShown=0;shopTouch=false;shopHands=0;shopReady=false;
    page={};alarmBackdrop={};aim={};latest={};driven={};enabled=on;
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
    // Keep the background texture native without replacing the board,
    // its pose or its pointer, regardless of submission order.
    if(s.resource==alarmMovie&&DeviceScreen::session.owners[unsigned(DeviceScreen::Page::Hacking)]){
        alarmBackdrop=s;return;
    }
    const bool continuing=same(s,page);
    if(!continuing){latest={};driven={};confirmedBoard=0;categoryTarget=0;shopReady=false;shopHands=0;}
    if(s.resource==ShopPanel::movie){
        page=s;
        memcpy(page.axes,shopAxes,sizeof shopAxes);
        page.meshPose=shopReady&&recent(shopShown,s.tick);
        return;
    }
    if(continuing&&page.meshPose&&recent(page.tick,s.tick)){page.tick=s.tick;return;}
    page=s;
}
inline void meshPlacement(const Source& s,const float* matrix){
    if(!matrix)return;
    float fit[12]{};
    if(computer(s.resource)){
        if(!computerTouch||!computerAxes(matrix,fit))return;
    }else if(!smallDisplay(s.resource)||!smallAxes(matrix,fit,s.resource))return;
    std::lock_guard lock(guard);
    if(!enabled||!same(s,page)||s.tag!=DeviceScreen::session.pointer())return;
    memcpy(page.axes,fit,sizeof fit);
    page.meshPose=true;
}
inline Source current(unsigned tag,uint64_t now,bool texturePass=false,uint64_t* sampledTick=nullptr){
    if(!enabled||!tag||tag!=DeviceScreen::session.pointer())return {};
    std::lock_guard lock(guard);
    if(sampledTick)*sampledTick=page.tick;
    if(texturePass&&tag==alarmBackdrop.tag&&recent(alarmBackdrop.tick,now))return alarmBackdrop;
    return tag==page.tag&&recent(page.tick,now)?page:Source{};
}
inline void track(const Aim& a){
    std::lock_guard lock(guard);
    aim=a;
    if(!a.tag){latest={};if(!driven.finger)driven={};}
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
    if(s.displayOnly||!same(s,page)||!enabled||s.tag!=DeviceScreen::session.pointer())return {};
    const bool tracked=a.tag==s.tag&&aim.tag==s.tag&&recent(a.tick,now);
    latest=tracked?Sample{s,hit,a.tick}:Sample{};
    // Keep sampling the ray during touch, including misses. A left finger
    // never needs the right controller to be aimed at the device.
    if(driven.finger){
        if(!touchSurface(page)||!same(driven.source,s)||!recent(driven.tick,now))return {};
        driven.delivered=true;
        return driven.wallHit();
    }
    if(!tracked||!hit.valid()){driven={};return {};}
    return same(driven.source,s)&&recent(driven.tick,now)?driven.hit:Contact{};
}
inline unsigned request(unsigned tag,uint64_t now,Sample& sample){
    if(!tag||!enabled)return 0;
    std::lock_guard lock(guard);
    if(tag!=DeviceScreen::session.pointer())return 0;
    // During the gap between alarm and board, never fall back to a click
    // on the distant inventory plane. Wait for the new native hit.
    if(DeviceScreen::session.shopVisit&&(!shopReady||!recent(shopShown,now)||page.resource!=ShopPanel::movie))return DeviceScreen::Surface;
    if(tag!=page.tag)return DeviceScreen::session.alarmVisit?DeviceScreen::Surface:0u;
    if(page.displayOnly)return DeviceScreen::Surface;
    // A miss stays on the native route, never arming the inventory plane.
    if(!same(latest.source,page)||!recent(latest.tick,now)||!recent(page.tick,now))return DeviceScreen::Surface;
    sample=latest;
    return DeviceScreen::Surface|(page.kind==Kind::Board?DeviceScreen::Board:0u)|
        (sample.hit.valid()?DeviceScreen::Hit:DeviceScreen::Miss);
}
inline void engage(const Sample& s,bool active){
    std::lock_guard lock(guard);
    driven=active&&s.hit.valid()&&same(page,s.source)&&
        (s.finger?touchSurface(page):same(page,latest.source))?s:Sample{};
}
}
