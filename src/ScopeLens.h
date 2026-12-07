#pragma once
// Lens scope, step 2a (December 6, 2026): the gun's scope as a third "eye".
// The game draws each eye by replaying the scene with that eye's pose and field of
// view (CameraMath::EyeWorld / EyeFrustum, relative to the head camera the scene was
// built with). A scope view along the gun is the same thing with a different pose
// and a narrow field of view, so it is expressed here as a Transport::Eye that every
// existing per-eye calculation (projection, lighting, sky, depth) accepts unchanged.
// Checked offline in tools/ScopeLensChecks.cpp.
#include "CameraMath.h"
#include <cmath>
#include <cstdint>

namespace ScopeLens {
using CameraMath::Matrix;

// PlayerCamera matrices are right/down/forward; the render viewport is right/up/forward.
inline Matrix FlipUp(Matrix m){for(int j=0;j<3;j++)m.m[4+j]=-m.m[4+j];return m;}

// The scope camera's pose relative to the head camera, in the render viewport's frame
// and game units: what CameraMath::EyeWorld returns for an eye. Both are PlayerCamera
// world matrices (rows right/down/forward, then position), as Snapshot::world.
inline Matrix Relative(const Matrix& scopeCamera,const Matrix& headCamera){
    return CameraMath::Multiply(FlipUp(scopeCamera),CameraMath::InverseRigid(FlipUp(headCamera)));
}

// The quaternion q with CameraMath::Rotation(q) equal to the rotation part of m
// (rows are the rotated axes). m must be a proper rotation.
inline Transport::Quaternion FromRows(const Matrix& m){
    const float* a=m.m;Transport::Quaternion q;
    const float trace=a[0]+a[5]+a[10];
    if(trace>0){const float s=std::sqrt(trace+1)*2;q={(a[6]-a[9])/s,(a[8]-a[2])/s,(a[1]-a[4])/s,s/4};}
    else if(a[0]>a[5]&&a[0]>a[10]){const float s=std::sqrt(1+a[0]-a[5]-a[10])*2;q={s/4,(a[4]+a[1])/s,(a[8]+a[2])/s,(a[6]-a[9])/s};}
    else if(a[5]>a[10]){const float s=std::sqrt(1+a[5]-a[0]-a[10])*2;q={(a[4]+a[1])/s,s/4,(a[9]+a[6])/s,(a[8]-a[2])/s};}
    else{const float s=std::sqrt(1+a[10]-a[0]-a[5])*2;q={(a[8]+a[2])/s,(a[9]+a[6])/s,s/4,(a[1]-a[4])/s};}
    const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    return {q.x/n,q.y/n,q.z/n,q.w/n};
}

// The eye whose CameraMath::EyeWorld(t with this eye, eye, scale) equals relative, with a
// symmetric field of view of the given tangent of half the angle. Inverts EyeWorld:
// eyeWorld = Rotation({-q.x,-q.y,q.z,q.w}) with q = inverse(head) * eye, and position
// (x, y, -z) * scale of the eye's offset from the head in head axes.
inline Transport::Eye Eye(const Transport::Tracking& t,const Matrix& relative,float scale,float tanHalf){
    const auto r=FromRows(relative);
    const Transport::Quaternion q{-r.x,-r.y,r.z,r.w};
    Transport::Eye e{};
    e.pose.orientation=CameraMath::Multiply(t.head.orientation,q);
    const Transport::Vector offset{relative.m[12]/scale,relative.m[13]/scale,-relative.m[14]/scale};
    const auto moved=CameraMath::Rotate(t.head.orientation,offset);
    e.pose.position={t.head.position.x+moved.x,t.head.position.y+moved.y,t.head.position.z+moved.z};
    const float half=std::atan(tanHalf);
    e.left=-half;e.right=half;e.up=half;e.down=-half;
    return e;
}

// Half the scope view's angle: a lens seen at lensDegrees across (whole angle) from the
// eye, magnified. Kept between 0.25 and 30 degrees.
inline float TanHalf(float lensDegrees,float magnification){
    if(!(magnification>=1))magnification=1;
    float half=lensDegrees*.5f*3.14159265f/180.f;
    float t=std::tan(half)/magnification;
    const float lo=std::tan(.25f*3.14159265f/180.f),hi=std::tan(30.f*3.14159265f/180.f);
    if(!(t>=lo))t=lo;if(t>hi)t=hi;
    return t;
}

// Step 2b: the scope picture shown in each eye as a round lens (ScopeLensDraw.h).
// A real scope shows its picture focused at infinity: an eye ray that runs within the
// lens's half angle of the scope's axis sees the world magnified about that axis. So
// for each pixel of an eye image, turn the eye's ray into the scope's axes; inside the
// lens, its tangents (divided by the magnification) say where in the scope picture to
// look. Both eyes are Transport::Eye in the same tracking space (the scope from Eye()).
// Step 2c: the lens sits in the held gun's eyepiece. Window is that eyepiece's glass as a
// disc across the scope's axis, in tracking space (metres); radius 0 = no eyepiece known,
// and the lens is the step 2b one (an angle about the scope's axis, wherever it points).
// Rocket launcher (December 6): its sight is a flat rectangular plate, not a lens. A window
// with halfHeight > 0 is that plate: radius is then its half width, and the picture is laid
// flat on it like a display (it does not shift with the eye).
struct Window {Transport::Vector centre{};float radius{};float halfHeight{};};
struct LensMap {
    float rows[3][4]{};        // eye axes to scope axes (rows; w unused)
    float tangents[4]{};       // the eye image's left, right, up, down tangents
    float lensTan{},pictureScale{},screenHalfHeight{},pad{}; // screenHalfHeight > 0: a flat screen (window[3] its half width)
    float window[4]{};         // eyepiece centre from this eye in scope axes (metres), radius (0 = none)
};
inline LensMap Map(const Transport::Eye& eye,const Transport::Eye& scope,float lensDegrees,float magnification,float tanHalfScope,const Window& w={}){
    LensMap m;
    const auto inverse=CameraMath::Inverse(scope.pose.orientation);
    const auto r=CameraMath::Multiply(inverse,eye.pose.orientation);
    const Transport::Vector x=CameraMath::Rotate(r,{1,0,0}),y=CameraMath::Rotate(r,{0,1,0}),z=CameraMath::Rotate(r,{0,0,1});
    const float c[3][3]={{x.x,y.x,z.x},{x.y,y.y,z.y},{x.z,y.z,z.z}};
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)m.rows[i][j]=c[i][j];
    m.tangents[0]=std::tan(eye.left);m.tangents[1]=std::tan(eye.right);m.tangents[2]=std::tan(eye.up);m.tangents[3]=std::tan(eye.down);
    m.lensTan=std::tan(lensDegrees*.5f*3.14159265f/180.f);
    if(!(magnification>=1))magnification=1;
    m.pictureScale=tanHalfScope>0?1.f/(magnification*tanHalfScope):0.f;
    if(w.radius>0) {
        const auto& e=eye.pose.position;
        const auto d=CameraMath::Rotate(inverse,{w.centre.x-e.x,w.centre.y-e.y,w.centre.z-e.z});
        m.window[0]=d.x;m.window[1]=d.y;m.window[2]=d.z;m.window[3]=w.radius;
        m.screenHalfHeight=w.halfHeight>0?w.halfHeight:0.f;
    }
    return m;
}
// CPU mirror of the lens shader. u, v: 0-1 across the eye image (v down). Returns false
// outside the lens; otherwise su, sv are where in the scope picture to read (0-1, v down)
// and edge is how far out from the centre (0 centre, 1 the lens's rim).
// With an eyepiece window, the lens is where the eye's ray passes through the eyepiece's
// disc; what it shows is still the magnified direction (a real scope's picture is focused
// at infinity). A direction outside the scope picture reads past its edge (black).
inline bool LensUv(const LensMap& m,float u,float v,float& su,float& sv,float& edge){
    const float d[3]={m.tangents[0]+(m.tangents[1]-m.tangents[0])*u,m.tangents[2]+(m.tangents[3]-m.tangents[2])*v,-1};
    float s[3];for(int i=0;i<3;i++)s[i]=m.rows[i][0]*d[0]+m.rows[i][1]*d[1]+m.rows[i][2]*d[2];
    if(!(s[2]<0))return false;
    const float tx=s[0]/-s[2],ty=s[1]/-s[2],r=std::sqrt(tx*tx+ty*ty);
    if(m.window[3]>0) {
        if(!(m.window[2]<0))return false; // the eyepiece is not in front of this eye
        const float k=m.window[2]/s[2];   // along the ray to the eyepiece's plane
        const float hx=k*s[0]-m.window[0],hy=k*s[1]-m.window[1];
        if(m.screenHalfHeight>0) {
            // A flat screen: the picture is laid on the rectangle, its longer side spanning the
            // whole picture (the shorter side shows the middle of it).
            edge=std::max(std::abs(hx)/m.window[3],std::abs(hy)/m.screenHalfHeight);
            if(!(edge<=1))return false;
            const float most=std::max(m.window[3],m.screenHalfHeight);
            su=.5f+.5f*hx/most;sv=.5f-.5f*hy/most;
            return true;
        }
        edge=std::sqrt(hx*hx+hy*hy)/m.window[3];
        if(!(edge<=1))return false;
    } else {
        if(!(r<=m.lensTan))return false;
        edge=r/m.lensTan;
    }
    su=.5f+.5f*tx*m.pictureScale;sv=.5f-.5f*ty*m.pictureScale;
    return true;
}

