#pragma once
#include "ApartmentScene.h"
#include "SettingsMenu.h"

namespace Apartment {
constexpr float scale=316.f,distance=7*.3048f;
constexpr float height=Scene::glassHeight/scale,width=height*16.f/9.f;
constexpr float rise=(Scene::center.z-4915.f)/scale;

// XrTime is in nanoseconds. Use the same predicted time for both eyes and
// keep the live TV quads outside the fade.
inline float arrival(uint64_t first,uint64_t now){
    if(now<=first)return 0.f;
    if(now-first>=400000000ull)return 1.f;
    const float t=float(now-first)/400000000.f;
    return t*t*(3.f-2.f*t);
}

inline unsigned screen(const Transport::RenderInfo& pair){
    return pair.coverState&(Transport::TitleScreen|Transport::GameOverScreen|Transport::OtherScreen);
}
inline bool title(const Transport::RenderInfo& pair){
    return pair.mode==0&&!pair.eyeMask&&screen(pair)==Transport::TitleScreen;
}
inline bool gameOver(const Transport::RenderInfo& pair){
    return pair.mode==0&&!pair.eyeMask&&screen(pair)==Transport::GameOverScreen;
}
inline Transport::Pose place(Transport::Pose head){
    auto f=SettingsMenu::Rotate(head.orientation,{0,0,-1});
    auto r=SettingsMenu::Rotate(head.orientation,{1,0,0});
    float yaw=std::hypot(f.x,f.z)>.001f?std::atan2(-f.x,-f.z):std::atan2(-r.z,r.x);
    head.orientation={0,std::sin(.5f*yaw),0,std::cos(.5f*yaw)};
    head.position.x-=distance*std::sin(yaw);
    head.position.y+=rise;
    head.position.z-=distance*std::cos(yaw);
    return head;
}
// This state owns only placement and light. Never retain or draw an old
// game image while waiting to see whether Game Over leads to the title.
struct Visit {
    Transport::Pose tv{};
    bool placed{},waiting{},nightVisible{};
    uint64_t fadeStart{},lastDeath{},dawn{};
    float night{};
    void clear(){*this={};}
    bool returning(uint64_t now)const{
        return lastDeath&&now>=lastDeath&&now-lastDeath<=250000000;
    }
    void leave(const Transport::RenderInfo& pair,const Transport::Tracking& t,bool reset){
        if(reset||!t.valid||screen(pair)||pair.mode==2||!returning(t.displayTime))clear();
    }
    bool enter(bool death,const Transport::Tracking& t,bool reset){
        const auto now=t.displayTime;
        if(reset||now<lastDeath||now<dawn||(night>0&&!t.valid))clear();
        if(death){
            if(!t.valid||!now){clear();return false;}
            if(!lastDeath)clear();
            lastDeath=now;
            night=1.f;
        }else{
            if(lastDeath){
                if(!returning(now))clear();
                else if(nightVisible)dawn=now;
                lastDeath=0;
            }
            // Twice the 400 ms arrival time. Both eyes use this same value.
            night=dawn?1.f-arrival(dawn,dawn+(now-dawn)/2):0.f;
            if(!night)dawn=0;
        }
        if(!placed&&t.valid){tv=place(t.head);placed=true;}
        return placed;
    }
    float brightness(uint64_t displayTime){
        if(!waiting)return 1.f;
        if(!fadeStart)fadeStart=displayTime;
        const float light=arrival(fadeStart,displayTime);
        if(light==1.f){waiting=false;fadeStart=0;}
        return light;
    }
};
// The TV centre is the origin of the room in LOCAL. The scene uses X right,
// Y into the display, Z up. Keep each eye's asymmetric projection and pose.
struct Camera {
    V3 eye;float night;
    V3 right;float sx;
    V3 up;float sy;
    V3 forward;float ox;
    float oy;
    struct {float fade,rays,dim;} lighting;
};
inline Camera camera(Transport::Pose tv,const Transport::Eye& view){
    auto q=tv.orientation;q.y=-q.y;
    auto local=[q](Transport::Vector v){
        auto a=SettingsMenu::Rotate(q,v);return V3{a.x,-a.z,a.y};
    };
    auto axis=[&](Transport::Vector v){return local(SettingsMenu::Rotate(view.pose.orientation,v));};
    auto p=view.pose.position,t=tv.position;
    float l=std::tan(view.left),r=std::tan(view.right),u=std::tan(view.up),d=std::tan(view.down);
    return {Scene::center+local({p.x-t.x,p.y-t.y,p.z-t.z})*scale,0,
        axis({1,0,0}),2/(r-l),axis({0,1,0}),2/(u-d),axis({0,0,-1}),-(r+l)/(r-l),-(u+d)/(u-d),{}};
}
}
