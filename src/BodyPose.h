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
    double motionSeconds{}; // Captured with the camera. Frame and tick can both repeat.
    bool repeated(double seconds,uint64_t priorFrame,uint64_t priorTick)const{
        return motionSeconds>0&&seconds>0?motionSeconds==seconds:frame==priorFrame&&tick==priorTick;
    }
    float elapsed(double seconds,uint64_t priorTick)const{
        return motionSeconds>0&&seconds>0?float(motionSeconds-seconds):
            tick>=priorTick?float(tick-priorTick)*.001f:0.f;
    }
    float gripBlend{};
    float heightOffset{}; // world units already applied to eyes and tracked hands
};
inline float turn(V from,V to){return std::atan2(cross(from,to).z,dot(from,to));}
inline float angleDelta(float a){return std::atan2(std::sin(a),std::cos(a));}
struct Posture {
    uintptr_t owner{};
    unsigned mode{};
    uint64_t tick{},frame{};
    double motionSeconds{};
    V player{},anchor{},roomX{},bend[2]{};
    V priorHand[2]{},priorReach[2]{};
    float priorGuide[2]{},momentum[2]{};
    float facing{},dt{},palmRoll[2]{},shaftRoll[2]{};
    float chestTurn{};
    bool hasRoll[2]{};
    Frame body;
    bool advance(const V* bind,const Input& in,unsigned selection){
        if(!valid(in.roomX)||std::abs(dot(in.roomX,in.roomX)-1)>.01f||std::abs(in.roomX.z)>.01f)return false;
        if(owner==in.owner&&mode==selection&&in.repeated(motionSeconds,frame,tick)){dt=0;return true;}
        dt=in.elapsed(motionSeconds,tick);
        motionSeconds=in.motionSeconds;
        const bool reset=owner!=in.owner||mode!=selection||!tick||in.tick<tick||dt<0||dt>.20f||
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
            bend[0]=bend[1]={};dt=0;chestTurn=0;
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
        float crouch=ramp((555-in.height)/296.39f);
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
struct Foot {V world{},from{};bool planted=true;float remaining{};};
struct Gait {
    Posture posture;
    uintptr_t owner{};
    uint64_t tick{},frame{};
    V last{},direction{};
    double motionSeconds{};
    Foot foot[2];
    float phase{},speed{},stepTime{},leanSpeed{};
    float lastDistance{},lastTime{},paused{};
    V kneePole[2]{};
    V ankle[2]{};
    float rollAngle[2]{};
    V stoppingFrom[2]{};
    float stoppingRoll[2]{},elapsed{};
    int firstFoot{};
    bool walking{},settling{};
    void step(const Input& in,float low,const V* hip){
        if(owner==in.owner&&in.repeated(motionSeconds,frame,tick)){stepTime=0;return;}
        const float dt=in.elapsed(motionSeconds,tick);
        // Accumulate distance until the clock actually advances.
        if(tick&&owner==in.owner&&dt==0&&in.tick>=tick){stepTime=0;return;}
        motionSeconds=in.motionSeconds;
        V delta=in.player-last;delta.z=0;
        bool reset=owner!=in.owner||dt<0||dt>.15f||!tick||len(delta)>3200*dt+24||
                   std::abs(last.z-in.player.z)>110;
        const float observed=dt>0?len(delta)/dt:speed;
        stepTime=reset?0.f:dt;
        if(reset){
            speed=phase=0;direction={};walking=settling=false;
            lastDistance=lastTime=paused=0;
            kneePole[0]=kneePole[1]={};
        }
        else if(dt>0){
            const float rate=std::min(1.f,dt*18);
            // Some animations repeat a position, then deliver two frames
            // of travel at once. Average before clipping the speed.
            const float v=(lastDistance+len(delta))/(lastTime+dt);
            lastDistance=len(delta);lastTime=dt;
            speed+=(std::min(2700.f,v)-speed)*rate;
            if(observed>40)direction=unit(lerp(direction,unit(delta),rate));
        }
        tick=in.tick;frame=in.frame;last=in.player;owner=in.owner;
        // Preserve the last support point when the stick returns to neutral.
        // Land the raised foot first, then bring the other one in with a step.
        const float held=paused;
        paused=!reset&&walking&&observed<80?paused+dt:0;
        if(paused>0&&paused<.019f)return;
        if(paused>0){
            firstFoot=ankle[1].z>ankle[0].z?1:0;
            for(int j=0;j<2;j++){
                stoppingFrom[j]=ankle[j];stoppingRoll[j]=rollAngle[j];
            }
            elapsed=0;settling=true;walking=false;
        }
        // Do not discard a half-finished step on a slow restart.
        if(settling&&observed>=80&&speed>145)settling=false;
        if(settling){
            elapsed+=dt;
            // Speed continues to decay so the spine can ease out of a sprint.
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
        const float previous=phase;
        // Include a held frame here so a landing never gets skipped.
        phase=std::fmod(phase+(dt+held)/period*moving,1.f);
        const V travel=in.world.local(direction);
        // Shorten ground contact at running speed. The foot must leave
        // the floor while the trailing leg can still reach it.
        const float span=std::min(75.f-22*low,speed*period*.25f);
        const float contact=std::min(.50f,2*span/std::max(1.f,speed*period));
        for(int j=0;j<2;++j){
            auto& f=foot[j];
            const float sign=j?1.f:-1.f;
            const float t=std::fmod(phase+.5f*j,1.f);
            const bool landing=t<std::fmod(previous+.5f*j,1.f);
            V home{40*sign,14+100*low,38.373f};
            if(reset||!walking){
                if(reset)ankle[j]=home;
                else ankle[j]=lerp(ankle[j],home,std::min(1.f,dt*9));
                f={in.world.apply(ankle[j]),{},true,0};
                rollAngle[j]=reset?0:rollAngle[j]*std::max(0.f,1-dt*12);
                continue;
            }
            V next=home+travel*(moving*span);
            next.x=sign*std::clamp(sign*next.x,21.f,106.f);
            V a=in.world.undo(f.world);
            a.z=home.z;
            const bool release=sign*a.x<19||sign*a.x>114||len(a-hip[j])>289;
            if(f.planted&&(t>=contact||release)){
                // Start at the last actual ankle position, even if the leg
                // ran out of reach before its normal lift-off phase.
                f.planted=false;f.from=ankle[j];f.remaining=1-t;
            }
            float swing=0;
            if(!f.planted){
                swing=landing?1.f:ramp(1-(1-t)/f.remaining);
                a=lerp(f.from,next,swing);
                a.z+=4*swing*(1-swing)*(39-26*low)*moving;
            }
            a.x=sign*std::clamp(sign*a.x,19.f,114.f);
            // A reversal can move the next target by a whole stride.
            // Land where the foot reached, then keep that contact fixed.
            const V change=a-ankle[j];
            const float distance=len(change);
            const float allowed=std::max(850.f,speed*1.12f)*dt;
            if(distance>allowed)a=ankle[j]+change*(allowed/distance);
            if(landing){
                // Keep the horizontal landing point. A late change of
                // direction may still leave a little height to descend.
                f={in.world.apply({a.x,a.y,home.z}),{},true,0};
            }
            const float angle=12-58*std::sin(rad*180*swing);
            const float rollTarget=rad*angle*moving*(-travel.y);
            rollAngle[j]+=std::clamp(rollTarget-rollAngle[j],-480*rad*dt,480*rad*dt);
            ankle[j]=a;
        }
    }
};
// The contact edge of the two meshes is behind the tracked hand bone.
// Shift the last metal band 1.5 mm toward the palm at default scale.
// The tracked hand and the center of wrist rotation stay put.
constexpr float wristAdvance=.45f,wristDepth=11.4f-wristAdvance;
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
    // Solve at native proportions. Preserve tracked wrist positions, physical
    // head travel and floor-relative gait. Shape fits the lower mesh afterwards.
    if(in.heightOffset){
        if(!std::isfinite(in.heightOffset)||std::abs(in.heightOffset)>170)return false;
        in.height-=in.heightOffset;
        for(auto& hand:in.palms)hand.p.z-=in.heightOffset;
    }
    if(mode<1||mode>2||!in.owner||!in.world.rigid()||!in.chest.rigid()||
       !valid(in.player)||!(in.height>165&&in.height<710)||!std::isfinite(in.down))return false;
    for(auto& m:in.palms)if(!m.rigid())return false;
    auto& posture=gait.posture;
    if(!posture.advance(bind,in,mode))return false;
    in.world=out.world=posture.body;
    const float low=out.low=ramp((555-in.height)/296.39f);
    out.look=ramp((in.down-40)/38)*(1-ramp((low-.17f)/.65f));
    // The original skeleton's top reference is above the eyes. In a standing
    // pose fit the pelvis to the feet instead of pulling it down from there.
    const float uprightFit=ramp((in.height-430)/115);

    Frame spine[6];
    const V chain[]={{0,4.4386f,330.898f},bind[13],bind[14],bind[15],bind[16],bind[18],{0,0,587.326f}};
    {
        // The hip fit precedes the foot update. Use the same speed for
        // every request for this camera pose, including a second eye.
        if(in.owner!=gait.owner)gait.leanSpeed=0;
        else if(!in.repeated(gait.motionSeconds,gait.frame,gait.tick))gait.leanSpeed=gait.speed;
        const float lean=3+5*ramp((gait.leanSpeed-1750)/550);
        const float upright[]={.65f,.9f,1,.9f,.45f,0},down[]={65,92,78,58,30,26};
        V end{0,10*out.look,in.height-10*(1-low)};
        for(int i=5;i>=0;--i){
            spine[i]=pitch(rad*(lean*upright[i]*(1-low)+down[i]*low));
            end=end-spine[i].rotate(chain[i+1]-chain[i]);
            spine[i]=spine[i].at(chain[i],end);
        }
    }
    {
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
    // When both hands hold one weapon, a side reach turns the upper
    // chest. Use the placed palms, never the gaze or the controller roll.
    const float brace=ramp(in.gripBlend);
    float targetTurn=0;
    if(brace>0){
        const V pivot=spine[3].apply((bind[125]+bind[96])*.5f);
        const V rear=in.world.undo(in.palms[0].apply(bind[130]))-pivot;
        const V front=in.world.undo(in.palms[1].apply(bind[101]))-pivot;
        const V reach=(front+rear)*.5f;
        const float bearing=std::atan2(reach.x,std::max(12.f,-reach.y));
        // A long grip puts the support shoulder forward. A close grip
        // allows some sideways aim before the chest needs to turn.
        const float spread=std::clamp((len(front)-len(rear))/72.f,-1.f,1.f);
        const float freeArc=19*rad;
        const float offset=freeArc*std::tanh(bearing/freeArc)*(1-std::abs(spread))+25*rad*spread;
        targetTurn=brace*ramp((len({reach.x,reach.y,0})-32)/52)*
            std::clamp(bearing-offset,-65*rad,65*rad);
    }
    // The game can drop the support hand in one update when sprint
    // starts. Unwind the chest without delaying release of either hand.
    const float step=posture.dt*440*rad;
    if(len(posture.bend[0])<.5f)posture.chestTurn=targetTurn;
    else posture.chestTurn+=std::clamp(targetTurn-posture.chestTurn,-step,step);
    if(posture.chestTurn!=0){
        for(int k=1;k<=5;k++){
            const float weight=k==1?.28f:k==2?.63f:1.f;
            spine[k]=rotateAbout(spine[k],{0,0,1},posture.chestTurn*weight).at(chain[k],spine[k].apply(chain[k]));
        }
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
        if(brace>0){
            // Only advance the shoulder for a reach that needs it. A
            // hand brought back to the chest naturally folds the elbow.
            const V target=a.wrist-natural;
            const V placed=natural+unit(target)*std::clamp(len(target)-upper-lower+2,0.f,31.f);
            a.shoulder=lerp(a.shoulder,placed,brace);
        }
        const float d=len(a.wrist-a.shoulder),scale=std::max(1.f,d/((upper+lower)*.995f));
        if(!(scale<=1.15f))return false;
        V axis=unit(a.wrist-a.shoulder,{0,-1,0}),down=unit({.5f*sign,.25f,-1});
        // At the side the reach can circle the usual downward reference,
        // turning its projection through a full revolution. In + Arms carry
        // the bend from a forward, lowered reach by the shortest rotation.
        // Keep the original reference for forward and deep rear reaches.
        if(mode==1&&brace<1){
            const float hang=ramp((axis.y+.52f)/.40f)*ramp((.25f-axis.z)/.64f)*
                             (1-ramp((axis.y-.5f)/.45f))*(1-brace);
            if(hang>0){
                const V base=unit({0,-1,-.5f}),rest=unit({sign*.56f,.5f,-1});
                const V moved=rest-(axis+base)*(dot(axis,rest)/(1+dot(axis,base)));
                down=unit(lerp(down,moved,hang));
            }
        }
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
        const float reachStep=len(reach-posture.priorReach[j])/110;
        const float handStep=len(hint-posture.priorHand[j]);
        const float travel=handStep+reachStep;
        const float speed=travel/std::max(.004f,dt);
        const bool hadGuide=len(posture.priorHand[j])>.5f&&len(posture.bend[j])>.5f;
        // Two elbow positions can fit the same hand. Discourage switching
        // sides on a small tilt, but release this preference on a fast turn.
        const float stability=hadGuide?12.f*(1-ramp((speed-1.f)/4.f)):0.f;
        // Score tuck, wrist angle and torso clearance in one pass.
        if(correction>0&&brace<1){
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
                    .001f*penalty(b.z-a.shoulder.z+8)+.035f*tuck*penalty(clearanceAt(b)-2);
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
            // A second solve of the same camera pose cannot advance the swivel.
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
        // Estimate how much bend would remain with the previous elbow.
        // An ordinary bend can stay at the palm. A reach can move the
        // elbow right away. Give a deep or sideways bend help gradually.
        const V fixed=unit(axis*(d-along)-unit(carried)*depth);
        const float bendAngle=std::acos(std::clamp(dot(fixed,line),-1.f,1.f))/rad;
        const float tilt=std::abs(std::asin(std::clamp(dot(fixed,sideAxis),-1.f,1.f)))/rad;
        const float follow=std::max(ramp((bendAngle-44)/24),ramp((tilt-27)/18));
        const float moving=ramp((speed-.25f)/1.1f);
        const float swivelStep=moving*(2*reachStep+follow*(1.5f*handStep+.8f*limit*fast));

        // With a support grip, let the elbow hang below and outside
        // the reach line. Free-hand roll no longer steers the upper arm.
        V supported{};
        if(brace>0){
            const V side=spine[3].x*sign;
            V lateral=cross(V{0,0,1},axis)*sign;
            const float horizontal=len(lateral);
            lateral=pole(axis,lerp(side,unit(lateral,side),ramp((horizontal-.12f)/.38f)));
            const V below=cross(lateral,axis)*sign;
            // Give a folded arm more room outside the ribcage.
            const float flare=(20+8*ramp((156-d)/76))*rad;
            supported=lateral*std::sin(flare)+below*std::cos(flare);
        }
        auto direction=[&](float angle0){
            if(history&&dt==0&&in.motionSeconds>0)return carried;
            V target=roll(bend,axis,sign*angle0);
            if(!history||brace>=1)return unit(lerp(target,supported,brace),target);
            float delta=std::atan2(dot(axis,cross(carried,target)),dot(carried,target));
            const float rate=30+48*fast;
            // Retain the knee clearance correction when crouching.
            const float step=std::min(limit,swivelStep+low*std::abs(angle0));
            const V free=roll(carried,axis,std::clamp(delta*(1-std::exp(-rate*dt)),-step,step));
            return brace>0?unit(lerp(free,supported,brace),free):free;
        };
        auto elbow=[&](float angle0,bool candidate=false){
            const V pole0=candidate?roll(bend,axis,sign*angle0):direction(angle0);
            V aim=unit(axis*along+pole0*depth,down);
            return a.shoulder+unit(lerp(down,aim,blend),down)*(upper*scale-.5f*(upper-lower)*(1-blend));
        };
        float swivel=0;
        a.elbow=elbow(0);
        {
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
            // Deep crouches can have two equally clear knee positions.
            // Carry the chosen side onto the new circle and turn toward the
            // target on that circle. Both leg lengths remain exact.
            const bool priorKnee=len(gait.kneePole[j])>.5f;
            const V carriedKnee=pole(dir,gait.kneePole[j]);
            auto followKnee=[&](V q){
                if(!priorKnee)return q;
                const V n=unit(q-mid);
                const float delta=std::atan2(dot(dir,cross(carriedKnee,n)),dot(carriedKnee,n));
                const float limit=gait.stepTime*300*rad;
                return mid+roll(carriedKnee,dir,std::clamp(delta,-limit,limit))*radius;
            };
            V k=followKnee(knee(rad*26*low));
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
                if(brace<1){
                    for(int off=-36;off<=60;off+=12)score(float(off));
                    for(float step:{6.f,3.f,1.5f,.75f}){
                        const float center=swivel;
                        if(center-step>=-36)score(center-step);
                        if(center+step<=60)score(center+step);
                    }
                }
                a.elbow=elbow(rad*swivel);
                best=1.e10f;
                for(int off=-34;off<=34;off+=2){
                    V q=knee(rad*(26+off)*low);
                    float closest=std::min(clearance(a.wrist,a.elbow,q,hip),clearance(a.wrist,a.elbow,q,ankle));
                    float cost=penalty(58-closest)+.95f*penalty(65-len(q-a.elbow))+
                        30*penalty(27-sign*q.x)+30*penalty(sign*q.x-115)+
                        30*penalty(65-q.z)+.035f*off*off;
                    if(priorKnee)cost+=30*(1-dot(carriedKnee,unit(q-mid)));
                    if(cost<best){k=q;best=cost;}
                }
                k=followKnee(k);
            }
            if(sign*k.x<5)return false;
            gait.kneePole[j]=unit(k-mid);
            out.knee[j]=k;out.foot[j]=ankle;
            const V left{1,0,0};
            out.bone[leg]=align(bind[leg+1]-bind[leg],k-hip,left,left).at(bind[leg],hip);
            out.bone[leg+1]=align(bind[leg+2]-bind[leg+1],ankle-k,left,left).at(bind[leg+1],k);
            out.bone[leg+2]=pitch(-gait.rollAngle[j]).at(bind[leg+2],ankle);
            out.bone[leg+3]=out.bone[leg+2];
            out.bone[leg+4]=out.bone[leg]; // upper-leg helper
        }
        posture.bend[j]=direction(rad*swivel);
        if(brace>0){
            const V rest=pole(axis,down);
            a.guide=std::atan2(dot(axis,cross(rest,posture.bend[j])),dot(rest,posture.bend[j]));
        }
        V u=bind[e]-bind[s],v=bind[h]-bind[e],u1=a.elbow-a.shoulder,v1=a.wrist-a.elbow;
        // The bend is at the base of the palm. The original wrist rim
        // stays on the shaft, a fixed distance back from the hand target.
        const V handLine=unit(palm.rotate(v)),shaft=unit(v1);
        a.joint=a.wrist-shaft*wristDepth;
        const V guard=unit(cross(u1,{0,-1,0}));
        V normal=unit(lerp(guard,unit(cross(u1,v1),guard),blend),guard);
        Frame top=align(u,u1,cross(u,v),normal).at(bind[s],a.shoulder);
        const V lowerAxis=unit(a.joint-a.elbow);
        Frame turn=swing(handLine,lowerAxis);
        Frame bottom=Frame{turn.rotate(palm.x),turn.rotate(palm.y),turn.rotate(palm.z),{}}.at(bind[h],a.wrist);
        out.bone[s-1]=swing(bind[s]-bind[s-1],a.shoulder-c).at(bind[s-1],c);
        // Follow one continuous turn through the signed half-turn boundary.
        // Keep the tracked palm free to turn beyond the shaft's range.
        const V ref=unit(cross(u,v)),from=unit(top.rotate(ref)),to=unit(bottom.rotate(ref));
        const float twist=std::atan2(dot(lowerAxis,cross(from,to)),dot(from,to));
        float rollAngle=twist;
        if(history&&posture.hasRoll[j]){
            const float last=posture.shaftRoll[j];
            const float motion=std::abs(angleDelta(twist-posture.palmRoll[j]));
            // Take the nearest equivalent angle at the limit. If the hand
            // completes a full turn, return to neutral with the hand.
            const float turnBy=std::abs(twist)>110*rad?angleDelta(twist-last):twist-last;
            rollAngle=last+std::clamp(turnBy,-1.5f*motion,1.5f*motion);
        }
        posture.hasRoll[j]=true;
        posture.palmRoll[j]=twist;
        posture.shaftRoll[j]=rollAngle=std::clamp(rollAngle,-140*rad,140*rad);
        bottom=rotateAbout(bottom,lowerAxis,rollAngle-twist).at(bind[h],a.wrist);
        out.bone[h-1]=bottom;
        a.give=std::clamp(.20f*rollAngle,-15*rad,15*rad);
        a.relief=std::clamp(.52f*rollAngle,-54*rad,54*rad);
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
    out.world.p.z+=in.heightOffset;
    return true;
}
}
