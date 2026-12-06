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
struct LensMap {
    float rows[3][4]{};        // eye axes to scope axes (rows; w unused)
    float tangents[4]{};       // the eye image's left, right, up, down tangents
    float lensTan{},pictureScale{},pad[2]{};
};
inline LensMap Map(const Transport::Eye& eye,const Transport::Eye& scope,float lensDegrees,float magnification,float tanHalfScope){
    LensMap m;
    const auto r=CameraMath::Multiply(CameraMath::Inverse(scope.pose.orientation),eye.pose.orientation);
    const Transport::Vector x=CameraMath::Rotate(r,{1,0,0}),y=CameraMath::Rotate(r,{0,1,0}),z=CameraMath::Rotate(r,{0,0,1});
    const float c[3][3]={{x.x,y.x,z.x},{x.y,y.y,z.y},{x.z,y.z,z.z}};
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)m.rows[i][j]=c[i][j];
    m.tangents[0]=std::tan(eye.left);m.tangents[1]=std::tan(eye.right);m.tangents[2]=std::tan(eye.up);m.tangents[3]=std::tan(eye.down);
    m.lensTan=std::tan(lensDegrees*.5f*3.14159265f/180.f);
    if(!(magnification>=1))magnification=1;
    m.pictureScale=tanHalfScope>0?1.f/(magnification*tanHalfScope):0.f;
    return m;
}
// CPU mirror of the lens shader. u, v: 0-1 across the eye image (v down). Returns false
// outside the lens; otherwise su, sv are where in the scope picture to read (0-1, v down)
// and edge is how far out from the centre (0 centre, 1 the lens's rim).
inline bool LensUv(const LensMap& m,float u,float v,float& su,float& sv,float& edge){
    const float d[3]={m.tangents[0]+(m.tangents[1]-m.tangents[0])*u,m.tangents[2]+(m.tangents[3]-m.tangents[2])*v,-1};
    float s[3];for(int i=0;i<3;i++)s[i]=m.rows[i][0]*d[0]+m.rows[i][1]*d[1]+m.rows[i][2]*d[2];
    if(!(s[2]<0))return false;
    const float tx=s[0]/-s[2],ty=s[1]/-s[2],r=std::sqrt(tx*tx+ty*ty);
    if(!(r<=m.lensTan))return false;
    su=.5f+.5f*tx*m.pictureScale;sv=.5f-.5f*ty*m.pictureScale;edge=r/m.lensTan;
    return true;
}
} // namespace ScopeLens
