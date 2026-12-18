#pragma once
#include "CameraMath.h"
#include "WheelSettings.h"
#include <atomic>
#include <mutex>

// QuickSelector only. One fixed basis in OpenXR LOCAL space for the
// opening grip, the ring, its control legend and the virtual left stick.
namespace HandWheel {
using CameraMath::Matrix;
using Transport::Vector;
using Transport::Tracking;
inline Vector Add(Vector a,Vector b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vector Sub(Vector a,Vector b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vector Scale(Vector a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float Dot(Vector a,Vector b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vector Cross(Vector a,Vector b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline bool Fresh(const Tracking& t,bool left,uint64_t now){
    const unsigned tracked=Transport::HeadTracked|(left?Transport::LeftTracked:Transport::RightTracked);
    return t.valid && (t.reserved&tracked)==tracked && (left?t.leftGrip:t.rightGrip).valid &&
        t.tick && t.tick<=now && now-t.tick<250;
}
struct Anchor {
    Vector origin{},center{},right{},up{};
    float diameter{};
    bool left{};
};
inline Matrix Eye(const Tracking& t,unsigned eye){
    Matrix depth;depth.m[10]=1;depth.m[14]=-.01f;
    return CameraMath::EyeProjection(depth,t,eye,1.f);
}
inline bool Project(const Matrix& m,Vector v,float& x,float& y){
    auto component=[&](int j){return v.x*m.m[j]+v.y*m.m[4+j]+v.z*m.m[8+j]+m.m[12+j];};
    float w=component(3);
    if(!(w>1e-6f))return false;
    x=component(0)/w;y=component(1)/w;
    return std::isfinite(x)&&std::isfinite(y);
}
inline constexpr float diameter=WheelSettings::meters(WheelSettings::defaultInches);
inline constexpr float fullThrow=.10f;
inline const char* Place(const Tracking& t,bool left,uint64_t now,Anchor& out){
    // A grip can still have a valid inferred position at the player's side.
    // Require active tracking again before supplying stick input.
    const auto& grip=left?t.leftGrip:t.rightGrip;
    if(!t.valid||!grip.valid||!t.tick||t.tick>now||now-t.tick>=250)return "tracking";
    const auto d=Sub(grip.pose.position,t.head.position);
    const float distance2=Dot(d,d);
    if(!(distance2>.01f&&distance2<2.25f))return "distance";
    const auto normal=Scale(d,1/std::sqrt(distance2));
    // At the hip, world up points almost along the viewing ray. Project
    // the opening head's right axis instead, so "up" points away from the
    // body when looking straight down. Never rotate with subsequent motion.
    auto right=Cross(normal,{0,1,0});
    if(std::abs(normal.y)>.75f){
        auto side=CameraMath::Rotate(t.head.orientation,{1,0,0});
        auto projected=Sub(side,Scale(normal,Dot(side,normal)));
        if(Dot(projected,projected)>.01f)right=projected;
    }
    if(!(Dot(right,right)>.001f))right={1,0,0};
    right=Scale(right,1/std::sqrt(Dot(right,right)));
    // Tip halfway back toward vertical about the wheel's own horizontal
    // axis. Keep that axis even at the hip so reducing pitch adds no roll.
    // This basis drives both the artwork and the virtual stick.
    auto up=Cross(right,normal);
    const float tip=.5f*std::atan2(-normal.y,up.y);
    up=Sub(Scale(up,std::cos(tip)),Scale(normal,std::sin(tip)));
    out={grip.pose.position,grip.pose.position,right,up,diameter,left};
    return "anchored";
}

// The parent can be scaled/translated. Use the border's resting diameter,
// leaving the game's opening animation and item layout inside this branch.
struct Stage {float x{},y{},width{},height{};};
enum class Part {Ring=1,Backdrop=2,Legend=3};
inline constexpr float parkPixels=6000.f,undoTwips=20.f*parkPixels;
struct Draw {
    Anchor anchor;Stage stage;unsigned generation{};float z{};
    Stage legend{};Part part=Part::Ring;
};
inline bool Clip(const Draw& d,const Tracking& view,unsigned eye,const Matrix& vp,Matrix& result){
    const auto& a=d.anchor;
    const bool legend=d.part==Part::Legend;
    const auto& s=legend?d.legend:d.stage;
    const float width=legend?a.diameter*1.2f:a.diameter;
    Vector pivot{20*s.x,20*s.y,d.z};
    float x,y,x1,y1,x2,y2;
    if(!Project(vp,pivot,x,y)||!Project(vp,Add(pivot,{20*s.width,0,0}),x1,y1)||
       !Project(vp,Add(pivot,{0,20*s.height,0}),x2,y2))return false;
    float w=x1-x,h=y-y2;
    if(!(w>.005f&&w<10.f&&h>.005f&&h<10.f&&std::abs(x)<10&&std::abs(y)<10))return false;
    const auto right=Scale(CameraMath::HeadDirection(view,a.right),width/w);
    const auto up=Scale(CameraMath::HeadDirection(view,a.up),width/h);
    const auto pivotXR=legend?Sub(a.center,Scale(a.up,.60f*a.diameter)):a.center;
    const auto center=CameraMath::HeadDirection(view,Sub(pivotXR,view.head.position));
    const auto p=Sub(center,Add(Scale(right,x),Scale(up,y)));
    Matrix m{{right.x,right.y,right.z,0,up.x,up.y,up.z,0,0,0,0,0,p.x,p.y,p.z,1}};
    result=CameraMath::Multiply(m,Eye(view,eye));
    for(int i=0;i<4;i++)result.m[4*i+2]=0;
    for(float v:result.m)if(!std::isfinite(v))return false;
    return true;
}

struct Layout {int weapons{},total{};};
struct Reach {
    unsigned sent{};
    bool stick{};
    float peak{};
    // Use the final XInput axes. The game owns the dead zone, angular
    // hysteresis, highlighted item, categories and release behaviour.
    void Poll(const Anchor& a,const Tracking& t,uint64_t now,bool allowed,bool clear,
              int16_t& lx,int16_t& ly){
        if(clear||int64_t(lx)*lx+int64_t(ly)*ly>=6553LL*6553)stick=true;
        if(stick||!allowed||!t.gamepad.valid||!Fresh(t,a.left,now))return;
        const auto d=Sub((a.left?t.leftGrip:t.rightGrip).pose.position,a.origin);
        const float x=Dot(d,a.right),y=Dot(d,a.up);
        const float radius=std::hypot(x,y);
        if(!std::isfinite(radius))return;
        const float scale=32767.f/(radius>fullThrow?radius:fullThrow);
        lx=int16_t(std::lround(x*scale));ly=int16_t(std::lround(y*scale));
        if(radius>peak)peak=radius;
        ++sent;
    }
};

// Shared by movie, render and XInput threads. Never call into the engine,
// the movie, or another subsystem under this lock.
struct Session {
    Draw draw{};
    Layout layout{};
    Reach reach{};
    unsigned placed[2]{},failed{};
    uint64_t started{},parked{},closed{};
    bool running{};
    unsigned labels[2]{},backgrounds{},views{};
    const char* initial="anchored";
    uint64_t opened{};
    float targetDiameter=diameter;
};
inline std::mutex guard;
inline Session session;
inline std::atomic<bool> active{},tagged{};
inline void Open(const Anchor& a,uint64_t now,const char* initial="anchored",float size=diameter){
    std::lock_guard lock(guard);
    unsigned next=session.draw.generation+1;
    session={};session.draw={a,{},next};session.started=now;
    // Keep zero as the missing-pose marker until the first usable grip.
    session.targetDiameter=size;
    if(a.diameter)session.draw.anchor.diameter=size;
    session.initial=initial;session.opened=now;
    session.running=true;tagged=false;active=true;
}
// Retry only a missed opening sample, never wait for the hand to rise.
inline void Observe(const Tracking& live,uint64_t now){
    std::lock_guard lock(guard);
    auto& s=session;
    if(!s.running)return;
    if(live.valid)++s.views;
    if(s.draw.anchor.diameter||now<s.opened||now-s.opened>250||live.tick<s.opened)return;
    Place(live,s.draw.anchor.left,now,s.draw.anchor);
    if(s.draw.anchor.diameter){s.draw.anchor.diameter=s.targetDiameter;s.started=now;}
}
inline Session Close(uint64_t now){
    std::lock_guard lock(guard);
    if(session.running){session.running=false;session.closed=now;}
    active=false;return session;
}
inline void Poll(const Tracking& t,uint64_t now,bool allowed,bool clear,int16_t& x,int16_t& y){
    std::lock_guard lock(guard);
    auto& s=session;
    if(s.running)s.reach.Poll(s.draw.anchor,t,now,
        allowed&&s.placed[0]&&s.placed[1]&&!s.failed&&t.tick>=s.started,clear,x,y);
}
inline void Expire(uint64_t now){
    std::lock_guard lock(guard);
    if(!session.running&&now>=session.closed&&now-session.closed>300)tagged=false;
}
inline bool Recognise(float y,float z,uint64_t now,Draw& d){
    if(!(y>-3*undoTwips-30000&&y<-undoTwips+60000))return false;
    const auto part=y<-2.5f*undoTwips?Part::Legend:y<-1.5f*undoTwips?Part::Backdrop:Part::Ring;
    std::lock_guard lock(guard);
    if(!tagged)return false;
    if(!session.running&&now>=session.closed&&now-session.closed>300){tagged=false;return false;}
    d=session.draw;d.z=z;d.part=part;
    if(part==Part::Backdrop)++session.backgrounds;
    return true;
}
inline void Placed(const Draw& d,unsigned eye,bool ok){
    std::lock_guard lock(guard);
    if(session.draw.generation!=d.generation||!session.running)return;
    if(!ok)++session.failed;
    else if(d.part==Part::Legend)++session.labels[eye];
    else ++session.placed[eye];
}
}
