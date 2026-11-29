#include "HandPunch.h"
#include <cstdio>
#include <limits>
int main(){
    using namespace HandPunch;
    int fail=0;auto check=[&](bool ok,const char* label){printf("%s %s\n",ok?"PASS":"FAIL",label);if(!ok)++fail;};
    Speed s;float p[3]{};
    check(s.Step(p,1000)==0,"first sample has no speed");
    p[0]=.064f;check(s.Step(p,1016)==0,"one short interval is not trusted");
    p[0]=.128f;check(std::abs(s.Step(p,1032)-4.f)<.01f,"4 m/s over two samples");
    check(std::abs(s.Step(p,1032)-4.f)<.01f,"repeated sample changes nothing");
    p[0]=.9f;check(s.Step(p,1048)==0,"77 cm tracking jump resets");
    p[0]=.91f;check(s.Step(p,1200)==0,"tracking gap resets");
    p[0]=std::numeric_limits<float>::quiet_NaN();check(s.Step(p,1216)==0&&s.count==0,"invalid sample resets");
    Speed slow;float q[3]{};float last=0;
    for(int i=0;i<12;i++){q[0]=.016f*float(i);last=slow.Step(q,2000+16*i);}
    check(std::abs(last-1.f)<.01f,"reaching at 1 m/s stays well under the threshold");
    // True 2 m/s at 90 Hz, seen through a 15.6 ms clock.
    Speed noisy;float worst=0;uint64_t seen=0;
    for(int i=0;i<200;i++){
        const double ms=i*1000./90;const uint64_t k=3000+uint64_t(double(uint64_t(ms/15.625))*15.625);
        if(k==seen)continue;
        seen=k;const float r[3]{float(ms*.002),0,0};worst=std::max(worst,noisy.Step(r,k));
    }
    check(worst<DefaultSpeedMetres,"2 m/s through the coarse clock never reads as a punch");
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
    float from[3]{-100,0,400},gentle[3]{150,0,-60},out[3]{9,9,9};
    check(PushVelocity(from,gentle,foot,scale,1.5f,out)&&std::abs(out[0]-150)<.01f&&out[1]==0&&out[2]==0,"gentle contact moves a person sideways only");
    float quick[3]{1200,0,0};check(PushVelocity(from,quick,foot,scale,1.5f,out)&&std::abs(out[0]-450)<.01f,"a quick hand moves them no faster than the limit");
    float backHand[3]{-150,0,0};check(!PushVelocity(from,backHand,foot,scale,1.5f,out),"a hand moving away does not pull them");
    float along[3]{0,150,0};check(!PushVelocity(from,along,foot,scale,1.5f,out),"a hand sliding past does not move them");
    float resting[3]{10,0,0};check(!PushVelocity(from,resting,foot,scale,1.5f,out),"a resting hand does not move them");
    float frame[16]{0,1,0,0, 0,0,-1,0, 1,0,0,0, 50,60,70,1},worldP[3]{50,360,70},loc[3];
    Local(worldP,frame,300,loc);check(std::abs(loc[0]-1)<.001f&&std::abs(loc[1])<.001f&&std::abs(loc[2])<.001f,"a point is measured in the player's own frame");
    Contact push;
    for(uint64_t t=1000;t<=1300;t+=16)push.Touch(t);
    check(push.Pushing(1310)&&push.Pushing(1600),"a hand that has been pushing cannot strike at once");
    check(!push.Pushing(1900),"half a second off them and it can");
    Contact swing;swing.Touch(5000);swing.Touch(5016);
    check(!swing.Pushing(5040),"the moment of contact before a swing lands does not block it");
    Contact again;again.Touch(1000);again.Touch(1100);again.Touch(1900);
    check(again.Held()==0,"a new touch after a gap starts over");
    check(!Contact{}.Pushing(100)&&!Stumbles(Contact{},5,5),"no contact, nothing");
    check(Stumbles(push,.3f,.12f)&&Stumbles(push,1.2f,0),"a real push stumbles them");
    check(!Stumbles(push,.3f,.04f),"a brush does not");
    Contact brief;brief.Touch(1000);check(!Stumbles(brief,3,0),"one instant of contact does not");
    check(SideOf(0)==0&&SideOf(1)==1&&SideOf(2)==0&&SideOf(5)==0,"the weapon belongs to the right hand");
    check(ReactionScore("MediumHit")>ReactionScore("Hit")&&ReactionScore("Hit")>0,"the stagger for a medium shot is preferred, then the flinch");
    check(!ReactionScore("HitMelee")&&!ReactionScore("BigHit")&&!ReactionScore("Hit_EMP")&&!ReactionScore("KnockDown")&&!ReactionScore("hit")&&!ReactionScore("")&&!ReactionScore(nullptr),"no other reaction is ever used, HitMelee included");
    check(CanStagger(1u<<TagEnemy,70)&&!CanStagger(1u<<TagCivilian,70)&&!CanStagger((1u<<TagEnemy)|(1u<<TagCivilian),70)&&!CanStagger(1u<<TagEnemy,1)&&!CanStagger(0,70),"only an enemy who could survive a shot staggers");
    check(std::abs(StepDistance(.8f)-1.5f)<.001f&&StepDistance(.1f)==1.2f&&StepDistance(5)==2.2f,"a pushed person walks a short way off");
    check(IsKnockDown("KnockDown")&&!IsKnockDown("KnockDown_GetUp")&&!IsKnockDown("HitMelee")&&!IsKnockDown("Takedown_Knockdown")&&!IsKnockDown("")&&!IsKnockDown(nullptr),"a shove uses KnockDown and nothing else");
    {
        Contact c;c.Touch(9000);
        check(!Shoves(c,3,DefaultShoveMetres,0,9000),"a hand only just arriving may still be a punch");
        c.Touch(9031);
        check(Shoves(c,3,DefaultShoveMetres,0,9031)&&!Shoves(c,1.5f,DefaultShoveMetres,0,9031),"a firm shove knocks down, a gentle touch does not");
        check(!Shoves(c,3,DefaultShoveMetres,8000,9031)&&Shoves(c,3,DefaultShoveMetres,3000,9031),"not again until they have had time to get up");
        check(!Notices(c)&&!Shoves(Contact{},9,DefaultShoveMetres,0,9031)&&!Notices(Contact{}),"a moment's contact is not yet noticed, and no contact is nothing");
        c.Touch(9160);check(Notices(c),"a hand left on someone is noticed");
        check(DefaultShoveMetres<DefaultSpeedMetres,"a shove is slower than a punch");
        check(Stands(1.f,1.05f)&&!Stands(.6f,1.05f)&&!Stands(1,0),"someone standing is told from someone on the floor");
        check(!GetUpOver(0,1000,2000,false)&&!GetUpOver(1900,1000,2000,false)&&GetUpOver(1700,1000,2000,false)&&!GetUpOver(1000,1000,1500,false)&&GetUpOver(0,1000,1000+GetUpMs,false)&&GetUpOver(0,1000,1001,true),
            "a get-up is over once they have stood a moment, or in the end");
        check(LostPose(94,96)&&!LostPose(96,96)&&!LostPose(0,0),"a body without a pose is noticed");
        float tall[60]{};for(int i=0;i<20;i++)tall[3*i+2]=100.f+float(i);
        check(std::abs(MeanHeight(tall,20,100,10)-.95f)<.001f&&MeanHeight(tall,5,100,10)==0&&MeanHeight(tall,20,100,0)==0,"how high the body is");
    }
    check(DefaultSpeedMetres>=5.f,"a knockout needs a real swing");
    // The shove that knocked someone out on bc3abb6: touching at 4.25 m/s, 109 ms later 4.68.
    Contact shove;for(uint64_t t=41895062;t<=41895171;t+=15)shove.Touch(t);
    check(shove.Pushing(41895171),"a shove that speeds up while touching stays a shove");
    Contact landing;landing.Touch(7000);landing.Touch(7030);
    check(!landing.Pushing(7031),"a swing still lands when it touched 30 ms before its speed was seen");
    // The other one: 5.02 m/s, a second after pushing the same person.
    check(5.02f<NeededSpeed(DefaultSpeedMetres,41899859,41900875),"the next shove a second later is not a hit");
    check(NeededSpeed(DefaultSpeedMetres,41873812,41876437)==DefaultSpeedMetres,"two seconds after pushing, a normal swing hits again");
    check(NeededSpeed(5,0,100)==5&&NeededSpeed(5,200,100)==5,"someone never pushed needs no more");
    return fail;
}
