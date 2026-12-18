#pragma once
#include "CameraMath.h"
#include <atomic>
#include <mutex>

// QuickSelector only. Keep the normal wheel until the hand is up. Once
// anchored in OpenXR LOCAL space, the ring stays fixed for this opening.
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
inline bool Fits(const Anchor& a,const Tracking& view){
    for(unsigned i=0;i<2;i++){
        auto eye=Eye(view,i);
        for(int k=0;k<24;k++){
            float angle=k*.26179939f;
            Vector rim=Add(a.center,Scale(Add(Scale(a.right,std::cos(angle)),Scale(a.up,std::sin(angle))),a.diameter*.5f));
            float x,y;
            if(!Project(eye,CameraMath::HeadDirection(view,Sub(rim,view.head.position)),x,y)||
               std::abs(x)>.97f||std::abs(y)>.97f)return false;
        }
    }
    return true;
}
// Height is relative to the eyes, so this also works seated. Check against
// the paused camera as well, including asymmetric eye fields of view.
inline const char* Place(const Tracking& live,const Tracking& view,bool left,uint64_t now,Anchor& out){
    if(!view.valid||!Fresh(live,left,now))return "tracking";
    const auto grip=(left?live.leftGrip:live.rightGrip).pose.position;
    const auto d=Sub(grip,view.head.position);
    if(d.y<-.36f)return "low";
    const auto local=CameraMath::HeadDirection(view,d);
    if(!(local.z>.24f&&Dot(d,d)<1.44f))return "distance";
    const auto normal=Scale(d,1/std::sqrt(Dot(d,d)));
    auto right=Cross(normal,{0,1,0});
    if(!(Dot(right,right)>.01f))return "vertical";
    right=Scale(right,1/std::sqrt(Dot(right,right)));
    Anchor a{grip,Add(grip,Scale(normal,.03f)),right,Cross(right,normal),0,left};
    for(float size:{.35f,.30f,.25f,.22f}){
        a.diameter=size;
        if(Fits(a,view)){out=a;return "raised";}
    }
    return "edge";
}

// The parent can be scaled/translated. Use the border's resting diameter,
// leaving the game's opening animation and item layout inside this branch.
struct Stage {float x{},y{},width{},height{};};
struct Draw {Anchor anchor;Stage stage;unsigned generation{};float z{};};
inline bool Clip(const Draw& d,const Tracking& view,unsigned eye,const Matrix& vp,Matrix& result){
    const auto& a=d.anchor;const auto& s=d.stage;
    Vector pivot{20*s.x,20*s.y,d.z};
    float x,y,x1,y1,x2,y2;
    if(!Project(vp,pivot,x,y)||!Project(vp,Add(pivot,{20*s.width,0,0}),x1,y1)||
       !Project(vp,Add(pivot,{0,20*s.height,0}),x2,y2))return false;
    float w=x1-x,h=y-y2;
    if(!(w>.005f&&w<10.f&&h>.005f&&h<10.f&&std::abs(x)<10&&std::abs(y)<10))return false;
    const auto right=Scale(CameraMath::HeadDirection(view,a.right),a.diameter/w);
    const auto up=Scale(CameraMath::HeadDirection(view,a.up),a.diameter/h);
    const auto center=CameraMath::HeadDirection(view,Sub(a.center,view.head.position));
    const auto p=Sub(center,Add(Scale(right,x),Scale(up,y)));
    Matrix m{{right.x,right.y,right.z,0,up.x,up.y,up.z,0,0,0,0,0,p.x,p.y,p.z,1}};
    result=CameraMath::Multiply(m,Eye(view,eye));
    for(int i=0;i<4;i++)result.m[4*i+2]=0;
    for(float v:result.m)if(!std::isfinite(v))return false;
    return true;
}

