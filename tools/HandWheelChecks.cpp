// Standalone offline checks. cl /std:c++20 /EHsc /DNOMINMAX /I src tools\HandWheelChecks.cpp
#include "HandWheelMovie.h"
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
    }
}
static void directions(const Anchor& a,Tracking t){
    auto& grip=(a.left?t.leftGrip:t.rightGrip).pose.position;
    unsigned slots=0,excluded=0;
    for(int w=0;w<=12;w++)for(int g=0;g<=6;g++)for(int c=0;c<=5;c++){
        int n=w+g+c;
        for(int i=0;i<n;i++)for(float z:{-.06f,0.f,.06f}){
            const float angle=(270.f+(i-(w-1)*.5f)*360/n)*.01745329252f;
            const float x=std::cos(angle),y=-std::sin(angle);
            grip=Add(a.origin,Add(Scale(Add(Scale(a.right,x),Scale(a.up,y)),.11f),Scale(Cross(a.up,a.right),z)));
            Reach reach;int16_t lx=0,ly=0;
            reach.Poll(a,{w,n},t,100,true,false,lx,ly);
            assert(!lx&&!ly);
            reach.Poll(a,{w,n},t,135,true,false,lx,ly);
            if(i<w){
                assert(reach.last==i&&std::abs(lx-30000*x)<2&&std::abs(ly-30000*y)<2);
            }else{assert(!lx&&!ly);++excluded;}
            ++slots;
        }
    }
    assert(slots==18837&&excluded==9009);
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
    const auto saved=p;
    Open(a,100);
    m.Update(&p,readValue,writeValue,110,true,true);
    m.Update(&p,readValue,writeValue,120,true,true);
    assert(active&&p[m.y.path]==335.25-5000&&p[m.center.path]==20&&p[m.info.path]==-89+(a.left?355:-355));
    Draw d{};
    assert(!Recognise(120000,0,120,d)&&!Recognise(0,0,120,d));
    assert(Recognise(-120000+337*20,0,120,d));
    assert(std::abs(d.stage.x-630.028)<.01&&std::abs(d.stage.y-337.05)<.01);
    auto& grip=(a.left?t.leftGrip:t.rightGrip).pose.position;
    grip=Add(a.origin,Scale(a.up,.10f));
    int16_t x=0,y=0;
    Placed(d,0,true);
    Poll(t,120,true,false,x,y);Poll(t,155,true,false,x,y);assert(!x&&!y);
    Placed(d,1,true);
    auto neutral=[&](bool allow){
        Poll(t,160,allow,false,x,y);Poll(t,195,allow,false,x,y);assert(!x&&!y);
    };
    neutral(false);
    t.reserved=0;neutral(true);t.reserved=sample(a.left).reserved;
    t.tick=99;neutral(true);t.tick=100;
    grip=Add(a.origin,Scale(a.up,.04f));neutral(true);
    grip=Add(a.origin,Scale(a.up,.10f));
    Poll(t,200,true,false,x,y);Poll(t,235,true,false,x,y);assert(!x&&y==30000);
    assert(session.draw.anchor.origin.y==a.origin.y);
    x=9000;y=-333;Poll(t,240,true,false,x,y);assert(x==9000&&y==-333);
    x=y=0;Poll(t,245,true,false,x,y);Poll(t,280,true,false,x,y);assert(!x&&!y);
    m.Finish(&p,readValue,writeValue,290);assert(!active&&p==saved);
    assert(Recognise(-120000,0,310,d)&&!Recognise(-120000,0,600,d));
    assert(m.stats.reach.stick&&m.stats.reach.last==1);
    Open(a,600);m={};m.owner=&m;
    m.Update(&p,readValue,writeValue,610,true,false);
    Placed(d,0,true);assert(!session.placed[0]); // late draw from preceding opening
    p[m.info.path]=77; // game moved a clip before fallback
    m.Update(&p,readValue,writeValue,1050,true,false);
    assert(!active&&p[m.info.path]==77&&p[m.y.path]==335.25&&p[m.center.path]==100);
    Expire(1400);assert(!tagged);
    p.erase(root+"m_weaponItemsData_array.length");p[root+"m_weaponSectionEndIndex_num"]=0;
    assert(!Movie::Inventory(&p,readValue).weapons);
    Reach reach;t.tick=1200;
    reach.Poll(a,{3,8},t,1200,true,true,x,y);assert(reach.stick&&!x&&!y);
    reach={};reach.Poll(a,{3,8},t,1500,true,false,x,y);assert(reach.slot==-1);
}
int main(){
    for(bool left:{false,true}){
        Tracking t=sample(left);Anchor a{};
        for(auto pos:{Vector{.15f,-.55f,-.6f},Vector{.8f,0,-.3f},Vector{0,0,-.1f}}){
            auto low=t;(left?low.leftGrip:low.rightGrip).pose.position=pos;
            Place(low,t,left,100,a);assert(!a.diameter);
        }
        Place(t,t,left,350,a);assert(!a.diameter);
        Place(t,t,left,100,a);assert(a.diameter==.35f);
        geometry(a,t);directions(a,t);interaction(a,t);
        printf("PASS %s hand, low and raised, stereo, 18837 reaches, gates, stick takeover, restore and reopen\n",left?"left":"right");
    }
}
