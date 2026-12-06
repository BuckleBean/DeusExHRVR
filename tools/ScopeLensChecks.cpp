// Offline checks for ScopeLens.h: the gun's scope as a third eye. A point straight
// ahead of the scope must land in the middle of the scope picture whatever the head
// does, with the same projection path the game uses for the eyes (scene view from the
// head camera, then EyeProjection). Runs as 32- and 64-bit.
#include "ScopeLens.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace {
using CameraMath::Matrix;
void Check(bool ok,const char* why){if(!ok){std::printf("FAIL %s\n",why);std::exit(1);}std::printf("PASS %s\n",why);}
bool Near(float a,float b,float e){return std::fabs(a-b)<=e;}
bool NearM(const Matrix& a,const Matrix& b,float e){for(int i=0;i<16;i++)if(!Near(a.m[i],b.m[i],e))return false;return true;}
Transport::Quaternion Q(float x,float y,float z,float w){const float n=std::sqrt(x*x+y*y+z*z+w*w);return {x/n,y/n,z/n,w/n};}
bool SameRotation(Transport::Quaternion a,Transport::Quaternion b){
    const float d=std::fabs(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w);return Near(d,1,1e-5f);
}
// A PlayerCamera world matrix (rows right/down/forward) from a rotation and a position.
Matrix Camera(Transport::Quaternion q,float x,float y,float z){auto m=CameraMath::Rotation(q);m.m[12]=x;m.m[13]=y;m.m[14]=z;return m;}
// Where a world point lands in a picture: row vector times scene view times projection.
bool Ndc(const Matrix& headCamera,const Matrix& projection,const float p[3],float& x,float& y){
    const Matrix view=CameraMath::InverseRigid(ScopeLens::FlipUp(headCamera));
    const Matrix all=CameraMath::Multiply(view,projection);
    float c[4];for(int j=0;j<4;j++)c[j]=p[0]*all.m[j]+p[1]*all.m[4+j]+p[2]*all.m[8+j]+all.m[12+j];
    if(!(c[3]>0))return false;x=c[0]/c[3];y=c[1]/c[3];return true;
}
Transport::Tracking Tracked(){
    Transport::Tracking t{};t.valid=1;
    t.head.orientation=Q(.1f,-.3f,.05f,.94f);t.head.position={.2f,1.6f,-.4f};
    for(int e=0;e<2;e++){
        t.eyes[e].pose.orientation=CameraMath::Multiply(t.head.orientation,Q(0,e?-.02f:.02f,0,1));
        t.eyes[e].pose.position={t.head.position.x+(e?.032f:-.032f),t.head.position.y,t.head.position.z};
        t.eyes[e].left=-.8f;t.eyes[e].right=.7f;t.eyes[e].up=.75f;t.eyes[e].down=-.8f;
    }
    return t;
}
}

