#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Body-local coordinates use the model's axes. -Y is forward, Z is up.
// Work in game units, independently of the player's tracking-to-world scale.
namespace BodyView {
constexpr float rad=0.01745329252f;
struct V {
    float x{},y{},z{};
    V operator+(V a)const{return {x+a.x,y+a.y,z+a.z};}
    V operator-(V a)const{return {x-a.x,y-a.y,z-a.z};}
    V operator*(float a)const{return {x*a,y*a,z*a};}
};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float len(V v){return std::sqrt(dot(v,v));}
inline bool valid(V v){return dot(v,v)<1.e14f;}
inline V unit(V v,V fallback={1,0,0}){float l=len(v);return l>.0001f?v*(1/l):fallback;}
inline float ramp(float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}
inline V lerp(V v,V w,float t){return v+(w-v)*t;}
struct Frame {
    V x{1,0,0},y{0,1,0},z{0,0,1},p{};
    V rotate(V v)const{return x*v.x+y*v.y+z*v.z;}
    V apply(V v)const{return p+rotate(v);}
    V local(V v)const{return {dot(v,x),dot(v,y),dot(v,z)};}
    V undo(V v)const{return local(v-p);}
    Frame at(V pivot,V to)const{return {x,y,z,to-rotate(pivot)};}
    Frame relative(const Frame& f)const{return {local(f.x),local(f.y),local(f.z),undo(f.p)};}
    bool rigid()const{
        return valid(p)&&std::abs(dot(x,x)-1)<.03f&&std::abs(dot(y,y)-1)<.03f&&
            std::abs(dot(z,z)-1)<.03f&&std::abs(dot(x,y))<.02f&&
            std::abs(dot(x,z))<.02f&&std::abs(dot(y,z))<.02f&&dot(cross(x,y),z)>.96f;
    }
};
inline Frame pitch(float a){
    float c=std::cos(a),s=std::sin(a);
    return {{1,0,0},{0,c,s},{0,-s,c},{}};
}
inline Frame basis(V aim,V normal){
    V x=unit(aim),y=unit(cross(normal,x),unit(cross(std::abs(x.z)<.9f?V{0,0,1}:V{0,1,0},x)));
    return {x,y,cross(x,y),{}};
}
inline Frame align(V a,V b,V normal,V newNormal){
    auto u=basis(a,normal),v=basis(b,newNormal);
    float scale=len(b)/std::max(.01f,len(a));
    v.x=v.x*scale;
    return {v.rotate(u.local({1,0,0})),v.rotate(u.local({0,1,0})),v.rotate(u.local({0,0,1})),{}};
}
inline Frame swing(V a,V b){
    V n=unit(cross(a,b),basis(a,{0,0,1}).z);
    return align(a,b,n,n);
}
inline V roll(V v,V axis,float a){
    return v*std::cos(a)+cross(axis,v)*std::sin(a)+axis*(dot(axis,v)*(1-std::cos(a)));
}
struct Input {
    Frame world; // eye XY, floor Z and torso yaw, shared by both eyes
    V player;
    float height{},down{};
    uint64_t tick{},frame{};
    uintptr_t owner{};
    Frame palms[2],chest;
};
struct Foot {V world{},from{};bool planted=true;float lift{};};
struct Gait {
    uintptr_t owner{};
    uint64_t tick{},frame{};
    V last{},direction{};
    Foot foot[2];
    float phase{},speed{};
    V ankle[2]{};
    float rollAngle[2]{};
    void step(const Input& in,float low,const V* hip){
        if(in.tick==tick&&owner==in.owner&&frame==in.frame)return;
        const float dt=in.tick>=tick?float(in.tick-tick)*.001f:0;
        V delta=in.player-last;delta.z=0;
        bool reset=owner!=in.owner||dt>.15f||!tick||len(delta)>3200*dt+24||
                   std::abs(last.z-in.player.z)>110;
        if(reset){speed=phase=0;direction={};}
        else if(dt>0){
            const float rate=std::min(1.f,dt*18);
            float v=std::min(2700.f,len(delta)/dt);
            speed+=(v-speed)*rate;
            if(v>40)direction=unit(lerp(direction,unit(delta),rate));
        }
        tick=in.tick;frame=in.frame;last=in.player;owner=in.owner;
        const float moving=ramp((speed-100)/370),fast=ramp((speed-1750)/550);
        const float period=.67f-.137f*fast;
        phase=std::fmod(phase+dt/period*moving,1.f);
        const V travel=in.world.local(direction);
        for(int j=0;j<2;++j){
            auto& f=foot[j];
            const float sign=j?1.f:-1.f;
            float t=std::fmod(phase+.5f*j,1.f);
            V home{40*sign,14+100*low+16*fast,38.373f};
            const float stride=std::min(118.f-33*low,speed*period*.22f);
            const float contact=.55f-.17f*fast;
            if(reset||moving<.01f){
                f={in.world.apply(home),{},true,0};
                t=0;
            }
            V next=home+travel*(moving*stride);
            next.x=sign*std::clamp(sign*next.x,21.f,116.f);
            V a=in.world.undo(f.world);
            float reach=len(a-hip[j]);
            const bool released=sign*a.x<19||sign*a.x>136||reach>289||reach<107;
            if(f.planted&&moving>.01f&&(t>=contact||released)){
                f.planted=false;f.from=f.world;
            }
            if(!f.planted){
                const float w=ramp((t-contact)/(1-contact));
                if(t<contact){
                    // Transfer support early on a lateral step instead of crossing the legs.
                    f.planted=true;a=next;f.world=in.world.apply(a);
                }else{
                    a=lerp(in.world.undo(f.from),next,w);
                    a.z=home.z+4*w*(1-w)*(39-26*low)*moving;
                }
            }else a.z=home.z;
            a.x=sign*std::clamp(sign*a.x,19.f,136.f);
            a=lerp(home,a,moving);
            float heel=12*(1-ramp(t/.14f)),toe=(50-23*low)*ramp((t-.12f)/.35f);
            float angle=(heel-toe)*(1-ramp((t-contact)/(.99f-contact)))+12*ramp((t-.93f)/.07f);
            rollAngle[j]=rad*angle*moving*(-travel.y);
            ankle[j]=a;
        }
    }
};
struct Arm {V shoulder,elbow,wrist,normal;float fold;};
struct Pose {
    Frame bone[223];
    Arm arm[2];
    V hip[2],knee[2],foot[2];
    float low{},look{};
};
inline V pole(V axis,V hint){
    V d=hint-axis*dot(hint,axis);
    return unit(d,basis(axis,{0,1,0}).y);
}
inline float pointSegment(V p,V a,V b){
    V d=b-a;return len(p-(a+d*std::clamp(dot(p-a,d)/std::max(dot(d,d),.01f),0.f,1.f)));
}
inline float clearance(V a,V b,V c,V d){
    const V u=b-a,v=d-c,w=a-c;
    float x=dot(u,u),y=dot(u,v),z=dot(v,v),e=dot(u,w),f=dot(v,w);
    float s=std::clamp((y*f-z*e)/std::max(.0001f,x*z-y*y),0.f,1.f);
    float t=std::clamp((y*s+f)/std::max(z,.0001f),0.f,1.f);
    return pointSegment(c+v*t,a,b);
}
inline float penalty(float x){return x>0?x*x:0.f;}
inline bool solve(const V* bind,const Input& in,Gait& gait,unsigned mode,Pose& out){
    if(mode<1||mode>2||!in.owner||!in.world.rigid()||!in.chest.rigid()||
       !valid(in.player)||!(in.height>165&&in.height<710)||!std::isfinite(in.down))return false;
    for(auto& m:in.palms)if(!m.rigid())return false;
    const float low=out.low=mode==2?ramp((555-in.height)/296.39f):0;
    out.look=mode==2?ramp((in.down-40)/38)*(1-ramp((low-.17f)/.65f)):0;
    V core{0,0,in.height-587.326f};
    Frame spine[6];
    const V chain[]={{0,4.4386f,330.898f},bind[13],bind[14],bind[15],bind[16],bind[18],{0,0,587.326f}};
    if(mode==2){
        const float lean=3+5*ramp((gait.speed-1750)/550);
        const float upright[]={.65f,.9f,1,.9f,.45f,0},down[]={65,92,78,58,30,26};
        V end{0,10*out.look,in.height-10*(1-low)};
        for(int i=5;i>=0;--i){
            spine[i]=pitch(rad*(lean*upright[i]*(1-low)+down[i]*low));
            end=end-spine[i].rotate(chain[i+1]-chain[i]);
            spine[i]=spine[i].at(chain[i],end);
        }
    }else for(auto& s:spine)s.p=core;
    for(auto& b:out.bone)b=spine[3];
    out.bone[2]=spine[0];out.bone[13]=spine[1];out.bone[14]=spine[2];
    for(int i=16;i<=18;i++)out.bone[i]=spine[4];
    out.bone[18]=spine[5];
    for(int i=162;i<223;i++)out.bone[i]=spine[2];
    for(int j=0;j<2;j++)out.hip[j]=spine[0].apply(bind[3+j*5]);
    if(mode==2)gait.step(in,low,out.hip);
    for(int j=0;j<2;j++){
        const float sign=j?1.f:-1.f;
        const int s=j?96:125,e=s+3,h=s+5;
        const Frame palm=in.world.relative(in.palms[j]);
        auto& a=out.arm[j];a.wrist=palm.apply(bind[h]);
        const V c=spine[3].apply(bind[s-1]),natural=spine[3].apply(bind[s]);
        V base=natural-c,goal=a.wrist-c;
        float upper=len(bind[e]-bind[s]),lower=len(bind[h]-bind[e]);
        if(!(upper>70&&upper<100&&lower>70&&lower<100))return false;
        const float r=len(base),g=len(goal);
        const float angle=std::acos(std::clamp(dot(unit(base),unit(goal)),-1.f,1.f));
        const float arc=std::acos(std::clamp((g*g+r*r-penalty(upper+lower-5))/std::max(.001f,2*g*r),-1.f,1.f));
        a.shoulder=c+roll(base,unit(cross(base,goal),{0,0,1}),std::clamp(angle-arc,0.f,28*rad));
        const float d=len(a.wrist-a.shoulder),scale=std::max(1.f,d/((upper+lower)*.995f));
        if(!(scale<=1.15f))return false;
        V axis=unit(a.wrist-a.shoulder,{0,-1,0}),down=unit({.5f*sign,.25f,-1});
        V bend=pole(axis,down);
        const float along=.5f*d+(upper*upper-lower*lower)*scale*scale/(2*std::max(d,15.f));
        const float depth=std::sqrt(std::max(0.f,penalty(upper*scale)-along*along));
        const float blend=ramp((d-8)/28);
        auto elbow=[&](float angle0){
            V aim=unit(axis*along+roll(bend,axis,sign*angle0)*depth,down);
            return a.shoulder+unit(lerp(down,aim,blend),down)*(upper*scale-.5f*(upper-lower)*(1-blend));
        };
        a.elbow=elbow(0);
        if(mode==2){
            const int leg=3+5*j;
            V hip=out.hip[j],ankle=gait.ankle[j];
            float u=len(bind[leg+1]-bind[leg]),v=len(bind[leg+2]-bind[leg+1]);
            if(!(u>125&&u<155&&v>140&&v<170))return false;
            const float dz=hip.z-ankle.z;
            if(dz>=u+v-1)return false;
            const float dy=std::sqrt(std::max(0.f,penalty(u+v-1)-dz*dz-penalty(std::abs(ankle.x-hip.x))));
            ankle.y=std::clamp(ankle.y,hip.y-dy,hip.y+dy);
            const float dyMin=std::sqrt(std::max(0.f,107.f*107-dz*dz-penalty(std::abs(ankle.x-hip.x))));
            if(dyMin>0)ankle.y=std::min(ankle.y,hip.y-dyMin);
            V dir=unit(ankle-hip);float dist=len(ankle-hip);
            if(!(dist>80&&dist<u+v))return false;
            const float span=(dist*dist+u*u-v*v)/(2*dist);
            V mid=hip+dir*span;
            V kneeDir=pole(dir,{sign*.19f*low,-1,0});
            float radius=std::sqrt(std::max(0.f,u*u-span*span));
            const float outward=cross(dir,kneeDir).x*sign<0?-1.f:1.f;
            auto knee=[&](float angle0){return mid+roll(kneeDir,dir,outward*angle0)*radius;};
            V k=knee(rad*26*low);
            // Reproject around the two IK circles. The best poles retain both limb lengths.
            for(int pass=0;pass<2;++pass){
                float best=1.e10f;
                for(int off=-36;off<=60;off+=12){
                    V b=elbow(rad*off);
                    float cost=.0015f*off*off+.07f*penalty(57-sign*b.x)+
                        .22f*penalty(59-clearance(a.wrist,b,k,hip))+.30f*penalty(62-len(b-k));
                    if(cost<best){a.elbow=b;best=cost;}
                }
                best=1.e10f;
                for(int off=-34;off<=34;off+=2){
                    V q=knee(rad*(26+off)*low);
                    float closest=std::min(clearance(a.wrist,a.elbow,q,hip),clearance(a.wrist,a.elbow,q,ankle));
                    float cost=penalty(58-closest)+.95f*penalty(65-len(q-a.elbow))+
                        30*penalty(27-sign*q.x)+30*penalty(sign*q.x-115)+
                        30*penalty(65-q.z)+.035f*off*off;
                    if(cost<best){k=q;best=cost;}
                }
            }
            if(sign*k.x<5)return false;
            out.knee[j]=k;out.foot[j]=ankle;
            const V left{1,0,0};
            out.bone[leg]=align(bind[leg+1]-bind[leg],k-hip,left,left).at(bind[leg],hip);
            out.bone[leg+1]=align(bind[leg+2]-bind[leg+1],ankle-k,left,left).at(bind[leg+1],k);
            out.bone[leg+2]=pitch(-gait.rollAngle[j]).at(bind[leg+2],ankle);
            out.bone[leg+3]=out.bone[leg+2];
            out.bone[leg+4]=out.bone[leg]; // upper-leg helper
        }
        V u=bind[e]-bind[s],v=bind[h]-bind[e],u1=a.elbow-a.shoulder,v1=a.wrist-a.elbow;
        const V guard=unit(cross(u1,{0,-1,0}));
        V normal=unit(lerp(guard,unit(cross(u1,v1),guard),blend),guard);
        Frame top=align(u,u1,cross(u,v),normal).at(bind[s],a.shoulder);
        Frame turn=swing(palm.rotate(v),v1);
        Frame bottom=Frame{turn.rotate(palm.x),turn.rotate(palm.y),turn.rotate(palm.z),{}}.at(bind[h],a.wrist);
        out.bone[s-1]=swing(bind[s]-bind[s-1],a.shoulder-c).at(bind[s-1],c);
        for(int m=s;m<e;m++)out.bone[m]=top;
        out.bone[e]=bottom;
        for(int m=h-1;m<=h+16;m++)out.bone[m]=palm;
        for(int m=h+17;m<=h+22;m++)out.bone[m]=bottom;
        a.fold=1-ramp((d-50)/70);
        V n=unit(lerp({-.56f*sign,1,.15f},a.shoulder-a.wrist,ramp((d-4)/31)));
        a.normal=unit(n-unit(u1)*(dot(n,unit(u1))*.91f*(1-ramp((d-4)/31))));
    }
    return true;
}
}
