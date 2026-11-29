#include "SprintDirection.h"
#include "CoverFollow.h"
#include "NativeHeading.h"
#include <cstdio>
#include <limits>
int main(){
    using namespace SprintDirection;
    int fail=0;auto check=[&](bool ok,const char* label){printf("%s %s\n",ok?"PASS":"FAIL",label);if(!ok)++fail;};
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(std::abs(Step(0,1.f,.25f)-.25f)<1e-5f,"turns no faster than the rate");
    check(std::abs(Step(.9f,1.f,.25f)-1.f)<1e-5f,"stops on the direction");
    check(std::abs(Wrap(Step(3.f,-3.f,.1f)-3.1f))<1e-4f,"takes the short way past straight behind");
    check(std::abs(Step(.3f,0,1.f))<1e-6f,"comes all the way back when the sprint ends");
    check(Step(.4f,nan,.1f)==.4f&&Step(nan,0,.1f)==0&&Step(.4f,1,0)==.4f,"bad values change nothing");
    check(Wanted(true,false,0)&&Wanted(false,true,.5f)&&!Wanted(false,true,.1f)&&!Wanted(false,false,1)&&!Wanted(false,true,nan),"sprinting, or the button held with the stick pushed");
    // The view stays put: turning the game's camera by the offset and back is no turn at all.
    CameraMath::Matrix at{};at.m[12]=5;at.m[13]=6;at.m[14]=7;at.m[15]=1;
    const float view=.7f,offset=1.2f;
    auto game=NativeHeading::Base(view+offset,at);
    Turn(game.m,-offset);
    const auto still=NativeHeading::Base(view,at);
    bool same=true;for(int i=0;i<16;i++)if(std::abs(game.m[i]-still.m[i])>1e-5f)same=false;
    check(same,"the view does not move while the body turns");
    // The body ends up facing the direction.
    float want{};const auto hand=NativeHeading::Base(-2.1f,at);
    check(CoverFollow::YawFromForward(hand.m+8,want)&&std::abs(Wrap(want+2.1f))<1e-4f,"a direction gives the look angle that faces it");
    check(std::abs(Wrap(view+Wrap(want-view)-want))<1e-4f,"view plus offset is the direction");
    return fail;
}
