// Offline checks of the image settings' values and the experimental render scale.
#include <cstdio>
#include "ImageAdjust.h"
#include "RenderScale.h"
#include "FrameCapture.h"
#include "RoomscaleTrace.h"
#include "HeadCenteredTurning.h"
#include "PhysicalFollow.h"
static int failures=0;
static void Check(bool ok,const char* name){printf("%s %s\n",ok?"PASS":"FAIL",name);if(!ok)++failures;}
static bool Near(float a,float b){return std::abs(a-b)<.0005f;}
int main() {
    {
        Transport::Pose ref{};ref.orientation.w=1;
        auto head=ref;head.position={.5f,.25f,-.3f};head.orientation={0,.5f,0,.8660254f};
        auto p=RoomscaleTrace::offset(ref,head);
        Check(Near(p.x,.5f)&&Near(p.y,.3f)&&Near(p.z,.25f)&&Near(p.yaw,60),"roomscale: relative pose axes and yaw");
        p=RoomscaleTrace::offset(head,head);
        Check(Near(p.x,0)&&Near(p.y,0)&&Near(p.z,0)&&Near(p.yaw,0),"roomscale: recenter removes offset");
        RoomscaleTrace::Recorder recorder;
        RoomscaleTrace::Row r{};r.tick=100;
        recorder.record(r);
        Check(!recorder.active&&recorder.count==0,"roomscale: dormant by default");
        recorder.active=true;recorder.record(r);
        Check(!recorder.due(101,0,0,0)&&recorder.due(101,2,0,0)&&recorder.due(101,0,0,2)&&recorder.due(250,0,0,0),"roomscale: cadence, ladder entry and reset");
        recorder.button(true);recorder.button(true);recorder.button(false);
        recorder.direction(-1,0);++recorder.queries[2];++recorder.queries[0];
        Check(recorder.due(102,0,0,0),"roomscale: short interact press survives polling");
        recorder.record(r);recorder.record(r);
        Check(Near(recorder.rows[1].lastForwardYaw,90)&&recorder.rows[2].lastForwardYaw==999.f,"roomscale: no stale candidate yaw");
        Check(recorder.rows[1].presses==1&&recorder.rows[1].queries[2]==1&&recorder.rows[1].queries[0]==1&&!recorder.rows[2].presses&&!recorder.rows[2].queries[2],"roomscale: count once per interval");
    }
    {
        using namespace HeadCenteredTurning;
        Transport::Pose h{},ref{};ref.orientation.w=h.orientation.w=1;
        h.position={-.208f,.036f,-.353f};
        Pivot pivot;pivot.reset(ref);
        Sample a{1,2,100,0,300,{}};
        Check(!pivot.update(a,h,ref).eligible,"pivot: first pose establishes baseline");
        const auto v=CameraMath::HeadWorld(NativeHeading::Base(0,{}),ref,h,300);
        a.yaw=-.523598776f;
        auto change=pivot.update(a,h,ref);
        const auto w=CameraMath::HeadWorld(NativeHeading::Base(a.yaw,{}),ref,h,300);
        Check(change.eligible&&Near(change.savedCm,std::hypot(.208f,.353f)*200*std::sin(.261799388f))&&
              Near(v.m[12],w.m[12])&&Near(v.m[13],w.m[13])&&Near(v.m[14],w.m[14]),"pivot: stationary head at measured offset");
        Check(pivot.update(a,h,ref).radians==0,"pivot: repeated heading cannot apply twice");
        auto before=ref;
        a.actor=3;a.yaw=2;
        bool skip=!pivot.update(a,h,ref).eligible;
        a.tick+=250;a.yaw=1;skip&=!pivot.update(a,h,ref).eligible;
        pivot.pause();a.yaw=0;skip&=!pivot.update(a,h,ref).eligible;
        a.manager=4;a.yaw=-1;skip&=!pivot.update(a,h,ref).eligible;
        a.base.x=600;a.yaw=1;skip&=!pivot.update(a,h,ref).eligible;
        a.scale=250;a.yaw=2;skip&=!pivot.update(a,h,ref).eligible;
        Check(skip&&ref.position.x==before.position.x&&ref.position.z==before.position.z,"pivot: no catch-up across player, clock, pause, manager, cut or scale changes");
        ref=h;pivot.reset(ref);pivot.update(a,h,ref);a.yaw=3;
        Check(pivot.update(a,h,ref).savedCm==0,"pivot: F9 clears previous offset");
    }
    {
        using namespace PhysicalFollow;
        State state{};
        Transport::Pose head{},ref{};
        head.orientation.w=ref.orientation.w=1;
        HeadCenteredTurning::Pivot pivot;pivot.reset(ref);
        HeadCenteredTurning::Sample s{1,2,100,0,300,{}};
        Feedback log{};
        auto frame=[&](bool rotate=true,bool walk=true){
            log={};state.update(s,s.tick,s.tick,head,ref,pivot,rotate,walk,log);
        };
        frame();
        head.position.x=.1f;s.tick+=20;frame();
        Check(log.speed==0&&state.takeTurn()==0,"room: lean");
        head.position.x=.2f;head.orientation={0,.38268343f,0,.92387953f};
        s.tick+=20;frame();
        const float step=state.takeTurn();
        Check(std::abs(step-3*Deg)<.0001f&&state.takeTurn()==0,"room: one bounded turn");
        state.confirmed(step);s.yaw+=step;
        const auto expected=CameraMath::HeadWorld(NativeHeading::Base(0,{}),ref,head,300);
        state.settle(ref,pivot);
        float v[4]{0,0,23,1};
        Check(state.offer(v)&&std::abs(v[0]-180)<.001f&&v[2]==23&&v[3]==1,"room: horizontal velocity");
        Check(!state.offer(v)&&!state.ready(2,2,s.tick)&&!state.ready(1,2,s.tick+100),"room: native, owner, stale");
        s.base.x=3;s.tick+=20;frame();
        auto base=NativeHeading::Base(s.yaw,{});base.m[12]=3;
        const auto actual=CameraMath::HeadWorld(base,ref,head,300);
        Check(std::abs(log.travel-.01f)<.0001f&&std::abs(actual.m[12]-expected.m[12])<.001f&&
            std::abs(actual.m[8]-expected.m[8])<.0001f,"room: partial walk and turn counted once");
        for(int i=0;i<11;++i){v[0]=v[1]=0;state.offer(v);s.tick+=20;frame();}
        Check(log.blocked&&log.speed==0&&std::abs(ref.position.x-.01f)<.0001f,"room: no wall debt");
        head.position.x=.4f;s.tick+=20;frame(false,false);
        Check(log.speed==0&&state.takeTurn()==0,"room: both disabled");
        state.pause();
        Check(!state.ready(1,2,s.tick),"room: reset");
    }
    using namespace ImageAdjust;
    Check(Settings{}.Neutral(),"image: 0 and 0 is the plain copy");
    bool same=true;for(int i=0;i<=255;++i)same=same&&Near(Apply(i/255.f,{}),i/255.f);
    Check(same,"image: neutral values change no shade");
    Check(Near(Apply(0,{50,0}),0)&&Near(Apply(1,{50,0}),1),"image: brightness keeps black and white");
    Check(Apply(.25f,{25,0})>.25f&&Apply(.25f,{-25,0})<.25f,"image: brightness raises and lowers shadows");
    Check(Apply(.25f,{0,25})<.25f&&Apply(.75f,{0,25})>.75f,"image: contrast spreads shades from the middle");
    Check(Near(Apply(.5f,{0,50}),.5f),"image: contrast keeps mid grey");
    Check(Parse(L"15")==15&&Parse(L"-10")==-10,"image: values read from the file");
    Check(Parse(L"7")==5&&Parse(L"999")==50&&Parse(L"-999")==-50,"image: values snap to steps and limits");
    Check(Parse(L"junk")==0&&Parse(L"")==0&&Parse(L"5x")==0,"image: bad text means neutral");
    Check(Decode(Encode(-50))==-50&&Decode(Encode(50))==50&&Decode(Encode(0))==0,"image: values survive the game-to-companion link");
    Check(ValidWire(0)&&ValidWire(Encode(-50))&&!ValidWire(50)&&!ValidWire(152)&&!ValidWire(108),"image: invalid link values refused");
    using namespace RenderScale;
    Check(RenderScale::Parse(L"1")==1.f&&RenderScale::Parse(L"junk")==1.f&&RenderScale::Parse(L"")==1.f,"scale: absent or bad text is off");
    Check(RenderScale::Parse(L".5")==1.f&&RenderScale::Parse(L"9")==2.f,"scale: limited to 1.0 through 2.0");
    {auto s=RenderScale::Apply(3048,3264,16384,8192,1.f);Check(s.width==3048&&s.height==3264,"scale: 1.0 leaves the size unchanged");}
    {auto s=RenderScale::Apply(3048,3264,16384,8192,1.25f);Check(s.width==3810&&s.height==4080,"scale: 1.25 multiplies both sides");}
    {auto s=RenderScale::Apply(3048,3264,16384,8192,1.33f);Check(s.width%2==0&&s.height%2==0,"scale: sizes stay even");}
    {auto s=RenderScale::Apply(3048,3264,4096,4096,2.f);Check(s.width<=4096&&s.height<=4096&&s.height>=4094,"scale: stays inside the runtime's limit");}
    {auto s=RenderScale::Apply(5000,5000,4096,4096,2.f);Check(s.width==5000&&s.height==5000,"scale: never shrinks the recommended size");}
    {
        using namespace FrameCapture;
        Request game;Receiver host;
        Check(!game.Poll(false,true)&&game.Next(true)==Linked,"linked F8 idle");
        Check(game.Poll(true,true)&&!game.Poll(true,true)&&!game.Poll(false,true)&&game.Next(true)==Requested,
              "linked F8 survives a dropped frame and release");
        host.mode=game.Next(true);game.pending=false;
        Check(host.Take(false,true)&&!host.Take(true,false)&&!host.Take(true,true),
              "linked F8 fires once without host key, never on repeated frame");
        Check(game.Poll(true,true)&&game.Next(true)==Requested,"linked F8 rearms");
        game.Poll(false,true,1000);
        Check(!game.pending,"linked F8 expires if delivery stalls for a second");
        game.Poll(false,false);host.mode=game.Next(false);
        Check(!game.pending&&host.Take(true,false)&&!host.Take(false,true),"off keeps independent F8");
    }
    return failures?1:0;
}
