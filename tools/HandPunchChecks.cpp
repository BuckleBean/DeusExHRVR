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
    return fail;
}
