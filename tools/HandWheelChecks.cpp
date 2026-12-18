// Standalone offline checks. cl /std:c++20 /EHsc /DNOMINMAX /I src tools\HandWheelChecks.cpp
#include "HandWheelMovie.h"
#include "WheelFrameStats.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
using namespace HandWheel;

static Tracking sample(bool left){
    Tracking t{};t.valid=t.leftGrip.valid=t.rightGrip.valid=t.gamepad.valid=1;
    t.reserved=Transport::HeadTracked|Transport::LeftTracked|Transport::RightTracked;
    t.head.orientation.w=1;t.tick=100;
    for(int i:{0,1}){
        auto& e=t.eyes[i];e.pose.orientation.w=1;e.pose.position.x=i?.032f:-.032f;
        e.up=e.right=.785398f;e.down=e.left=-e.up;
    }
    (left?t.leftGrip:t.rightGrip).pose.position={left?-.12f:.12f,-.13f,-.46f};
    return t;
}
static void geometry(const Anchor& a,const Tracking& t){
    // Full-size and region projections with the game's Flash view and depth.
    Matrix view{{1,0,0,0,0,-1,0,0,0,0,-1,0,-12800,7200,-24588.57f,1}};
    for(float factor:{1.f,1.f/3})for(float z:{0.f,2303.386f})for(unsigned eye:{0,1}){
        Matrix projection{{1.91698f*factor,0,0,0,0,3.415079f*factor,0,0,1-factor,factor-1,-1,-1,0,0,-1,0}};
        const auto vp=CameraMath::Multiply(view,projection);
        Draw d{a,{630.028f,337.05f,610.8f,610.8f},1,z};
        Matrix plane{};
        assert(!Clip(d,t,eye,{},plane));
        assert(Clip(d,t,eye,vp,plane));
        for(int k=0;k<360;k+=5){
            float x=.5f*std::cos(k*.01745329f),y=.5f*std::sin(k*.01745329f);
            Vector point{20*(d.stage.x+x*d.stage.width),20*(d.stage.y-y*d.stage.height),z};
            float u,v,l,r;
            assert(Project(CameraMath::Multiply(vp,plane),point,u,v));
            auto expected=Add(a.center,Scale(Add(Scale(a.right,x),Scale(a.up,y)),a.diameter));
            assert(Project(Eye(t,eye),CameraMath::HeadDirection(t,Sub(expected,t.head.position)),l,r));
            assert(std::hypot(u-l,v-r)<.00001f);
        }
        d.part=Part::Legend;d.legend={890.f,623.f,1305.f,1305.f};
        assert(Clip(d,t,eye,vp,plane));
        for(float fraction:{-.5f,0.f,.5f}){
            const Vector source{20*(d.legend.x+fraction*d.legend.width),20*d.legend.y,z};
            auto expected=Add(Sub(a.center,Scale(a.up,.60f*a.diameter)),Scale(a.right,fraction*1.2f*a.diameter));
            float u,v,l,r;
            assert(Project(CameraMath::Multiply(vp,plane),source,u,v));
            assert(Project(Eye(t,eye),CameraMath::HeadDirection(t,Sub(expected,t.head.position)),l,r));
            assert(std::hypot(u-l,v-r)<.00001f);
        }
    }
}
static void directions(const Anchor& a,Tracking t){
    auto& grip=(a.left?t.leftGrip:t.rightGrip).pose.position;
    Reach reach;
    for(int i=0;i<1440;i++)for(float radius:{0.f,.012f,.05f,.1f,.16f,.3f})for(float depth:{-.10f,0.f,.10f}){
        const float angle=i*.00436332313f;
        const float x=std::cos(angle),y=std::sin(angle);
        grip=Add(a.origin,Add(Scale(Add(Scale(a.right,x),Scale(a.up,y)),radius),Scale(Cross(a.up,a.right),depth)));
        int16_t lx=0,ly=0;
        reach.Poll(a,t,100,true,false,lx,ly);
        float scale=32767.f*std::min(1.f,radius/.10f);
        assert(std::abs(lx-scale*x)<1&&std::abs(ly-scale*y)<1);
    }
    assert(reach.sent==25920);
}
using Properties=std::map<std::string,double>;
static bool readValue(void* wrapper,const char* path,double& value){
    auto& props=*static_cast<Properties*>(wrapper);
    auto pos=props.find(path);if(pos==props.end())return false;
    value=pos->second;return true;
}
static bool writeValue(void* wrapper,const char* path,double value){
    static_cast<Properties*>(wrapper)->at(path)=value;return true;
}
static void interaction(const Anchor& a,Tracking t){
    Movie m{};m.owner=&m;m.left=a.left;
    std::string root="_root.mainQuickInventory_mc.";
    Properties p{{root+"_x",-132.45},{root+"_y",-65.25},{root+"_xscale",120},{root+"_yscale",120},
        {root+"wheel_mc._x",635.4},{m.y.path,335.25},{root+"m_totalItemsCount_num",8},
        {root+"m_weaponItemsData_array.length",3},{m.image.path,-85},{m.info.path,-89},
        {m.border.path,100},{m.center.path,100}};
    p[root+"legend_mc._x"]=157;p[m.legendY.path]=544.95;
    p[root+"legend_mc._width"]=1087.7;p[root+"legend_mc._height"]=81.8;
    const auto saved=p;
    Open(a,100);
    assert(!m.SkipBlur(&m,true));
    m.clearBackground=true;
    assert(m.SkipBlur(&m,true)&&!m.SkipBlur(&p,true)&&!m.SkipBlur(&m,false));
    m.Update(&p,readValue,writeValue,110,true,true);
    m.Update(&p,readValue,writeValue,120,true,true);
    assert(active&&p[m.parentY.path]==-12065.25&&p[m.y.path]==5335.25&&p[m.center.path]==20);
    assert(p[m.info.path]==-89+(a.left?355:-355));
    Draw d{};
    assert(!Recognise(120000,0,120,d)&&!Recognise(0,0,120,d));
    const double parent=p[m.parentY.path];
    assert(Recognise(float(20*(parent+1.2*p[m.legendY.path])),0,120,d)&&d.part==Part::Legend);
    Placed(d,0,true);Placed(d,1,true);
    assert(Recognise(float(20*parent),0,120,d)&&d.part==Part::Backdrop);
    assert(Recognise(float(20*(parent+1.2*p[m.y.path])),0,120,d)&&d.part==Part::Ring);
    assert(std::abs(d.stage.x-630.028)<.01&&std::abs(d.stage.y-337.05)<.01);
    assert(std::abs(d.legend.width-1305.24)<.01&&std::abs(d.legend.y-624.39)<.01);
    auto& grip=(a.left?t.leftGrip:t.rightGrip).pose.position;
    grip=Add(a.origin,Scale(a.up,.10f));
    int16_t x=0,y=0;
    Placed(d,0,true);
    Poll(t,120,true,false,x,y);assert(!x&&!y); // legend does not count as a ring
    Placed(d,1,true);
    Poll(t,125,false,false,x,y);assert(!x&&!y);
    t.reserved=0;Poll(t,125,true,false,x,y);assert(!x&&!y);
    t.reserved=sample(a.left).reserved;
    t.tick=99;Poll(t,125,true,false,x,y);assert(!x&&!y);
    t.tick=100;Poll(t,351,true,false,x,y);assert(!x&&!y);
    Poll(t,130,true,false,x,y);assert(!x&&y==32767);
    assert(session.draw.anchor.origin.y==a.origin.y);
    x=y=0;grip=Add(a.origin,Scale(a.up,-.05f));
    Poll(t,140,true,false,x,y);assert(!x&&std::abs(y+16384)<=1);
    x=9000;y=-333;Poll(t,145,true,false,x,y);assert(x==9000&&y==-333);
    x=y=0;Poll(t,155,true,false,x,y);assert(!x&&!y);
    m.Finish(&p,readValue,writeValue,170);assert(!active&&p==saved);
    assert(!m.SkipBlur(&m,true));
    assert(Recognise(-120000,0,310,d)&&!Recognise(-120000,0,600,d));
    assert(m.stats.reach.stick&&m.stats.labels[0]&&m.stats.backgrounds==1);
    Open(a,600);m={};m.owner=&m;
    m.Update(&p,readValue,writeValue,610,true,false);
    Placed(d,0,true);assert(!session.placed[0]);
    p[m.info.path]=77; // game moved a clip before fallback
    m.Update(&p,readValue,writeValue,1050,true,false);
    assert(!active&&p[m.info.path]==77);
    p[m.info.path]=-89;assert(p==saved);
    Expire(1400);assert(!tagged);
    // Fail the last write and check that both earlier changes roll back.
    Open(a,1500);m={};m.owner=&m;
    auto reject=[](void* obj,const char* key,double v){
        return !strstr(key,"legend_mc._y")&&writeValue(obj,key,v);
    };
    m.Update(&p,readValue,reject,1501,true,false);assert(!active&&p==saved);
    m={};m.owner=&m;m.clearBackground=true;
    Anchor missing{};missing.left=a.left;
    Open(missing,100,"busy");assert(!m.SkipBlur(&m,true));
    Observe(t,101);assert(m.SkipBlur(&m,true));
    Placed(session.draw,0,false);assert(!m.SkipBlur(&m,true));
    Close(102);assert(!m.SkipBlur(&m,true));
    Open(a,103);assert(m.SkipBlur(&m,true));
    Close(104);assert(!m.SkipBlur(&m,true));
    printf("PASS %s wheel blur opt-out, ownership, first frame, busy grip, failure, close and reopen\n",a.left?"left":"right");
    Reach clear;clear.Poll(a,t,120,true,true,x,y);assert(clear.stick&&!x&&!y);
}
static void frameCounts(){
    WheelFrameStats counts{};
    Transport::RenderInfo info{};info.mode=1;info.eyeMask=3;info.tracking.valid=1;
    unsigned reports=0;
    WheelFrameStats::Counts before{},held{};
    auto report=[&](auto a,auto b){before=a;held=b;++reports;};
    auto end=[&](uint64_t frame,bool fresh=true,bool tracked=true,bool requested=true,unsigned layers=1,bool ended=true){
        counts.Observe(info,frame,fresh,frame*7000,tracked,requested,layers,ended,report);
    };
    info.coverState=1;end(5);assert(!counts.closed.frames);
    info.coverState=1|Transport::WheelFrameLog;end(10);end(11);
    info.coverState=Transport::WheelFrameLog|Transport::WheelFrameOpen;
    assert(!(info.coverState&1));
    end(12);end(13,false);end(14,false);end(15);
    info.mode=2;info.eyeMask=1;end(16,true,true,true,0);
    info.mode=0;end(17,true,false,false,0);
    info.mode=1;info.eyeMask=3;end(18,true,true,true,1,false);
    assert(!reports);
    info.coverState=Transport::WheelFrameLog;end(19);
    assert(reports==1&&before.frames==2&&before.first==10&&before.last==11);
    assert(held.first==12&&held.last==18&&held.frames==7&&held.gaps==2&&held.reused==2);
    assert(held.incomplete==1&&held.screen==1&&held.lostHead==1&&held.maxGapUs==7000);
    assert(held.empty==1&&held.skipped==1&&held.errors==1);
    info.coverState|=Transport::WheelFrameOpen;end(20);
    counts.Finish(report);counts.Finish(report);
    assert(reports==2&&before.first==19&&before.frames==1&&held.frames==1&&!held.gaps);
    end(40);info.coverState=0;end(41);counts.Finish(report);
    assert(reports==2&&!counts.lastTime);
    printf("PASS wheel frame logging off, before/held, no writes while held, gaps, reuse, empty, skip, tracking, failed end, reset and live disable\n");
}
static void pitch(bool left){
    auto t=sample(left);
    for(float degrees:{-50.f,-30.f,0.f,10.f,40.f,47.f,65.f,90.f}){
        const float r=degrees*.01745329252f;
        auto& grip=left?t.leftGrip:t.rightGrip;
        grip.pose.position={0,-.6f*std::sin(r),-.6f*std::cos(r)};
        Anchor a{};Place(t,left,100,a);
        assert(a.diameter>0&&a.right.x>.99999f);
        assert(std::abs(a.up.y-std::cos(.5f*r))<.00001f&&std::abs(a.up.z+std::sin(.5f*r))<.00001f);
        assert(Dot(Sub(a.center,grip.pose.position),Sub(a.center,grip.pose.position))==0);
        grip.pose.orientation={0,1,0,0};
        Anchor b{};Place(t,left,100,b);
        assert(Dot(b.up,a.up)>.99999f&&Dot(b.right,a.right)>.99999f);
    }
    printf("PASS %s hand half tilt, eye level, above, below, straight down, fixed center and wrist independence\n",left?"left":"right");
}
int main(){
    frameCounts();
    for(bool left:{false,true}){
        pitch(left);
        Tracking t=sample(left);Anchor a{};
        Place(t,left,350,a);assert(!a.diameter);
        Place(t,left,100,a);assert(a.diameter==.46f);
        geometry(a,t);directions(a,t);interaction(a,t);
        for(unsigned inches=14;inches<=30;inches+=2){
            float size=WheelSettings::meters(inches);
            assert(std::abs(size-.0254f*inches)<.0051f);
            Open(a,100,"anchored",size);
            const auto fixed=session.draw.anchor;
            assert(fixed.diameter==size&&fixed.origin.x==a.origin.x);
            geometry(fixed,t);directions(fixed,t);
            Close(101);
            Anchor waiting{};waiting.left=left;
            Open(waiting,100,"busy",size);
            assert(!session.draw.anchor.diameter);
            Observe(t,101);
            assert(session.draw.anchor.diameter==size&&session.draw.anchor.left==left);
            Close(102);
        }
        printf("PASS %s hand, all nine wheel diameters, both opening paths, stereo prompts and fixed hand travel\n",left?"left":"right");
        for(Vector side:{Vector{0,-.8f,0},Vector{left?-.27f:.27f,-.80f,.05f}}){
            auto hip=t;(left?hip.leftGrip:hip.rightGrip).pose.position=side;
            Anchor b{};Place(hip,left,100,b);
            assert(b.diameter==.46f&&b.center.y==side.y&&b.center.x==side.x);
            assert(std::abs(Dot(b.up,b.right))<.00001f&&std::abs(Dot(b.right,side))<.00001f);
            directions(b,hip);
            // Look down and translate after opening. Both eyes should see
            // the same physical ring and prompts, at the original grip.
            hip.head.orientation={-.70710678f,0,0,.70710678f};hip.head.position.x=.035f;
            for(int i:{0,1}){
                hip.eyes[i].pose.orientation=hip.head.orientation;
                hip.eyes[i].pose.position.x+=hip.head.position.x;
            }
            geometry(b,hip);
            Anchor waiting{};waiting.left=left;Open(waiting,100,"busy");
            Observe(hip,101);assert(session.draw.anchor.origin.y==side.y);
            Observe(t,102);assert(session.draw.anchor.origin.y==side.y);
            Close(103);
        }
        printf("PASS %s hand, 77760 analog samples, opening pose, look down, stereo legend and ring, backdrop, stick, loss and restoration\n",left?"left":"right");
    }
}
