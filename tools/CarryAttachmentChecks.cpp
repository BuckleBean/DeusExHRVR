#include "CarryAttachment.h"
#include "CarriedBoxGrip.h"
#include <cstdio>
#include <limits>
using namespace CameraMath;
bool Near(float a,float b){return std::abs(a-b)<.002f;}
bool ContactAtHand(const CarryAttachment::Attachment& a,const Matrix& object,const Matrix& hand) {
    for(int j=0;j<3;j++){float p=object.m[12+j];for(int i=0;i<3;i++)p+=a.contact[i]*object.m[i*4+j];if(!Near(p,hand.m[12+j]))return false;}return true;
}
int main() {
    int failures=0;auto check=[&](bool ok,const char* label){printf("%s %s\n",ok?"PASS":"FAIL",label);if(!ok)++failures;};
    Matrix hand=Rotation({0,0,0,1}),object=hand,out{};hand.m[12]=10;object.m[12]=30;
    float contact[3]{10,0,0};CarryAttachment::Attachment a;
    check(a.Capture(hand,object,contact,300),"capture a real surface offset");
    check(a.Target(hand,out)&&Near(out.m[12],30)&&ContactAtHand(a,out,hand),"initial touching grab has no position jump or gap");
    hand.m[12]=45;hand.m[13]=20;hand.m[14]=80;
    check(a.Target(hand,out)&&Near(out.m[12],65)&&Near(out.m[13],20)&&Near(out.m[14],80),"translation follows the hand in all three axes");
    const float r=std::sqrt(.5f);
    hand=Rotation({0,0,r,r});hand.m[12]=10;
    check(a.Target(hand,out)&&ContactAtHand(a,out,hand)&&Near(out.m[12],10)&&Near(out.m[13],20),"quarter turn pivots the object around the grabbed surface");
    for(int axis=0;axis<3;axis++) {
        float q[4]{0,0,0,1};q[axis]=r;q[3]=r;hand=Rotation({q[0],q[1],q[2],q[3]});
        float native[4]{};bool ok=a.Target(hand,out)&&CarryAttachment::Quat(out,native);
        auto back=Rotation({native[0],native[1],native[2],native[3]});
        for(int i=0;i<12;i++)ok=ok&&Near(back.m[i],out.m[i]);
        check(ok&&ContactAtHand(a,out,hand),"native quaternion round trip preserves the wrist turn and anchor");
    }
    for(int axis=0;axis<3;axis++) {
        float q[4]{};q[axis]=1;hand=Rotation({q[0],q[1],q[2],q[3]});float converted[4]{};
        bool ok=CarryAttachment::Quat(hand,converted);auto back=Rotation({converted[0],converted[1],converted[2],converted[3]});
        for(int i=0;i<12;i++)ok=ok&&Near(hand.m[i],back.m[i]);check(ok,"half-turn conversion stays finite");
    }
    Matrix tilted=Rotation({r,0,0,r});tilted.m[12]=30;
    hand=Rotation({0,r,0,r});contact[0]=30;contact[1]=5;contact[2]=0;
    check(a.Capture(hand,tilted,contact,300)&&a.Target(hand,out)&&ContactAtHand(a,out,hand),"pre-rotated object retains orientation relative to either hand");
    for(int i=0;i<12;i++)if(!Near(out.m[i],tilted.m[i])){check(false,"original orientation preserved");break;}
    a.Reset();check(!a.Target(hand,out),"drop or failed grab discards attachment");
    Matrix bad=hand;bad.m[0]=std::numeric_limits<float>::quiet_NaN();
    check(!a.Capture(bad,object,contact,300),"invalid tracking cannot create attachment");
    bad=Rotation({0,0,0,1});bad.m[0]=-1;
    check(!CarryAttachment::Rigid(bad),"reflected frame rejected");
    contact[0]=10000;check(!a.Capture(hand,object,contact,300),"implausible surface offset rejected");
    namespace Grip=CarriedBoxGrip;
    // Fixture dimensions in reference millimetres. The selected spot is on
    // the near face. Rotate its front rim from 75 mm to the centre of a face.
    auto fixture=[](bool left,double back,double front,double top){
        Grip::Shape s;
        s.centre=Grip::Scale({(left?1.:-1.)*80,(front-back)/2,(top-95)/2},Grip::unit);
        s.size=Grip::Scale({160,front+back,top+95},Grip::unit);
        s.rotation={0,0,0,1};s.box=true;
        return s;
    };
    Matrix rest=Rotation({0,0,0,1});
    float origin[3]{};
    for(bool left:{false,true})for(bool human:{false,true}){
        auto edge=fixture(left,140,75,95);
        auto hook=Grip::Choose(edge,rest,origin,left,human);
        auto brace=Grip::Choose(fixture(left,180,180,150),rest,origin,left,human);
        auto corner=Grip::Choose(fixture(left,120,75,51),rest,origin,left,human);
        auto narrow=Grip::Choose(fixture(left,0,68,55),rest,origin,left,human);
        check(hook.valid()&&hook.left==left&&hook.human==human&&hook.offset>10&&hook.offset<14,
              "box stand-off matches the physical hand and mesh");
        check(brace.valid()&&corner.valid()&&brace.fingers[1].middle<20&&hook.fingers[1].middle>30&&
              corner.fingers[0].middle>25,"flat brace and rim wrap use different finger shapes");
        check(narrow.valid()&&narrow.thumb.bend>24&&narrow.offset>hook.offset,"narrow box leaves room for thumb opposition");
        check(!Grip::Choose(edge,rest,origin,!left,human).valid(),"box behind the palm retains ordinary attachment");
        auto turned=Rotation({0,0,r,r});auto local=edge;
        local.rotation={0,0,r,r};local.centre={-edge.centre[1]+7,edge.centre[0]-21,edge.centre[2]+13};
        float hit[]{7,-21,13};
        for(int j=0;j<3;j++)turned.m[12+j]=hit[j];
        auto moved=Grip::Choose(local,turned,hit,left,human);
        check(moved.valid()&&Near(moved.offset,hook.offset)&&
            std::abs(moved.fingers[1].root-hook.fingers[1].root)<2,"world rotation and translation preserve local edge fit");
        auto held=rest;
        for(int j=0;j<3;j++)held.m[12+j]=float(edge.centre[j]);
        CarryAttachment::Attachment grab;
        bool pinned=grab.Capture(rest,held,origin,316);
        for(auto wrist:{rest,turned,Rotation({r,0,0,r}),Rotation({0,1,0,0})}){
            Matrix target{};
            pinned=pinned&&grab.Target(wrist,target);
            auto expected=wrist;
            Grip::Place(hook,wrist,target);
            for(int j=0;j<3;j++)expected.m[12+j]+=(left?1.f:-1.f)*hook.offset*wrist.m[j];
            pinned=pinned&&ContactAtHand(grab,target,expected);
            for(int j=0;j<12;j++)pinned=pinned&&Near(target.m[j],wrist.m[j]);
        }
        check(pinned,"picked point tracks the palm through wrist turns without rotating the load independently");
        Grip::Display visible;
        visible.publish(hook,100,80);
        check(visible.read(112,80,left,human).valid()&&!visible.read(112,80,!left,human).valid()&&
            !visible.read(112,80,left,!human).valid()&&!visible.read(112,100,left,human).valid()&&
            !visible.read(226,80,left,human).valid(),"stale, wrong-side, changed rig and replacement grabs cannot borrow a fit");
        Grip::Transition blend;
        float last=0;bool smooth=true;
        for(unsigned j=0;j<=20;j++){
            float value=blend.step(100+j*10,j,hook,true,left,human);
            smooth=smooth&&value>=last&&value-last<.12f&&value==blend.step(101+j*10,j,hook,true,left,human);
            last=value;
        }
        check(smooth&&last==1,"box closes gradually once per scene and persists independently of grip input");
        for(unsigned j=21;j<=34;j++)last=blend.step(100+j*10,j,{},true,left,human);
        check(last==0&&!blend.last.valid(),"release clears the pose");
        blend.step(500,50,hook,true,left,human);
        check(blend.step(532,51,hook,true,left,human)>0&&blend.step(540,52,hook,false,left,human)==0&&
            !blend.last.valid(),"mode or weapon override clears the blend immediately");
    }
    InteractionCurl::GripEnvelope normal{},fitted{};
    for(auto* e:{&normal,&fitted}){
        e->Update(10,1,1,true,1);
        e->Update(140,2,1,true,1);
    }
    check(normal.Update(275,3,1,true,0)>.28f&&fitted.Update(275,3,1,true,0,true)==0,
          "settling into a box clears a previous fist earlier without changing ordinary opening speed");
    auto sample=fixture(false,140,75,95);
    auto reject=[&](Grip::Shape s){return !Grip::Choose(s,rest,origin,false,false).valid();};
    auto missing=sample;missing.box=false;auto thin=sample;thin.size[0]=1;
    auto invalid=sample;invalid.rotation.w=std::numeric_limits<float>::quiet_NaN();
    auto wrong=sample;wrong.centre[0]=0;
    check(reject(missing)&&reject(thin)&&reject(invalid)&&reject(wrong)&&
          !Grip::Choose(sample,bad,origin,false,false).valid(),"unsupported geometry, non-surface hit and malformed poses keep the original hold");
    return failures?1:0;
}