int main() {
    // 1. Rotation rows back to a quaternion, in all four branches.
    const Transport::Quaternion qs[]={Q(0,0,0,1),Q(.3f,-.2f,.1f,.9f),Q(.9f,.1f,-.2f,.1f),Q(.1f,.95f,.2f,-.1f),Q(-.2f,.1f,.97f,.05f),Q(.5f,.5f,.5f,-.5f)};
    bool all=true;for(auto q:qs)all=all&&SameRotation(ScopeLens::FromRows(CameraMath::Rotation(q)),q);
    Check(all,"rotation rows give back their quaternion (each largest-term branch)");
    // 2. Eye() inverts CameraMath::EyeWorld.
    {
        auto t=Tracked();const float scale=1.7f;
        Matrix wanted=CameraMath::EyeWorld(t,1,scale);
        auto s=t;s.eyes[0]=ScopeLens::Eye(t,wanted,scale,.1f);
        Check(NearM(CameraMath::EyeWorld(s,0,scale),wanted,1e-4f),"Eye(): EyeWorld of the made eye equals the requested pose (headset eye)");
        Matrix turned=CameraMath::Rotation(Q(.2f,.6f,-.1f,.75f));turned.m[12]=12;turned.m[13]=-30;turned.m[14]=45;
        s.eyes[0]=ScopeLens::Eye(t,turned,scale,.1f);
        Check(NearM(CameraMath::EyeWorld(s,0,scale),turned,1e-3f),"Eye(): a pose turned far from the head and 50 units away");
        Check(Near(s.eyes[0].left,-std::atan(.1f),1e-6f)&&Near(s.eyes[0].up,std::atan(.1f),1e-6f)&&s.eyes[0].right==-s.eyes[0].left&&s.eyes[0].down==-s.eyes[0].up,"Eye(): symmetric field of view from the tangent");
    }
    // 3. Relative().
    {
        const Matrix head=Camera(Q(.05f,.2f,-.3f,.9f),100,-50,20);
        Matrix id{};id.m[0]=id.m[5]=id.m[10]=id.m[15]=1;
        Check(NearM(ScopeLens::Relative(head,head),id,1e-5f),"the head camera relative to itself is the identity");
        Matrix ahead=head;for(int j=0;j<3;j++)ahead.m[12+j]+=30*head.m[8+j];
        const Matrix r=ScopeLens::Relative(ahead,head);
        Check(Near(r.m[12],0,1e-3f)&&Near(r.m[13],0,1e-3f)&&Near(r.m[14],30,1e-3f),"a camera 30 units ahead is +30 on the viewport's forward axis");
        Matrix below=head;for(int j=0;j<3;j++)below.m[12+j]+=10*head.m[4+j]; // PlayerCamera row 1 is down
        const Matrix b=ScopeLens::Relative(below,head);
        Check(Near(b.m[13],-10,1e-3f),"10 units down in the PlayerCamera is -10 on the viewport's up axis");
    }
    // 4. The whole path: a point straight ahead of the scope is in the middle of its picture.
    {
        auto t=Tracked();const float scale=1.f;
        const Matrix head=Camera(Q(.05f,.2f,-.3f,.9f),100,-50,20);
        const Matrix scopes[]={Camera(Q(.3f,-.4f,.2f,.85f),130,-70,10),Camera(Q(-.6f,.1f,.7f,.3f),90,-20,60),head};
        Matrix depth{};depth.m[10]=1;depth.m[11]=1;depth.m[14]=-10;
        int good=0;
        for(const auto& scope:scopes) {
            const Matrix rel=ScopeLens::Relative(scope,head);
            auto s=t;s.eyes[0]=ScopeLens::Eye(t,rel,scale,.05f);
            const Matrix projection=CameraMath::EyeProjection(depth,s,0,scale);
            float p[3],x,y,ok=1;
            for(int j=0;j<3;j++)p[j]=scope.m[12+j]+400*scope.m[8+j];
            ok=ok&&Ndc(head,projection,p,x,y)&&Near(x,0,1e-3f)&&Near(y,0,1e-3f);
            // 400 ahead and 10 to the right (row 0): tan = 0.025 = half the view's half-width.
            for(int j=0;j<3;j++)p[j]=scope.m[12+j]+400*scope.m[8+j]+10*scope.m[j];
            ok=ok&&Ndc(head,projection,p,x,y)&&Near(x,.5f,2e-3f)&&Near(y,0,2e-3f);
            // ...and 10 down (row 1, down): bottom half of the picture.
            for(int j=0;j<3;j++)p[j]=scope.m[12+j]+400*scope.m[8+j]+10*scope.m[4+j];
            ok=ok&&Ndc(head,projection,p,x,y)&&Near(x,0,2e-3f)&&Near(y,-.5f,2e-3f);
            if(ok)++good;
        }
        Check(good==3,"through EyeProjection: on-axis point centred, right is right, down is down (3 scope poses, one equal to the head)");
        // Same through the eye-view path (eyeViewFix): view times inverse eye world, then the plain frustum.
        const Matrix scope=scopes[0];const Matrix rel=ScopeLens::Relative(scope,head);
        auto s=t;s.eyes[0]=ScopeLens::Eye(t,rel,scale,.05f);
        const Matrix frustum=CameraMath::Multiply(CameraMath::InverseRigid(CameraMath::EyeWorld(s,0,scale)),CameraMath::EyeFrustum(depth,s,0));
        float p[3],x,y;for(int j=0;j<3;j++)p[j]=scope.m[12+j]+400*scope.m[8+j];
        Check(Ndc(head,frustum,p,x,y)&&Near(x,0,1e-3f)&&Near(y,0,1e-3f),"eye-view path gives the same centre");
    }
    // 5. The view starts on the barrel line nearest the looking eye.
    {
        const Matrix tip=Camera(Q(.3f,-.4f,.2f,.85f),130,-70,10);
        const float* f=tip.m+8;const float* r=tip.m;const float* d=tip.m+4;
        float eyes[2][3];
        for(int j=0;j<3;j++){eyes[0][j]=tip.m[12+j]-400*f[j]+30*r[j];eyes[1][j]=tip.m[12+j]-400*f[j]+12*d[j];}
        const auto s=ScopeLens::NearestToEye(tip,eyes);
        float want[3];for(int j=0;j<3;j++)want[j]=tip.m[12+j]-400*f[j];
        Check(s.valid&&s.eye==1&&Near(s.offLine,12,1e-2f)&&Near(s.moved,-400,1e-2f),"picks the eye nearer the barrel line, 400 behind the tip and 12 off it");
        Check(Near(s.camera.m[12],want[0],1e-2f)&&Near(s.camera.m[13],want[1],1e-2f)&&Near(s.camera.m[14],want[2],1e-2f),"moves the start back along the barrel to that point");
        bool same=true;for(int i=0;i<12;i++)same=same&&s.camera.m[i]==tip.m[i];
        Check(same,"keeps the barrel's direction");
        for(int j=0;j<3;j++){eyes[0][j]=tip.m[12+j]+50*f[j];eyes[1][j]=tip.m[12+j]+50*f[j]+5*r[j];}
        const auto ahead=ScopeLens::NearestToEye(tip,eyes);
        Check(ahead.valid&&ahead.eye==0&&Near(ahead.moved,50,1e-2f),"an eye ahead of the tip moves the start forward (no clamping)");
        Matrix flat=tip;for(int j=0;j<3;j++)flat.m[8+j]=0;
        Check(!ScopeLens::NearestToEye(flat,eyes).valid,"no barrel direction: unchanged and not valid");
        // Through the whole path: from the new start, a point ahead on the barrel is still centred.
        auto t=Tracked();const Matrix head=Camera(Q(.05f,.2f,-.3f,.9f),100,-50,20);
        Matrix depth{};depth.m[10]=1;depth.m[11]=1;depth.m[14]=-10;
        auto sv=t;sv.eyes[0]=ScopeLens::Eye(t,ScopeLens::Relative(s.camera,head),1.f,.05f);
        float p[3],x,y;for(int j=0;j<3;j++)p[j]=tip.m[12+j]+300*f[j];
        Check(Ndc(head,CameraMath::EyeProjection(depth,sv,0,1.f),p,x,y)&&Near(x,0,1e-3f)&&Near(y,0,1e-3f),"a point on the barrel line is centred from the moved start");
    }
    // 6. Field of view from lens size and magnification.
    Check(Near(ScopeLens::TanHalf(20,4),std::tan(10.f*3.14159265f/180)/4,1e-6f),"20-degree lens at 4x");
    Check(Near(ScopeLens::TanHalf(20,0),std::tan(10.f*3.14159265f/180),1e-6f)&&Near(ScopeLens::TanHalf(20,NAN),std::tan(10.f*3.14159265f/180),1e-6f),"magnification below 1 or not a number counts as 1");
    Check(Near(ScopeLens::TanHalf(20,1000),std::tan(.25f*3.14159265f/180),1e-7f)&&Near(ScopeLens::TanHalf(170,1),std::tan(30.f*3.14159265f/180),1e-6f),"kept between 0.25 and 30 degrees");
    return 0;
}
