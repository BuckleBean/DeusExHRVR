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

inline bool title(const Transport::RenderInfo& pair){
    return pair.mode==0&&!pair.eyeMask&&(pair.coverState&Transport::TitleScreen);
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
// The TV centre is the origin of the room in LOCAL. The scene uses X right,
// Y into the display, Z up. Keep each eye's asymmetric projection and pose.
struct Camera {
    V3 eye;float pad;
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
