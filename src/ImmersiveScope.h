#pragma once
#include "CameraMath.h"
#include <algorithm>
#include <cmath>
namespace ImmersiveScope {
// Where the gun controller's aim pose is relative to the head, in head space (metres;
// x right, y up, z back, so in front is negative z), and which of the gesture's limits
// it misses. Also what ScopeGestureLog writes.
struct Measure {
    CameraMath::Vector d{},f{};float distance{};
    // Missed limits: 1 too far from the head, 2 not in front of the face, 4 too far to
    // the side, 8 too high or low, 16 not pointing forward enough, 32 not a number.
    unsigned missed{};
    bool Aligned() const {return missed==0;}
};
// The gun's barrel direction in the gun controller's own aim axes (x right, y up, z back),
// from the muzzle before and after two-handed steering turned it (both from
// CameraMath::ControllerMuzzle, whose barrel is -row 1, row 0 is -right and row 2 is up).
// Unturned it is {0,0,-1}, the controller's own forward.
inline bool BarrelInAim(const CameraMath::Matrix& controller,const CameraMath::Matrix& barrel,CameraMath::Vector& out) {
    float b[3]{-barrel.m[4],-barrel.m[5],-barrel.m[6]};
    const float bn=std::sqrt(b[0]*b[0]+b[1]*b[1]+b[2]*b[2]);
    if(!std::isfinite(bn)||bn<1e-6f)return false;
    float c[3];
    for(int r=0;r<3;r++) {
        const float* row=controller.m+r*4;
        const float n=std::sqrt(row[0]*row[0]+row[1]*row[1]+row[2]*row[2]);
        if(!std::isfinite(n)||n<1e-6f)return false;
        c[r]=(row[0]*b[0]+row[1]*b[1]+row[2]*b[2])/(n*bn);
    }
    out={-c[0],c[2],c[1]};
    const float n=std::sqrt(out.x*out.x+out.y*out.y+out.z*out.z);
    if(!std::isfinite(n)||n<.5f)return false;
    out={out.x/n,out.y/n,out.z/n};return true;
}
// barrel: the barrel direction from BarrelInAim, or null to use the controller's own forward.
inline Measure Measured(const Transport::Tracking& t,bool engaged,const CameraMath::Vector* barrel=nullptr) {
    Measure m;
    m.d=CameraMath::Rotate(CameraMath::Inverse(t.head.orientation),{
        t.rightController.aim.position.x-t.head.position.x,
        t.rightController.aim.position.y-t.head.position.y,
        t.rightController.aim.position.z-t.head.position.z});
    m.f=CameraMath::Rotate(CameraMath::Multiply(CameraMath::Inverse(t.head.orientation),t.rightController.aim.orientation),
        barrel?*barrel:CameraMath::Vector{0,0,-1});
    const auto& d=m.d;
    if(!(std::isfinite(d.x)&&std::isfinite(d.y)&&std::isfinite(d.z)&&std::isfinite(m.f.z))){m.missed=32;return m;}
    m.distance=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    const float radius=engaged?.42f:.28f;
    if(!(d.x*d.x+d.y*d.y+d.z*d.z<radius*radius))m.missed|=1;
    if(!(d.z<.08f))m.missed|=2;
    if(!(std::abs(d.x)<.22f))m.missed|=4;
    if(!(std::abs(d.y)<.25f))m.missed|=8;
    if(!(m.f.z<-(engaged?.35f:.65f)))m.missed|=16;
    return m;
}
class Gesture {
    bool engaged{};uint64_t since{};
public:
    void Reset(){engaged=false;since=0;}
    bool Engaged() const {return engaged;}
    bool Update(const Transport::Tracking& t,bool eligible,uint64_t now,const CameraMath::Vector* barrel=nullptr) {
        if(!eligible || !t.valid || !t.rightController.valid || now<t.tick || now-t.tick>=250){Reset();return false;}
        if(!Measured(t,engaged,barrel).Aligned()){Reset();return false;}
        if(!since)since=now;
        if(now>=since+150)engaged=true;
        return engaged;
    }
};
inline Transport::Tracking Zoom(const Transport::Tracking& input,float magnification) {
    auto t=input;const float zoom=std::clamp(magnification,1.f,12.f);
    // A rifle scope has one optical origin. Keeping physical eye offsets here
    // introduces magnified parallax between its reticle and the firing ray.
    // Retain each eye orientation/frustum, but project from the same origin.
    for(auto& e:t.eyes){e.pose.position=t.head.position;e.left=std::atan(std::tan(e.left)/zoom);e.right=std::atan(std::tan(e.right)/zoom);e.up=std::atan(std::tan(e.up)/zoom);e.down=std::atan(std::tan(e.down)/zoom);}
    return t;
}
}