struct Layout {int weapons{},total{};};
struct Reach {
    int slot=-1,last=-1;
    uint64_t since{};
    unsigned sent{};
    bool stick{};
    // Game movie angles increase clockwise from the right. Only point at
    // the centre of a known weapon. A stray consumable can stick on release.
    void Poll(const Anchor& a,Layout items,const Tracking& t,uint64_t now,bool allowed,bool clear,
              int16_t& lx,int16_t& ly){
        if(clear||int64_t(lx)*lx+int64_t(ly)*ly>=6553LL*6553)stick=true;
        if(stick||!allowed||!t.gamepad.valid||!Fresh(t,a.left,now)||items.weapons<1||
           items.total<items.weapons||items.total>64){slot=-1;return;}
        const auto d=Sub((a.left?t.leftGrip:t.rightGrip).pose.position,a.origin);
        const float x=Dot(d,a.right),y=Dot(d,a.up);
        if(!(x*x+y*y>=.055f*.055f&&Dot(d,d)<.45f*.45f)){slot=-1;return;}
        constexpr float rad=.01745329252f;
        const float angle=std::atan2(-y,x)/rad,pitch=360.f/items.total;
        for(int i=0;i<items.weapons;i++){
            const float target=270.f+(i-(items.weapons-1)*.5f)*pitch;
            if(std::abs(std::remainder(angle-target,360.f))>=pitch*.5f-2.f)continue;
            if(slot!=i){slot=i;since=now;}
            if(now-since<30)return;
            lx=int16_t(std::lround(30000*std::cos(target*rad)));
            ly=int16_t(std::lround(-30000*std::sin(target*rad)));
            last=i;++sent;return;
        }
        slot=-1;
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
    // While the stock wheel is visible, wait for a short pause in the lift.
    // Use tracking timestamps so reusing a pose cannot satisfy this test.
    const char* initial="raised";
    const char* last="raised";
    uint64_t opened{},steadySince{},lastTick{};
    Vector steadyAt{};
    unsigned observations{},inView{};
    void Observe(const Tracking& live,const Tracking& view,uint64_t now){
        if(!running||draw.anchor.diameter||reach.stick)return;
        Anchor candidate{};
        last=Place(live,view,draw.anchor.left,now,candidate);
        ++observations;
        if(!candidate.diameter||!live.gamepad.valid||live.tick<opened){steadySince=0;return;}
        ++inView;
        const auto motion=Sub(candidate.origin,steadyAt);
        if(!steadySince||live.tick<lastTick||live.tick-lastTick>100||Dot(motion,motion)>.025f*.025f){
            steadySince=live.tick;steadyAt=candidate.origin;
        }
        lastTick=live.tick;
        if(live.tick-steadySince<90){last="lifting";return;}
        draw.anchor=candidate;
        started=now; // start the movie safety timeout at placement, not button-down
    }
};
inline std::mutex guard;
inline Session session;
inline std::atomic<bool> active{},tagged{};
inline void Open(const Anchor& a,uint64_t now,const char* initial="raised"){
    std::lock_guard lock(guard);
    unsigned next=session.draw.generation+1;
    session={};session.draw={a,{},next};session.started=now;
    session.initial=session.last=initial;session.opened=now;
    session.running=true;tagged=false;active=true;
}
inline void Observe(const Tracking& live,const Tracking& view,uint64_t now){
    std::lock_guard lock(guard);
    session.Observe(live,view,now);
}
inline Session Close(uint64_t now){
    std::lock_guard lock(guard);
    if(session.running){session.running=false;session.closed=now;}
    active=false;return session;
}
inline void Poll(const Tracking& t,uint64_t now,bool allowed,bool clear,int16_t& x,int16_t& y){
    std::lock_guard lock(guard);
    auto& s=session;
    if(s.running)s.reach.Poll(s.draw.anchor,s.layout,t,now,
        allowed&&s.placed[0]&&s.placed[1]&&!s.failed&&t.tick>=s.started,clear,x,y);
}
inline constexpr float parkPixels=6000.f,undoTwips=20.f*parkPixels;
inline void Expire(uint64_t now){
    std::lock_guard lock(guard);
    if(!session.running&&now>=session.closed&&now-session.closed>300)tagged=false;
}
inline bool Recognise(float y,float z,uint64_t now,Draw& d){
    if(!(y>-undoTwips-30000&&y<-undoTwips+60000))return false;
    std::lock_guard lock(guard);
    if(!tagged)return false;
    if(!session.running&&now>=session.closed&&now-session.closed>300){tagged=false;return false;}
    d=session.draw;d.z=z;return true;
}
inline void Placed(const Draw& d,unsigned eye,bool ok){
    std::lock_guard lock(guard);
    if(session.draw.generation!=d.generation||!session.running)return;
    if(ok)++session.placed[eye];else ++session.failed;
}
}
