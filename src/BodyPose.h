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
inline Frame rotateAbout(const Frame& f,V axis,float angle){
    return {roll(f.x,axis,angle),roll(f.y,axis,angle),roll(f.z,axis,angle),{}};
}
struct Input {
    Frame world; // eye XY, floor Z and horizontal view, shared by both eyes
    V roomX{1,0,0}; // horizontal tracking-space axis after virtual turning only
    V player;
    float height{},down{};
    uint64_t tick{},frame{};
    uintptr_t owner{};
    Frame palms[2],chest;
};
inline float turn(V from,V to){return std::atan2(cross(from,to).z,dot(from,to));}
inline float angleDelta(float a){return std::atan2(std::sin(a),std::cos(a));}
struct Posture {
    uintptr_t owner{};
    unsigned mode{};
    uint64_t tick{},frame{};
    V player{},anchor{},roomX{},bend[2]{};
    V priorHand[2]{},priorReach[2]{};
    float priorGuide[2]{},momentum[2]{};
    float facing{},dt{},give[2]{},relief[2]{};
    Frame body;
    bool advance(const V* bind,const Input& in,unsigned selection){
        if(!valid(in.roomX)||std::abs(dot(in.roomX,in.roomX)-1)>.01f||std::abs(in.roomX.z)>.01f)return false;
        if(owner==in.owner&&mode==selection&&frame==in.frame&&tick==in.tick){dt=0;return true;}
        dt=in.tick>=tick?float(in.tick-tick)*.001f:0;
        const bool reset=owner!=in.owner||mode!=selection||!tick||in.tick<tick||dt>.20f||
                         len(in.player-player)>3200*dt+110;
        const V up{0,0,1};
        const float head=turn(in.roomX,in.world.x);
        V span=in.palms[1].apply(bind[101])-in.palms[0].apply(bind[130]);
        float level=std::abs(span.z);span.z=0;
        const float hands=turn(in.roomX,span);
        // Separated, roughly level wrists can corroborate a physical turn. A
        // glance, a crossed hand or a single reach should not steer the hips.
        const float agree=ramp((len(span)-74)/45)*(1-ramp((level-38)/75))*
                          (1-ramp((std::abs(angleDelta(hands-head))/rad-10)/25));
        if(reset){
            facing=angleDelta(head+agree*angleDelta(hands-head));
            if(std::abs(head)<65*rad)facing*=1-ramp((65-std::abs(head)/rad)/25);
            bend[0]=bend[1]={};dt=0;
        }else{
            const float gaze=angleDelta(head-facing),arms=angleDelta(hands-facing);
            float follow=std::copysign(std::max(0.f,std::abs(gaze)-72*rad),gaze);
            if(arms*gaze>0){
                float together=std::copysign(std::min(std::abs(gaze),std::abs(arms)),gaze);
                float bias=agree*ramp((std::abs(together)/rad-5)/13);
                follow+=(together-follow)*bias;
            }
            facing=angleDelta(facing+std::clamp(follow*(1-std::exp(-9*dt)),-dt*180*rad,dt*180*rad));
        }
        // Estimate the neck pivot, not the position between the eyes. Keep
        // small residual tracking motion out of the feet. Follow room walking
        // in player-relative coordinates without delaying stick locomotion.
        body.x=roll(in.roomX,up,facing);body.y=cross(up,body.x);
        // The folded spine already pushes the shoulders rearward. Compensate
        // along the torso, keeping the neck pivot active during crouched looks.
        float crouch=selection==2?ramp((555-in.height)/296.39f):0;
        V target=in.world.p-in.player+(in.world.y-body.y*crouch)*31.f;
        if(reset||std::abs(turn(roomX,in.roomX))>2*rad)anchor=target;
        else {
            V delta=target-anchor;
            float distance=len(delta);
            if(distance>4)anchor=anchor+delta*(1-std::min(4.f+(distance-4)*std::exp(-26*dt),10.f)/distance);
        }
        body.p=in.player+anchor;
        player=in.player;owner=in.owner;tick=in.tick;frame=in.frame;roomX=in.roomX;mode=selection;
        return body.rigid();
    }
};
struct Foot {V world{},from{};bool planted=true;float lift{};};
struct Gait {
    Posture posture;
    uintptr_t owner{};
    uint64_t tick{},frame{};
    V last{},direction{};
    Foot foot[2];
    float phase{},speed{};
    V ankle[2]{};
    float rollAngle[2]{};
    V stoppingFrom[2]{};
    float stoppingRoll[2]{},elapsed{};
    int firstFoot{};
    bool walking{},settling{};
    void step(const Input& in,float low,const V* hip){
        if(in.tick==tick&&owner==in.owner&&frame==in.frame)return;
        const float dt=in.tick>=tick?float(in.tick-tick)*.001f:0;
        V delta=in.player-last;delta.z=0;
        bool reset=owner!=in.owner||dt>.15f||!tick||len(delta)>3200*dt+24||
                   std::abs(last.z-in.player.z)>110;
        const float observed=dt>0?len(delta)/dt:speed;
        if(reset){speed=phase=0;direction={};walking=settling=false;}
        else if(dt>0){
            const float rate=std::min(1.f,dt*18);
            float v=std::min(2700.f,observed);
            speed+=(v-speed)*rate;
            if(v>40)direction=unit(lerp(direction,unit(delta),rate));
        }
        tick=in.tick;frame=in.frame;last=in.player;owner=in.owner;
        // Preserve the last support point when the stick returns to neutral.
        // Land the raised foot first, then bring the other one in with a step.
        if(!reset&&walking&&observed<80){
            firstFoot=ankle[1].z>ankle[0].z?1:0;
            for(int j=0;j<2;j++){
                stoppingFrom[j]=ankle[j];stoppingRoll[j]=rollAngle[j];
            }
            elapsed=0;settling=true;walking=false;
        }
        if(settling&&observed>145)settling=false;
        if(settling){
            elapsed+=dt;
            speed=0;
            for(int j=0;j<2;j++){
                V home{j?40.f:-40.f,14+100*low,38.373f};
                const float progress=ramp((elapsed-(j==firstFoot?0.f:.24f))/.32f);
                const float lift=std::min(14.f,len(stoppingFrom[j]-home)*.19f);
                ankle[j]=lerp(stoppingFrom[j],home,progress);
                ankle[j].z+=4*progress*(1-progress)*lift;
                rollAngle[j]=stoppingRoll[j]*(1-progress);
                foot[j]={in.world.apply(ankle[j]),{},true,0};
            }
            if(elapsed>=.56f){settling=false;phase=0;}
            return;
        }
        const float moving=ramp((speed-100)/370),fast=ramp((speed-1750)/550);
        walking=moving>.01f;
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
// The contact edge of the two meshes is behind the tracked hand bone.
constexpr float wristDepth=11.4f;
struct Arm {V shoulder,elbow,wrist,normal,joint;float fold,give,relief,guide;};
struct Pose {
    Frame world;
    Frame bone[223];
    Arm arm[2];
    V hip[2],knee[2],foot[2];
    float low{},look{},rise{};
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
inline bool solve(const V* bind,Input in,Gait& gait,unsigned mode,Pose& out){
    if(mode<1||mode>2||!in.owner||!in.world.rigid()||!in.chest.rigid()||
       !valid(in.player)||!(in.height>165&&in.height<710)||!std::isfinite(in.down))return false;
    for(auto& m:in.palms)if(!m.rigid())return false;
    auto& posture=gait.posture;
    if(!posture.advance(bind,in,mode))return false;
    in.world=out.world=posture.body;
    const float low=out.low=mode==2?ramp((555-in.height)/296.39f):0;
    out.look=mode==2?ramp((in.down-40)/38)*(1-ramp((low-.17f)/.65f)):0;
    // The original skeleton's top reference is above the eyes. In a standing
    // pose fit the pelvis to the feet instead of pulling it down from there.
    const float uprightFit=ramp((in.height-430)/115);
    V core{0,0,in.height-587.326f+26*uprightFit};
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
    if(mode==2){
        for(int j=0;j<2;j++)out.hip[j]=spine[0].apply(bind[3+5*j]);
        gait.step(in,low,out.hip);
        // Fit the common pelvis to the shorter available vertical span. Leave
        // some flexion, preserve both leg lengths and absorb brief camera rises.
        float ceiling=1000,standing=1000;
        for(int j=0;j<2;j++){
            const int leg=3+j*5;
            const float thigh=len(bind[leg+1]-bind[leg]),shin=len(bind[leg+2]-bind[leg+1]);
            V delta=out.hip[j]-gait.ankle[j];
            const float xy=std::min(80.f*80.f,delta.x*delta.x+delta.y*delta.y);
            float span=std::sqrt(std::max(0.f,thigh*thigh+shin*shin+2*thigh*shin*std::cos(16*rad)-xy));
            ceiling=std::min(ceiling,span-delta.z);
            // A swinging foot can lower the pelvis to stay in reach. Compute
            // a second ceiling with both feet planted under the player.
            V home=out.hip[j]-V{j?40.f:-40.f,14+100*low,38.373f};
            float level=std::sqrt(std::max(0.f,span*span+xy-home.x*home.x-home.y*home.y));
            standing=std::min(standing,level-home.z);
        }
        const float shift=std::min(ceiling,std::min(41.f,ceiling*uprightFit));
        const float neutral=std::min(standing,std::min(41.f,standing*uprightFit));
        const float absorb=std::clamp((neutral-shift)*.8f,-14.f,14.f)*(1-ramp(low*3));
        out.rise=std::max(0.f,shift+absorb);
        for(int i=0;i<6;i++)spine[i].p.z+=shift+absorb*std::min(1.f,i/3.f);
    }
    for(auto& b:out.bone)b=spine[3];
    out.bone[2]=spine[0];out.bone[13]=spine[1];out.bone[14]=spine[2];
    for(int i=16;i<=18;i++)out.bone[i]=spine[4];
    out.bone[18]=spine[5];
    for(int i=162;i<223;i++)out.bone[i]=spine[2];
    for(int j=0;j<2;j++)out.hip[j]=spine[0].apply(bind[3+j*5]);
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
        // Let the shoulder slide on the ribcage for the last part of a reach.
        // Never move the controller target or relax the excessive-reach guard.
        V reach=a.wrist-a.shoulder;
        a.shoulder=a.shoulder+unit(reach)*std::clamp((len(reach)-upper-lower+3)*.72f,0.f,13.f);
        // A forward reach carries the shoulder blade around the chest.
        // Use wrist position so rolling the hand cannot lift the shoulder.
        const V forward{0,-1,0};
        a.shoulder=a.shoulder+forward*(13.f*ramp((-reach.y-104)/54)*ramp((len(reach)-124)/52)*(1-low));
        // At the end of a forward reach a hand pointing back to the chest
        // needs room for the elbow. Protract the clavicle along the reach,
        // without lifting it or using head direction.
        const V facing=unit(palm.rotate(bind[h]-bind[e]));
        const float extend=ramp((-reach.y-119)/43)*ramp((len(reach)-128)/32)*(1-low);
        const float returned=ramp((.50f-dot(unit(reach),facing))/.85f);
        const V outwardHand=unit({-facing.x,2.f*facing.y-2.5f,0},forward);
        a.shoulder=a.shoulder+outwardHand*(17*extend*returned);
        const float d=len(a.wrist-a.shoulder),scale=std::max(1.f,d/((upper+lower)*.995f));
        if(!(scale<=1.15f))return false;
        V axis=unit(a.wrist-a.shoulder,{0,-1,0}),down=unit({.5f*sign,.25f,-1});
        V bend=pole(axis,down);
        const float along=.5f*d+(upper*upper-lower*lower)*scale*scale/(2*std::max(d,15.f));
        const float depth=std::sqrt(std::max(0.f,penalty(upper*scale)-along*along));
        // The elbow can swivel on a circle about the shoulder-to-wrist line.
        // Estimate wrist strain with the elbow at its torso-relative rest pole.
        // A roll about the hand axis does not change the backward direction.
        const V hint=unit(palm.rotate(bind[e]-bind[h]));
        const V back=unit(bend*depth-axis*(d-along));
        const float strain=ramp((.80f-dot(back,hint))/1.18f);
        const float lateral=dot(axis,cross(bend,hint));
        // Avoid choosing an arbitrary side when the projected hint vanishes
        // or points exactly opposite. Fade as the arm straightens.
        const float guide=std::atan2(lateral,std::max(.45f,dot(bend,hint)));
        float aimAngle=guide*(.18f+.70f*strain)*ramp((depth-8)/22)*ramp((d-28)/43);
        // Approximate the clothed torso by an oval running down the spine.
        // Let the elbow pass in front of the chest. Keep the two sides apart.
        const V ribs=spine[3].apply(bind[15]-V{0,12,0});
        const V upright=spine[3].z;
        auto clearanceAt=[&](V b){
            const V v=b-ribs;
            const V r=v-upright*std::clamp(dot(v,upright),-132.f,20.f);
            return len({r.x,r.y*1.25f,r.z})-69.f;
        };
        // Follow the hand relative to the reach, so a head turn alone
        // cannot trigger the tuck. Yield to knee clearance in a deep crouch.
        const float outward=sign*(axis.y*hint.x-axis.x*hint.y);
        const float tuck=ramp((outward-.36f)/.36f)*ramp((-sign*hint.x-.29f)/.25f)*
            ramp((depth-8)/18)*ramp((d-36)/42)*(1-ramp((low-.35f)/.45f));
        // Retain the relaxed elbow direction for ordinary grips.
        const float center=sign*(a.shoulder.x+axis.x*along);
        const float start=center+sign*bend.x*depth;
        const float end=center+sign*roll(bend,axis,aimAngle).x*depth;
        if(end<start)aimAngle*=std::clamp((start-57)/std::max(.01f,start-end),0.f,1.f);
        if(tuck>0){
            // Prefer a tucked upper arm and a straighter wrist. Average nearby
            // solutions to prevent snapping at a change of preferred angle.
            float sum=0,weighted=0,minimum=1.e9f;
            for(int k=-16;k<=16;k++){
                const float turn=k*6.f*rad;
                V b=a.shoulder+axis*along+roll(bend,axis,turn)*depth;
                const float gap=clearanceAt(b);
                const float cost=.005f*penalty(gap-1)+.08f*penalty(3-gap)+
                    .15f*penalty(19-sign*b.x)+.0008f*penalty(b.z-a.shoulder.z+10)+
                    9.f*(1-dot(unit(b-a.wrist),hint))+.14f*turn*turn;
                if(cost<minimum){
                    const float r=std::exp(.75f*(cost-minimum));
                    sum*=r;weighted*=r;minimum=cost;
                }
                float w=std::exp(.75f*(minimum-cost));
                sum+=w;weighted+=turn*w;
            }
            aimAngle+=(weighted/sum-aimAngle)*tuck;
        }
        // Use the two hand landmarks separately. The hand can turn palm up
        // around the shaft, but has less freedom to bend across the knuckles
        // than to bend toward or away from the palm.
        const V knuckles=(bind[h+1]+bind[h+4]+bind[h+7]+bind[h+10])*.25f;
        const V line=unit(palm.rotate(knuckles-bind[h]));
        const V edge=palm.rotate(bind[h+1]-bind[h+10]);
        const V sideAxis=unit(edge-line*dot(line,edge));
        const V plane=palm.rotate(unit(cross(bind[e]-bind[s],bind[h]-bind[e])));
        const V jointLine=unit(lerp(hint,line*(-1.f),.56f));
        const float close=ramp((166-d)/36)*ramp((low-.08f)/.35f)*
                          ramp((79-std::abs(a.wrist.x))/34);
        const float around=close*ramp((hint.z+.05f)/.6f)*ramp((.18f-dot(back,hint))/.68f);
        const float available=ramp((depth-9)/22)*ramp((d-30)/48);
        const float load=ramp((.94f-dot(back,hint))/.72f);
        const float correction=available*(.45f+.55f*load)*(1-.5f*ramp(low*2));
        const float dt=posture.dt;
        const float travel=len(hint-posture.priorHand[j])+len(reach-posture.priorReach[j])/110;
        const float speed=travel/std::max(.004f,dt);
        const bool hadGuide=len(posture.priorHand[j])>.5f&&len(posture.bend[j])>.5f;
        // Two elbow positions can fit the same hand. Discourage switching
        // sides on a small tilt, but release this preference on a fast turn.
        const float stability=hadGuide?12.f*(1-ramp((speed-1.f)/4.f)):0.f;
        if(correction>0){
            float sum=0,weighted=0,minimum=1.e9f;
            for(int k=-16;k<=16;k++){
                const float theta=k*6.f*rad;
                const V b=a.shoulder+axis*along+roll(bend,axis,theta)*depth;
                const V fore=unit(b-a.wrist);
                const float across=std::abs(dot(fore,sideAxis));
                const float change=std::abs(theta-posture.priorGuide[j]);
                // Estimate roll before committing to an elbow. Carry the
                // hand's reference normal onto the candidate forearm by
                // the shortest rotation and compare with the elbow plane.
                const V n=unit(cross(b-a.shoulder,fore*(-1.f)));
                const float match=dot(plane,n)-dot(plane,fore)*dot(hint,n)/
                                  std::max(.06f,1+dot(hint,fore));
                const float cost=24*penalty(-.15f-match)+60*penalty(across-.48f)+
                    stability*penalty(change-20*rad)+.68f*penalty(std::abs(theta-aimAngle))+
                    (8+8*load)*(1-dot(fore,jointLine))+15*penalty(across-.27f)+
                    .12f*penalty(-clearanceAt(b))+.065f*penalty(21-sign*b.x)+
                    .001f*penalty(b.z-a.shoulder.z+8)+.004f*tuck*penalty(clearanceAt(b)-2);
                if(cost<minimum){
                    const float weight=std::exp(cost-minimum);
                    sum*=weight;weighted*=weight;minimum=cost;
                }
                const float w=std::exp(minimum-cost);
                sum+=w;weighted+=theta*w;
            }
            aimAngle+=correction*(weighted/sum-aimAngle);
        }
        aimAngle+=(sign*100.f*rad-aimAngle)*around;
        // Keep a pure twist in the forearm. Reconsider the preferred elbow
        // as soon as the hand points elsewhere or the reach changes.
        if(hadGuide){
            // Limit a change of preferred side to the motion that motivated
            // it. A few degrees at the hand cannot demand a half-turn.
            const float delta=(aimAngle-posture.priorGuide[j])*ramp((speed-.025f)/.28f);
            // A second solve at the same tick cannot advance the swivel.
            aimAngle=posture.priorGuide[j]+(dt>0?std::clamp(delta,-travel,travel):0.f);
        }
        posture.priorGuide[j]=a.guide=aimAngle;
        posture.priorHand[j]=hint;posture.priorReach[j]=reach;
        bend=roll(bend,axis,aimAngle);
        // Carry the preceding bend around the new shoulder-to-wrist axis.
        // Near a straight downward reach the projected hint can flip by 180
        // degrees. Retain the previous direction there and ease back elsewhere.
        const V previous=posture.bend[j];
        V carried=previous-axis*dot(previous,axis);
        const bool history=len(carried)>.05f;
        if(history){
            carried=unit(carried);
            const float strength=ramp((len(cross(axis,down))-.05f)/.36f);
            float delta=std::atan2(dot(axis,cross(carried,bend)),dot(carried,bend));
            bend=roll(carried,axis,delta*strength);
        }
        const float blend=ramp((d-8)/28);
        // Match the rate of the current hand movement. A slow constant
        // swivel cap lets a fast turn finish long before the elbow arrives.
        // Retain a short record of a deliberate sweep across an easing
        // endpoint. A discontinuity in tracking must not accelerate it.
        float fast=ramp((speed-1.35f)/3.9f)*(1-ramp((travel-.30f)/.38f));
        if(history)fast=std::max(fast,posture.momentum[j]*std::exp(-9*dt));
        posture.momentum[j]=fast;
        const float limit=dt*rad*(140+450*fast);
        auto direction=[&](float angle0){
            V target=roll(bend,axis,sign*angle0);
            if(!history)return target;
            float delta=std::atan2(dot(axis,cross(carried,target)),dot(carried,target));
            // Small tilts can stay at the wrist without pulling the elbow
            // after them. Allow the collision pass to move it immediately.
            const float active=std::max({ramp((std::abs(delta)/rad-9)/12),ramp((speed-.85f)/1.55f),
                                         ramp(std::abs(angle0)/.15f),fast});
            const float rate=28+8*active+42*fast;
            if(speed<.025f&&fast<.01f&&angle0==0&&std::abs(delta)<12*rad)return carried;
            const float step=std::min(limit,.29f*travel+active*limit);
            return roll(carried,axis,std::clamp(delta*(1-std::exp(-rate*dt)),-step,step));
        };
        auto elbow=[&](float angle0,bool candidate=false){
            const V pole0=candidate?roll(bend,axis,sign*angle0):direction(angle0);
            V aim=unit(axis*along+pole0*depth,down);
            return a.shoulder+unit(lerp(down,aim,blend),down)*(upper*scale-.5f*(upper-lower)*(1-blend));
        };
        float swivel=0;
        a.elbow=elbow(0);
        if(mode==2){
            const int leg=3+5*j;
            V hip=out.hip[j],ankle=gait.ankle[j];
            float u=len(bind[leg+1]-bind[leg]),v=len(bind[leg+2]-bind[leg+1]);
            if(!(u>125&&u<155&&v>140&&v<170))return false;
            const float dz=hip.z-ankle.z;
            if(dz>=u+v-1)return false;
            const float lateral=std::sqrt(std::max(0.f,penalty(u+v-1)-dz*dz));
            ankle.x=std::clamp(ankle.x,hip.x-lateral,hip.x+lateral);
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
                auto score=[&](float off){
                    // Compare destinations before applying the motion limit.
                    // Clipped candidates can otherwise exchange places while still.
                    const V b=elbow(rad*off,true);
                    const float sideCost=(1-tuck)*((1-correction)*penalty(57-sign*b.x)+correction*penalty(-clearanceAt(b)))+
                        tuck*(penalty(21-sign*b.x)+penalty(-clearanceAt(b)));
                    const float cost=.0015f*off*off+.07f*sideCost+
                        .22f*penalty(59-clearance(a.wrist,b,k,hip))+.30f*penalty(62-len(b-k));
                    if(cost<best){swivel=off;best=cost;}
                };
                for(int off=-36;off<=60;off+=12)score(float(off));
                for(float step:{6.f,3.f,1.5f,.75f}){
                    const float center=swivel;
                    if(center-step>=-36)score(center-step);
                    if(center+step<=60)score(center+step);
                }
                a.elbow=elbow(rad*swivel);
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
        posture.bend[j]=direction(rad*swivel);
        V u=bind[e]-bind[s],v=bind[h]-bind[e],u1=a.elbow-a.shoulder,v1=a.wrist-a.elbow;
        // Keep the palm pose intact. Bring the forearm up to the moving
        // hand rim, so that both sides bend around the same point.
        const V handLine=unit(palm.rotate(v)),shaft=unit(v1);
        const V hinge=cross(handLine,shaft);
        const float angleAtHand=std::atan2(len(hinge),dot(handLine,shaft));
        const float share=std::min(.40f*angleAtHand,10*rad)*(1-ramp((angleAtHand/rad-155)/25));
        out.bone[h-1]=rotateAbout(palm,unit(hinge),share).at(bind[h],a.wrist);
        a.joint=a.wrist-unit(out.bone[h-1].rotate(v))*wristDepth;
        // The hand bone sits inside the palm. Refit the elbow to the
        // actual joint while retaining the upper arm radius. Taper off
        // at a straight reach and around the knee clearance solution.
        const V toJoint=a.joint-a.shoulder;
        const V directionToJoint=unit(toJoint);
        const float upperSq=dot(u1,u1);
        const float projection=dot(u1,directionToJoint);
        const V away=u1-directionToJoint*projection;
        const float span=len(toJoint);
        const float foreLength=lower-wristDepth;
        const float exact=(upperSq+span*span-foreLength*foreLength)/(2*std::max(1.f,span));
        const float adjust=.63f*ramp((len(away)-5)/30)*ramp((span-30)/45)*(1-ramp(low*3))*
                           (.16f+.84f*ramp((-reach.y-110)/40));
        const float next=projection+adjust*std::max(0.f,std::min(exact,std::sqrt(upperSq)*.996f)-projection);
        if(next>projection){
            u1=directionToJoint*next+unit(away)*std::sqrt(std::max(0.f,upperSq-next*next));
            a.elbow=a.shoulder+u1;
            v1=a.wrist-a.elbow;
        }
        const V guard=unit(cross(u1,{0,-1,0}));
        V normal=unit(lerp(guard,unit(cross(u1,v1),guard),blend),guard);
        Frame top=align(u,u1,cross(u,v),normal).at(bind[s],a.shoulder);
        const V lowerAxis=unit(a.joint-a.elbow);
        Frame turn=swing(handLine,lowerAxis);
        Frame bottom=Frame{turn.rotate(palm.x),turn.rotate(palm.y),turn.rotate(palm.z),{}}.at(bind[h],a.wrist);
        out.bone[s-1]=swing(bind[s]-bind[s-1],a.shoulder-c).at(bind[s-1],c);
        // Let the upper arm turn a little and unwind the forearm at the
        // elbow. Limit change across the signed half-turn boundary.
        const V ref=unit(cross(u,v)),from=unit(top.rotate(ref)),to=unit(bottom.rotate(ref));
        const float twist=std::atan2(dot(lowerAxis,cross(from,to)),dot(from,to));
        auto response=[&](float& state,float fraction,float cap,float rate){
            const float target=std::clamp(twist*fraction,-cap*rad,cap*rad);
            const float step=posture.dt*rate*rad;
            return state=history?state+std::clamp(target-state,-step,step):target;
        };
        a.give=response(posture.give[j],.20f,15,110);
        a.relief=response(posture.relief[j],.52f,54,300);
        for(int m=s;m<e;m++){
            const float amount=m==s+1?.25f:m==s+2?.85f:1.f;
            out.bone[m]=rotateAbout(top,unit(u1),amount*a.give).at(bind[s],a.shoulder);
        }
        bottom=rotateAbout(bottom,lowerAxis,-a.relief).at(bind[e],a.elbow);
        out.bone[e]=bottom;
        for(int m=h;m<=h+16;m++)out.bone[m]=palm;
        for(int m=h+17;m<=h+22;m++)out.bone[m]=bottom;
        a.fold=1-ramp((d-50)/70);
        V n=unit(lerp({-.56f*sign,1,.15f},a.shoulder-a.wrist,ramp((d-4)/31)));
        a.normal=unit(n-unit(u1)*(dot(n,unit(u1))*.91f*(1-ramp((d-4)/31))));
    }
    return true;
}
}
