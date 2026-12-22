#pragma once
#include "CarryAttachment.h"
#include "InteractionCurl.h"
#include <mutex>

// One fit at pickup, in a common right/left palm frame. No scene queries or input.
namespace CarriedBoxGrip {
using namespace ModelHandAlignment;
using InteractionCurl::Q;
using InteractionCurl::Axis;
using InteractionCurl::Turn;
using InteractionCurl::Mul;
constexpr double unit=.316; // native model units per mm in the reference hand measurements
struct Shape {
    V centre{},size{};
    Q rotation{};
    bool box{};
};
struct Bend {double root{},middle{},end{};};
struct Thumb {double swing{},bend{},middle{},end{},across{};};
struct Fit {
    Bend fingers[4]{}; // index to little finger
    Thumb thumb{};
    float offset{}; // native model units along the physical palm normal
    bool left{},human{};
    bool valid()const{return offset>0;}
};
inline V Row(const Matrix& m,int i){return {m.m[4*i],m.m[4*i+1],m.m[4*i+2]};}
struct Box {
    V axis[3]{},half{},contact{};
    // Point relative to the picked spot, in the hand's finger/thumb/inward axes.
    double clearance(V p)const {
        double outside=0,inside=-1e6;
        for(int j=0;j<3;j++){
            double a=std::abs(contact[j]+Dot(axis[j],p))-half[j];
            inside=std::max(inside,a);
            if(a>0)outside+=a*a;
        }
        return inside<=0?inside:std::sqrt(outside);
    }
    bool read(const Shape& shape,const Matrix& hand,const float* point,bool left){
        if(!shape.box||!point||!CarryAttachment::Rigid(hand))return false;
        const auto& q=shape.rotation;
        double norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        if(!std::isfinite(norm)||std::abs(norm-1)>.002)return false;
        auto rotation=CameraMath::Rotation(InteractionCurl::NormalizeQ(q));
        const V delta=Scale(Sub({point[0],point[1],point[2]},shape.centre),1/unit);
        half=Scale(shape.size,.5/unit);
        for(int i=0;i<3;i++){
            if(!std::isfinite(half[i])||half[i]<20||half[i]>1000)return false;
            auto a=Row(rotation,i);
            contact[i]=Dot(delta,a);
            if(!std::isfinite(contact[i]))return false;
            // HeadWorld has already changed the sign of the grip's Y and Z.
            axis[i]={Dot(a,Row(hand,1)),Dot(a,Row(hand,2)),Dot(a,Row(hand,0))*(left?1:-1)};
        }
        // A surface hit must be on this box, with solid material on the palm side.
        if(std::abs(clearance({}))>8)return false;
        for(int i=0;i<3;i++){
            // A spot can lie on two faces. The facing one must lead into the box.
            if(std::abs(std::abs(contact[i])-half[i])<=8 &&
               (contact[i]<0?axis[i][2]:-axis[i][2])>.55)return true;
        }
        return false;
    }
};

// Rest-frame landmarks measured on the common 162/223-joint bind pose.
// Each segment has a centre line with a skin allowance. Keep the actual mesh
// out of the grab path. The renderer uses its own full-precision bind pivots.
struct Chain {V root,middle,end,pad;};
constexpr Chain digits[]{
    {{50.7,36.1,1.5},{88.1,41.6,10.9},{116.9,45.8,18.1},{137,47,24}},
    {{52.6,13.3,-1.1},{97.8,17.6,8.8},{135.1,21.1,16.9},{156,22,23}},
    {{53.1,-8.6,-1.9},{98.5,-7.3,6.1},{131.4,-6.4,12},{153,-6,17}},
    {{50.7,-31.1,1.5},{85.4,-31.0,9.5},{110.5,-31,15.3},{131,-31,21}},
    {{-33.8,25.2,9.6},{-1,53.6,23.7},{23.5,70.3,38.9},{41,79,48}}
};
using Rotations=std::array<Q,3>;
inline Rotations FingerPose(unsigned i,Bend b){
    auto axis=Cross(Sub(digits[i].end,digits[i].root),{0,0,1});
    return {Axis(axis,b.root),Axis(axis,b.middle),Axis(axis,b.end)};
}
inline Rotations ThumbPose(Thumb t){
    const V x{1,0,0},y{0,-1,0};
    Q root=Mul(Axis(y,t.bend),Axis(x,t.swing));
    auto back=CameraMath::Inverse(root);
    V local=Turn(back,y);
    return {root,Mul(Axis(Turn(back,x),t.across),Axis(local,t.middle)),Axis(local,t.end)};
}
struct Contact {
    double minGap{},tipGap{};
    double cost()const {
        const double intrusion=std::min(0.,minGap-.3),gap=tipGap-.9;
        return 36*intrusion*intrusion+std::min(625.,gap*gap);
    }
};
inline Contact Check(const Box& box,unsigned index,const Rotations& pose,double offset,bool human){
    const auto& f=digits[index];
    const bool thumb=index==4;
    // The unaugmented mesh has shorter distal pads, especially on the little finger.
    static constexpr V skinPads[]={{136,46,23.5},{155,22,19.5},{145,-6,15},{124,-30,17.5},{41,81,48}};
    V a=Sub(f.root,{0,0,offset});
    V b=Add(a,Turn(pose[0],Sub(f.middle,f.root)));
    Q r=Mul(pose[0],pose[1]);
    V c=Add(b,Turn(r,Sub(f.end,f.middle)));
    Q distal=Mul(r,pose[2]);
    V d=Add(c,Turn(distal,Sub(human?skinPads[index]:f.pad,f.end)));
    auto middle=[](V x,V y){return Scale(Add(x,y),.5);};
    double tip=std::min(box.clearance(d)-(thumb?10:7.5),box.clearance(middle(c,d))-(thumb?12:8));
    if(thumb){
        for(V p:{V{49,77,48},V{30,67,53},V{42,79,58},V{28,72,55}})
            tip=std::min(tip,box.clearance(Add(c,Turn(distal,Sub(p,f.end)))));
    }
    double gap=std::min({tip,box.clearance(c)-(thumb?12:8),
        box.clearance(middle(b,c))-(thumb?13:10),box.clearance(b)-(thumb?14:10),
        box.clearance(middle(a,b))-(thumb?(human?19:17):13)});
    if(thumb){
        // The rounded proxies overestimate lateral thickness when turned
        // onto the side. The web below uses separate skin measurements.
        if(pose[0].x>.28f||std::abs(pose[1].x)>.17f){gap+=1.9;tip+=1.9;}
        // The web is weighted between the palm and both thumb joints. A
        // single rigid pad misses the folded skin on narrow or sloping rims.
        auto web=[&](V p,double root,double mid){
            auto x=Add(a,Turn(pose[0],Sub(p,f.root)));
            auto y=Add(b,Turn(r,Sub(p,f.middle)));
            V q=Scale(Sub(p,{0,0,offset}),1-root-mid);
            gap=std::min(gap,box.clearance(Add(q,Add(Scale(x,root),Scale(y,mid)))));
        };
        if(human){
            web({17.7,51.8,17.3},.26,.47);
            web({15.4,55.8,12.8},.25,.63);
            web({16.4,46.5,24.4},.29,.25);
            web({19.2,50.5,15.6},.29,.34);
            web({-5.9,28.1,35.8},.21,0);
            web({-10.4,54.4,38.5},.33,.67);
        }else{
            web({14,44.3,17.9},.71,0);
            web({14,43.3,23},.68,0);
            web({10.4,42.1,30.5},.62,0);
            web({9.2,34.5,29.8},.34,0);
        }
    }
    return {gap,tip};
}
inline Fit Choose(const Shape& shape,const Matrix& hand,const float* surface,bool left,bool human){
    Box box;
    if(!box.read(shape,hand,surface,left))return {};
    // Include the heel and the thumb web, which extend beyond the grip origin.
    const V palm[]={{-84,-7,34.6},{-81,-32,23},{-66,27,25},{-26,25,34.5},{-12,34,human?38.:32.},
        {-19,-38,20},{14,38,27},{50,32,human?21.:15.},{50,-28,15},{18,-30,22},{0,0,28},
        {-45,-7,28},{-55,-2,32},{-65,-16,30},{-54,-14,30},{-70,11,28},{-35,0,28},
        {51,-5,17},{51,-12,17},{43,34,18},{42,6,18},{-82,9,30},{-48,-4,30},{-2,-27,24}};
    // Leave room for the thumb web if the near rim fits between thumb and fingers.
    const bool oppose=box.clearance({-16,0,28})>5&&box.clearance({16,0,28})< -4;
    double z=oppose?(human?46.:44.):(human?39.:36.);
    for(;z<=60;z+=2){
        bool clear=true;
        for(auto p:palm)if(box.clearance(Sub(p,{0,0,z}))<.5){clear=false;break;}
        if(human&&clear)for(V p:{V{-105,-32,24},V{-108,2,30},V{-101,23,24}})
            if(box.clearance(Sub(p,{0,0,z}))<.5){clear=false;break;}
        if(clear)break;
    }
    if(z>60)return {};
    Fit fit;fit.left=left;fit.human=human;
    unsigned pads=0;
    double gaps[4]{};
    for(unsigned i=0;i<4;i++){
        double best=1e9;Contact chosen{};
        // Start with a brace. Bend over a reachable rim only if the pad can
        // actually land there without driving an earlier bone into the box.
        for(int k=-19;k<=36;k++)for(int variation:{-1,0,1}){
            const double bend=std::clamp(k*2.+variation*16.,0.,84.);
            Bend a{double(k),bend,.56*bend};
            auto c=Check(box,i,FingerPose(i,a),z,human);
            double cost=c.cost()+.002*(k-9)*(k-9)+.2*variation*variation;
            if(cost<best){best=cost;fit.fingers[i]=a;chosen=c;}
        }
        if(chosen.minGap< -2)return {};
        gaps[i]=chosen.tipGap;
        if(chosen.tipGap<=9)++pads;
    }
    if(pads<2)return {};
    // Let an unsupported finger follow its closest supported neighbour.
    // Never displace a pad that already has a contact of its own.
    for(int i=0;i<4;i++)if(gaps[i]>15){
        int neighbour=-1;
        for(int j=0;j<4;j++)if(gaps[j]<=9&&(neighbour<0||std::abs(j-i)<std::abs(neighbour-i)))neighbour=j;
        if(neighbour<0)continue;
        const auto& b=fit.fingers[neighbour];
        Bend a{std::min(31.,b.root*.85+3),std::min(64.,b.middle*.8+8),std::min(36.,b.end*.8+4)};
        auto c=Check(box,i,FingerPose(i,a),z,human);
        if(c.minGap>1&&c.tipGap<gaps[i]+6)fit.fingers[i]=a;
    }
    double best=1e9;Contact thumb{};
    auto consider=[&](Thumb a){
        auto c=Check(box,4,ThumbPose(a),z,human);
        // Prefer a thumb on the opposite side over an apparently close tip
        // that is actually perched just above the corner.
        double cost=c.cost()+.00045*(a.swing*a.swing+a.bend*a.bend);
        if(oppose)cost+=.022*((a.swing-46)*(a.swing-46)+(a.bend-39)*(a.bend-39));
        else if(a.across>0&&box.clearance({30,70,28})>4)cost-=8;
        if(cost<best){best=cost;fit.thumb=a;thumb=c;}
    };
    for(int swing=-24;swing<=52;swing+=4)for(int bend=-16;bend<=44;bend+=4)
        consider({double(swing),double(bend),bend>24?-8.:0.,bend>24?-6.:0.,0});
    for(int side:{24,30,36,42})consider({-5,-6,12,4,double(side)});
    consider(human?Thumb{-5,-5,14,0,30}:Thumb{-5,-9,7,8,36});
    if(oppose){
        consider({45,41,-10,-6,0});
        consider({50,37,-5,-6,0});
    }
    if(thumb.minGap< -2||thumb.tipGap>19)return {};
    fit.offset=float(z*unit);
    return fit;
}
inline void Place(const Fit& fit,const Matrix& hand,Matrix& object){
    const float d=fit.left?fit.offset:-fit.offset;
    for(int j=0;j<3;j++)object.m[12+j]+=d*hand.m[j];
}
inline InteractionCurl::Definition Definition(const Fit& fit,const Matrix& frame,const InteractionCurl::Definition& base,double amount){
    auto pose=base;pose.lateThumb=false;
    // A rotation axis is an axial vector. The canonical right-hand basis
    // reverses parity. Use model side here, physical side in Place.
    bool left=pose.palm==101;
    auto joint=[&](Q local){
        V axis=Add(Add(Scale(Row(frame,1),-local.x),Scale(Row(frame,2),-local.y)),
                   Scale(Row(frame,0),left?local.z:-local.z));
        if(!left)axis=Scale(axis,-1);
        return Q{float(axis[0]),float(axis[1]),float(axis[2]),local.w};
    };
    for(unsigned i=0;i<4;i++){
        auto a=FingerPose(i,fit.fingers[i]);
        for(unsigned j=0;j<3;j++)pose.target[9-i*3+j]=joint(a[j]);
    }
    auto a=ThumbPose(fit.thumb);
    // Let the opposing thumb go around the lip during both pickup and release.
    if(fit.thumb.bend>24&&amount>0)
        a[0]=Mul(Axis({0,-1,1},18*std::sin(amount*3.14159265)/amount),a[0]);
    for(int j=0;j<3;j++)pose.target[12+j]=joint(a[j]);
    return pose;
}

// Only copied values cross from the game update to the render thread. A new
// grab cannot inherit the previous owner's fit, even on the same hand.
struct Display {
    std::mutex mutex;
    Fit fit{};
    uint64_t placed{},start{};
    void publish(const Fit& applied,uint64_t now,uint64_t grab){
        std::lock_guard lock(mutex);
        fit=applied;placed=now;start=grab;
    }
    Fit read(uint64_t now,uint64_t grab,bool left,bool human){
        std::lock_guard lock(mutex);
        if(!placed||now<placed||now-placed>125||start!=grab||left!=fit.left||human!=fit.human)return {};
        return fit;
    }
};
struct Transition {
    Fit last{};
    uint64_t tick{},frame{};
    float amount{};
    float step(uint64_t now,uint64_t scene,const Fit& next,bool allowed,bool left,bool human){
        if(!allowed){*this={};return 0;}
        if(last.left!=left||last.human!=human||now<tick||now-tick>250)*this={};
        if(next.valid())last=next;
        if(!last.valid())return 0;
        if(!tick||scene!=frame){
            const float dt=tick?float(std::min<uint64_t>(now-tick,40)):0;
            amount=std::clamp(amount+(next.valid()?dt/145.f:-dt/115.f),0.f,1.f);
            tick=now;frame=scene;
        }
        if(!next.valid()&&amount==0)last={};
        return amount*amount*(3-2*amount);
    }
};
}
