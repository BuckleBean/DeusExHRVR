// Offline checks for ScopeLens.h: the gun's scope as a third eye. A point straight
// ahead of the scope must land in the middle of the scope picture whatever the head
// does, with the same projection path the game uses for the eyes (scene view from the
// head camera, then EyeProjection). Runs as 32- and 64-bit.
#include "ScopeLens.h"
#include "WeaponCalibration.h"
#include "ThrowAim.h"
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
    // 5. Field of view from lens size and magnification.
    Check(Near(ScopeLens::TanHalf(20,4),std::tan(10.f*3.14159265f/180)/4,1e-6f),"20-degree lens at 4x");
    Check(Near(ScopeLens::TanHalf(20,0),std::tan(10.f*3.14159265f/180),1e-6f)&&Near(ScopeLens::TanHalf(20,NAN),std::tan(10.f*3.14159265f/180),1e-6f),"magnification below 1 or not a number counts as 1");
    Check(Near(ScopeLens::TanHalf(20,1000),std::tan(.25f*3.14159265f/180),1e-7f)&&Near(ScopeLens::TanHalf(170,1),std::tan(30.f*3.14159265f/180),1e-6f),"kept between 0.25 and 30 degrees");
    // 6. The lens in each eye (ScopeLens::Map / LensUv, mirrored by ScopeLensDraw.h's shader).
    // Each picture's pixel for a far world point comes from the game's own path (the scene
    // view from the head camera, then the eye-view matrices), for both eyes and the scope.
    {
        auto t=Tracked();const float scale=1.f;
        const Matrix head=Camera(Q(.05f,.2f,-.3f,.9f),100,-50,20);
        const Matrix scope=Camera(CameraMath::Multiply(Q(.05f,.2f,-.3f,.9f),Q(.02f,.03f,.01f,1)),104,-46,23);
        Matrix depth{};depth.m[10]=1;depth.m[11]=1;depth.m[14]=-10;
        const Matrix rel=ScopeLens::Relative(scope,head);
        auto Picture=[&](const Transport::Tracking& s,int eye,const float p[3],float& u,float& v){
            const Matrix f=CameraMath::Multiply(CameraMath::InverseRigid(CameraMath::EyeWorld(s,eye,scale)),CameraMath::EyeFrustum(depth,s,eye));
            float x,y;if(!Ndc(head,f,p,x,y))return false;u=(x+1)*.5f;v=(1-y)*.5f;return true;
        };
        // A point far ahead of the scope, tx right and ty down of its axis (tangents).
        auto Far=[&](float tx,float ty,float p[3]){const float D=1e5f;for(int j=0;j<3;j++)p[j]=scope.m[12+j]+D*(scope.m[8+j]+tx*scope.m[j]+ty*scope.m[4+j]);};
        for(float magnification:{1.f,4.f}) {
            const float tanHalf=ScopeLens::TanHalf(20,magnification);
            auto s=t;s.eyes[0]=ScopeLens::Eye(t,rel,scale,tanHalf);
            Check(Near(std::tan(s.eyes[0].right),tanHalf,1e-6f),"the scope eye's own field gives back its tangent (what DrawScopeLens passes)");
            int good=0,tried=0;
            for(int eye=0;eye<2;eye++) {
                const auto map=ScopeLens::Map(t.eyes[eye],s.eyes[0],20,magnification,tanHalf);
                const float offsets[][2]={{0,0},{.08f,0},{0,.06f},{-.1f,-.07f},{.05f,.12f}};
                for(auto& o:offsets) {
                    ++tried;
                    float p[3],q[3],u,v,su,sv,edge,pu,pv;Far(o[0],o[1],p);Far(o[0]/magnification,o[1]/magnification,q);
                    // The eye sees p; the lens there must show the scope picture's pixel of q
                    // (p's direction about the axis, its angle divided by the magnification).
                    if(Picture(t,eye,p,u,v)&&ScopeLens::LensUv(map,u,v,su,sv,edge)&&Picture(s,0,q,pu,pv)&&Near(su,pu,2e-3f)&&Near(sv,pv,2e-3f))++good;
                }
            }
            char what[160];std::snprintf(what,sizeof(what),"%gx: in both eyes the lens shows the scope picture's pixel for the magnified direction (%d of %d points)",magnification,good,tried);
            Check(good==tried,what);
            const auto map=ScopeLens::Map(t.eyes[1],s.eyes[0],20,magnification,tanHalf);
            float p[3],u,v,su,sv,edge;Far(0,0,p);
            Check(Picture(t,1,p,u,v)&&ScopeLens::LensUv(map,u,v,su,sv,edge)&&Near(su,.5f,1e-3f)&&Near(sv,.5f,1e-3f)&&edge<.01f,"the scope's axis is the lens centre");
            Far(.2f,0,p);
            Check(Picture(t,1,p,u,v)&&!ScopeLens::LensUv(map,u,v,su,sv,edge),"11 degrees off the axis is outside a 20-degree lens");
            Far(.17f,0,p);
            Check(Picture(t,1,p,u,v)&&ScopeLens::LensUv(map,u,v,su,sv,edge)&&edge>.9f&&edge<1.f&&su>.95f,"just inside the rim: near the picture's right edge");
        }
        float su,sv,edge;ScopeLens::LensMap behind{};behind.rows[0][0]=1;behind.rows[1][1]=1;behind.rows[2][2]=-1;behind.lensTan=1;behind.pictureScale=1;
        behind.tangents[0]=-1;behind.tangents[1]=1;behind.tangents[2]=1;behind.tangents[3]=-1;
        Check(!ScopeLens::LensUv(behind,.5f,.5f,su,sv,edge),"a ray pointing away from the scope is outside the lens");
    }
    // Rocket launcher: a flat screen 4 x 5.2 cm, 10 cm ahead on the axis. The picture is laid on
    // the plate (its taller side spans the whole picture) and does not move with the eye.
    {
        ScopeLens::LensMap m{};m.rows[0][0]=1;m.rows[1][1]=1;m.rows[2][2]=1;m.lensTan=1;m.pictureScale=1;
        m.tangents[0]=-1;m.tangents[1]=1;m.tangents[2]=1;m.tangents[3]=-1;
        m.window[0]=0;m.window[1]=0;m.window[2]=-.1f;m.window[3]=.02f;m.screenHalfHeight=.026f;
        float su,sv,edge;
        Check(ScopeLens::LensUv(m,.5f,.5f,su,sv,edge)&&Near(su,.5f,1e-5f)&&Near(sv,.5f,1e-5f)&&edge<1e-5f,"screen: straight ahead is the picture's centre");
        Check(ScopeLens::LensUv(m,.595f,.375f,su,sv,edge)&&Near(su,.5f+.5f*.019f/.026f,1e-4f)&&Near(sv,.5f-.5f*.025f/.026f,1e-4f)&&edge>.95f&&edge<1,"screen: a point near its upper right corner reads that part of the picture");
        Check(!ScopeLens::LensUv(m,.605f,.5f,su,sv,edge)&&!ScopeLens::LensUv(m,.5f,.36f,su,sv,edge),"screen: past its side or top is outside");
        auto moved=m;moved.window[0]=.01f; // the eye 1 cm to the left of the plate's axis
        Check(ScopeLens::LensUv(moved,.55f,.5f,su,sv,edge)&&Near(su,.5f,1e-4f),"screen: the plate's centre shows the picture's centre from an eye off to one side");
        const auto* r=ScopeLens::FindEyepiece(0x4b0a);
        Check(r&&r->halfHeight==6.96f&&r->radius==5.38f&&r->bone==0&&ScopeLens::FindEyepiece(0x4b0b)&&ScopeLens::FindEyepiece(0xf95c)&&ScopeLens::FindEyepiece(0x72a2)->halfHeight==0,
            "eyepiece table: the three rocket launchers are screens 10.76 x 13.92 on bone 0; the rifles are round");
    }
    // 7. Step 2c: the lens in the held gun's eyepiece.
    {
        // The eyepiece's place: the scope eye made from the muzzle (as the camera code does),
        // then EyepieceCentre, must be where the game's own world-to-tracking path
        // (ThrowAim::WorldToTracking, used for the throw marker) puts the model point
        // muzzle + x row0 + y row1 + z row2.
        auto t=Tracked();const float scale=300;
        const Matrix head=Camera(Q(.05f,.2f,-.3f,.9f),1000,-500,200);
        Matrix muzzle=CameraMath::Rotation(Q(.3f,-.1f,.2f,.9f));muzzle.m[12]=1100;muzzle.m[13]=-420;muzzle.m[14]=260;
        const Matrix rel=ScopeLens::Relative(WeaponCalibration::Camera(muzzle),head);
        const auto scope=ScopeLens::Eye(t,rel,scale,.05f);
        const ScopeLens::Eyepiece e{1,"test",{-11.73f,256.6f,31.15f},4.26f};
        const auto got=ScopeLens::EyepieceCentre(scope,e,scale);
        float w[3];for(int j=0;j<3;j++)w[j]=muzzle.m[12+j]+e.offset[0]*muzzle.m[j]+e.offset[1]*muzzle.m[4+j]+e.offset[2]*muzzle.m[8+j];
        const auto want=ThrowAim::WorldToTracking(w,head.m,{t.head.position.x,t.head.position.y,t.head.position.z},{t.head.orientation.x,t.head.orientation.y,t.head.orientation.z,t.head.orientation.w},scale);
        Check(Near(got.x,want.x,1e-4f)&&Near(got.y,want.y,1e-4f)&&Near(got.z,want.z,1e-4f),"eyepiece centre: the muzzle's axes and the game's world-to-tracking path agree (side, back and up offsets)");
        // The table.
        Check(ScopeLens::FindEyepiece(0x52b8)&&ScopeLens::FindEyepiece(0x52b8)->radius==3.28f&&ScopeLens::FindEyepiece(0x9a01)&&ScopeLens::FindEyepiece(0xd6b5)&&!ScopeLens::FindEyepiece(0x1ef1)&&!ScopeLens::FindEyepiece(~0u),"eyepiece table: scoped guns found, a pistol and no gun not");
        // Placement data: a drawn gun turned and moved by a skin matrix, drawn from a muzzle at
        // its marker with the gun's own axes. The glass offset read back is glass - marker, in
        // the same form as the table's offset, also when the gun is drawn larger.
        {
            Matrix skin=CameraMath::Rotation(Q(-.2f,.4f,.1f,.9f));skin.m[12]=900;skin.m[13]=-300;skin.m[14]=150;
            skin.m[3]=7;skin.m[7]=-3;skin.m[11]=5;skin.m[15]=11; // engine values in the fourth column are ignored
            const float marker[3]={0,-359.4f,24.3f};const auto* e=ScopeLens::FindEyepiece(0x72a2);
            bool ok=e&&e->bone==0;
            for(float s:{1.f,1.5f}) {
                Matrix sk=skin;for(int k=0;k<12;k++)if(k%4!=3)sk.m[k]*=s;
                Matrix muzzle=sk;for(int j=0;j<3;j++)muzzle.m[12+j]=marker[0]*sk.m[j]+marker[1]*sk.m[4+j]+marker[2]*sk.m[8+j]+sk.m[12+j];
                float o[3]{};ok=ok&&ScopeLens::GlassOffset(sk.m,e->glass,muzzle.m,o);
                for(int j=0;j<3;j++)ok=ok&&Near(o[j],e->glass[j]-marker[j],2e-3f);
            }
            Matrix flat{};float o[3];ok=ok&&!ScopeLens::GlassOffset(skin.m,e->glass,flat.m,o);
            Check(ok,"placement data: the drawn gun's glass, read relative to its muzzle, is glass minus marker at any position, turn and size; a degenerate muzzle is refused");
            // The table's bones and glass points: the snipers and crossbow on the gun's main
            // bone, the tranquilizer and laser rifle on bone 1; glass = marker + offset.
            Check(ScopeLens::FindEyepiece(0x52b8)->bone==0&&ScopeLens::FindEyepiece(0xd6b5)->bone==0&&ScopeLens::FindEyepiece(0x734d)->bone==1&&ScopeLens::FindEyepiece(0xb04e)->bone==1
                &&Near(ScopeLens::FindEyepiece(0x72a2)->glass[1]-ScopeLens::FindEyepiece(0x72a2)->offset[1],-359.4f,.05f),"eyepiece table: glass bones and points as measured from the meshes");
        }
        // Steadying: a gun turning about its up axis, 90 updates a second.
        {
            auto turn=[](float deg){const float h=deg*.5f/57.29578f;return Transport::Quaternion{0,std::sin(h),0,std::cos(h)};};
            const float dt=1.f/90;
            ScopeLens::Steady s;
            bool first=SameRotation(s.Update(turn(10),dt),turn(10));
            // Held still with a 0.2-degree, 9 Hz shake: the picture moves much less.
            float most=0;
            for(int i=0;i<450;i++){const float a=.2f*std::sin(2*3.14159265f*9*i*dt);const auto q=s.Update(turn(10+a),dt);if(i>180)most=std::max(most,std::fabs(ScopeLens::AngleDegrees(q,turn(10))));}
            Check(first&&most<.08f,"steadying: starts on the gun; a 0.2-degree 9 Hz shake moves the picture under 0.08 degrees");
            // Then a 2-degree move, held: settled within a second.
            for(int i=0;i<90;i++)s.Update(turn(12),dt);
            Check(ScopeLens::AngleDegrees(s.q,turn(12))<.05f,"steadying: a 2-degree move is followed within a second");
            // A 90-degree-a-second swing: the picture keeps up within 3 degrees.
            float lag=0;
            for(int i=0;i<90;i++){const auto q=s.Update(turn(12+90.f*(i+1)*dt),dt);lag=ScopeLens::AngleDegrees(q,turn(12+90.f*(i+1)*dt));}
            Check(lag<3,"steadying: a fast swing (90 degrees a second) lags under 3 degrees");
            // A pause longer than 0.2 s, or a reset, starts from the gun again.
            const bool gap=SameRotation(s.Update(turn(-40),.5f),turn(-40));
            s.Update(turn(-40),dt);s.Reset();
            Check(gap&&SameRotation(s.Update(turn(30),dt),turn(30)),"steadying: after a pause or a reset the picture starts on the gun");
        }
        // Enlargement and the picture's angle.
        Check(Near(ScopeLens::Enlargement(.3f,2.5f),1,1e-6f)&&Near(ScopeLens::Enlargement(.5f,2.5f),1,1e-6f)&&Near(ScopeLens::Enlargement(.1f,2.5f),2.5f,1e-6f)&&Near(ScopeLens::Enlargement(.05f,2.5f),2.5f,1e-6f)&&Near(ScopeLens::Enlargement(.2f,2.5f),1.75f,1e-6f),"enlargement: true size from 30 cm, full at 10 cm, halfway at 20 cm");
        Check(Near(ScopeLens::Enlargement(.1f,.5f),1,1e-6f)&&Near(ScopeLens::Enlargement(NAN,2.5f),1,1e-6f),"enlargement below 1 or an unknown distance counts as true size");
        Check(Near(ScopeLens::CoverDegrees({0,0,-.1f},.01f),2*std::atan(.105f)*57.29578f,1e-3f)&&ScopeLens::CoverDegrees({0,0,.1f},.01f)==20&&ScopeLens::CoverDegrees({0,0,-1},.0001f)==4,"picture angle covers the eyepiece with 5% to spare; 20 if it is behind; at least 4");
        // The window: an eye looking straight along the scope at an eyepiece 10 cm ahead, radius 1 cm.
        Transport::Eye eye{};eye.pose.orientation=Q(.1f,.2f,0,1);eye.pose.position={.3f,1.5f,-.2f};eye.left=-.5f;eye.right=.5f;eye.up=.5f;eye.down=-.5f;
        Transport::Eye sc=eye;sc.pose.position={1,1,1}; // the scope's own position does not matter, only its axes
        const auto ahead=CameraMath::Rotate(eye.pose.orientation,{0,0,-.1f});
        const ScopeLens::Window win{{eye.pose.position.x+ahead.x,eye.pose.position.y+ahead.y,eye.pose.position.z+ahead.z},.01f};
        const auto map=ScopeLens::Map(eye,sc,20,4,ScopeLens::TanHalf(20,4),win);
        auto UvFor=[&](float tx,float ty,float& u,float& v){u=(tx-std::tan(eye.left))/(std::tan(eye.right)-std::tan(eye.left));v=(ty-std::tan(eye.up))/(std::tan(eye.down)-std::tan(eye.up));};
        float u,v,su,sv,edge;UvFor(0,0,u,v);
        Check(ScopeLens::LensUv(map,u,v,su,sv,edge)&&Near(edge,0,1e-4f)&&Near(su,.5f,1e-4f)&&Near(sv,.5f,1e-4f),"eyepiece: looking at its centre along the scope's axis shows the picture's centre");
        UvFor(.095f,0,u,v);
        Check(ScopeLens::LensUv(map,u,v,su,sv,edge)&&Near(edge,.95f,1e-3f)&&su>.5f,"eyepiece: 9.5 mm right of its centre at 10 cm is inside, near the rim, right of the picture's centre");
        UvFor(0,.105f,u,v);
        Check(!ScopeLens::LensUv(map,u,v,su,sv,edge),"eyepiece: 10.5 mm above its centre is outside");
        // The same eyepiece 3 cm to the right of the eye's line: the lens moves with it, and
        // shows the direction of the ray (tangent .3), not the picture's centre.
        const auto side=CameraMath::Rotate(eye.pose.orientation,{.03f,0,-.1f});
        const ScopeLens::Window moved{{eye.pose.position.x+side.x,eye.pose.position.y+side.y,eye.pose.position.z+side.z},.01f};
        const auto map2=ScopeLens::Map(eye,sc,20,4,ScopeLens::TanHalf(20,4),moved);
        UvFor(0,0,u,v);Check(!ScopeLens::LensUv(map2,u,v,su,sv,edge),"eyepiece moved 3 cm right: straight ahead is no longer in it");
        UvFor(.3f,0,u,v);
        Check(ScopeLens::LensUv(map2,u,v,su,sv,edge)&&Near(edge,0,1e-3f)&&Near(su,.5f+.5f*.3f*map2.pictureScale,1e-3f),"eyepiece moved 3 cm right: its centre shows the ray's own direction, magnified");
        ScopeLens::Window behindEye{{eye.pose.position.x-ahead.x,eye.pose.position.y-ahead.y,eye.pose.position.z-ahead.z},.01f};
        const auto map3=ScopeLens::Map(eye,sc,20,4,ScopeLens::TanHalf(20,4),behindEye);
        bool none=true;for(float a=.05f;a<1;a+=.1f)for(float b=.05f;b<1;b+=.1f)none=none&&!ScopeLens::LensUv(map3,a,b,su,sv,edge);
        Check(none,"eyepiece behind the eye: no lens anywhere");
        const auto plain=ScopeLens::Map(eye,sc,20,4,ScopeLens::TanHalf(20,4));
        Check(plain.window[3]==0,"no eyepiece: the lens is the step 2b one");
    }
    return 0;
}
