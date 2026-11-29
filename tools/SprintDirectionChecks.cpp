#include "SprintDirection.h"
#include <cstdio>
#include <limits>
int main(){
    using namespace SprintDirection;
    int fail=0;auto check=[&](bool ok,const char* label){printf("%s %s\n",ok?"PASS":"FAIL",label);if(!ok)++fail;};
    auto same=[](float x,float y,float a,float b){return std::abs(x-a)<1e-4f&&std::abs(y-b)<1e-4f;};
    const float nan=std::numeric_limits<float>::quiet_NaN();
    float h[2]{};
    const float level[3]{3,4,9},up[3]{.01f,0,1},bad[3]{nan,1,0};
    check(Heading(level,h)&&same(h[0],h[1],.6f,.8f),"a direction keeps only its heading");
    check(!Heading(up,h)&&!Heading(bad,h),"straight up, or not a number, gives no direction");
    // For many facings and directions: what the game makes of sprinting straight ahead (6.5 along
    // minus row 1 of his matrix) ends up along the direction, at the same speed.
    bool along=true,kept=true,back=true;
    for(float yaw=-6.f;yaw<6.f;yaw+=.37f)for(float want=-3.f;want<3.f;want+=.41f) {
        const float to[2]{std::cos(want),std::sin(want)};float a{};
        if(!Angle(yaw,to,a)){along=false;continue;}
        float v[2]{6.5f*std::sin(yaw),-6.5f*std::cos(yaw)};
        Turn(v,a);
        if(!same(v[0],v[1],6.5f*to[0],6.5f*to[1]))along=false;
        float side[2]{-std::cos(yaw),-std::sin(yaw)};Turn(side,a);
        if(!same(side[0],side[1],to[1],-to[0]))kept=false;
        // His speed told along his own axes (minus row 0, minus row 1), turned back, is straight ahead.
        float local[2]{-(v[0]*std::cos(yaw)+v[1]*std::sin(yaw)),-(-v[0]*std::sin(yaw)+v[1]*std::cos(yaw))};
        Turn(local,-a);
        if(std::abs(local[0])>1e-3f||std::abs(local[1]-6.5f)>1e-3f)back=false;
    }
    check(along,"sprinting straight ahead goes along the direction, at the same speed");
    check(kept,"sideways stays to the same side of the direction");
    check(back,"his speed along the direction is told as straight ahead");
    float a{};const float to[2]{1,0},badTo[2]{nan,0};
    check(!Angle(nan,to,a)&&!Angle(0,badTo,a),"bad values give no angle");
    check(Angle(Pi/2,to,a)&&std::abs(a)<1e-4f,"facing the direction already changes nothing");
    return fail;
}
