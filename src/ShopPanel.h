#pragma once
#include "DeviceScreen.h"
#include "SettingsMenu.h"
#include <cmath>

// A store is a native flat movie opened from a conversation. Give only that
// movie a local-space quad. Do not wake the player camera during dialogue.
namespace ShopPanel {
inline constexpr unsigned picture=1u<<6,latePoint=1u<<7;
inline constexpr float width=.6604f,height=width*9/16; // 26-inch wide panel
inline std::atomic<bool> enabled{},early{true},shortLift{true},haptics{true};
inline unsigned visit(unsigned reasons){
    if(reasons!=1||!enabled)return 0;
    auto& s=DeviceScreen::session;
    const auto tag=DeviceScreen::tag(s.serial.load());
    for(unsigned i=0;i<unsigned(DeviceScreen::Page::Count);++i)
        if(bool(s.owners[i].load())!=(i==unsigned(DeviceScreen::Page::Shop)))return 0;
    return tag==DeviceScreen::tag(s.serial.load())?tag:0;
}
inline unsigned stamp(unsigned reasons,const Transport::RenderInfo& pair,bool overlay){
    if(overlay||pair.mode||pair.eyeMask||DeviceScreen::tag(pair.coverState))return 0;
    const auto tag=visit(reasons);
    return tag?tag|picture|(early?0u:latePoint):0;
}
using Transport::Pose;
using Transport::Vector;
inline Vector add(Vector a,Vector b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vector local(Pose p,Vector at){
    const auto q=p.orientation;
    return SettingsMenu::Rotate({-q.x,-q.y,-q.z,q.w},
        {at.x-p.position.x,at.y-p.position.y,at.z-p.position.z});
}
// Coordinates of the extended index and proximal joint in the grip frame.
// The human and augmented bind poses give the same offsets to .003 units.
inline Vector joint(Pose grip,float scale,bool left,bool tip){
    const float sign=left?1.f:-1.f;
    const auto p=tip?Vector{sign*8.421f,-45.893f,-15.65f}:Vector{sign*.484f,-16.019f,-11.421f};
    return add(grip.position,SettingsMenu::Rotate(grip.orientation,{p.x/scale,p.y/scale,p.z/scale}));
}
struct Point {
    float x{},y{},depth{};
    bool live{};
    Pose marker{};
};
inline Point project(Pose panel,Pose grip,float scale,bool left,float limit){
    if(!(scale>0&&std::isfinite(scale)))return {};
    auto p=local(panel,joint(grip,scale,left,true));
    const auto knuckle=local(panel,joint(grip,scale,left,false));
    if(!(p.z>-.065f&&p.z<=limit&&knuckle.z-p.z>5.f/scale&&
         std::abs(p.x)<width*.5f&&std::abs(p.y)<height*.5f))return {};
    Pose marker=panel;
    marker.position=add(panel.position,SettingsMenu::Rotate(panel.orientation,{p.x,p.y,.002f}));
    return {.5f+p.x/width,.5f-p.y/height,p.z,true,marker};
}
struct Panel {
    Pose pose{};
    unsigned tag{};
    Point tips[2]{};
    int hand{-1};
    bool active()const{return tag!=0;}
    void prepare(const Transport::RenderInfo& pair,const Transport::Tracking& t,bool recenter){
        const unsigned id=DeviceScreen::tag(pair.coverState);
        if(!id||!(pair.coverState&picture)||pair.mode||pair.eyeMask){*this={};return;}
        if(id!=tag||recenter){
            *this={};
            if(!t.valid||!(t.reserved&Transport::HeadTracked))return;
            const auto f=SettingsMenu::Rotate(t.head.orientation,{0,0,-1});
            if(!(std::hypot(f.x,f.z)>.05f))return;
            const float half=.5f*std::atan2(-f.x,-f.z);
            Transport::Quaternion yaw{0,std::sin(half),0,std::cos(half)};
            pose.position=add(t.head.position,SettingsMenu::Rotate(yaw,{0,-.127f,-.4953f}));
            // Tip the top away from the viewer, around the panel's local X.
            const float c=std::cos(.12f),s=-std::sin(.12f);
            pose.orientation={yaw.w*s,yaw.y*c,-yaw.y*s,yaw.w*c};
            tag=id;
        }
    }
    void sample(const Transport::Tracking& t,float scale,bool allow,bool earlier){
        const int previous=hand;
        hand=-1;
        for(int i=0;i<2;++i){
            const auto& g=i?t.leftGrip:t.rightGrip;
            const float limit=earlier?(i==previous?.2032f:.1778f):(i==previous?.105f:.070f);
            tips[i]=active()&&allow&&t.valid&&(t.reserved&Transport::HeadTracked)&&
                (t.reserved&(i?Transport::LeftTracked:Transport::RightTracked))&&g.valid?
                project(pose,g.pose,scale,i!=0,limit):Point{};
            if(tips[i].live&&(hand<0||tips[i].depth-(i==previous?.006f:0.f)<
                tips[hand].depth-(hand==previous?.006f:0.f)))hand=i;
        }
    }
    // Only on a negotiated shop route. Ordinary pointerActive is 0 or 1.
    // Encode signed depth at 0.1 mm precision with a positive bias. Send
    // samples, never pulses that could disappear between game frames.
    void write(Transport::MenuState& m)const{
        if(hand<0)return;
        const auto& p=tips[hand];
        m.pointerX=p.x;m.pointerY=p.y;
        m.pointerActive=2u*unsigned(1000+std::lround(p.depth*10000.f))+unsigned(hand);
        m.pointerDown=0;
    }
};
struct Tap {
    uint64_t tick{};
    unsigned tag{},hand{};
    float x{},y{},depth{};
    bool armed{},repeat{},release{};
    bool step(Transport::MenuState& m,unsigned visitTag,bool allow,uint64_t now,bool shorter){
        if(!visitTag||!allow||m.pointerActive<700||m.pointerActive>6100||m.pointerDown||
           !(m.pointerX>=0&&m.pointerX<1&&m.pointerY>=0&&m.pointerY<1)||
           !m.hostTick||m.hostTick>now||now-m.hostTick>=120){
            *this={};return false;
        }
        const auto side=m.pointerActive&1u;
        const float z=float(int(m.pointerActive/2)-1000)/10000.f;
        if(tag!=visitTag||side!=hand||m.hostTick<tick||m.hostTick-tick>=120)*this={};
        const float dx=width*(m.pointerX-x),dy=height*(m.pointerY-y);
        const bool down=armed&&!release&&depth>.002f&&z<=.002f&&depth-z<.065f&&
            std::hypot(dx,dy)<.045f;
        if(z>=(repeat&&shorter?.008f:.016f))armed=true;
        if(z<=.002f)armed=false;
        if(release){m.pointerX=x;m.pointerY=y;}
        else{x=m.pointerX;y=m.pointerY;}
        if(down)repeat=true;
        depth=z;tag=visitTag;hand=side;tick=m.hostTick;release=down;
        m.pointerActive=1;m.pointerDown=down;
        return true;
    }
};
}
