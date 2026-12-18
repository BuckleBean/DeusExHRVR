// Offline player replay. The local capture and game meshes are not shipped.
#include "BodyGeometry.h"
#include <fstream>
#include <cstdio>
#include <cassert>
#include <iterator>
#include <string>
using namespace BodyView;
namespace {
struct Record {
    float id,tick,standing;
    V player,eye,back,room;
    float down;
    V wrist[2],palm[2][3];
};
static_assert(sizeof(Record)==40*4);
struct Region {
    float high=0,low=100,sq=0;
    unsigned count=0;
    void add(float v){
        ++count;sq+=(v-1)*(v-1);low=std::min(low,v);high=std::max(high,v);
    }
};
struct Result {
    V shoulder[2],elbow[2],wrist[2],foot[2];
    float roll[2]{};
};
float degrees(V a,V b){return std::acos(std::clamp(dot(unit(a),unit(b)),-1.f,1.f))/rad;}
// Fix both wrists, steer the palms back toward the elbows, then swivel
// them out. A roll about each hand's long axis should leave its pole alone.
void testGuide(const Mesh& m){
    Gait g{};Input in{};in.owner=3;in.height=555;in.world.p={0,-31,0};in.tick=1000;
    V w[2]={{-55,-101,465},{55,-101,465}},axis[2],fore[2];Frame neutral[2];
    for(int j=0;j<2;j++)in.palms[j]=Frame{}.at(m.bind[j?101:130],w[j]);
    Pose first{};
    assert(solve(m.bind.data(),in,g,m.mode,first));
    for(int j=0;j<2;j++){
        int h=j?101:130;
        const auto& a=first.arm[j];
        axis[j]=unit(w[j]-a.shoulder);
        fore[j]=unit(w[j]-a.elbow);
        neutral[j]=swing(unit(m.bind[h]-m.bind[h-2]),fore[j]);
    }
    Pose rest{},bent{},prev=first;
    for(int i=1;i<=300;i++){
        ++in.frame;in.tick+=11;
        for(int j=0;j<2;j++){
            int h=j?101:130;
            float swivel=(j?1:-1)*std::clamp((i-60)*1.25f,0.f,110.f)*rad;
            Frame target=rotateAbout(neutral[j],axis[j],swivel);
            V hand=unit(target.rotate(m.bind[h]-m.bind[h-2]));
            in.palms[j]=rotateAbout(target,hand,std::max(i-200,0)*2*rad).at(m.bind[h],w[j]);
        }
        Pose p{};assert(solve(m.bind.data(),in,g,m.mode,p));
        if(i==60){
            rest=p;
            // Flex and return at a fixed palm base before the larger sweep.
            Gait check=g;Input small=in;
            for(int t=1;t<=40;t++){
                ++small.frame;small.tick+=11;
                const float angle=(20-std::abs(20-t))*.75f*rad;
                for(int j=0;j<2;j++){
                    int h=j?101:130;
                    small.palms[j]=rotateAbout(neutral[j],axis[j],(j?1:-1)*angle).at(m.bind[h],w[j]);
                }
                Pose turn{};assert(solve(m.bind.data(),small,check,m.mode,turn));
                for(int j=0;j<2;j++){
                    assert(len(turn.arm[j].elbow-rest.arm[j].elbow)<.1f);
                    assert(len(turn.arm[j].wrist-w[j])<.005f);
                }
            }
        }
        if(i==200)bent=p;
        if(i>200){
            // A continuous palm roll through +/-180 degrees must not unwind
            // the forearm the opposite way or drive an elbow reversal.
            for(int j=0;j<2;j++){
                int h=j?101:130;
                V n=unit(cross(m.bind[h-2]-m.bind[h-5],m.bind[h]-m.bind[h-2]));
                V from=prev.bone[h-1].rotate(n),to=p.bone[h-1].rotate(n);
                assert(degrees(from,to)<3.1f);
                assert(std::abs(g.posture.shaftRoll[j])<=140*rad);
                assert(std::abs(g.posture.shaftRoll[j]-p.arm[j].relief)<90*rad);
            }
        }
        for(int j=0;j<2;j++){
            auto& a=p.arm[j];
            assert(len(a.shoulder-first.arm[j].shoulder)<.005f&&len(a.wrist-w[j])<.005f);
            assert(len(a.elbow-prev.arm[j].elbow)<2.5f);
            if(i>=200){
                assert(len(a.elbow-rest.arm[j].elbow)>21.f);
                assert(len(a.elbow-bent.arm[j].elbow)<.1f);
            }
        }
        prev=p;
    }
}
// Reverse the hand, ease to a stop and hold it there. A constant elbow
// speed cap used to leave over 20 cm of movement after the stop.
void turnAndHold(const Mesh& m){
    struct Key {V wrist,x,y;};
    constexpr Key path[]={
        {{52,-139,454},{.906f,.419f,.055f},{.213f,-.342f,-.915f}},
        {{51,-133,454},{.989f,-.117f,.095f},{.058f,-.286f,-.956f}},
        {{59,-122,456},{.155f,-.984f,-.086f},{.143f,.108f,-.984f}},
        {{66,-117,461},{-.516f,-.681f,-.521f},{.641f,.097f,-.761f}},
        {{64,-115,462},{-.534f,-.614f,-.582f},{.729f,.014f,-.684f}},
        {{63,-114,463},{-.521f,-.572f,-.633f},{.787f,-.035f,-.616f}},
        {{64,-113,464},{-.509f,-.566f,-.649f},{.808f,-.053f,-.587f}}
    };
    for(unsigned interval:{8u,11u,14u}){
        Gait gait{};Input in{};in.height=559;in.world.p={0,-31,0};
        in.owner=1;in.palms[0]=Frame{}.at(m.bind[130],{-64,-113,464});
        V initial{},stop{},last{};
        for(unsigned step=0;step*interval<=1400;step++){
            in.frame=step+1;in.tick=1000+step*interval;
            const float t=std::min(6.f,step*interval/94.f);
            const int k=std::min(5,int(t));
            const auto& a=path[k];const auto& b=path[k+1];
            const V x=lerp(a.x,b.x,t-k),y=lerp(a.y,b.y,t-k);
            const V target=lerp(a.wrist,b.wrist,t-k);
            in.palms[1]=basis(x,cross(x,y)).at(m.bind[101],target);
            const auto before=gait.posture;
            Pose p{};assert(solve(m.bind.data(),in,gait,m.mode,p));
            const auto& arm=p.arm[1];
            assert(len(p.world.apply(arm.wrist)-target)<.01f);
            if(step){
                // A tiny change in hand direction or reach must not
                // switch the elbow to a different solution in one frame.
                const auto& after=gait.posture;
                const float travel=len(after.priorHand[1]-before.priorHand[1])+
                                   len(after.priorReach[1]-before.priorReach[1])/110;
                assert(std::abs(arm.guide-before.priorGuide[1])<=travel+.0001f);
                Gait repeat=gait;
                Pose again{};assert(solve(m.bind.data(),in,repeat,m.mode,again));
                assert(again.arm[1].guide==arm.guide);
            }
            if(!step)initial=arm.elbow;
            else assert(len(arm.elbow-last)<1.02f*interval);
            if(t==6){
                if(!len(stop))stop=arm.elbow;
                assert(len(arm.elbow-stop)<7.5f);
                assert(len(arm.elbow-initial)>60);
            }
            last=arm.elbow;
        }
    }
}
// Sparse captures can miss an elbow twist between two good poses. Rebuild
// the intervening hand targets and check both arms throughout the turn.
void movingRoll(const Mesh& m){
    for(int interval:{8,11,14}){
        std::ifstream records("build-current/body-view/movement.bin",std::ios::binary);
        Gait gait{};
        Record r{},old{};
        unsigned frame=0;
        float peak=0;
        while(records.read(reinterpret_cast<char*>(&r),sizeof r)){
            const int elapsed=int(r.tick-old.tick);
            const int count=old.id>0&&elapsed>0&&elapsed<180?
                std::max(1,(elapsed+interval/2)/interval):1;
            for(int i=1;i<=count;i++){
                float t=float(i)/count;
                Input in{};in.owner=1;in.frame=++frame;
                in.tick=uint64_t(r.tick)-elapsed*(count-i)/count;
                in.player=lerp(old.player,r.player,t);
                V eye=lerp(old.eye,r.eye,t),back=unit(lerp(old.back,r.back,t));
                in.height=eye.z-in.player.z;in.down=old.down+(r.down-old.down)*t;
                in.roomX=unit(lerp(old.room,r.room,t));
                in.world={V{back.y,-back.x,0},back,V{0,0,1},{eye.x,eye.y,in.player.z}};
                in.chest=in.world;
                for(int j=0;j<2;j++){
                    auto h=r.palm[j];
                    Frame hand{h[0],h[1],h[2],{}};
                    if(i<count){
                        V x=unit(lerp(old.palm[j][0],h[0],t)),y=lerp(old.palm[j][1],h[1],t);
                        hand=basis(x,cross(x,y));
                    }
                    in.palms[j]=hand.at(m.bind[j?101:130],lerp(old.wrist[j],r.wrist[j],t));
                }
                Pose p{};assert(solve(m.bind.data(),in,gait,m.mode,p));
                for(int j=0;j<2;j++){
                    const int b=j?96:125;
                    V n=unit(cross(m.bind[b+3]-m.bind[b],m.bind[b+5]-m.bind[b+3]));
                    peak=std::max(peak,degrees(p.bone[b].rotate(n),p.bone[b+3].rotate(n)));
                }
            }
            old=r;
        }
        printf("moving roll, mode %u, %d ms, %u frames, peak %.2f degrees\n",m.mode,interval,frame,peak);
        assert(frame>8000&&peak<120);
    }
}
void footTransfer(const Mesh& m){
    if(m.mode!=2)return;
    // Hold eye and hand targets still and move the planted foot forward.
    // The pelvis can yield, but most of its motion should stop below the chest.
    Gait g{};Input in{};in.height=563;in.owner=2;in.frame=10;in.tick=1000;
    g.owner=g.posture.owner=in.owner;g.frame=g.posture.frame=in.frame;
    g.tick=g.posture.tick=in.tick;g.posture.mode=m.mode;
    for(int j=0;j<2;j++){
        g.ankle[j]={j?40.f:-40.f,14,38.373f};
        in.palms[j]=Frame{}.at(m.bind[j?101:130],V{j?60.f:-60.f,-96,465});
    }
    Pose a{},b{};
    assert(solve(m.bind.data(),in,g,m.mode,a));
    g.ankle[0].y=-100;
    assert(solve(m.bind.data(),in,g,m.mode,b));
    const float drop=a.hip[0].z-b.hip[0].z;
    assert(drop>6&&drop<18);
    for(int j=0;j<2;j++)assert(std::abs(a.arm[j].shoulder.z-b.arm[j].shoulder.z)<drop*.3f);
}
void samePresentation(const Mesh& m){
    for(int hz:{90,144}){
        Gait g{};int repeats=0;
        for(int i=0;i<2*hz;i++){
            Input in{};in.owner=7;in.height=561;
            in.motionSeconds=10.+double(i)/hz;
            in.tick=2000+uint64_t((i*64/hz)*15.625);
            in.frame=100+i-(i%7==0);
            in.player.y=-2300.f*i/hz;in.world.p=in.player+V{0,-31,0};
            for(int j=0;j<2;j++)in.palms[j]=Frame{}.at(m.bind[j?101:130],
                in.player+V{j?64.f:-64.f,-121,465});
            if(in.frame==g.posture.frame&&in.tick==g.posture.tick)repeats++;
            Pose p{};assert(solve(m.bind.data(),in,g,m.mode,p));
            assert(len(p.world.p-in.player)<.01f);
            if(i&&m.mode==2)assert(g.stepTime>0);
            auto again=g;Pose twice{};++in.frame;
            assert(solve(m.bind.data(),in,again,m.mode,twice));
            assert(again.phase==g.phase&&again.stepTime==0&&again.posture.dt==0);
            for(int j=0;j<2;j++)assert(len(p.arm[j].shoulder-twice.arm[j].shoulder)<.001f);
        }
        assert(repeats>0);
    }
}
void supportTurns(const Mesh& m){
    for(float height:{561.f,330.f})for(float spread:{12.f,72.f}){
        Gait g{};Pose prior{};float peak=0;
        for(int i=0;i<=600;i++){
            Input in{};in.owner=1;in.height=height;in.tick=1000+i*7;
            in.frame=100+i;in.motionSeconds=10.+double(i)/144;
            in.world.p={0,-31,0};
            in.gripBlend=i>=570?0.f:ramp(i/30.f);
            const float yaw=70*rad*std::sin(i*rad*1.5f);
            const float reach=120-50*ramp((i-220.f)/80)+50*ramp((i-340.f)/80);
            const Frame aim=rotateAbout(Frame{},{0,0,1},yaw);
            for(int j=0;j<2;j++){
                const int h=j?101:130;
                V target=aim.rotate({j?7.f:-7.f,-reach-spread*j,height-64+35*std::sin(i*rad*3)});
                in.palms[j]=aim.at(m.bind[h],target);
            }
            Pose p{};assert(solve(m.bind.data(),in,g,m.mode,p));
            auto again=g;Pose twice{};assert(solve(m.bind.data(),in,again,m.mode,twice));
            for(int j=0;j<2;j++){
                const auto& a=p.arm[j];
                assert(len(a.elbow-twice.arm[j].elbow)<.01f);
                const int h=j?101:130;
                assert(len(p.world.apply(a.wrist)-in.palms[j].apply(m.bind[h]))<.01f);
                if(in.gripBlend==1){
                    V ray=a.wrist-a.shoulder;
                    V outside=unit({-ray.y,ray.x,0})*(j?1.f:-1.f);
                    assert(dot(a.elbow-a.shoulder,outside)>-.1f);
                    peak=std::max(peak,len(a.elbow-prior.arm[j].elbow)/3);
                }
            }
            prior=p;
        }
        assert(peak<5);
    }
}
void constantTravel(const Mesh& m){
    if(m.mode!=2)return;
    // The game can submit several frames in a single GetTickCount64 tick.
    for(int hz:{90,144})for(float speed:{1500.f,2300.f})for(int repeat:{1,2}){
        Gait g{};Pose prev{};float peak=0;
        for(int i=0;i<hz*4;i++){
            Input in{};in.frame=i+1;in.owner=1;in.height=561;
            in.motionSeconds=10.+double(i)/hz;
            in.tick=1000+uint64_t((i*64/hz)*15.625);
            // Repeated positions model a render rate above the player update rate.
            in.player.y=-speed*(i/repeat*repeat)/hz;in.world.p=in.player+V{0,-31,0};
            for(int j=0;j<2;j++)in.palms[j]=Frame{}.at(m.bind[j?101:130],
                in.player+V{j?55.f:-55.f,-100,465});
            Pose p{};assert(solve(m.bind.data(),in,g,m.mode,p));
            if(i>=hz){
                assert(std::abs(g.speed-speed)<.01f*speed);
                for(int j=0;j<2;j++){
                    peak=std::max(peak,len(p.foot[j]-prev.foot[j])/3);
                    assert(len(p.knee[j]-prev.knee[j])/3<8.f);
                }
            }
            prev=p;
        }
        assert(peak>1&&peak<10);
    }
}
// With a shared skeleton even the hidden knees contribute to the pose.
// Both modes must keep the same shoulders and grip targets through a crouch.
void armsCrouch(const Mesh& m){
    if(m.mode!=1)return;
    for(float grip:{0.f,1.f}){
        Input in{};in.owner=5;in.gripBlend=grip;
        Gait gait{},full{};
        for(int f=0;f<=180;f++){
            in.frame=100+f;in.tick=1000+11*f;
            float dz=-320.f*ramp(1-std::abs(f-90)/90.f);
            in.height=561+dz;
            V shift{0,0,dz};
            for(int j=0;j<2;j++){
                V target=grip?V{9,j?-159.f:-99.f,469}:V{j?68.f:-68.f,-95,427};
                in.palms[j]=Frame{}.at(m.bind[j?101:130],target+shift);
            }
            Pose p{},ref{};
            assert(solve(m.bind.data(),in,gait,1,p)&&solve(m.bind.data(),in,full,2,ref));
            assert(p.low==ref.low&&len(p.world.p-ref.world.p)<.001f);
            for(int j=0;j<2;j++){
                const auto& a=p.arm[j];const auto& b=ref.arm[j];
                assert(len(a.shoulder-b.shoulder)<.01f);
                assert(len(a.wrist-b.wrist)<.01f);
                assert(len(p.hip[j]-ref.hip[j])<.01f);
                if(grip)assert(len(a.elbow-b.elbow)<.01f);
            }
        }
    }
}
// Circle the old downward reference in both directions with the arm bent.
// Measure the geometric elbow path, independent of a +/-180 degree wrap.
void hangingReach(const Mesh& m){
    if(m.mode!=1)return;
    for(int direction:{-1,1}){
        Gait gait{};Input in{};in.owner=33;in.height=561;
        float turn[2]{};
        V lastAxis[2]{},lastPole[2]{};
        for(int f=0;f<=288;f++){
            in.frame=100+f;in.tick=5000+unsigned(f*1000/144);
            in.motionSeconds=5+double(f)/144;
            float t=direction*f*2.5f*rad;
            for(int j=0;j<2;j++){
                const float sign=j?1.f:-1.f;
                V target{sign*(105+34*std::cos(t)),30+38*std::sin(t),409};
                in.palms[j]=Frame{}.at(m.bind[j?101:130],target);
            }
            Pose p{};assert(solve(m.bind.data(),in,gait,1,p));
            for(int j=0;j<2;j++){
                const auto& a=p.arm[j];
                V axis=unit(a.wrist-a.shoulder),b=pole(axis,a.elbow-a.shoulder);
                if(f){
                    V ref=swing(lastAxis[j],axis).rotate(lastPole[j]);
                    turn[j]+=std::atan2(dot(axis,cross(ref,b)),dot(ref,b))/rad;
                    assert(std::abs(turn[j])<180);
                }
                lastAxis[j]=axis;lastPole[j]=b;
                assert(len(p.world.apply(a.wrist)-in.palms[j].apply(m.bind[j?101:130]))<.01f);
            }
        }
    }
}
void sweep(const Mesh& m){
    hangingReach(m);
    armsCrouch(m);
    samePresentation(m);
    supportTurns(m);
    constantTravel(m);
    footTransfer(m);
    // Sweep across the signed half-turn with the wrist position fixed.
    Gait g{};Input in{};in.height=561;in.owner=5;in.tick=1000;
    Pose last{};float moved=0,split=0;
    for(int i=0;i<=360;i++){
        in.tick+=11;++in.frame;
        for(int j=0;j<2;j++){
            const int h=j?101:130;
            auto rot=rotateAbout(Frame{},unit(m.bind[h]-m.bind[h-2]),i*rad);
            in.palms[j]=rot.at(m.bind[h],{j?68.f:-68.f,-95,427});
        }
        Pose p{};assert(solve(m.bind.data(),in,g,m.mode,p));
        for(int j=0;j<2;j++){
            auto& a=p.arm[j];const int b=j?96:125;
            const V ref=unit(cross(m.bind[b+3]-m.bind[b],m.bind[b+5]-m.bind[b+3]));
            split=std::max(split,degrees(p.bone[b].rotate(ref),p.bone[b+1].rotate(ref)));
            moved=std::max(moved,std::abs(a.give));
            assert(len(p.bone[b+5].apply(m.bind[b+5])-a.wrist)<.01f);
            if(i){
                assert(std::abs(a.give-last.arm[j].give)<1.22f*rad);
                assert(std::abs(a.relief-last.arm[j].relief)<3.31f*rad);
            }
        }
        last=p;
    }
    assert(moved>10*rad&&split>7);
    if(m.mode!=2)return;
    // Enter the stop at different points in a stride and continue at 90 Hz.
    for(int steps:{15,27,43,54,81}){
        Gait gait{};Input a{};a.owner=1;a.tick=1000;V hip[]={{-25,0,296},{25,0,296}};
        for(int i=0;i<steps;i++){
            a.world.p.y=a.player.y-=12;
            ++a.frame;a.tick+=11;gait.step(a,0,hip);
        }
        assert(gait.walking);
        for(int i=0;i<54;i++){
            Gait prev=gait;
            ++a.frame;a.tick+=11;gait.step(a,0,hip);
            for(int j=0;j<2;j++){
                assert(len(gait.ankle[j]-prev.ankle[j])<10);
                if(i==0)assert(len(gait.ankle[j]-prev.ankle[j])<1);
            }
            const float elapsed=gait.elapsed;gait.step(a,0,hip);assert(elapsed==gait.elapsed);
        }
        assert(!gait.walking&&!gait.settling);
        for(int j=0;j<2;j++)assert(len(gait.ankle[j]-V{j?40.f:-40.f,14,38.373f})<.01f);
    }
}
void run(bool shirt,unsigned mode,const char* label){
    std::ifstream mesh(shirt?"2026-10-18-hand-models/mesh-10233.bin":"2026-10-15-hand-mesh-diagnostic/mesh-fixture.bin",std::ios::binary);
    Bytes blob(std::istreambuf_iterator<char>(mesh),{});
    Mesh m;m.count=shirt?162:223;m.mode=mode;
    std::ifstream sk(shirt?"build-current/body-view/bind1.bin":"build-current/body-view/bind0.bin",std::ios::binary);
    assert(sk.read((char*)m.bind.data(),sizeof(V)*m.count));
    assert(prepare(m,[&](uintptr_t addr,void* dst,size_t n){
        if(addr+n>blob.size())return false;
        memcpy(dst,blob.data()+addr,n);return true;
    }));
    std::ifstream input("build-current/body-view/movement.bin",std::ios::binary);
    testGuide(m);
    turnAndHold(m);
    movingRoll(m);
    sweep(m);
    std::ofstream output(std::string("build-current/body-view/")+label+(shirt?"-shirt-":"-coat-")+std::to_string(mode)+".csv");
    output<<"sample,standing,kneeR,kneeL,dropR,dropL,footStep,shoulderStep,near,front,elbowMax,elbowMin,elbowRms,wristMax,wristMin,wristRms,otherMax,otherMin,otherRms,rollR,rollL,wristAngleR,wristAngleL,upperScale,dy,bendStep\n";
    Record r{};Gait gait{};Result last{};
    unsigned total=0,rejected=0,prev=0,over=0,sharp=0;
    std::vector<float> drops,knees,front;
    float maxError=0,stop=0,turnShift=0,turnStep=0;
    V reference[2]{};
    while(input.read(reinterpret_cast<char*>(&r),sizeof r)){
        ++total;
        Input in{};in.tick=uint64_t(r.tick);in.frame=unsigned(r.id);in.owner=1;in.player=r.player;
        in.height=r.eye.z-r.player.z;in.down=r.down;in.roomX=r.room;
        in.world={V{r.back.y,-r.back.x,0},r.back,V{0,0,1},{r.eye.x,r.eye.y,r.player.z}};
        in.chest=in.world;
        for(int j=0;j<2;j++){
            auto h=r.palm[j];
            in.palms[j]=Frame{h[0],h[1],h[2],{}}.at(m.bind[j?101:130],r.wrist[j]);
        }
        Pose p{};Shape s;Gait next=gait;
        if(!solve(m.bind.data(),in,next,mode,p)||!shape(m,in,p,s)){
            if(++rejected<6)printf("Rejected sample %.0f at %.2f\n",r.id,in.height);
            continue;
        }
        gait=next;
        Result cur{};V eye=p.world.undo(r.eye);
        float knee[2]{},drop[2]{},wristAngle[2]{},footStep=0,shoulderStep=0,upperScale=0,bendStep=0;
        for(int j=0;j<2;j++){
            auto& a=p.arm[j];
            cur.shoulder[j]=p.world.apply(a.shoulder);
            cur.elbow[j]=p.world.apply(a.elbow);
            cur.wrist[j]=p.world.apply(a.wrist);
            cur.foot[j]=p.world.apply(p.foot[j]);
            maxError=std::max(maxError,len(cur.wrist[j]-r.wrist[j]));
            int b=j?96:125;
            auto u=m.bind[b+3]-m.bind[b],v=m.bind[b+5]-m.bind[b+3];
            auto n=unit(cross(u,v));
            cur.roll[j]=degrees(p.bone[b].rotate(n),p.bone[b+3].rotate(n));
            wristAngle[j]=degrees(p.bone[b+5].rotate(v),a.wrist-a.elbow);
            upperScale=std::max(upperScale,len(a.elbow-a.shoulder)/len(u));
            knee[j]=degrees(p.knee[j]-p.hip[j],p.foot[j]-p.knee[j]);
            drop[j]=(eye.z-a.shoulder.z)/3;
            if(prev+1==in.frame&&prev){
                V diff=cur.foot[j]-last.foot[j];diff.z=0;
                footStep=std::max(footStep,len(diff)/3);
                shoulderStep=std::max(shoulderStep,len(cur.shoulder[j]-last.shoulder[j])/3);
                bendStep=std::max(bendStep,degrees(cross(cur.elbow[j]-cur.shoulder[j],cur.wrist[j]-cur.elbow[j]),
                    cross(last.elbow[j]-last.shoulder[j],last.wrist[j]-last.elbow[j])));
            }
            if(in.frame==804)reference[j]=cur.shoulder[j];
            if(in.frame>804&&in.frame<=811){
                turnShift=std::max(turnShift,len(cur.shoulder[j]-reference[j])/3);
                turnStep=std::max(turnStep,bendStep);
            }
            if(mode==2){
                auto leg=j?8:3;
                assert(std::abs(len(p.knee[j]-p.hip[j])-len(m.bind[leg+1]-m.bind[leg]))<.02f);
                assert(std::abs(len(p.knee[j]-p.foot[j])-len(m.bind[leg+2]-m.bind[leg+1]))<.02f);
            }
        }
        if(in.frame==382||in.frame==475||in.frame==669||in.frame==961)stop=std::max(stop,footStep);
        auto d=measure(m,s,eye);
        if(mode==2){
            assert(d.nearest>25);
            if(r.standing){drops.push_back(drop[0]);knees.push_back(knee[0]);front.push_back(d.front/3);}
        }
        if(std::max(wristAngle[0],wristAngle[1])>90)++sharp;
        if(d.stretched)++over;
        Region range[3]{};
        for(const auto& e:m.edges)if(e.length>=3){
            V mid=(m.nodes[e.a].rest+m.nodes[e.b].rest)*.5f;
            int h=mid.x>0?101:130;
            int region=len(mid-m.bind[h-2])<=36?0:len(mid-m.bind[h])<=36?1:2;
            range[region].add(len(s.position[e.a]-s.position[e.b])/e.length);
        }
        int region=0;
        for(auto logged:{d.elbow,d.wrist,d.other}){
            auto q=range[region++];
            assert(q.count==logged.count&&q.low==logged.low&&q.high==logged.high);
            assert(std::abs(std::sqrt(q.sq/q.count)-logged.rms())<.0001f);
            assert(!logged.shortened&&!logged.lengthened);
        }
        assert(std::max(cur.roll[0],cur.roll[1])<120&&upperScale<1.01f);
        output<<r.id<<','<<r.standing<<','<<knee[0]<<','<<knee[1]<<','<<drop[0]<<','<<drop[1]<<','<<footStep<<','<<shoulderStep<<','<<d.nearest/3<<','<<d.front/3;
        for(auto q:range)output<<','<<q.high<<','<<q.low<<','<<std::sqrt(q.sq/q.count);
        output<<','<<cur.roll[0]<<','<<cur.roll[1]<<','<<wristAngle[0]<<','<<wristAngle[1]<<','<<upperScale<<','<<eye.y/3<<','<<bendStep<<'\n';
        last=cur;prev=unsigned(r.id);
        for(unsigned k=0;k<m.nodes.size();k++)if(m.nodes[k].leg)assert(s.position[k].z>-.02f);
    }
    printf("%s %u, %u inputs, %u rejected, %u >2x, wrist error %.4fu stop %.2fcm turn %.2fcm bend %.2fdeg\n",
        shirt?"shirt":"coat",mode,total,rejected,over,maxError,stop,turnShift,turnStep);
    assert(total==1195&&!rejected&&!over&&maxError<.06f&&sharp<45);
    assert(turnShift<4&&turnStep<5);
    if(mode==2){
        auto median=[](std::vector<float>& v){
            assert(v.size()==120);std::sort(v.begin(),v.end());
            return (v[59]+v[60])*.5f;
        };
        assert(std::abs(median(knees)-16)<1&&std::abs(median(drops)-22.4f)<1&&stop<9);
        assert(std::abs(median(front)-(shirt?5.08f:8.f))<.2f);
    }
}
}
int main(int argc,char** argv){
    setvbuf(stdout,nullptr,_IONBF,0);
    for(bool shirt:{true,false})for(unsigned mode:{2u,1u})
        run(shirt,mode,argc>1?argv[1]:"candidate");
}
