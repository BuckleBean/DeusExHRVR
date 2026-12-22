// Offline checks of the image settings' values and the experimental render scale.
#include <cstdio>
#include "ImageAdjust.h"
#include "RenderScale.h"
#include "FrameCapture.h"
#include "RoomscaleTrace.h"
#include "LadderTrace.h"
#include <filesystem>
#include "HeadCenteredTurning.h"
#include "PhysicalFollow.h"
#include "RoomOrientation.h"
static int failures=0;
static void Check(bool ok,const char* name){printf("%s %s\n",ok?"PASS":"FAIL",name);if(!ok)++failures;}
static bool Near(float a,float b){return std::abs(a-b)<.0005f;}
int main() {
    {
        namespace fs=std::filesystem;
        const auto before=fs::current_path();
        const auto dir=fs::temp_directory_path()/("hrvr-traces-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
        if(!fs::create_directory(dir))return 1;
        fs::current_path(dir);
        RoomscaleTrace::Recorder room;
        LadderTrace::Recorder ladder;
        ladder.start(false);
        Check(!ladder.active&&!fs::exists(ladder.Path),"ladder unavailable does not create a log");
        ladder.start(true);room.start(true);
        RoomscaleTrace::Row row{};row.tick=101;
        room.record(row);ladder.camera(101,1,true);
        room.stop();ladder.stop();
        auto bytes=fs::file_size(room.Path),lb=fs::file_size(ladder.Path);
        Check(!room.active&&!ladder.active&&!room.count&&!ladder.count&&room.written==1&&ladder.written==1,"stop drains pending samples");
        room.start(true);ladder.start(true);
        Check(fs::file_size(room.Path)>bytes&&fs::file_size(ladder.Path)>lb,"resuming preserves previous samples");
        for(int i=0;i<2;i++){
            room.written=room.Limit;ladder.written=ladder.Limit;
            row.tick+=2000;room.record(row);room.drain(row.tick);
            ladder.camera(row.tick,2,false);ladder.sense(row.tick,2,{});
            Check(room.active&&ladder.active&&room.written==1&&ladder.written==2&&
                fs::exists(room.Previous)&&fs::exists(ladder.Previous),"both logs continue across rotation");
        }
        room.stop();ladder.stop();
        fs::remove(room.Path);fs::create_directory(room.Path);
        room.start(false);
        Check(!room.active&&(LogState::errors.load()&(1u<<20)),"roomscale file failure reported");
        fs::remove(room.Path);fs::remove(room.Previous);fs::remove(ladder.Path);fs::remove(ladder.Previous);
        fs::current_path(before);fs::remove(dir);
    }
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
        // Integrate actual offered motion. Tick deliberately repeats, as in the headset logs.
        bool lean=true,walk=true,bend=true,credit=true,settle=true,old=true,halt=true;
        for(int hz:{72,90,144})for(float scale:{300.f,316.f})for(bool enabled:{false,true}){
            State st{};
            HeadCenteredTurning::Pivot pivot{};
            Transport::Pose h{},ref{};
            h.orientation.w=ref.orientation.w=1;
            pivot.reset(ref);
            XY body{};
            int frame=0;
            auto step=[&](XY target,bool neutral=true,bool blocked=false){
                const double seconds=1.+double(frame)/hz;
                const uint64_t tick=1000+uint64_t(frame*64/hz)*1000/64;
                h.position.x=target.x;h.position.z=-target.y;
                HeadCenteredTurning::Sample s{1,2,tick,0,scale,{body.x*scale,body.y*scale,0}};
                Feedback f{};
                st.update(s,uint64_t(++frame),tick,h,ref,pivot,false,neutral,f,false,true,true,enabled,seconds);
                pivot.update(s,h,ref);st.finishSnap(s,ref,f);
                if(enabled&&!blocked)credit&=!f.overBound&&
                    (body-XY{ref.position.x,-ref.position.z}).length()<.0003f;
                float v[2]{};
                if(st.offer(v)&&!blocked)body=body+XY{v[0],v[1]}*(1.f/(scale*hz));
                return f;
            };
            for(int i=0;i<=hz;i++)step({.14f*std::sin(3.14159265f*float(i)/hz),0});
            lean&=body.length()==0;
            bool matched=false,steered=false;
            for(int i=1;i<=4*hz;i++){
                float d=float(i)*1.8f/hz;
                auto f=step({std::min(3.6f,d),std::max(0.f,d-3.6f)});
                matched|=f.paced&&f.speed>1.7f;
                steered|=f.corner;
                if(enabled)bend&=body.x>=3.56f||body.y<=.04f;
                else old&=!f.paced&&!f.corner&&f.speed<=1.6f;
            }
            const XY end{3.6f,3.6f};
            if(enabled){
                walk&=matched&&steered&&(end-body).length()<.1f;
                for(int i=0;i<hz;i++)step(end);
                const auto stopped=body;
                for(int i=0;i<hz;i++)step(end+XY{0,.135f*float(i)/hz});
                settle&=(end-stopped).length()<.012f&&(body-stopped).length()<.003f;
                for(int i=0;i<hz;i++)step(end+XY{0,.135f+float(i)/hz});
                auto back=step(end+XY{0,1.115f});
                halt&=back.retreat&&back.speed==0;
                step(end+XY{0,1.09f},false);
                halt&=!st.path.size&&!st.path.paced&&st.velocity.length()==0;
                bool hit=false;
                for(int i=0;i<hz;i++)hit|=step(end+XY{0,1.09f+.6f*float(i)/hz},true,true).blocked;
                halt&=hit;
                if(!walk||!bend||!halt)printf("path hz=%d match=%d steer=%d bend=%d retreat=%d gap=%.4f hit=%d\n",hz,matched,steered,bend,back.retreat,back.gap,hit);
            }
        }
        Check(lean&&settle,"walk path: free lean before and after sustained walking");
        Check(walk&&bend,"walk path: brisk pace and tight corners at 72, 90 and 144 Hz");
        Check(credit,"walk path: credit fast steps once even with repeated millisecond ticks");
        Check(old&&halt,"walk path: independent opt-out, retreat, stick priority and obstruction");
    }
    {
        using namespace PhysicalFollow;
        // One accepted 8 mm step, then a 4 mm continuation while the game
        // reports nonzero velocity. The extra travel must be counted once.
        auto trial=[](int scenario,bool adaptive,float scale){
            State st{};HeadCenteredTurning::Pivot pivot{};Transport::Pose h{},ref{};
            ref.orientation.w=h.orientation.w=1;pivot.reset(ref);
            auto update=[&](int ms,float x,float y=0,float z=0,bool walk=true){
                HeadCenteredTurning::Sample s{1,2,1000u+unsigned(ms),0,scale,{x*scale,y*scale,z*scale}};
                Feedback f{};st.update(s,ms+1,s.tick,h,ref,pivot,false,walk,f,false,true,true,
                                        adaptive,1.+.001*ms,scenario!=1);
                pivot.update(s,h,ref);st.finishSnap(s,ref,f);return f;
            };
            update(0,0);h.position.x=.23f;update(10,0);
            float v[2]{};
            if(scenario!=10&&!st.offer(v))return false;
            auto first=update(20,.008f);
            if(scenario!=10&&!Near(first.travel,.008f))return false;
            float occupied[2]{.4f*scale,0};
            if(st.offer(occupied)||occupied[0]!=.4f*scale)return false;
            if(scenario==7)st.snapPending=true;
            if(scenario==8)h.position.x=0;
            if(scenario==9)st.pause();
            auto f=update(scenario==2?56:30,scenario==3?.004f:scenario==4?.12f:.012f,
                          scenario==5?.01f:0,scenario==6?-.01f:0,scenario!=11);
            if(scenario)return !f.continued&&f.travel==0;
            if(!f.continued||!Near(f.travel,.004f)||!Near(ref.position.x,.012f))return false;
            if(update(40,.012f).travel!=0||!update(50,.016f).continued)return false;
            return !update(60,.02f).continued&&Near(ref.position.x,.016f);
        };
        bool credit=true,reject=true;
        for(float scale:{300.f,316.f,320.f})for(bool adaptive:{false,true}){
            credit&=trial(0,adaptive,scale);
            for(int i=1;i<=11;i++)reject&=trial(i,adaptive,scale);
        }
        Check(credit,"walk stabilization: same step, no double count, no self renewal, both walking modes");
        Check(reject,"walk stabilization: off, expiry, reverse, impulse, lateral, fall, snap, return, pause, no prior step, stick");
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
        Check(std::abs(step-45*Deg)<.0001f&&state.takeTurn()==0,"room: one full turn");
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
    {
        using namespace RoomOrientation;
        using PhysicalFollow::Deg;
        auto yaw=[](float d){return Transport::Quaternion{0,std::sin(d*Deg/2),0,std::cos(d*Deg/2)};};
        HeadCenteredTurning::Pivot pivot;
        Transport::Pose h{},ref{};ref.orientation=yaw(-170);h.orientation=yaw(170);
        PhysicalFollow::State st;PhysicalFollow::Feedback feedback{};
        HeadCenteredTurning::Sample a{1,2,100,0,300,{}};
        auto read=[&](bool rotate,bool snap){
            st.update(a,a.tick,a.tick,h,ref,pivot,rotate,false,feedback,snap);return st.takeTurn();
        };
        Check(std::abs(read(true,false)+20*Deg)<.0001f,"room: short way through yaw wrap");
        a.tick+=328;h.orientation=yaw(-40);
        Check(std::abs(read(true,false)-130*Deg)<.0001f,"room: recover absolute facing across 328ms pause");
        a.tick+=16;
        Check(std::abs(read(false,true)-130*Deg)<.0001f,"room: independent snap residual");
        a.tick+=16;h.orientation={.7071068f,0,0,.7071068f};
        Check(!read(true,true),"room: no undefined vertical heading");
        h.orientation=yaw(90);h.position={.3f,1.8f,-.2f};ref.position.y=1.6f;
        Entry entry;
        Check(entry.update(1,1,h,ref,pivot)&&ref.position.y==1.6f&&ref.position.x==.3f&&
            ref.position.z==-.2f&&ref.orientation.y==h.orientation.y,"room: centered ladder without height reset");
        h.orientation=yaw(110);h.position.x=.5f;
        Check(!entry.update(1,1,h,ref,pivot)&&ref.position.x==.3f&&ref.orientation.y!=h.orientation.y,
            "room: can turn and lean during climb");
        entry.sequence(true,false,600);
        Check(entry.sequenceUntil&&entry.update(2,1,h,ref,pivot),"room: independent third person entry");
        entry.sequence(false,true,650);Check(!entry.sequenceUntil,"room: sequence exit");
        Conversation c;DialogueCamera::State state;
        auto held=NativeHeading::Base(155*Deg,{});held.m[14]=500;
        c.remember(1,2,3,300,{},held);c.screen(1,1);
        auto actual=NativeHeading::Base(-86*Deg,{});
        Check(c.resume(state,1,2,3,300,{},10000)&&state.Update(true,true,false,2,{},300,10000,actual)&&
            std::abs(CameraMath::HeadingDelta(actual,held))<.0001f,"room: preserve same shop dialogue past timeout");
        c.screen(1,1);
        Check(!c.resume(state,1,2,3,300,{100,0,0},10100),"room: reject moved player");
        c.remember(1,2,3,300,{},held);c.screen(1,1);
        Check(!c.resume(state,4,2,3,300,{},10100),"room: reject different conversation");
        const auto view=NativeHeading::Base(0,{});
        const auto left=arrow(-90*Deg,view)|3u,right=arrow(90*Deg,view);
        Check(angle(left)==9000&&angle(right)==-9000&&(left&3)==3&&(left&Visible)&&
            angle(arrow(180*Deg,view))==0&&arrow(0,{})==0,"room: actual actor arrow and hand bits");
        h.orientation=yaw(0);const auto icon=panel(h,left);
        Check(CameraMath::Rotate(icon.orientation,{0,1,0}).x<-.99f&&icon.position.y<h.position.y&&
            icon.position.z<h.position.z,"room: left arrow points left below eyes");
        auto image=pixels();
        Check(!image[0]&&image[24*Size+64]==0xff47c3ffu&&image[110*Size+64]!=0xff47c3ffu,
            "room: upright amber arrow and transparent corners");
    }
    {
        using namespace PhysicalFollow;
        // Replay a 60 cm sidestep, then stand still for 1.4 seconds.
        for(bool recover:{false,true})for(int scenario=0;scenario<5;++scenario){
            State st;Transport::Pose h{},ref{};h.orientation.w=ref.orientation.w=1;
            HeadCenteredTurning::Pivot pivot{};pivot.reset(ref);
            float body=0;bool ok=true;
            for(int j=0;j<=240;++j){
                const uint64_t now=1000+10*j;
                h.position.x=.006f*(j>100?100:j);
                if(scenario==4&&j>100)h.position.x=0;
                HeadCenteredTurning::Sample s{1,2,now,0,300,{body,0,0}};
                if(scenario==2&&j<=100){st.pause();pivot.pause();continue;}
                Feedback log{};
                const bool walk=scenario!=1||j>100;
                st.update(s,j+1,now,h,ref,pivot,true,walk,log,true,true,recover);
                pivot.update(s,h,ref);st.finishSnap(s,ref,log);
                if(!Near(body/300,ref.position.x))ok=false;
                float v[2]{};
                if(st.offer(v)){
                    if(!walk||v[0]<0||v[0]>481||v[1]!=0)ok=false;
                    if(scenario<3||j>100)body+=.01f*v[0];
                }
            }
            if(scenario==4&&!recover)continue;
            const float expected=scenario==4 ? 0.f : ((recover||scenario==0) ? .145f : .6f);
            Check(ok&&Near(h.position.x-ref.position.x,expected)&&!st.velocity.length(),
                recover?"walk recovery: preserve view, stick priority, pause, collision and retreat":
                        "walk recovery off: preserve original sidestep response");
        }
        auto trial=[](bool slides,float x,float y,bool issue=true){
            State st;Feedback log{};
            Transport::Pose h{},ref{};h.orientation.w=ref.orientation.w=1;
            HeadCenteredTurning::Pivot pivot;
            HeadCenteredTurning::Sample a{1,2,100,0,300,{}};
            st.update(a,1,100,h,ref,pivot,false,true,log,false,slides);
            h.position.x=.2f;a.tick+=10;
            st.update(a,2,110,h,ref,pivot,false,true,log,false,slides);
            float v[4]{};
            if(issue)st.offer(v);
            a.base={x,y,0};a.tick+=10;log={};
            st.update(a,3,120,h,ref,pivot,false,true,log,false,slides);
            if(log.slide)Check(std::abs(ref.position.x*300-x)<.0001f&&std::abs(ref.position.z*300+y)<.0001f,
                "walk: slide credited in both axes");
            return log;
        };
        Check(!trial(false,.3f,1).travel&&trial(true,.3f,1).slide,"walk: angled slide independent switch");
        Check(!trial(true,0,1).travel&&!trial(true,-.1f,1).travel&&!trial(true,.3f,1,false).travel&&
            !trial(true,1,9).travel,"walk: lateral, reverse, unsolicited and oversized slide refused");
        for(bool slides:{false,true}){
            State st;Transport::Pose h{},ref{};h.orientation.w=ref.orientation.w=1;
            h.position.x=.48f;HeadCenteredTurning::Pivot pivot;
            HeadCenteredTurning::Sample s{1,2,100,0,300,{}};
            auto frame=[&](bool snap,bool walk){
                Feedback log{};st.snapPending=snap;
                st.update(s,s.tick,s.tick,h,ref,pivot,false,walk,log,false,slides);
                pivot.update(s,h,ref);st.finishSnap(s,ref,log);return log;
            };
            frame(false,true);s.tick+=10;s.yaw=30*Deg;
            auto l=frame(false,true);
            Check(!l.catching&&!l.speed,"walk: ordinary turn leaves anchor alone");
            s.tick+=10;s.yaw=60*Deg;l=frame(true,true);
            Check(l.snapStart&&l.catching&&std::abs(st.velocity.y)<.001f&&st.velocity.x>0,
                "walk: post-pivot target uses actual world offset");
            for(int i=0;i<22;++i){
                float v[4]{};st.offer(v);s.tick+=10;l=frame(false,true);
            }
            Check(l.blocked&&!l.speed&&!st.catchUntil,"walk: blocked snap times out");
            s.tick+=10;l=frame(true,false);
            Check(!l.snapStart&&!l.speed,"walk: stick cancels snap");
            s.tick+=10;l=frame(false,true);
            Check(!l.speed,"walk: no deferred step after stick");
            s.tick+=10;l=frame(true,true);float v[4]{};st.offer(v);
            s.base.x=3;s.tick+=10;l=frame(false,true);
            const auto camera=CameraMath::HeadWorld(NativeHeading::Base(s.yaw,{}),ref,h,300);
            Check(l.catching&&std::abs(l.travel-.01f)<.0001f&&std::abs(camera.m[12]+s.base.x-144)<.001f,
                "walk: actual catch-up leaves eyes stationary");
            s.tick+=10;l=frame(false,false);
            Check(!st.velocity.length()&&!st.catchUntil,"walk: interrupted catch-up stops immediately");
        }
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
        AfterResume arm;
        auto quiet=[&](unsigned begin,unsigned end){
            for(unsigned t=begin;t<end;t+=100)if(arm.Poll(t,true))return false;
            return !arm.Poll(end-1,true);
        };
        arm.Toggle(1,Sequence::Single);
        Check(!arm.Poll(5000,false)&&arm.remaining==1,"menu F8 waits while paused");
        Check(quiet(5100,8000)&&!arm.Poll(8000,false)&&quiet(8200,10100),"F8 resets on menu");
        Check(quiet(10500,13500)&&arm.Poll(13500,true)&&quiet(13600,20000)&&!arm.remaining,
              "Single waits three seconds after a stall and fires exactly once");
        arm.Toggle(1,Sequence::Burst);
        Check(quiet(100,3100)&&arm.Poll(3100,true)&&arm.remaining==2&&arm.Armed(Sequence::Burst),
              "Burst takes first shot after three seconds");
        Check(quiet(3200,5000)&&!arm.Poll(5000,false)&&quiet(6800,8800)&&arm.Poll(8800,true)&&arm.remaining==1,
              "Burst resumes with a fresh two-second wait and no repeat of the first shot");
        Check(quiet(9300,11300)&&arm.Poll(11300,true)&&!arm.remaining&&quiet(11400,18000),
              "Burst stall delays the last shot without catch-up or extra shots");
        arm.Toggle(1,Sequence::Burst);
        Check(quiet(100,3100)&&arm.Poll(3100,true),"Burst starts before cancellation");
        arm.Toggle(3200,Sequence::Burst);
        Check(!arm.remaining&&quiet(3300,10300),"Burst cancellation clears remaining shots");
        arm.Toggle(1,Sequence::Burst);
        Check(!arm.Poll(90001,true)&&!arm.remaining,"Unused F8 arm expires");
        arm.Toggle(1,Sequence::Burst);
        Check(quiet(86000,89000)&&arm.Poll(89000,true)&&quiet(89100,91000)&&arm.Poll(91000,true),
              "Late resume gives remaining burst shots time to finish");
        Check(!arm.Poll(181000,false)&&!arm.remaining,"Paused burst also expires");
        Check(!Recent(0,5)&&!Recent(1,1001)&&Recent(0xfffffff0u,7),"F8 mailbox age and tick wrap");
        for(bool linked:{false,true}){
            for(auto sequence:{Sequence::Single,Sequence::Burst}){
                AfterResume timer;timer.Toggle(10,sequence);
                Request producer;Receiver companion;
                bool ok=true;unsigned shots=0;
                for(unsigned ms=0;ms<=9000;ms+=13){
                    const bool shot=timer.Poll(100+ms,true);
                    if(shot){
                        const unsigned expected=3000+2000*shots++;
                        if(ms<expected||ms>=expected+13)ok=false;
                    }
                    if(producer.Poll(false,linked,100+ms,shot)!=shot)ok=false;
                    companion.mode=producer.Next(linked);producer.pending=false;
                    if(companion.Take(false,true)!=shot||companion.Take(false,true))ok=false;
                }
                Check(ok&&shots==unsigned(sequence)&&!timer.remaining&&producer.Next(linked)==(linked?Linked:Independent),
                      "Menu schedule links each shot at 3 or 3/5/7 seconds and restores keyboard mode");
            }
            Request q;Receiver r;
            Check(q.Poll(false,linked,50,true)&&!q.Poll(false,linked,60)&&q.Next(linked)==Requested,"menu F8 survives dropped pair");
            r.mode=q.Next(linked);q.pending=false;
            Check(r.Take(false,true)&&!r.Take(false,true),"one companion capture per click");
            Check(!q.Poll(false,linked,70)&&q.Next(linked)==(linked?Linked:Independent),"physical F8 mode restored");
            q.Poll(false,linked,80,true);q.Poll(false,linked,1080);
            Check(!q.pending&&!q.menu,"dropped menu capture expires");
        }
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