// Each scoped gun's eyepiece glass, measured offline from the game's own models
// (build-current/scope-lens-eyepiece/findings.md, December 6, 2026). Key: the number the
// mod reads at weapon+0x58 (found at offset 292 of each weapon file's object section;
// four of them match numbers in the mod's own logs). Offset: from the barrel-tip marker
// (id 50; marker 1 for the tranquilizer rifle, which has no 50) to the glass's centre, in
// the model's x (side), y (back) and z (up) units; radius in the same units.
// Not verified: that this marker is the game's muzzle, and that a model unit is a game unit.
// offset: the glass centre from the gun's muzzle marker (model x, y, z). bone and glass: the
// model bone that carries the glass and the glass centre in model coordinates (game units),
// read from the gun's mesh (its vertices' bone index through the batch's bone map).
// halfHeight > 0: the sight is a flat rectangular screen (radius is then its half width).
struct Eyepiece {uint32_t key;const char* name;float offset[3];float radius;int bone;float glass[3];float halfHeight{};};
inline const Eyepiece* FindEyepiece(uint32_t key){
    static const Eyepiece table[]={
        {0x52b8,"sniper rifle",{0,332.2f,20.51f},3.28f,0,{0,3.5f,44.85f}},
        {0x72a2,"silenced sniper rifle",{0,362.9f,22.93f},3.25f,0,{0,3.5f,47.23f}},
        {0x734d,"tranquilizer rifle",{-.08f,279.9f,17.19f},3.0f,1,{-.08f,-4.5f,47.19f}},
        {0x9a01,"tranquilizer rifle (upgraded)",{-.08f,279.9f,17.19f},3.0f,1,{-.08f,-4.5f,47.19f}},
        {0xd6b6,"crossbow",{0,129.3f,16.89f},3.26f,0,{0,21.8f,35.89f}},
        {0xd6b5,"crossbow (upgraded)",{0,129.3f,16.89f},3.26f,0,{0,21.8f,35.89f}},
        {0xb04e,"laser rifle",{-11.73f,256.6f,31.15f},4.26f,1,{-11.73f,16.4f,70.15f}},
        // Rocket launcher (normal 0x4b0b, upgraded 0x4b0a, DLC 0xf95c; numbers from offset 292 of each
        // file): a flat plate 10.76 x 13.92 at y 4.0 inside the sight's hood, facing the shooter,
        // centre (0, 4.0, 72.52), on the gun's bone 0 (its vertices' bone index 0, like the sniper
        // rifle's glass); the same in all three files. Offset from marker 50 (0, -101.1, 49.3).
        {0x4b0b,"rocket launcher",{0,105.1f,23.22f},5.38f,0,{0,4.0f,72.52f},6.96f},
        {0x4b0a,"rocket launcher (upgraded)",{0,105.1f,23.22f},5.38f,0,{0,4.0f,72.52f},6.96f},
        {0xf95c,"rocket launcher (DLC)",{0,105.1f,23.22f},5.38f,0,{0,4.0f,72.52f},6.96f},
    };
    for(const auto& e:table)if(e.key==key)return &e;
    return nullptr;
}
// The eyepiece's centre in tracking space, from the scope eye (Eye(), placed at the muzzle
// with the muzzle's axes: right is -model x, up model z, back model y).
inline Transport::Vector EyepieceCentre(const Transport::Eye& scope,const Eyepiece& e,float worldScale){
    const Transport::Vector local{-e.offset[0]/worldScale,e.offset[2]/worldScale,e.offset[1]/worldScale};
    const auto moved=CameraMath::Rotate(scope.pose.orientation,local);
    const auto& p=scope.pose.position;
    return {p.x+moved.x,p.y+moved.y,p.z+moved.z};
}
// Placement data (ScopeLensPlacement): the glass's model point carried by the drawn gun's
// skin matrix for its bone (row vector, translation in m[12..14]; the fourth column holds
// engine values and is not used), then expressed along the rows of the muzzle the gun was
// drawn from, the same form as Eyepiece::offset. False for a degenerate muzzle row.
inline bool GlassOffset(const float* skin,const float* glass,const float* muzzle,float out[3]){
    float w[3];
    for(int j=0;j<3;j++)w[j]=glass[0]*skin[j]+glass[1]*skin[4+j]+glass[2]*skin[8+j]+skin[12+j];
    const float d[3]={w[0]-muzzle[12],w[1]-muzzle[13],w[2]-muzzle[14]};
    for(int i=0;i<3;i++){
        const float* r=muzzle+i*4;const float rr=r[0]*r[0]+r[1]*r[1]+r[2]*r[2];
        if(!(rr>1e-12f))return false;
        out[i]=(d[0]*r[0]+d[1]*r[1]+d[2]*r[2])/rr;
        if(!std::isfinite(out[i]))return false;
    }
    return true;
}
// Steadying (ScopeLensSteady): the scope picture's direction follows the gun through a
// speed-adaptive low-pass filter (a "one euro" filter). Slow movement, such as hand shake
// while holding still, is smoothed strongly; fast swings follow with little lag. Only the
// direction is filtered; the eyepiece stays where the gun is. A gap of more than 0.2 s,
// or Reset(), starts again from the gun's own direction.
inline float SteadyAlpha(float hz,float dt){const float tau=1/(2*3.14159265f*hz);return 1/(1+tau/dt);}
inline float AngleDegrees(Transport::Quaternion a,Transport::Quaternion b){
    float d=std::fabs(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w);if(d>1)d=1;
    return 2*std::acos(d)*57.29578f;
}
struct Steady {
    float minHz=1.5f;   // smoothing when still (lower = steadier, more lag)
    float beta=.05f;    // extra Hz per degree a second of movement
    float speedHz=1.f;  // smoothing of the speed estimate
    bool valid{};Transport::Quaternion q{0,0,0,1};float speed{};
    void Reset(){valid=false;speed=0;}
    Transport::Quaternion Update(Transport::Quaternion raw,float dt){
        const float n=std::sqrt(raw.x*raw.x+raw.y*raw.y+raw.z*raw.z+raw.w*raw.w);
        if(!(n>0))return raw;
        raw={raw.x/n,raw.y/n,raw.z/n,raw.w/n};
        if(!valid||!(dt>0)||dt>.2f){valid=true;q=raw;speed=0;return q;}
        if(q.x*raw.x+q.y*raw.y+q.z*raw.z+q.w*raw.w<0)raw={-raw.x,-raw.y,-raw.z,-raw.w};
        speed+=SteadyAlpha(speedHz,dt)*(AngleDegrees(q,raw)/dt-speed);
        const float k=SteadyAlpha(minHz+beta*speed,dt);
        Transport::Quaternion m{q.x+k*(raw.x-q.x),q.y+k*(raw.y-q.y),q.z+k*(raw.z-q.z),q.w+k*(raw.w-q.w)};
        const float l=std::sqrt(m.x*m.x+m.y*m.y+m.z*m.z+m.w*m.w);
        q={m.x/l,m.y/l,m.z/l,m.w/l};
        return q;
    }
};
// How much the eyepiece is enlarged at a distance (metres) from the eye: 1 (true size) at
// 30 cm or more, most at 10 cm or less, smoothly between. most below 1 counts as 1.
inline float Enlargement(float distance,float most){
    if(!(most>=1))most=1;
    if(!(distance==distance))return 1;
    float s=(.30f-distance)/(.30f-.10f);
    s=s<0?0:(s>1?1:s);s=s*s*(3-2*s);
    return 1+(most-1)*s;
}
// The whole angle (degrees) the scope picture must cover so that every ray from the eye
// through the eyepiece disc lands inside it, with 5% to spare; 4 to 90 degrees.
// rel: the eyepiece's centre from the eye, in scope axes (in front is negative z).
inline float CoverDegrees(Transport::Vector rel,float radius){
    if(!(rel.z<0))return 20;
    const float t=(std::sqrt(rel.x*rel.x+rel.y*rel.y)+radius)/-rel.z*1.05f;
    float degrees=2*std::atan(t)*180.f/3.14159265f;
    if(!(degrees>=4))degrees=4;if(degrees>90)degrees=90;
    return degrees;
}
} // namespace ScopeLens
