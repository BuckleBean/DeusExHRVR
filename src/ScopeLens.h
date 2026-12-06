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

// Where along the barrel the scope view starts. The game's muzzle point is the barrel tip,
// more than a metre ahead of the eye with a rifle, and a view from there leaves out
// everything between the scope and the tip. The view starts instead at the point on the
// barrel line (the camera's position and its forward row 2) nearest the looking eye: the
// eye of the two nearest that line. eyes are world positions in the camera's units.
struct Start {Matrix camera;unsigned eye{};float offLine{},moved{};bool valid{};};
inline Start NearestToEye(const Matrix& camera,const float eyes[2][3]){
    Start s{camera};
    const float* f=camera.m+8;
    const float fn=std::sqrt(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]);
    if(!(fn>1e-6f))return s;
    float best=INFINITY,along=0;
    for(unsigned e=0;e<2;e++){
        float d[3],t=0;
        for(int j=0;j<3;j++){d[j]=eyes[e][j]-camera.m[12+j];t+=d[j]*f[j]/fn;}
        float off=0;for(int j=0;j<3;j++){const float r=d[j]-t*f[j]/fn;off+=r*r;}
        off=std::sqrt(off);
        if(std::isfinite(off)&&std::isfinite(t)&&off<best){best=off;along=t;s.eye=e;}
    }
    if(!std::isfinite(best))return s;
    for(int j=0;j<3;j++)s.camera.m[12+j]+=along*f[j]/fn;
    s.offLine=best;s.moved=along;s.valid=true;
    return s;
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
} // namespace ScopeLens
