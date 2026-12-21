#include "HandPunch.h"
#include "HandPush.h"
#include "HandHitSoundChecks.h"
#include "HitHapticsChecks.h"
#include "ControllerNamesChecks.h"
#include "SoundTrace.h"
#include "ObjectHitSound.h"
#include <cstdio>
#include <limits>
int main(){
    if(HandPunch::SpeedTenths(5.f)!=50||HandPunch::SpeedTenths(4.5f)!=45||HandPunch::SpeedTenths(0)!=10||HandPunch::SpeedTenths(20)!=140||HandPunch::ValidTenths(9)||HandPunch::ValidTenths(141)||!HandPunch::ValidTenths(10)||!HandPunch::ValidTenths(140)){puts("FAIL swing speed for the menu");return 1;}
    puts("PASS swing speed for the menu");
    using namespace HandPunch;
    int fail=0;auto check=[&](bool ok,const char* label){printf("%s %s\n",ok?"PASS":"FAIL",label);if(!ok)++fail;};
    HandHitSoundChecks(check);
    HitHapticsChecks(check);
    ControllerNamesChecks(check);
    {
        constexpr unsigned protectedIds[]{787,810,848,938,946,947,948,1001,1005,1006,1412,
            2093,2483,2500,2541,2542,2600,2601,2603,2612,2665,2865,4050};
        bool exact=true,off=true;
        for(unsigned id=0;id<=65535;++id){
            bool listed=false;
            for(unsigned target:protectedIds)if(target==id)listed=true;
            if(StoryProtected(id,true)!=listed)exact=false;
            if(StoryProtected(id,false))off=false;
        }
        check(exact&&!StoryProtected(0x10000u+938,true),"story filter matches only verified full object IDs");
        check(off,"story protection off restores all original target rules");
        check(StoryProtected(938,true)&&!StoryProtected(20448,true)&&!StoryProtected(22489,true),
              "both opening Megan placements share one definition, not their individual instance IDs");
        check(!StoryProtected(877,true)&&!StoryProtected(954,true)&&!StoryProtected(858,true)&&
              !StoryProtected(866,true)&&!StoryProtected(4049,true),"staff, scripted soldiers and boss retain normal rules");
    }
    {
        using HandKnockdown::Recovery;using HandKnockdown::Step;
        check(HandKnockdown::LightShove(true,false,2.5f,4.f)&&
              !HandKnockdown::LightShove(true,false,4.f,4.f),"shove/takedown boundary has no overlap");
        check(!HandKnockdown::LightShove(false,false,3.f,4.f)&&
              !HandKnockdown::LightShove(true,true,3.f,4.f),"off switch and light weapon contact do not shove");
        check(HandKnockdown::LightShove(true,false,.8f,1.f),"lowest takedown setting retains a lighter shove interval");
        HandKnockdown::Setups setups;HandKnockdown::Setup a;a.component=10;a.a2=1;
        setups.Save(a);a.a2=2;setups.Save(a);
        check(setups.Find(10)&&setups.Find(10)->a2==2&&!setups.Find(11)&&!setups.Find(0),"a routine's newest setup is kept, one per routine");
        for(uintptr_t c=100;c<100+HandKnockdown::Setups::Size;c++){HandKnockdown::Setup b;b.component=c;setups.Save(b);}
        check(!setups.Find(10)&&setups.Find(100)&&setups.Find(100+HandKnockdown::Setups::Size-1),"the oldest setups make way when the table is full");
        {   // Standing steady (d3def65 traces).
            HandKnockdown::Standing lying;bool any=false;float age=0;
            for(int i=0;i<60;i++){age+=.05f;any|=lying.Update(age,3.f,.2f,true);}
            check(!any,"lying still on the floor is not standing");
            HandKnockdown::Standing early;any=false;age=0;
            for(int i=0;i<60;i++){age+=.05f;any|=early.Update(age,1.f,.85f,true);}
            check(!any,"nothing is handed over in the first 2 s of the get-up");
            HandKnockdown::Standing rising;bool at=false;age=0;float h=.4f;
            for(int i=0;i<12;i++){age+=.05f;h+=.04f;at|=rising.Update(age,5.f,h,true);}
            check(!at,"still rising is not standing");
            const float ends[]{.84f,.85f,.84f,.84f,.84f,.84f,.84f};int hold=0;
            for(float e:ends){age+=.05f;if(rising.Update(age,5.f,e,true))break;++hold;}
            check(hold==6,"84% held steady for 0.3 s is standing (the drop came 0.4 s later)");
            HandKnockdown::Standing sway;any=false;age=0;
            const float swaying[]{.80f,.76f,.81f,.77f,.80f,.76f,.81f,.77f,.80f,.76f};
            for(float e:swaying){age+=.05f;any|=sway.Update(age,4.f,e,true);}
            check(!any,"swaying by more than 3% is not standing still");
        }
        Recovery falling;
        for(int i=0;i<50;i++)falling.Update(.02f,true,false,false,true,0.f);
        check(!falling.requested,"a ragdoll on the floor does not trigger recovery");
        Recovery collapsed;
        for(int i=0;i<30;i++)collapsed.Update(.02f,false,true,false,true,.65f);
        check(collapsed.Update(.02f,false,true,false,true,0.f)==Step::Restore,
              "historical 65 percent get-up followed by zero-height pose requests restoration");
        check(collapsed.Update(.02f,false,false,true,true,0.f)==Step::Wait,
              "an action name alone never proves recovery of a collapsed body");
        Step restored=Step::Wait;
        for(int i=0;i<30;i++)restored=collapsed.Update(.02f,false,false,true,true,1.f);
        check(restored==Step::Recovered,"recovery needs a sustained pose and its normal activity");
        Recovery end;end.Update(.02f,false,true,false,true,.3f);
        check(end.Update(.02f,false,false,false,false,0.f)==Step::Restore,
              "observed get-up ending requests continuation even when bone data is missing");
        Recovery start;
        check(start.Update(.02f,false,true,false,true,0.f)==Step::Wait,
              "initial low get-up pose is not mistaken for the later collapse");
        for(int i=0;i<30;i++)start.Update(.02f,false,true,false,false,1.f);
        check(!start.requested,"missing bones cannot establish upright posture");
        Recovery pause;
        for(int i=0;i<200;i++)pause.Update(0,false,true,false,true,1.f);
        check(!pause.sawRising&&pause.age==0,"paused game does not advance recovery");
        Recovery upright;
        for(int i=0;i<200;i++)upright.Update(.02f,false,true,false,true,1.f);
        check(!upright.requested,"standing up while the get-up still plays does not hand back (the game ignores it then)");
        check(upright.Update(.02f,false,false,false,true,1.f)==Step::Restore,"the get-up ending hands back");
        Recovery late;Step lateStep=Step::Wait;
        for(int i=0;i<530&&lateStep==Step::Wait;i++)lateStep=late.Update(.02f,false,true,false,true,1.f);
        check(lateStep==Step::Restore&&late.risingAge>=Recovery::LongGetUp,"a get-up still playing after 10 s while upright hands back");
        Recovery stuck;Step last=Step::Wait;
        for(int i=0;i<800;i++)last=stuck.Update(.02f,false,true,false,true,.3f);
        check(last==Step::Failed&&!stuck.requested,"stalled get-up times out without a forced timer-based reset");
    }
    {   // Return addresses the sound log reports: the seven bytes before each.
        const unsigned char rel[7]{0x90,0x90,0xe8,1,2,3,4},abs[7]{0x90,0xff,0x15,1,2,3,4},disp8[7]{0x90,0x90,0x90,0x90,0xff,0x52,0x34},
            reg[7]{0x90,0x90,0x90,0x90,0x90,0xff,0xd0},data[7]{0x8b,0x44,0x24,0x10,0x89,0x45,0xfc};
        check(SoundTrace::AfterCall(rel)&&SoundTrace::AfterCall(abs)&&SoundTrace::AfterCall(disp8)&&SoundTrace::AfterCall(reg),"sound log: return addresses after the four kinds of call are recognised");
        check(!SoundTrace::AfterCall(data),"sound log: an ordinary value on the stack is not taken for a return address");
    }
    {   // Object hit sound.
        using namespace ObjectHitSound;
        check(std::abs(Strength(1260.f,12.6f,100)-100.f)<.01f&&std::abs(Strength(1260.f,12.6f,250)-250.f)<.01f,"object sound: hand speed in the game's collision units, scaled by ObjectHitSoundStrength");
        check(Strength(1260.f,12.6f,1)==Strength(1260.f,12.6f,10)&&Strength(1260.f,12.6f,5000)==Strength(1260.f,12.6f,1000)&&Strength(0,12.6f,100)==0&&Strength(NAN,12.6f,100)==0,"object sound: strength kept within 10-1000%, nothing for no speed");
        Recent r;
        check(r.Take(1,1000)&&!r.Take(1,1100)&&!r.Take(1,1350)&&r.Take(1,1700)&&r.Take(2,1700),"object sound: one sound per object per touch, again after 300 ms apart");
        for(uintptr_t b=10;b<20;b++)r.Take(b,2000);
        check(r.Take(1,2001),"object sound: an object pushed out of the recent list sounds again");
    }
    Speed s;float p[3]{};
    check(s.Step(p,1000000)==0,"first sample has no speed");
    p[0]=.064f;check(s.Step(p,1016000)==0,"one short interval is not trusted");
    p[0]=.128f;check(std::abs(s.Step(p,1032000)-4.f)<.01f,"4 m/s over two samples");
    check(std::abs(s.Step(p,1032000)-4.f)<.01f,"repeated sample changes nothing");
    p[0]=.9f;check(s.Step(p,1048000)==0,"77 cm tracking jump resets");
    p[0]=.91f;check(s.Step(p,1200000)==0,"tracking gap resets");
    p[0]=std::numeric_limits<float>::quiet_NaN();check(s.Step(p,1216000)==0&&s.count==0,"invalid sample resets");
    Speed slow;float q[3]{};float last=0;
    for(int i=0;i<12;i++){q[0]=.016f*float(i);last=slow.Step(q,2000000+16000*uint64_t(i));}
    check(std::abs(last-1.f)<.01f,"reaching at 1 m/s stays well under the threshold");
    // A true 6 m/s while the rate jumps between 144, 72, 48 and 36 every frame, and at 500.
    {
        Speed varying;float low=99,high=0;double ms=0;int read=0;
        const double step[7]{1000./144,1000./72,1000./48,1000./144,1000./36,1000./72,1000./144};
        for(int i=0;i<400;i++){
            ms+=step[(i*i+i/3)%7];
            const float r[3]{float(std::fmod(ms*.006,1.e6)),0,0};
            const float v=varying.Step(r,3000000+uint64_t(ms*1000));
            if(v>0){low=std::min(low,v);high=std::max(high,v);++read;}
        }
        check(read>380&&low>5.97f&&high<6.03f,"6 m/s reads as 6 m/s while the frame rate keeps changing");
        Speed fastRate;float v=0;
        for(int i=0;i<60;i++){const float r[3]{.012f*float(i),0,0};v=fastRate.Step(r,9000000+2000*uint64_t(i));}
        check(std::abs(v-6.f)<.05f,"and at 500 frames a second");
    }
    // The end of a swung weapon at 30 m/s, through someone, at 72 frames a second.
    {
        Path path;HandPush::Motion pushing;float v[3],c2[3],d2,h2;int hits=0,old=0;
        const float feet[3]{0,0,0};
        for(int i=0;i<40;i++){
            const double ms=500+i*1000./72;
            const float point[3]{float((ms-775)*.030*300),0,400};
            if(path.Step(point,300,uint64_t(ms*1000))&&Reaches(path.from,point,feet,300,.35f,c2,&d2,&h2)==Hit)++hits;
            if(pushing.Step(point,300,uint64_t(ms),v)&&Reaches(pushing.pathStart,point,feet,300,.35f,c2,&d2,&h2)==Hit)++old;
        }
        check(old==0,"the push limits drop a 30 m/s swing (why a fast barrel never hit)");
        check(hits>0,"the hit path keeps it");
        Path jump;float a2[3]{0,0,0},b2[3]{500,0,0};
        check(!jump.Step(a2,300,1000)&&!jump.Step(b2,300,15000)&&!jump.Step(b2,300,15000)&&jump.Step(b2,300,29000),"a 1.7 m jump is refused, then followed again");
        check(!jump.Step(b2,300,200000),"a gap in tracking is not a path");
    }
    const float scale=300;float foot[3]{0,0,0},a[3]{-200,0,400},b[3]{-90,0,400},c[3],dist,height;
    check(Reaches(a,b,foot,scale,.35f,c,&dist,&height)==Hit&&std::abs(dist-.3f)<.001f,"straight punch to the chest hits");
    float hookA[3]{-60,-150,450},hookB[3]{-60,30,450};
    check(Reaches(hookA,hookB,foot,scale,.35f,c,&dist,&height)==Hit,"sideways hook across the body hits");
    float fastA[3]{-200,0,400},fastB[3]{200,0,400};
    check(Reaches(fastA,fastB,foot,scale,.35f,c,&dist,&height)==Hit&&dist<.01f,"a swing that passes right through still hits");
    check(Reaches(b,a,foot,scale,.35f,c,&dist,&height)==NotToward,"pulling the hand back does not hit");
    float shortB[3]{-150,0,400};check(Reaches(a,shortB,foot,scale,.35f,c,&dist,&height)==TooFar,"falling short does not hit");
    float lowA[3]{-200,0,30},lowB[3]{-90,0,30};check(Reaches(lowA,lowB,foot,scale,.35f,c,&dist,&height)==TooLow,"ankle height does not hit");
    float hiA[3]{-200,0,700},hiB[3]{-90,0,700};check(Reaches(hiA,hiB,foot,scale,.35f,c,&dist,&height)==TooHigh,"over the head does not hit");
    float downA[3]{-95,0,600},downB[3]{-85,0,400};check(Reaches(downA,downB,foot,scale,.35f,c,&dist,&height)==NotToward,"dropping the hand beside someone does not hit");
    check(Reaches(a,a,foot,scale,.35f,c,&dist,&height)!=Hit,"a still hand out of reach does not hit");
    check(Reaches(b,b,foot,scale,.35f,c,&dist,&height)==NotToward,"a still hand within reach does not hit");
    float bad[3]{0,0,std::numeric_limits<float>::infinity()};check(Reaches(a,b,bad,scale,.35f,c,&dist,&height)==BadInput,"invalid position rejected");
    check(Reaches(a,b,foot,0,.35f,c,&dist,&height)==BadInput,"invalid scale rejected");
    float bigA[3]{-400,0,800},bigB[3]{-180,0,800};check(Reaches(bigA,bigB,foot,600,.35f,c,&dist,&height)==Hit,"reach follows world scale");
    check(KindOf(1u<<TagEnemy,false)==KindAllowed,"enemies allowed");
    check(KindOf(1u<<TagCivilian,false)==KindExcluded&&KindOf(0,false)==KindNotEnemy,"civilians and unmarked people refused by default");
    check(KindOf(1u<<TagCivilian,true)==KindAllowed&&KindOf(0,true)==KindAllowed,"the civilians setting allows them");
    bool kept=true;for(int t:ExcludedTags)if(KindOf((1u<<t)|(1u<<TagEnemy)|(1u<<TagCivilian),true)!=KindExcluded)kept=false;
    check(kept,"the game's own knockout exclusions stay excluded with the civilians setting");
    // Seated: the body is 60 cm behind where the game places the character.
    float bones[9]{180,0,200, 180,0,300, 180,10,400},seatA[3]{60,0,390},seatB[3]{140,0,390};
    check(Reaches(seatA,seatB,foot,scale,.35f,c,&dist,&height)!=Hit,"seated body is out of the standing reach");
    check(ReachesBones(seatA,seatB,bones,3,scale,BoneReachMetres,c,&dist)==Hit&&dist<BoneReachMetres,"a punch to the seated body hits its bones");
    check(ReachesBones(seatB,seatA,bones,3,scale,BoneReachMetres,c,&dist)==NotToward,"pulling away from the body does not hit");
    float farB[3]{80,0,390};check(ReachesBones(seatA,farB,bones,3,scale,BoneReachMetres,c,&dist)==TooFar,"falling short of the body does not hit");
    check(ReachesBones(seatA,seatB,bones,0,scale,BoneReachMetres,c,&dist)==BadInput,"no bones, no body hit");
    float broken[3]{0,0,std::numeric_limits<float>::quiet_NaN()};check(ReachesBones(seatA,seatB,broken,1,scale,BoneReachMetres,c,&dist)==BadInput,"invalid bones are ignored");
    check(TypeFor(true,true,1u<<TagEnemy)==TypeLethal,"a weapon kills an enemy");
    check(TypeFor(true,true,1u<<TagCivilian)==TypeKnockout&&TypeFor(true,true,0)==TypeKnockout,"a weapon only knocks out a civilian");
    check(TypeFor(true,true,(1u<<TagEnemy)|(1u<<TagCivilian))==TypeKnockout,"someone marked both ways is only knocked out");
    check(TypeFor(false,true,1u<<TagEnemy)==TypeKnockout,"a hand never kills");
    check(TypeFor(true,false,1u<<TagEnemy)==TypeKnockout,"WeaponHitLethal=0 never kills");
    float frame[16]{0,1,0,0, 0,0,-1,0, 1,0,0,0, 50,60,70,1},worldP[3]{50,360,70},loc[3];
    Local(worldP,frame,300,loc);check(std::abs(loc[0]-1)<.001f&&std::abs(loc[1])<.001f&&std::abs(loc[2])<.001f,"a point is measured in the player's own frame");
    // A refused touch (someone already down, or a wall) must not cost the next target the swing.
    {
        Wait w;const uint64_t t=100000;
        check(w.Ready(0,t)&&w.Ready(3,t),"a fresh hand and weapon may hit");
        w.Tried(0,false,false,t);w.Tried(2,true,false,t);
        check(w.Ready(0,t)&&w.Ready(0,t+5)&&w.Ready(3,t+5),"a refused touch leaves the hand and weapon ready for the next person");
        w.Tried(0,false,true,t);
        check(!w.Ready(0,t+399)&&w.Ready(0,t+400)&&w.Ready(1,t)&&w.Ready(2,t),"a hit makes only that hand wait 400 ms");
        w.Tried(4,true,true,t);
        check(!w.Ready(2,t+1)&&!w.Ready(5,t+399)&&w.Ready(2,t+400)&&w.Ready(1,t+1),"a weapon hit makes every point of the weapon wait, not the hands");
    }
    check(DefaultSpeedMetres==4.f,"swing speed default is 4, as accepted");
    {
        BumpWait w;
        check(w.Touch(10000),"first NPC approach may notify the native AI");
        check(!w.Touch(10000)&&!w.Touch(10010),"both hands in one contact send only one bump");
        bool repeated=false;
        for(uint64_t t=10020;t<=14000;t+=10)repeated|=w.Touch(t);
        check(!repeated,"continuous contact never repeatedly notifies the NPC");
        check(!w.Touch(14199)&&w.Touch(14399),"new contact needs 200 ms separation");
        check(!w.Touch(14600)&&!w.Touch(15800)&&w.Touch(16000),"rapid repeat approaches respect the 1.5 s cooldown");
        check(!w.Touch(15900),"a backwards clock cannot bypass the bump cooldown");
        BumpWait other;check(other.Touch(16000),"another NPC has its own contact latch");
    }
    return fail;
}
