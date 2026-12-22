#include "MenuCursorPolicy.h"
#include "HandDrawDiagnostic.h"
#include "WorldScaleConfig.h"
#include "SceneCache.h"
#include "SettingsMenuDraw.h"
#include "CameraMath.h"
#include "InteractionDiagnostics.h"
#include "SettingsPersistence.h"
#include "QuickBarPersistence.h"
#include "HostFailureLog.h"
#include "NativeMenuPointer.h"
#include "GameMenuPointer.h"
#include "DeviceSurface.h"
#include "MenuCursorExtract.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>

// Centre of the closed VR SETTINGS shortcut (top-right corner since Nov 15).
constexpr float EX=SettingsMenu::Entry.x+SettingsMenu::Entry.w*.5f,EY=SettingsMenu::Entry.y+SettingsMenu::Entry.h*.5f;
// Main page in tabs (Nov 17): centre of the snap-angle +, the turning, movement
// and recenter rows (Movement tab), and of each tab.
constexpr float PX=SettingsMenu::Plus.x+SettingsMenu::Plus.w*.5f,PY=SettingsMenu::Plus.y+SettingsMenu::Plus.h*.5f;
constexpr float TY=SettingsMenu::MainRowY(0)+25.f,MY=SettingsMenu::MainRowY(2)+25.f,RY=SettingsMenu::Recenter.y+25.f;
inline float TX(int i){return SettingsMenu::Tab(i).x+SettingsMenu::Tab(i).w*.5f;}
inline float TabY(){return SettingsMenu::Tab(0).y+SettingsMenu::Tab(0).h*.5f;}

int wmain(int argc,wchar_t** argv) {
    // Disabled diagnostics must return before pointer reads, counters or locks.
    assert(!DiagnosticOptions::hands&&!DiagnosticOptions::runtime&&!DiagnosticOptions::liveHandConfig);
    HandMeshDiagnostic::Capture(nullptr,0);
    HandDrawDiagnostic::MarkPose(123,1);
    HandDrawDiagnostic::Observe(nullptr,nullptr,false,1);
    assert(HandMeshDiagnostic::seen.load()==0&&HandMeshDiagnostic::captured==0);
    assert(HandDrawDiagnostic::calls.load()==0&&HandDrawDiagnostic::poseCursor==0);
    // Opt-in still collects; ReadProcessMemory rejects null safely.
    DiagnosticOptions::hands=true;HandMeshDiagnostic::Capture(nullptr,0);
    HandDrawDiagnostic::MarkPose(123,1);
    assert(HandMeshDiagnostic::seen.load()==1&&HandDrawDiagnostic::poseCursor==1);
    DiagnosticOptions::hands=false;
    // Production scale handoff: requests never mutate an already-built view.
    // Cached eyes, head and controller must all retain the old units until
    // the camera builds a complete new snapshot, including multiple requests.
    LiveWorldScale scale;scale.Request(300);assert(scale.BeginCamera()==300);
    struct View {float scale;float padding[3]{};CameraMath::Matrix head,hand;};
    SceneCache<View> cache;
    auto base=CameraMath::Rotation({0,0,0,1});
    CameraMath::Pose reference{},head{},hand{};
    reference.orientation.w=head.orientation.w=hand.orientation.w=1;
    head.position.x=.2f;hand.position.x=.5f;
    auto view=[&](float units){return View{units,{},CameraMath::HeadWorld(base,reference,head,units),CameraMath::HeadWorld(base,reference,hand,units)};};
    int scene=0;cache.Store(&scene,view(scale.Active()),1);
    scale.Request(100);scale.Request(200);
    assert(scale.Active()==300&&scale.Configured()==200);
    auto old=cache.Find(&scene);assert(old.scale==300&&std::abs(old.head.m[12]-60)<.001&&old.hand.m[12]==150);
    auto fresh=view(scale.BeginCamera());
    assert(fresh.scale==200&&std::abs(fresh.head.m[12]-40)<.001&&fresh.hand.m[12]==100);
    assert(cache.Find(&scene).scale==300); // a queued scene still uses its own stereo scale
    Transport::Tracking eyes{};eyes.head.orientation.w=1;
    eyes.eyes[0].pose.orientation.w=eyes.eyes[1].pose.orientation.w=1;
    eyes.eyes[0].pose.position.x=-.032f;eyes.eyes[1].pose.position.x=.032f;
    auto left=CameraMath::EyeWorld(eyes,0,old.scale),right=CameraMath::EyeWorld(eyes,1,old.scale);
    assert(std::abs(std::abs(right.m[12]-left.m[12])-19.2f)<.001);
    left=CameraMath::EyeWorld(eyes,0,fresh.scale);right=CameraMath::EyeWorld(eyes,1,fresh.scale);
    assert(std::abs(std::abs(right.m[12]-left.m[12])-12.8f)<.001);
    for(float bad:{0.f,1001.f,std::numeric_limits<float>::quiet_NaN()})scale.Request(bad);
    assert(scale.Configured()==200&&scale.BeginCamera()==200);
    scale.Request(300);assert(scale.BeginCamera()==300); // reversible without restarting
    assert(argc==2);std::filesystem::path out=argv[1];std::filesystem::create_directories(out);
    {
        const auto hostIni=std::filesystem::absolute(out/L"host-exit-test.ini");
        const auto hostLog=std::filesystem::absolute(out/L"host-exit-test.log");
        {std::ofstream config(hostIni);config<<"[VR]\n";}
        {std::ofstream blank(hostLog);}
        HostFailureLog::Reporter testExit{456,hostIni.c_str(),hostLog.c_str()};
        testExit.record(1,HostFailureLog::Adapter);
        assert(std::filesystem::file_size(hostLog)>0);
        {std::ofstream seed(hostLog,std::ios::binary);seed<<std::string(FailureFile::Limit-1,'x');}
        assert(WritePrivateProfileStringW(L"VR",L"FeatureFailureLog",L"1",hostIni.c_str()));
        const char* cases[]={HostFailureLog::Adapter,HostFailureLog::Device,HostFailureLog::Shared,
            HostFailureLog::Mutex,HostFailureLog::Layout,HostFailureLog::Texture,HostFailureLog::Acquire,HostFailureLog::Release};
        for(auto why:cases)testExit.record(12,why,E_FAIL);
        const auto sizeBeforeOff=std::filesystem::file_size(hostLog);
        assert(WritePrivateProfileStringW(L"VR",L"FeatureFailureLog",L"0",hostIni.c_str()));
        assert(WritePrivateProfileStringW(L"VR",L"RuntimeDiagnosticLog",L"1",hostIni.c_str()));
        testExit.record(13,HostFailureLog::Release,E_FAIL);
        assert(std::filesystem::file_size(hostLog)==sizeBeforeOff);
        std::ifstream messages(hostLog);
        std::string line;
        for(auto why:cases){
            assert(std::getline(messages,line)&&line.find("companion exit pid=")!=std::string::npos&&
                line.find("gamePid=456 generation=12")!=std::string::npos&&line.find(why)!=std::string::npos&&
                line.find("status=0x80004005")!=std::string::npos);
        }
        assert(!std::getline(messages,line));
        puts("PASS T-2 companion exit log: eight causes, PIDs, status, default on, cap, explicit off even with detail");
    }
    {
        const auto fixture=std::filesystem::absolute(out/L"tilde.ini");
        {std::ofstream f(fixture);f<<"[VR]\nQuickBarAutoHide=0\nOther=89\n";}
        QuickBarRule::Tilde tilde;
        std::atomic<int> remembered{0};
        unsigned attempts=0;
        auto toggle=[&](int live,ULONGLONG tick){
            tilde.update(remembered,remembered.load(),live,tick,[&](bool hide){
                ++attempts;return QuickBarRule::Save(fixture.c_str(),hide);
            });
        };
        auto disk=[&]{return GetPrivateProfileIntW(L"VR",L"QuickBarAutoHide",9,fixture.c_str());};
        auto locked=CreateFileW(fixture.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
        assert(locked!=INVALID_HANDLE_VALUE);
        toggle(1,100);toggle(1,1099);
        assert(remembered==0&&tilde.visible(0)==1&&attempts==1);
        CloseHandle(locked);
        toggle(1,1100);toggle(1,2200);
        assert(remembered==1&&disk()==1&&attempts==2);
        {std::ofstream f(fixture);f<<"[invalid]\n";}
        toggle(0,2300);assert(remembered==1&&tilde.visible(1)==0);
        {std::ofstream f(fixture);f<<"[VR]\nQuickBarAutoHide=1\nOther=89\n";}
        toggle(1,2400);toggle(1,4400);
        assert(remembered==1&&disk()==1&&attempts==4&&tilde.pending<0);
        toggle(0,4500);assert(remembered==0&&disk()==0&&attempts==5);
        remembered=-1;toggle(1,6500);
        std::ifstream iniCheck(fixture,std::ios::binary);char start[4]{};iniCheck.read(start,4);
        assert(!memcmp(start,"[VR]",4)&&GetPrivateProfileIntW(L"VR",L"Other",0,fixture.c_str())==89&&attempts==5);
        puts("PASS HS-16 tilde locked, throttled, retried, invalid prefix, new choice supersedes retry, absent preference, BOM-free");
    }
    // Exercise the exact Win32 reader called by EngineCamera::Install, using
    // scratch INIs only. Existing valid choices must survive a default change.
    const auto config=std::filesystem::absolute(out/L"world-scale-default-test.ini");
    auto readScale=[&](const char* entry,float expected){
        {std::ofstream f(config,std::ios::binary);f<<"[VR]\n"<<entry<<"\n";}
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,config.c_str());
        const auto value=WorldScaleConfig::Read(config.c_str());
        LiveWorldScale loaded;loaded.Request(value);
        assert(value==expected&&loaded.BeginCamera()==expected);
    };
    LiveWorldScale defaults;assert(defaults.Configured()==316&&defaults.Active()==316);
    readScale("",316);
    assert(PlayerPages::Read(config.c_str()).on(PlayerPages::PathFollow));
    readScale("WalkPathFollow=0",316);
    auto pathOff=PlayerPages::Read(config.c_str());
    assert(!pathOff.on(PlayerPages::PathFollow)&&pathOff.on(PlayerPages::Stabilize));
    auto pathOn=pathOff;pathOn.flags|=PlayerPages::bit(PlayerPages::PathFollow);
    assert((PlayerPages::Edit{pathOff,pathOn}.save(config.c_str()))&&PlayerPages::Read(config.c_str())==pathOn);
    assert((PlayerPages::Edit{pathOn,pathOff}.save(config.c_str()))&&PlayerPages::Read(config.c_str())==pathOff);
    for(const char* invalid:{"", "garbage", "0", "1001", "nan", "inf"}){
        const auto entry=std::string("WorldUnitsPerMetre=")+invalid;
        readScale(entry.c_str(),316);
    }
    readScale("WorldUnitsPerMetre=100",100);
    readScale("WorldUnitsPerMetre=300",300);
    readScale("WorldUnitsPerMetre=316",316);
    readScale("WorldUnitsPerMetre=320",320);
    readScale("WorldUnitsPerMetre=275.5",275.5f);
    readScale("WorldUnitsPerMetre=10",10);
    readScale("WorldUnitsPerMetre=1000",1000);
    readScale("StandingEyeCm=160",316);
    {
        const auto prior=PlayerPages::Read(config.c_str());
        assert(prior.eyeCm==160&&StandingEye::display(prior.eyeCm,316)==-19);
        PlayerPages::Edit edit{prior,prior};edit.after.eyeCm=0;
        assert(edit.save(config.c_str())&&PlayerPages::Read(config.c_str()).eyeCm==0);
        assert(GetPrivateProfileIntW(L"VR",L"StandingEyeCm",0,config.c_str())==160);
    }
    puts("PASS old eye height retained until edited, reset takes priority after reload");
    std::filesystem::remove(config);
    assert(WorldScaleConfig::Read(config.c_str())==316); // absent INI
    Transport::Header h{};h.magic=Transport::Magic;h.version=9;h.pid=42;
    assert(!Transport::Compatible(&h,42));h.version=Transport::Version;assert(Transport::Compatible(&h,42));
    assert(Transport::LockMenu(&h));Transport::MenuState read{};assert(!Transport::ReadMenu(&h,read));Transport::UnlockMenu(&h);
    assert(Transport::ReadMenu(&h,read));assert(Transport::Fresh(100,599));assert(!Transport::Fresh(100,600));assert(!Transport::Fresh(100,99));
    assert(SettingsMenu::Eligible(2));assert(SettingsMenu::Eligible(2|32));
    for(unsigned reason:{0u,1u,4u,8u,16u,32u,64u,128u,2u|4u,2u|16u})assert(!SettingsMenu::Eligible(reason));
    for(unsigned reason:{1u,2u,8u,2u|8u,2u|32u,1u|32u})assert(SettingsMenu::PointerEligible(reason));
    for(unsigned reason:{0u,4u,16u,32u,64u,128u,8u|4u,8u|16u,8u|64u,1u|4u,1u|128u})assert(!SettingsMenu::PointerEligible(reason));
    {
        SettingsMenu::State over;Transport::MenuState gm{};GamepadMapping::Input input{};input.active=true;
        const float x=SettingsMenu::Entry.x+10.f,y=SettingsMenu::Entry.y+10.f;
        over.Update(true,true,true,x,y,input,gm,100,true);
        input.rightTrigger=1;over.Update(true,true,true,x,y,input,gm,101,true);
        assert(over.nativePointer&&over.nativeDown&&over.blocked&&!over.open&&!over.shortcutAvailable);
        over.Update(true,false,true,x,y,input,gm,102,true);assert(!over.nativePointer&&!over.nativeDown);
        over.Update(true,true,true,x,y,input,gm,103,true);assert(!over.nativeDown); // held trigger cannot click after focus returns
        input.rightTrigger=0;over.Update(true,true,true,x,y,input,gm,104,true);
        input.rightTrigger=1;over.Update(true,true,true,x,y,input,gm,105,true);assert(over.nativeDown);
        Transport::Gamepad pad{};pad.buttons=XINPUT_GAMEPAD_A;pad.rightTrigger=255;
        over.FilterTrigger(pad,input,true);
        over.Update(false,true,false,x,y,input,gm,106,true);
        pad.rightTrigger=255;over.FilterTrigger(pad,input,true);
        assert(!pad.rightTrigger&&pad.buttons==XINPUT_GAMEPAD_A&&!over.blocked);
        input.active=false;input.rightTrigger=0;over.FilterTrigger(pad,input,true);
        assert(over.waitForPointerRelease);
        input.active=true;over.FilterTrigger(pad,input,true);
        input.rightTrigger=1;pad.rightTrigger=255;over.FilterTrigger(pad,input,true);
        assert(pad.rightTrigger==255&&!over.waitForPointerRelease);
        over.nativeCapture=true;over.FilterTrigger(pad,input,false);assert(pad.rightTrigger==255);
        puts("PASS flat menu click stays captured through exit, other inputs unaffected, release and off switch");
        printf("PASS game-over native pointing: clicks across full screen, no settings shortcut, focus loss and held-trigger recovery\n");
    }
    {
        SettingsMenu::State rc;Transport::MenuState gm{};GamepadMapping::Input input{};input.active=true;
        rc.open=true;rc.draft=45;rc.original=30;
        using FrameCapture::Sequence;
        const auto single=SettingsMenu::CaptureSingle,burst=SettingsMenu::CaptureBurst;
        auto point=[&](int ms,int down,SettingsMenu::Rect r){
            input.rightTrigger=float(down);rc.Update(true,true,true,r.x+r.w*.5f,r.y+r.h*.5f,input,gm,ms);
        };
        point(100,0,single);point(200,1,single);point(300,1,burst);
        assert(rc.captureF8.Armed(Sequence::Single)&&rc.captureF8.expires==90200&&rc.captureF8.remaining==1);
        point(400,0,single);point(500,1,single);assert(!rc.captureF8.remaining);
        point(600,0,burst);point(700,1,burst);assert(rc.captureF8.Armed(Sequence::Burst)&&rc.captureF8.remaining==3);
        point(800,0,single);point(900,1,single);assert(rc.captureF8.Armed(Sequence::Single)&&rc.captureF8.remaining==1);
        point(1000,0,burst);point(1100,1,burst);assert(rc.captureF8.Armed(Sequence::Burst));
        point(1200,0,burst);point(1300,1,burst);assert(!rc.captureF8.remaining);
        assert(rc.draft==45&&rc.open&&!rc.request&&!rc.recenterAt);
        puts("PASS F8 Single and Burst arm, hold, replace and cancel without changing drafts or recenter");
        rc.tab=SettingsMenu::TabCamera;
        point(1400,0,single);point(1500,1,single);assert(!rc.captureF8.remaining);
        rc.tab=SettingsMenu::TabView;rc.saving=true;rc.request=1;
        point(1600,0,burst);point(1700,1,burst);assert(!rc.captureF8.remaining);
        rc.saving=false;
        point(1800,0,burst);point(1900,1,burst);rc.Update(false,true,false,0,0,input,gm,2000);
        assert(rc.captureF8.Armed(Sequence::Burst)&&!rc.open);
        puts("PASS F8 ignores hidden controls and saving, keeps the burst through menu exit");
    }
    // Countdown preserves drafts, fires once, and cancels on focus/screen loss.
    for(int cancel=0;cancel<4;++cancel){
        SettingsMenu::State rc;Transport::MenuState gm{};GamepadMapping::Input input{};input.active=true;
        rc.open=true;rc.draft=45;rc.original=30;
        rc.Update(true,true,true,1100,RY,input,gm,100);
        input.rightTrigger=1;rc.Update(true,true,true,1100,RY,input,gm,200);
        assert(rc.recenterAt==3200&&rc.recenterSeconds==3&&!rc.request);
        input.rightTrigger=0;rc.Update(true,true,false,0,0,input,gm,1200);
        assert(rc.recenterSeconds==2&&!rc.recenterPulse);
        if(cancel==1)input.menu=true;
        rc.Update(cancel!=2,cancel!=3,false,0,0,input,gm,2200);
        rc.Update(cancel!=2,cancel!=3,false,0,0,input,gm,3200);
        assert(rc.recenterPulse==(cancel==0)&&!rc.recenterAt&&!rc.request);
        if(!cancel)assert(rc.draft==45&&rc.Dirty());
        rc.Update(true,true,false,0,0,input,gm,3300);assert(!rc.recenterPulse);
    }
    for(float heading : {0.f,.5f,1.5f,3.f}){
        float previous=0;
        for(int n=0;n<=1000;++n){
            float mag=n/1000.f,x=mag*std::cos(heading),y=mag*std::sin(heading);
            auto normal=CameraMath::MovementResponse(x,y,false);assert(normal.strafe==x&&normal.walk==y);
            auto gentle=CameraMath::MovementResponse(x,y,true);float length=std::hypot(gentle.strafe,gentle.walk);
            assert(length+1e-6f>=previous&&length<=mag+1e-6f);
            assert(std::abs(x*gentle.walk-y*gentle.strafe)<1e-6f);
            if(n==1000)assert(std::abs(length-1)<1e-6f);previous=length;
        }
    }
    // Dense radial sweep checks direction and monotonicity for the new curve.
    for(float heading:{0.f,.5f,1.5f,3.f}){
        float previous=0;
        for(int n=0;n<=1000;++n){
            float r=n/1000.f,x=r*std::cos(heading),y=r*std::sin(heading);
            auto v=CameraMath::MovementResponse(x,y,2);float length=std::hypot(v.strafe,v.walk);
            assert(std::isfinite(length)&&length+.00001f>=previous&&length<=1.00001f);
            if(r>=.2f&&r<=.8f)assert(length>=.19999f&&length<=.55001f);
            assert(length-previous<.0031f);
            assert(std::abs(x*v.walk-y*v.strafe)<.00001f);previous=length;
        }
    }
    for(auto point:{CameraMath::MovementAxes{0,0},{.2f,.2f},{.8f,.55f},{1,1}}){
        auto v=CameraMath::MovementResponse(0,point.strafe,2);
        assert(std::abs(v.walk-point.walk)<.00001f&&v.strafe==0);
    }
    for(float knot:{.2f,.8f}){
        const float h=.0001f;
        auto f=[](float r){return CameraMath::MovementResponse(0,r,2).walk;};
        assert(std::abs((f(knot)-f(knot-h))/h-(f(knot+h)-f(knot))/h)<.02f);
    }
    // Exact center remains finite; tiny movements do not introduce a new deadzone.
    assert(CameraMath::MovementResponse(0,0,2).walk==0);
    assert(CameraMath::MovementResponse(0,1e-6f,2).walk>0);
    auto full=CameraMath::MovementResponse(1,1,2);assert(full.strafe==1&&full.walk==1);
    auto invalid=CameraMath::MovementResponse(.2f,.3f,3);assert(invalid.strafe==.2f&&invalid.walk==.3f);
    auto diagonal=CameraMath::MovementResponse(1,1,true);assert(diagonal.strafe==1&&diagonal.walk==1);
    #include "MenuRedesignChecks.inl"
    float degrees=30;double counts=300;
    // Validate the diagnostic's native frame offsets and failed-read handling.
    {
        alignas(16) unsigned char frame[0xe0]{};
        struct Descriptor {uint32_t type;float reach;} descriptor{9,2.f};
        float origin[3]{1,2,3},hit[3]{1,2,303},extra=40000;
        memcpy(frame+0x60,origin,12);memcpy(frame+0xd0,hit,12);
        memcpy(frame+0x28,&extra,4);frame[0x13]=1;
        InteractionDiagnostics::Hit sample;
        assert(InteractionDiagnostics::ReadHit(&sample,frame,&descriptor));
        assert(sample.type==9&&sample.extended&&sample.origin[2]==3&&sample.point[2]==303);
        assert(std::abs(sample.range-632.10004f)<.001f&&sample.extraRangeSquared==extra);
        descriptor.reach=std::numeric_limits<float>::quiet_NaN();
        assert(!InteractionDiagnostics::ReadHit(&sample,frame,&descriptor));
        assert(!InteractionDiagnostics::ReadHit(&sample,frame,nullptr)&&!sample.readable);
    }
    assert(SettingsMenu::ApplyAngle(45,degrees,counts)&&degrees==45&&counts==450);
    assert(SettingsMenu::ApplyAngle(30,degrees,counts)&&counts==300);
    assert(!SettingsMenu::ApplyAngle(181,degrees,counts));assert(!SettingsMenu::ApplyAngle(std::numeric_limits<float>::quiet_NaN(),degrees,counts));
    SettingsMenu::InputGate gate;gate.latest.hostTick=100;gate.latest.blocked=1;
    assert(gate.Blocked(599));assert(!gate.Blocked(600)); // cached lock contention/focus expiry
    XINPUT_GAMEPAD physical{};physical.wButtons=XINPUT_GAMEPAD_A;
    assert(gate.Physical(true,physical));assert(gate.Physical(false,physical));
    physical={};assert(!gate.Physical(false,physical));
    {   // The panel sits 1 cm in front of the game screen, toward the viewer, whatever the screen's heading (Nov 18).
        for(float yaw:{0.f,.7f,-2.f,3.1f}){
            Transport::Pose screen{{0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)},{-2.f*std::sin(yaw),1.6f,-2.f*std::cos(yaw)}};
            auto p=SettingsMenu::PanelPose(screen);
            const float dx=p.position.x-screen.position.x,dy=p.position.y-screen.position.y,dz=p.position.z-screen.position.z;
            assert(std::abs(std::hypot(dx,dy,dz)-SettingsMenu::PanelLift)<1e-5f&&std::abs(dy)<1e-6f);
            assert(std::hypot(p.position.x,p.position.z)<std::hypot(screen.position.x,screen.position.z)); // nearer the viewer at the origin
            assert(p.orientation.y==screen.orientation.y&&p.orientation.w==screen.orientation.w);
            Transport::Pose eye{{0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)},{0,1.6f,0}};float px{},py{};
            assert(SettingsMenu::Hit(eye,p,px,py)&&std::abs(px-800)<.01f&&std::abs(py-450)<.01f); // still centred on the lifted plane
        }
    }
    Transport::Pose panel{{0,0,0,1},{0,0,-2}},aim{{0,0,0,1},{0,0,0}};float x{},y{};
    assert(SettingsMenu::Hit(aim,panel,x,y));assert(std::abs(x-800)<.01&&std::abs(y-450)<.01);
    aim.position.x=.8f;assert(SettingsMenu::Hit(aim,panel,x,y));assert(std::abs(x-1200)<.01);
    aim.orientation={0,1,0,0};assert(!SettingsMenu::Hit(aim,panel,x,y));aim.orientation={0,0,0,1};aim.position.z=-3;assert(!SettingsMenu::Hit(aim,panel,x,y));
    SettingsMenu::State s;GamepadMapping::Input in{};in.active=true;Transport::MenuState game{};game.snapEnabled=1;game.degrees=30;
    auto update=[&](float px,float py){s.Update(true,true,true,px,py,in,game);};
    update(EX,EY);assert(!s.open&&!s.blocked);
    in.rightTrigger=.1f;update(EX,EY);assert(s.blocked&&!s.open);
    in.rightTrigger=.8f;update(EX,EY);assert(s.open&&s.blocked);
    {
        auto trial=s;
        Transport::MenuState controls=game;
        controls.interaction=4;
        trial={};
        auto press=[&](SettingsMenu::Rect area){
            GamepadMapping::Input button{};button.active=true;
            for(float level:{0.f,.8f}){
                button.rightTrigger=level;
                trial.Update(true,true,true,float(area.x+20),float(area.y+20),button,controls);
            }
        };
        using namespace SettingsMenu;
        press(Entry);press(Tab(TabControls));assert(trial.draftInteraction==4);
        press(Interaction);assert(trial.draftInteraction==1);
        press(Interaction);assert(trial.draftInteraction==2);
        press(Interaction);assert(!trial.Dirty()&&trial.draftInteraction==4);
        press(Interaction);trial.ResetDraft();assert(!trial.Dirty()&&trial.draftInteraction==4);
        assert(!wcscmp(DirectionConfig::Interaction::Label(4),L"BOTH HANDS"));
        assert(!wcscmp(DirectionConfig::Interaction::Label(3),L"FROM CONFIG"));
        puts("PASS Interaction method: Both, Head, Right, Both, discard and custom labels");
    }
    for(unsigned mode=0;mode<3;++mode){
        using namespace SettingsMenu;
        State ui;Transport::MenuState live{};GamepadMapping::Input input{};input.active=true;
        live.pages={mode<<27,30,42};live.degrees=30;live.worldScale=live.activeWorldScale=300;
        live.wristLayout=WristSettings::Auto;live.handHud=1;
        auto press=[&](Rect r){
            input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
            input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
        };
        press(Entry);press(Tab(TabView));press(ViewPlus(8));
        assert(ui.helpRow==8&&!ui.Dirty()&&ui.draftPages.value(PlayerPages::Avatar)==mode);
        press(HandHud);press(ViewPlus(8));
        assert(ui.Changes()==2&&ui.draftImage.wrist==WristSettings::Stacked);
        press(ViewPlus(8));assert(ui.draftImage.wrist==WristSettings::SideBySide);
        press(ViewMinus(8));assert(ui.draftImage.wrist==WristSettings::Stacked);
        press(ViewPlus(7));assert(ui.Changes()==3&&ui.draftImage.wrist==WristSettings::Stacked);
        press(Discard);assert(!ui.Dirty()&&ui.draftImage.wrist==WristSettings::Auto&&!ui.draftHandHud);
        press(HandHud);press(ViewMinus(8));press(Save);
        assert(ui.saving&&ui.requestedHandHud==2&&ui.requestedImage.wrist==WristSettings::SideBySide);
        assert(!ui.requestedImage.scale&&!ui.requestedImage.wheel.present()&&!ui.requestedPages.present());
    }
    puts("PASS wrist layouts in all three modes, HUD enable, discard, reverse and save");
    {
        using namespace SettingsMenu;
        for(bool scrollOnly:{false,true}){
            State ui;Transport::MenuState live{};GamepadMapping::Input input{};input.active=true;
            live.shop={19,2};live.degrees=30;live.worldScale=live.activeWorldScale=300;
            live.menuPointer=live.menuScroll=2;
            auto clickShop=[&](Rect r){
                input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
                input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
            };
            clickShop(Entry);clickShop(Tab(TabView));clickShop(Pointers);
            assert(ui.tab==TabPointers&&ui.HelpRows()==5&&!ui.Dirty());
            for(int i=0;i<20;++i)clickShop(MainPlus(3));
            assert(ui.draftImage.shop.inches==30&&ui.ShopChanged());
            for(int i=0;i<20;++i)clickShop(MainMinus(3));
            assert(ui.draftImage.shop.inches==14);
            clickShop(MainRow(4));assert(ui.Changes()==2&&ui.draftImage.shop.scroll==1);
            clickShop(Discard);assert(!ui.Dirty()&&ui.draftImage.shop==live.shop);
            clickShop(scrollOnly?MainRow(4):MainPlus(3));clickShop(Back);
            assert(ui.tab==TabView&&ui.Changes()==1&&ui.ShopChanged());
            clickShop(Save);assert(ui.saving&&ui.requestedImage.shop.inches==(scrollOnly?0:20));
            assert(ui.requestedImage.shop.scroll==(scrollOnly?1:0));
            assert(!ui.requestedMenuPointer&&!ui.requestedMenuScroll&&!ui.requestedImage.wheel.present());
        }
        puts("PASS shop distance and swipe controls, limits, discard, separate saves and existing pointers");
    }
    // Edits stay local, including rapid clicks, until explicit save.
    {
        using namespace SettingsMenu;
        State ui;Transport::MenuState live{};GamepadMapping::Input input{};input.active=true;
        live.wheel={2,18};live.degrees=30;live.worldScale=live.activeWorldScale=300;
        auto pressWheel=[&](Rect r){
            input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
            input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
        };
        pressWheel(Entry);pressWheel(Tab(TabControls));pressWheel(MainRow(7));
        assert(ui.tab==TabWheel&&ui.HelpRows()==2&&!ui.Dirty());
        pressWheel(MainRow(0));pressWheel(MainPlus(1));
        assert(ui.Changes()==1&&ui.draftImage.wheel.mode==1&&ui.draftImage.wheel.inches==18);
        pressWheel(Back);assert(ui.tab==TabControls&&ui.WheelChanged());
        pressWheel(MainRow(7));pressWheel(MainRow(0));assert(!ui.Dirty());
        for(int i=0;i<10;++i)pressWheel(MainPlus(1));
        assert(ui.draftImage.wheel.inches==30);
        for(int i=0;i<10;++i)pressWheel(MainMinus(1));
        assert(ui.draftImage.wheel.inches==14);
        pressWheel(MainRow(0));assert(ui.Changes()==2);
        pressWheel(Discard);assert(!ui.Dirty()&&ui.draftImage.wheel==live.wheel);
        for(int i=0;i<3;++i)pressWheel(MainPlus(1));
        pressWheel(Tab(TabView));assert(ui.Changes()==1&&!ui.ImageChanged());
        pressWheel(Save);assert(ui.saving&&ui.requestedImage.wheel.mode==0&&ui.requestedImage.wheel.inches==24);
        assert(!ui.requestedImage.scale&&!ui.requestedPages.present()&&live.wheel.inches==18);
        puts("PASS weapon wheel navigation, disabled sizing, limits, discard and size-only save");
    }
    {
        using namespace SettingsMenu;
        State ui;Transport::MenuState live{};GamepadMapping::Input input{};input.active=true;
        live.renderPercent=ImagePresets::Custom;live.apartment={100,4};
        live.degrees=30;live.worldScale=live.activeWorldScale=300;
        auto pressImage=[&](Rect r){
            input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
            input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,live);
        };
        pressImage(Entry);pressImage(Tab(TabImage));assert(ui.HelpRows()==6&&!ui.Dirty());
        pressImage(MainRow(6));assert(!ui.Dirty()); // earlier builds have no rays row
        live.apartment.rays=ApartmentSettings::raysOn;ui.LoadTabDrafts(live);
        assert(ui.HelpRows()==7);
        pressImage(MainRow(6));assert(ui.Changes()==1&&ui.draftImage.apartment.rays==ApartmentSettings::raysOff);
        pressImage(MainRow(6));assert(!ui.Dirty());
        pressImage(MainRow(6));pressImage(Discard);assert(!ui.Dirty()&&ui.draftImage.apartment==live.apartment);
        pressImage(RenderPlus);pressImage(MainPlus(4));assert(!ui.Dirty());
        for(int i=0;i<12;++i)pressImage(MainMinus(4));
        assert(ui.draftImage.apartment.percent==50&&ui.Changes()==1&&ui.ImageChanged());
        pressImage(MainPlus(5));assert(ui.draftImage.apartment.samples==1&&ui.Changes()==2);
        pressImage(Discard);assert(!ui.Dirty()&&ui.draftImage.apartment==live.apartment);
        pressImage(MainMinus(5));pressImage(ImageReset);
        assert(ui.draftImage.apartment.samples==2&&ui.draftImage.scale==ImagePresets::Custom);
        pressImage(Save);assert(ui.saving&&ui.requestedImage.apartment.samples==2);
        assert(!ui.requestedImage.apartment.percent&&!ui.requestedImage.scale&&live.apartment.samples==4);
        assert(!ui.requestedImage.apartment.rays);
        puts("PASS apartment controls, custom game resolution, limits, discard and MSAA-only save");
        ui=State{};live.apartment={100,2,ApartmentSettings::raysOn};
        pressImage(Entry);pressImage(Tab(TabImage));pressImage(MainRow(6));pressImage(Save);
        const auto change=ui.requestedImage.apartment;
        assert(ui.saving&&!change.percent&&!change.samples&&change.rays==ApartmentSettings::raysOff);
        assert(!ui.requestedImage.scale&&live.apartment.rays==ApartmentSettings::raysOn);
        puts("PASS independent apartment rays, old menu, discard, change count and isolated request");
    }
    auto click=[&](float px,float py){in.rightTrigger=0;update(px,py);in.rightTrigger=.8f;update(px,py);};
    {
        auto before=s;const auto oldInput=in;
        game.renderPercent=0;s.LoadTabDrafts(game);
        s.tab=SettingsMenu::TabImage;assert(s.HelpRows()==3);
        click(990,430);click(990,490);assert(!s.ImageChanged());
        s.tab=SettingsMenu::TabView;assert(s.HelpRows()==9);
        {
            auto original=s.originalPages;
            s.originalPages=s.draftPages=PlayerPages::Values{0,30,42};
            const float row=float(SettingsMenu::ViewRowY(7)+20);
            click(990,row);assert(s.draftPages.value(PlayerPages::Avatar)==1&&s.Dirty());
            click(990,row);assert(s.draftPages.value(PlayerPages::Avatar)==2);
            click(990,row);assert(s.draftPages.value(PlayerPages::Avatar)==0);
            click(680,row);assert(s.draftPages.value(PlayerPages::Avatar)==2);
            s.ResetTabDrafts();assert(s.draftPages.value(PlayerPages::Avatar)==0);
            s.tab=SettingsMenu::TabRoom;
            assert(s.HelpRows()==9&&s.PageOption(8)==PlayerPages::Stabilize&&s.PageOption(6)==PlayerPages::Crouch&&s.PageOption(7)==PlayerPages::PathFollow);
            click(990,float(SettingsMenu::ViewRowY(6)+20));
            assert(s.RoomChanged()&&s.Dirty()&&s.draftPages.valid()&&s.draftPages.on(PlayerPages::Crouch));
            assert(!s.GesturesChanged()&&s.draftPages.value(PlayerPages::Avatar)==0);
            s.ResetTabDrafts();assert(!s.draftPages.on(PlayerPages::Crouch));
            s.draftPages.flags|=PlayerPages::bit(PlayerPages::Walking);
            click(990,float(SettingsMenu::ViewRowY(7)+20));
            assert(s.draftPages.on(PlayerPages::PathFollow)&&s.draftPages.valid()&&s.RoomChanged());
            s.ResetTabDrafts();assert(!s.draftPages.on(PlayerPages::PathFollow));
            s.tab=SettingsMenu::TabView;
            puts("PASS physical crouch row, change, and discard independent of walking, gestures and body");
            s.originalPages=s.draftPages=original;
            puts("PASS first-person body choices cycle in both directions and discard");
        }
        game.renderPercent=100;s.LoadTabDrafts(game);
        s.tab=SettingsMenu::TabImage;assert(s.HelpRows()==4&&!s.ImageChanged());
        click(990,430);click(990,490);
        assert(s.ImageChanged()&&s.draftImage.scale==105);
        click(720,370);assert(s.draftImage.scale==105);
        s.ResetTabDrafts();assert(!s.ImageChanged());
        for(int i=0;i<8;++i)click(990,430);
        assert(s.draftImage.scale==125);
        click(1100,820);assert(s.saving&&s.requestedImage.scale==125);
        s=before;in=oldInput;game.renderPercent=0;
        printf("PASS six View rows, optional render scale, bounds, discard and save\n");
    }
    update(PX,PY);assert(!s.request);
    for(int n=0;n<4;++n)click(PX,PY);
    assert(s.draft==90&&s.request==0&&game.degrees==30);
    click(700,820);if(s.remapping)click(300,820);click(300,820);assert(!s.open&&s.request==0); // discard
    click(EX,EY);assert(s.open&&s.draft==30);
    click(PX,PY);click(1100,820);
    assert(s.open&&s.saving&&s.request==1&&s.requested==45);
    click(PX,PY);assert(s.request==1&&s.draft==45); // pending blocks edits
    game.acknowledged=game.saved=1;game.result=0;game.degrees=45;
    in.rightTrigger=0;update(1100,820);assert(!s.open&&!s.saving);
    click(EX,EY);click(PX,PY);click(1100,820);
    game.acknowledged=2;game.result=3;update(1100,820);
    assert(s.open&&!s.saving&&s.committed); // failure stays open, no false success
    click(1100,820);assert(s.request==3&&s.saving); // explicit retry
    game.acknowledged=game.saved=3;game.result=0;game.degrees=60;
    in.rightTrigger=0;update(1100,820);assert(!s.open);
    click(EX,EY);click(PX,PY);
    s.Update(false,false,false,0,0,in,game);assert(!s.open&&s.draft==s.original&&s.request==3);
    update(EX,EY);assert(!s.open); // held trigger on refocus
    click(EX,EY);assert(s.open&&s.draft==60);
    in.rightTrigger=0;update(1000,PY);in.rightX=.8f;update(1000,PY);
    assert(s.draft==75&&s.request==3);update(1000,PY);assert(s.draft==75);
    in.rightX=0;update(1000,PY);in.rightX=-.8f;update(1000,PY);assert(s.draft==60);
    // Another tab shown: the stick does not edit the angle.
    in.rightX=0;click(TX(SettingsMenu::TabView),TabY());in.rightTrigger=0;update(1000,PY);in.rightX=.8f;update(1000,PY);assert(s.draft==60);
    in.rightX=0;click(TX(SettingsMenu::TabMovement),TabY());in.rightTrigger=0;update(1000,PY);
    // Angle shortcut cannot accidentally edit while pointing at another setting.
    in.rightX=0;update(1000,float(SettingsMenu::MainRowY(4)+25));in.rightX=.8f;update(1000,float(SettingsMenu::MainRowY(4)+25));assert(s.draft==60);
    // The centered overlay blocks the native menu even outside its panel.
    in.rightX=0;in.rightTrigger=0;update(80,450);in.rightTrigger=.8f;update(80,450);
    assert(s.open&&s.blocked&&!s.nativeDown);
    // Mode edits are drafts; smooth preserves angle and disables angle edits.
    s={};in={};in.active=true;game={};game.snapEnabled=1;game.degrees=30;
    click(EX,EY);click(1000,TY);assert(!s.draftSnap&&s.request==0);
    click(PX,PY);assert(s.draft==30);click(700,820);if(s.remapping)click(300,820);click(300,820);assert(!s.open&&s.request==0);
    click(EX,EY);assert(s.draftSnap);click(1000,TY);click(1100,820);
    assert(s.saving&&s.request==1&&!s.requestedSnap&&s.requested==30);
    game.acknowledged=game.saved=1;game.snapEnabled=0;in.rightTrigger=0;update(1100,820);
    click(EX,EY);assert(!s.draftSnap);click(1000,TY);click(PX,PY);
    assert(s.draftSnap&&s.draft==45);click(1100,820);assert(s.requestedSnap&&s.requested==45);
    // Movement choices never offer native mode; discard and save remain explicit.
    s={};in={};in.active=true;game={};game.snapEnabled=1;game.degrees=30;game.movement=1;
    click(EX,EY);click(1000,MY);assert(s.draftMovement==3&&s.request==0);
    click(700,820);if(s.remapping)click(300,820);click(300,820);click(EX,EY);assert(s.draftMovement==1);
    click(1000,MY);click(1100,820);assert(s.requestedMovement==3&&s.saving);
    game.acknowledged=game.saved=s.request;game.movement=3;in.rightTrigger=0;update(1100,820);
    click(EX,EY);click(1000,MY);assert(s.draftMovement==2);click(1000,MY);assert(s.draftMovement==1);
    Transport::Tracking directions{};directions.leftController.valid=1;directions.leftController.aim.position.x=-1;
    directions.rightController.valid=1;directions.rightController.aim.position.x=1;
    assert(DirectionConfig::Aim(DirectionConfig::Source::LeftController,directions)->aim.position.x==-1);
    assert(DirectionConfig::Aim(DirectionConfig::Source::Controller,directions)->aim.position.x==1);
    directions.leftController.valid=0;assert(!DirectionConfig::Aim(DirectionConfig::Source::LeftController,directions));
    assert(DirectionConfig::Aim(DirectionConfig::Source::Controller,directions));
    assert(DirectionConfig::Parse(L"LeftController",DirectionConfig::Source::Mouse)==DirectionConfig::Source::LeftController);
    // Action list: selection click is not captured; capture requires release,
    // confirmation is a draft, and occupied controls report the displaced action.
    s={};in={};in.active=true;game={};game.degrees=30;game.snapEnabled=1;
    game.bindings[0]=XINPUT_GAMEPAD_RIGHT_SHOULDER;game.holdMs[0]=300;game.bindings[10]=1u<<19;
    game.bindings[2]=XINPUT_GAMEPAD_START;game.holdMs[2]=500;game.bindings[12]=1u<<18;
    game.bindings[4]=game.bindings[3]=XINPUT_GAMEPAD_Y;game.bindings[18]=XINPUT_GAMEPAD_A;
    click(EX,EY);click(TX(SettingsMenu::TabControls),TabY());click(1000,float(SettingsMenu::Remap.y+25));assert(s.remapping&&s.Area().x==180);
    click(1000,240);assert(s.listening&&!s.captureReady&&!s.confirming); // Jump row
    update(1000,240);assert(s.listening);in.rightTrigger=0;update(1000,240);assert(s.captureReady);
    in.b=true;update(1000,240);assert(s.pressedSlot==1);in.b=false;update(1000,240);
    assert(s.confirming&&s.candidate==1&&s.draftBindings==game.bindings&&!s.request);
    click(1100,820);assert(!s.confirming&&s.draftBindings[1]==XINPUT_GAMEPAD_A&&!s.draftBindings[18]);
    assert(!s.nativeDown&&s.blocked);click(700,820);if(s.remapping)click(300,820);click(300,820);assert(!s.open&&!s.request); // discard
    click(EX,EY);click(TX(SettingsMenu::TabControls),TabY());click(1000,float(SettingsMenu::Remap.y+25));assert(s.draftBindings==game.bindings);
    // Capturing a configured tap preserves its hold assignment.
    click(1000,240);in.rightTrigger=0;s.Update(true,true,true,1000,240,in,game,1000);
    in.x=true;s.Update(true,true,true,1000,240,in,game,1100);
    in.x=false;s.Update(true,true,true,1000,240,in,game,1200);
    assert(s.confirming&&s.candidate==12);click(1100,820);
    assert(s.draftBindings[12]==XINPUT_GAMEPAD_A&&s.draftBindings[2]==XINPUT_GAMEPAD_START);
    click(1100,820);assert(s.saving&&(s.requestedBindingMask&(1u<<12))&&(s.requestedBindingMask&(1u<<18)));
    game.acknowledged=game.saved=s.request;in.rightTrigger=0;update(1100,820);assert(!s.open);
    // Existing duplicate assignments are visible and unchanged until confirmed.
    s={};in={};in.active=true;click(EX,EY);click(TX(SettingsMenu::TabControls),TabY());click(1000,float(SettingsMenu::Remap.y+25));
    auto duplicates=SettingsMenu::Assigned(XINPUT_GAMEPAD_Y,s.draftBindings,game);
    assert(duplicates.find(L"LEFT Y")!=std::wstring::npos&&duplicates.find(L"LEFT GRIP")!=std::wstring::npos);
    click(1000,240);in.rightTrigger=0;update(1000,240);in.a=true;
    s.Update(true,true,true,1000,240,in,game,1000);in.a=false;s.Update(true,true,true,1000,240,in,game,1400);
    assert(s.confirming&&s.candidate==0);click(300,820);assert(!s.confirming&&s.draftBindings==game.bindings);
    // The pointer trigger can itself be captured, but cannot click through.
    click(1000,240);in.rightTrigger=0;update(1000,240);in.rightTrigger=.8f;update(1000,240);
    in.rightTrigger=0;update(1000,240);assert(s.confirming&&s.candidate==9&&!s.nativeDown);
    click(300,820);click(1000,240);in.rightTrigger=0;update(1000,240);
    in.leftClick=in.rightClick=true;update(1000,240);assert(!s.captureReady&&!s.confirming);
    in.leftClick=in.rightClick=false;update(1000,240);in.menu=true;update(1000,240);assert(!s.listening&&!s.confirming);
    in.menu=false;update(1000,240);
    click(1000,240);in.rightTrigger=0;update(1000,240);in.a=true;update(1000,240);
    in.a=false;in.active=false;update(1000,240);assert(!s.listening&&!s.confirming); // tracking/input loss cannot bind
    in.active=true;update(1000,240);
    click(1000,240);in.rightTrigger=0;update(1000,240);in.rightY=.8f;update(1000,240);
    in.rightY=0;update(1000,240);assert(s.confirming&&s.candidate==18);click(300,820);
    for(int i=0;i<20;++i)click(1350,650);assert(s.page==SettingsMenu::Actions-SettingsMenu::Rows);
    click(1000,240);s.Update(false,false,false,0,0,in,game);assert(!s.open&&!s.listening&&!s.confirming);
    // Native-menu hover and click route independently of the VR panel.
    s={};in={};in.active=true;update(800,450);assert(s.nativePointer&&!s.nativeDown&&!s.blocked);
    in.rightTrigger=.1f;update(800,450);assert(s.blocked&&!s.nativeDown);
    in.rightTrigger=.8f;update(800,450);assert(s.nativeDown&&s.blocked&&!s.open);
    update(EX,EY);assert(!s.open&&!s.nativeDown&&s.blocked); // drag cannot open VR panel
    in.rightTrigger=0;update(800,450);update(800,450);assert(!s.blocked&&s.nativePointer);
    s.Update(false,false,false,0,0,in,game);in.rightTrigger=.8f;update(800,450);assert(!s.nativeDown);
    in.rightTrigger=0;update(800,450);in.rightTrigger=.8f;update(800,450);assert(s.nativeDown);
    s={};in={};in.active=true;update(800,450);
    in.leftY=.8f;update(800,450);assert(!s.nativePointer&&!s.blocked);
    in.leftY=0;update(805,452);assert(!s.nativePointer); // tremor cannot steal focus
    update(850,450);assert(s.nativePointer); // deliberate aim resumes mouse
    in.leftY=.8f;update(850,450);in.leftY=0;in.rightTrigger=.1f;update(850,450);assert(s.nativePointer);
    in.rightTrigger=0;update(EX,EY);in.rightTrigger=.8f;update(EX,EY);
    assert(s.open&&s.nativePointer&&!s.nativeDown); // arrow moves over VR, click remains isolated
    // Shortcut in the top-right corner (Nov 15).
    static_assert(SettingsMenu::Entry.x+SettingsMenu::Entry.w<=SettingsMenu::Width-20&&SettingsMenu::Entry.y>=20); // inside the screen, with a margin
    static_assert(SettingsMenu::Entry.x>=SettingsMenu::Width*3/4&&SettingsMenu::Entry.y+SettingsMenu::Entry.h<=SettingsMenu::Height/10); // top-right corner
    // Clear of the game's Save/Load details column (authored at stage 805-1181 x 264-549 of 1280x720 = x1.25 here).
    static_assert(SettingsMenu::Entry.y+SettingsMenu::Entry.h<264*5/4);
    {   // Hit at the corner and still a normal game-menu click just below it.
        SettingsMenu::State st;GamepadMapping::Input pi{};pi.active=true;Transport::MenuState g{};g.degrees=30;
        auto at=[&](float px,float py){st.Update(true,true,true,px,py,pi,g);};
        at(EX,SettingsMenu::Entry.y+SettingsMenu::Entry.h+5.f);assert(st.nativePointer);
        pi.rightTrigger=.8f;at(EX,SettingsMenu::Entry.y+SettingsMenu::Entry.h+5.f);assert(st.nativeDown&&!st.open);
        pi.rightTrigger=0;at(EX,EY);at(EX,EY);pi.rightTrigger=.8f;at(EX,EY);assert(st.open&&!st.nativeDown);
        // Old spot is now an ordinary game-menu point.
        st={};pi={};pi.active=true;at(1200,450);pi.rightTrigger=.8f;at(1200,450);assert(st.nativeDown&&!st.open);
    }
    LONG dx{},dy{};
    assert(NativeMenuPointer::Position(.5f,.5f,{0,0,1920,1080},{0,0},{-1920,0,1920,1080},dx,dy));
    assert(dx>49000&&dx<49200&&dy>32700&&dy<32800);
    assert(!NativeMenuPointer::Position(1,0,{0,0,1920,1080},{0,0},{0,0,1920,1080},dx,dy));
    NativeMenuPointer::State mouse;DWORD flags{};bool success=true;
    auto send=[&](LONG,LONG,DWORD f){flags=f;return success;};
    mouse.Update(true,true,0,0,send);assert(!mouse.down); // held at entry
    mouse.Update(true,false,0,0,send);mouse.Update(true,true,0,0,send);
    assert(mouse.down&&(flags&MOUSEEVENTF_LEFTDOWN));
    flags=0;mouse.Update(true,true,0,0,send);assert(flags==0); // no redundant mouse movement
    success=false;mouse.Update(false,false,0,0,send);assert(mouse.down); // retry failed release
    success=true;mouse.Update(false,false,0,0,send);assert(!mouse.down&&(flags&MOUSEEVENTF_LEFTUP));
    mouse.Update(true,true,0,0,send);assert(!mouse.down); // no refocus click
    {
        // CursorState: cursor placed without raw input; mouse mode only on purpose; buttons take back a still pointer.
        NativeMenuPointer::CursorState c;int places=0,nudges=0;DWORD last=0;bool ok=true;
        auto place=[&](LONG,LONG){++places;return ok;};auto nudge=[&]{++nudges;return ok;};auto button=[&](DWORD f){last=f;return ok;};
        auto at=[&](float x,bool pressed=false,bool pad=false){c.Update(true,pressed,x,.5f,LONG(x*1000),500,pad,.02f,place,nudge,button);};
        at(.5f);at(.505f);at(.51f);assert(places==0&&nudges==0&&!c.engaged);            // a still hand sends nothing
        at(.53f);assert(c.engaged&&places==1&&nudges==1);                                // a deliberate move: one nudge
        at(.6f);at(.6f);assert(places==2&&nudges==1);                                    // then cursor only, no repeats
        at(.6f,false,true);assert(!c.engaged);at(.61f);assert(places==2&&nudges==1);     // controller takes over; drift ignored
        at(.64f);assert(c.engaged&&nudges==2);                                           // deliberate move takes it back
        at(.64f,false,true);at(.64f,true);assert(c.down&&last==MOUSEEVENTF_LEFTDOWN&&nudges==2&&c.engaged); // a click needs no nudge
        at(.64f,false);assert(!c.down&&last==MOUSEEVENTF_LEFTUP);
        at(.64f,true);ok=false;c.Update(false,false,0,0,0,0,false,.02f,place,nudge,button);assert(c.down);   // retry failed release
        ok=true;c.Update(false,false,0,0,0,0,false,.02f,place,nudge,button);assert(!c.down&&last==MOUSEEVENTF_LEFTUP);
        at(.64f,true);assert(!c.down);                                                   // held at entry: no click
        c={};places=nudges=0;last=0;
        auto heldMove=[&](float x,bool click=false,bool coexist=false){
            c.Update(true,click,x,.5f,LONG(x*1000),500,false,.02f,place,nudge,button,coexist,true);
        };
        at(.3f);heldMove(.4f);heldMove(.7f);at(.7f);
        assert(!c.engaged&&!places&&!nudges); // discard drift, even on release
        at(.75f);assert(c.engaged&&nudges==1);
        heldMove(.4f);heldMove(.4f,true);assert(c.down&&last==MOUSEEVENTF_LEFTDOWN);
        heldMove(.4f);assert(!c.down&&last==MOUSEEVENTF_LEFTUP&&nudges==1);
        heldMove(.7f,false,true);assert(c.engaged&&nudges==1);
        heldMove(.4f,true);assert(c.down);
        c.Update(false,true,0,0,0,0,false,.02f,place,nudge,button,false,true);
        assert(!c.down&&last==MOUSEEVENTF_LEFTUP&&!c.anchored);
        puts("PASS menu A/B hold ignores movement until release and preserves clicks, coexistence and focus loss");
        c={};places=nudges=0;last=0;
        c.Update(true,false,.5f,.5f,500,500,false,.02f,place,nudge,button,true);
        assert(c.engaged&&places==1&&nudges==0&&last==0); // visible immediately, no activation click/nudge
        c.Update(true,false,.51f,.5f,510,500,true,.02f,place,nudge,button,true);
        assert(c.engaged&&places==2&&nudges==0); // LT/navigation cannot disengage keyboard pointer
        c.Update(true,true,.51f,.5f,510,500,true,.02f,place,nudge,button,true);
        assert(c.down&&last==MOUSEEVENTF_LEFTDOWN&&nudges==0);
        c.Update(false,true,0,0,0,0,false,.02f,place,nudge,button,true);
        assert(!c.down&&!c.engaged&&last==MOUSEEVENTF_LEFTUP);
        c.Update(true,true,.51f,.5f,510,500,false,.02f,place,nudge,button,true);
        assert(!c.down); // refocus while held cannot click
        c.Update(true,false,.51f,.5f,510,500,true,.02f,place,nudge,button,false);
        assert(!c.engaged); // ordinary menu handoff restored
        c={};ok=false;last=0;
        c.Update(true,false,.5f,.5f,500,500,false,.02f,place,nudge,button,true);
        c.Update(true,true,.5f,.5f,500,500,false,.02f,place,nudge,button,true);
        assert(!c.down&&last==0); // failed initial placement cannot click old position
        ok=true;c.Update(true,true,.5f,.5f,500,500,false,.02f,place,nudge,button,true);
        assert(c.down); // same held press delivered once placement succeeds
        ok=false;c.Update(true,false,.6f,.5f,600,500,false,.02f,place,nudge,button,true);
        assert(c.down&&last==MOUSEEVENTF_LEFTUP); // release attempted despite failed move, retried when send recovers
        ok=true;c.Update(false,false,0,0,0,0,false,.02f,place,nudge,button,true);assert(!c.down);
        std::puts("PASS menu pointer: cursor without raw moves, nudge only past the dead zone, controller takes over");
    }
    {
        // A real monitor uses an offscreen texture. Hacking uses an attached board.
        using namespace DeviceSurface;
        assert(noticeRow(noticeUnits+498*20)&&noticeRow(noticeUnits-720*20));
        assert(!noticeRow(0)&&!noticeRow(120000)&&!noticeRow(-120000));
        const auto upright=CameraMath::Rotation({0,0,0,1});
        auto raised=above(upright);
        for(float y:{34.5f,163.f,350.f,498.f}){
            const float clipY=1.f-2.f*y/720.f;
            assert(clipY*raised.m[5]+raised.m[13]>1.05f);
        }
        assert(raised.m[0]==raised.m[5]&&raised.m[0]>.75f&&raised.m[15]==1.f&&upright.m[13]==0);
        assert(identify(9580,30,0x701fda,1024,1024,2)==Kind::Monitor);
        assert(identify(9583,30,0x701fda,1024,1024,0)==Kind::Monitor);
        assert(identify(9581,25,0x72d79c,1024,1024,16)==Kind::Board);
        assert(identify(9581,25,0x72d79c,1024,1024,0)==Kind::Other);
        keypadEnabled=false;
        assert(identify(9622,30,0x701fda,512,512,1)==Kind::Other);
        keypadEnabled=true;
        for(unsigned id:{9622u,9621u}){
            const unsigned owner=id==9622?1u:4u;
            assert(identify(id,30,0x701fda,512,512,owner)==Kind::Monitor);
            assert(identify(id,30,0x701fda,1024,1024,owner)==Kind::Other);
            assert(identify(id,30,0x701fda,512,1024,owner)==Kind::Other);
            assert(identify(id,30,0x72d79c,512,512,owner)==Kind::Other);
            assert(identify(id,25,0x701fda,512,512,owner)==Kind::Other);
            assert(identify(id,30,0x701fda,512,512,owner|16u)==Kind::Other);
            assert(identify(id,30,0x701fda,512,512,owner^5u)==Kind::Other);
            assert(textureSize(id)==512&&textureSize(9580)==1024);
            assert(codeRow(codeUnits+440*20)&&!codeRow(noticeUnits)&&!noticeRow(codeUnits));
            const auto card=beside(upright,id==9622);
            const float left=id==9622?767.f:-18.f;
            assert((left/640-1)*card.m[0]+card.m[12]>1.1f);
            assert(std::abs(card.m[0]/card.m[5]-1280.f/720.f)<.0001f);
        }
        {
            using P=DeviceScreen::Page;
            auto& session=DeviceScreen::session;
            int alarmOwner{},boardOwner{};
            session.movie(P::Alarm,true,&alarmOwner);
            assert(session.blocked(false)&&!session.blocked(true));
            session.begin(false);
            assert(!session.pointer()&&identify(alarmMovie,30,0x701fda,512,512,128)==Kind::Other);
            session.begin(true);DeviceSurface::reset(true);
            const auto alarmTag=session.pointer();
            assert(alarmTag&&session.alarmVisit&&textureSize(alarmMovie)==512&&!codeDisplay(alarmMovie));
            for(unsigned flags:{30u,14u}){
                assert(identify(alarmMovie,flags,0x701fda,512,512,128)==Kind::Monitor);
                assert(identify(alarmMovie,flags,0x701fda,512,625,128)==Kind::Other);
                assert(identify(alarmMovie,flags,0x72d79c,512,512,128)==Kind::Other);
                assert(identify(alarmMovie,flags,0x701fda,512,512,1)==Kind::Other);
            }
            assert(identify(alarmMovie,6,0x701fda,512,512,128)==Kind::Other);
            Source face{alarmTag,7,alarmMovie,Kind::Monitor,500};
            assert(smallAxes(upright.m,face.axes,alarmMovie));
            assert(std::abs(face.axes[1]-68.34652f)<.001f&&std::abs(face.axes[2]-22.03553f)<.001f);
            assert(std::abs(face.axes[7]-44.31875f)<.001f&&std::abs(face.axes[11]-60.39605f)<.001f);
            observe(face);Aim hand{};hand.tick=500;hand.tag=alarmTag;track(hand);
            Sample sample{};publish(face,hand,{.30f,.582f,80},500);
            assert(DeviceScreen::contact(request(alarmTag,500,sample)));
            face.displayOnly=true;observe(face);
            publish(face,hand,{.70f,.58f,80},500);
            assert(request(alarmTag,500,sample)==DeviceScreen::Surface);
            session.movie(P::Hacking,true,&boardOwner);
            const auto hackingTag=session.pointer();
            assert(hackingTag!=alarmTag&&!current(alarmTag,500).tag);
            assert(identify(9581,25,0x72d79c,1024,1024,144)==Kind::Board);
            assert(identify(9581,25,0x72d79c,1024,1024,208)==Kind::Other);
            assert(request(hackingTag,500,sample)==DeviceScreen::Surface);
            face.tag=hackingTag;observe(face);
            Source hack{hackingTag,8,9581,Kind::Board,500};
            observe(hack);observe(face);
            assert(current(hackingTag,500).resource==9581&&current(hackingTag,500,true).resource==alarmMovie);
            session.movie(P::Hacking,false,&boardOwner);
            assert(!current(hackingTag,500,true).tag&&request(session.pointer(),500,sample)==DeviceScreen::Surface);
            session.movie(P::Shop,true,&boardOwner);assert(!session.pointer());
            session.reset();DeviceSurface::reset(false);
            std::puts("PASS alarm on/off, native shape, display-only, overlap, hacking, stale contacts and shop exclusion");
        }
        assert(identify(9581,25,0x72d79c,1024,1024,16)==Kind::Board);
        keypadEnabled=false;
        std::puts("PASS keypad and dedicated terminal owner, shape, card and rollback checks");
        assert(identify(9580,30,0x701fda,1024,1024,66)==Kind::Other);
        Source page{256,1,9580,Kind::Monitor,1000};
        auto view=CameraMath::Rotation({0,0,0,1});view.m[12]=-0.f;
        auto p=view;p.m[10]=1.f/3980;p.m[14]=20.f/3980;
        assert(classify(page,256,1010,page.axes,p,view,view)==Kind::Monitor);
        assert(classify(page,512,1010,page.axes,p,view,view)==Kind::Other);
        assert(classify(page,256,1200,page.axes,p,view,view)==Kind::Other);
        // Hit the upper right quadrant with a controller facing -Z.
        const float axes[]{0,0,-2,1, 1,0,0,1, 0,.5f,0,.5f};
        Ray ray{{.5f,.25f,0,1},{0,0,-1,0}};
        auto hit=board(axes,ray);
        assert(hit.x==.75f&&hit.y==.25f&&hit.distance==2);
        ray.direction[2]=1;assert(!board(axes,ray).valid());
        ray.direction[2]=-1;ray.origin[0]=2;assert(!board(axes,ray).valid());
        auto stageView=view;stageView.m[5]=stageView.m[10]=-1;
        stageView.m[12]=-12800;stageView.m[13]=7200;stageView.m[14]=-24588;
        auto stageP=p;stageP.m[11]=-1;stageP.m[15]=0;
        assert(stage(stageP,stageView,view)&&!stage(p,stageView,view)&&!stage(stageP,stageView,stageView));
        assert(!stage(stageP,view,view));
        const float pos[]={10,20,30},yaw[]={0,0,-1.57079633f},roll[]={.1f,0,0};
        monitorAxes(pos,roll,page.axes);assert(!page.axes[3]);
        monitorAxes(pos,yaw,page.axes);
        assert(std::abs(page.axes[0]-64.0371f)<.001f&&std::abs(page.axes[5]+133.21055f)<.001f);
        {
            const float a[]={1.57079633f,1.57079633f,0};
            float face[12]{};
            smallInstance(pos,a,face);
            assert(std::abs(face[0]-18.68074f)<.001f&&std::abs(face[2]-78.34536f)<.001f);
            auto bad=upright;bad.m[4]=1;assert(!smallAxes(bad.m,face));
            assert(smallAxes(upright.m,face));
            Ray finger{{0,48.34536f,90,1},{0,0,-1,0}};
            for(float u:{.27f,.5f,.73f})for(float v:{.41f,.57f,.73f,.89f}){
                finger.origin[0]=(u-.5f)*79.4609f;
                finger.origin[1]=48.34536f+(.5f-v)*80.645f;
                auto at=board(face,finger);
                assert(at.valid()&&std::abs(at.x-u)<.0001f&&std::abs(at.y-v)<.0001f);
            }
        }
        // Device centre two metres ahead. Each eye sees the same point
        // at the opposite signed disparity, with the UI stencil depth.
        Transport::Tracking t{};t.valid=1;t.head.orientation.w=1;
        auto camera=view;camera.m[5]=camera.m[10]=-1;
        page.kind=Kind::Board;memcpy(page.axes,axes,sizeof axes);
        for(unsigned i:{0u,1u}){
            auto& eye=t.eyes[i];eye.pose.orientation.w=1;eye.pose.position.x=i?.03f:-.03f;
            eye.left=eye.down=-.78539816f;eye.right=eye.up=.78539816f;
            auto clip=view;
            assert(!overlay({},camera,t,i,1,clip)&&identity(clip));
            assert(overlay(page,camera,t,i,1,clip));
            assert(std::abs(clip.m[12]+eye.pose.position.x)<.0001f&&clip.m[15]==2);
            assert(clip.m[14]==0&&std::abs(clip.m[5]-.5f)<.0001f);
        }
        std::puts("PASS device UI follows the monitor or board in stereo, with guarded stage and fallback");
    }
    {
        GameMenuPointer::State g;
        auto step=[&](bool active,bool hit,bool pad,float rt){
            Transport::Gamepad out{};out.rightTrigger=uint8_t(rt*255);
            g.Update(active,hit,rt,active,pad);g.Filter(out,active);
            assert(!(g.down&&out.rightTrigger));
            return out.rightTrigger;
        };
        assert(!step(true,false,true,1)); // entering with RT down
        assert(!step(true,false,true,0)&&step(true,false,true,.8f)==204);
        assert(step(true,true,false,1)==255&&!g.pointer); // crossing while zoomed
        assert(!step(true,true,false,0)&&!step(true,true,false,1)&&g.down);
        assert(!step(true,false,true,1)&&!g.down); // dragging off cannot zoom
        assert(!step(true,true,false,0)&&step(true,true,true,1)==255);
        assert(!step(false,false,false,1)&&!step(false,false,false,0));
        assert(step(false,false,false,1)==255);
        std::puts("PASS device RT stays with the pointer or controller through release and exit");
    }
    {
        // In-game menu pointer: exactly the in-game menu; hits on the HUD plane 2 m ahead of the rendered head.
        assert(GameMenuPointer::Eligible(32)&&!GameMenuPointer::Eligible(32|64)&&!GameMenuPointer::Eligible(32|128)&&!GameMenuPointer::Eligible(2)&&!GameMenuPointer::Eligible(0));
        const float h=std::sin(.6f),c=std::cos(.6f); // head turned 69 degrees about +Y, at 1, 1.6, -3
        Transport::Pose head{{0,h,0,c},{1,1.6f,-3}};
        auto plane=GameMenuPointer::Plane(head);float px{},py{};
        Transport::Pose aim=head;assert(SettingsMenu::Hit(aim,plane,px,py)&&std::abs(px-800)<.5f&&std::abs(py-450)<.5f);
        // Aim at the plane point of UI clip (-0.5, +0.5): head frame (-0.8, 0.45, -2) -> pixel (400, 225).
        const auto target=SettingsMenu::Rotate(head.orientation,{-.8f,.45f,-2});
        const Transport::Vector dir{target.x,target.y,target.z};const float len=std::sqrt(dir.x*dir.x+dir.y*dir.y+dir.z*dir.z);
        // Orientation whose -Z is dir: rotate -Z onto dir about their cross product.
        const Transport::Vector f{0,0,-1},d{dir.x/len,dir.y/len,dir.z/len};
        Transport::Vector axis{f.y*d.z-f.z*d.y,f.z*d.x-f.x*d.z,f.x*d.y-f.y*d.x};const float dot=f.x*d.x+f.y*d.y+f.z*d.z;
        Transport::Quaternion q{axis.x,axis.y,axis.z,1+dot};const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);q={q.x/n,q.y/n,q.z/n,q.w/n};
        aim.orientation=q;assert(SettingsMenu::Hit(aim,plane,px,py)&&std::abs(px-400)<1.f&&std::abs(py-225)<1.f);
        GameMenuPointer::State g;Transport::Gamepad pad{};pad.rightTrigger=200;
        g.Update(true,true,.8f);assert(g.pointer&&!g.down);            // held on entry: no click
        g.Update(true,true,0);g.Update(true,true,.8f);assert(g.down);   // released, then pressed: click
        g.Filter(pad,true);assert(pad.rightTrigger==0);                 // the trigger stays off the game
        g.Update(false,false,.8f);pad.rightTrigger=200;g.Filter(pad,false);assert(!g.down&&pad.rightTrigger==0); // held on exit stays filtered
        g.Update(false,false,0);pad.rightTrigger=200;g.Filter(pad,false);assert(pad.rightTrigger==200);         // released: back to the game
        {
            GameMenuPointer::StickScroll s;short rx=0,ry=0;
            assert(s.Step(rx,ry,0)==0);
            rx=0;ry=20000;assert(s.Step(rx,ry,1000)==1&&ry==0);              // push up: one notch at once, kept from the game
            rx=0;ry=20000;assert(s.Step(rx,ry,1100)==0&&ry==0);              // held: waits
            rx=0;ry=20000;assert(s.Step(rx,ry,1350)==1);                     // then repeats
            rx=0;ry=32767;assert(s.Step(rx,ry,1450)==0);rx=0;ry=32767;assert(s.Step(rx,ry,1510)==1); // full push repeats faster
            rx=0;ry=0;assert(s.Step(rx,ry,1520)==0);
            rx=0;ry=-20000;assert(s.Step(rx,ry,1530)==-1);                   // released then down: at once
            rx=25000;ry=5000;assert(s.Step(rx,ry,2000)==0&&rx==25000&&ry==5000); // sideways: untouched
        }
        std::puts("PASS in-game menu pointer: eligibility, HUD-plane hits on a turned head, click and trigger gates");
    }
    // Existing mappings retain their calibration and menu chords.
    GamepadMapping::Mapper mapper;in={};in.active=true;in.leftClick=in.rightClick=true;auto pad=mapper.Update(in,1);assert(!pad.buttons&&!pad.leftTrigger&&!pad.rightTrigger);
    mapper.Reset();in={};in.active=true;in.rightClick=in.x=true;pad=mapper.Update(in,1);assert(pad.buttons&XINPUT_GAMEPAD_BACK);
    auto ini=out/L"settings-test.ini";
    {std::ofstream f(ini,std::ios::binary);f<<"[VR]\r\n; preserve comment\r\nSnapTurnDegrees=30\r\nSnapTurnMouseCounts=300\r\n[Buttons]\r\nLeftX=Start\r\n";}
    assert(SettingsPersistence::Save(ini.wstring(),true,45,450));
    std::ifstream f(ini,std::ios::binary);std::string contents((std::istreambuf_iterator<char>(f)),{});
    assert(contents.starts_with("[VR]"));assert(contents.find("preserve comment")!=std::string::npos);assert(contents.find("LeftX=Start")!=std::string::npos);f.close();
    auto bom=out/L"bom-test.ini";{std::ofstream b(bom,std::ios::binary);b<<"\xef\xbb\xbf[VR]\r\n";}
    assert(!SettingsPersistence::Save(bom.wstring(),true,45,450));
    assert(!SettingsPersistence::Save((out/L"missing.ini").wstring(),true,45,450));
    assert(SettingsPersistence::Save(ini.wstring(),true,22.5f,225));
    // Rapid requests apply elsewhere immediately, but only the latest is persisted.
    auto& writer=SettingsWriter();
    writer.Queue(ini.c_str(),450,100,45);
    writer.Queue(ini.c_str(),600,101,60);
    assert(writer.completed.load()==0);
    assert(GetPrivateProfileIntW(L"VR",L"SnapTurnDegrees",0,ini.c_str())==22);
    for(int n=0;n<200&&writer.completed.load()!=101;++n)Sleep(10);
    assert(writer.completed.load()==101&&writer.failed.load()!=101);
    assert(GetPrivateProfileIntW(L"VR",L"SnapTurnDegrees",0,ini.c_str())==60);
    assert(GetPrivateProfileIntW(L"VR",L"SnapTurnMouseCounts",0,ini.c_str())==600);
    ButtonBindings::Layout bindings{};bindings[2]=XINPUT_GAMEPAD_A;
    writer.Queue(ini.c_str(),600,102,60,1,1,bindings,1u<<2);
    writer.Queue(ini.c_str(),601); // calibration cannot drop the pending layout
    for(int n=0;n<200&&writer.completed.load()!=102;++n)Sleep(10);
    assert(writer.completed.load()==102&&writer.failed.load()!=102);
    wchar_t target[32];GetPrivateProfileStringW(L"Buttons",L"LeftX",L"",target,32,ini.c_str());assert(!wcscmp(target,L"A"));
    assert(GetPrivateProfileIntW(L"VR",L"SnapTurnMouseCounts",0,ini.c_str())==601);
    SettingsMenuDraw draw;s={};s.visible=true;s.draftMovement=s.originalMovement=1;s.draftSnap=s.originalSnap=true;s.draft=s.original=30;game={};game.snapEnabled=1;game.degrees=30;
    int exitFailures=0;
    // Save from the confirmation, release the trigger and deliver a result.
    // Both error codes must expose the editor's existing status immediately.
    for(bool dev:{false,true})for(unsigned code:{2u,3u}){
        SettingsMenu::State exitPanel{};
        Transport::MenuState feedback{};
        exitPanel.visible=exitPanel.open=exitPanel.armed=true;exitPanel.draftSnap=exitPanel.originalSnap=true;
        exitPanel.draft=45;exitPanel.original=30;exitPanel.draftMovement=exitPanel.originalMovement=1;
        exitPanel.developer=dev;exitPanel.devDraft=dev?1u:0u;
        GamepadMapping::Input controls{};controls.active=true;
        auto press=[&](float px,float trigger){
            controls.rightTrigger=trigger;exitPanel.Update(true,true,true,px,820,controls,feedback);
        };
        press(300,.8f);press(300,0);
        if(!(dev?exitPanel.devExitConfirm:exitPanel.exitConfirm))return 1;
        press(1100,.8f);press(1100,0);
        if(!(dev?exitPanel.devSaving:exitPanel.saving))return 1;
        if(dev){feedback.devAcknowledged=exitPanel.devRequest;feedback.devResult=uint8_t(code);}
        else{feedback.acknowledged=exitPanel.request;feedback.result=uint8_t(code);}
        press(1100,0);
        const bool shown=exitPanel.open&&exitPanel.developer==dev&&!exitPanel.devExitConfirm&&!exitPanel.exitConfirm&&
            !exitPanel.devSaving&&!exitPanel.saving&&exitPanel.draft==45&&(dev?exitPanel.DevDirty():exitPanel.committed);
        const auto bmp=dev?(code==3?L"menu-dev-save-error.bmp":L"menu-dev-refused.bmp"):
            (code==3?L"menu-save-error.bmp":L"menu-refused.bmp");
        if(!draw.Save((out/bmp).c_str(),exitPanel,feedback))return 1;
        if(!dev){
            // On the five top-level tabs Back and Discard both used to close.
            // On child tabs Back still goes up and the middle button still closes.
            const auto failed=exitPanel;
            bool footer=true;
            for(int tab=0;tab<=SettingsMenu::TabWheel;++tab){
                const bool child=tab>=SettingsMenu::Tabs;
                exitPanel=failed;exitPanel.tab=tab;
                const auto pixels=static_cast<const uint32_t*>(draw.Draw(exitPanel,feedback));
                if(!pixels)return 1;
                auto pixel=[&](int px){return pixels[820*SettingsMenu::Width+px];};
                footer&=pixel(230)!=pixel(480)&&(pixel(500)!=pixel(480))==child;
                press(700,.8f);press(700,0);
                footer&=exitPanel.open==!child&&exitPanel.request==failed.request;
                exitPanel=failed;exitPanel.tab=tab;
                press(300,.8f);press(300,0);
                footer&=exitPanel.open==child&&!exitPanel.exitConfirm&&exitPanel.request==failed.request;
                if(child)footer&=exitPanel.tab<SettingsMenu::Tabs;
            }
            exitPanel=failed;
            printf("%s player result=%u single Close on 5 main tabs, Back and Close on 7 child tabs, no hidden action\n",footer?"PASS":"FAIL",code);
            if(!footer)exitFailures++;
        }
        press(1100,.8f);press(1100,0);
        const bool retry=dev?exitPanel.devSaving&&exitPanel.devRequest==2:exitPanel.saving&&exitPanel.request==2;
        if(dev){feedback.devAcknowledged=feedback.devSaved=2;feedback.devResult=0;}
        else{feedback.acknowledged=feedback.saved=2;feedback.result=0;}
        press(1100,0);
        const bool ok=shown&&retry&&(dev?exitPanel.developer&&!exitPanel.devSaving:!exitPanel.open);
        printf("%s SI-16 %s result=%u editor visible=%d retry=%d\n",ok?"PASS":"FAIL",dev?"developer":"player",code,shown,retry);
        if(!ok)exitFailures++;
    }
    if(exitFailures)return 1;
    assert(draw.Save((out/L"menu-entry.bmp").c_str(),s,game));
    auto entryPixels=static_cast<const uint32_t*>(draw.Draw(s,game));
    assert(entryPixels[(SettingsMenu::Entry.y+SettingsMenu::Entry.h-2)*SettingsMenu::Width+SettingsMenu::Entry.x+2]==0);
    {   // Closed, not pointed at: only the corner button is drawn; its plate is translucent like
        // the game's PCButton base (alpha x0.75), its label and edge solid; the rest is see-through.
        const SettingsMenu::Rect around{SettingsMenu::Entry.x-2,SettingsMenu::Entry.y-2,SettingsMenu::Entry.w+4,SettingsMenu::Entry.h+4};
        static_assert(SettingsMenuDraw::ShortcutOpacity==.75f);
        auto lin=[](float f){return f<=.04045f?f/12.92f:std::pow((f+.055f)/1.055f,2.4f);};
        // sRGB swapchain alpha: the plate over a mid-grey background shows as in the game's encoded-value blend.
        assert(SettingsMenuDraw::ShortcutAlphaSrgb==unsigned((1.f-(lin((26.f+.25f*127.5f)/255.f)-lin(26.f/255.f))/lin(.5f))*255.f+.5f));
        assert(SettingsMenuDraw::ShortcutAlphaLinear==unsigned(.75f*255.f+.5f));
        static_assert(SettingsMenuDraw::Premultiply(34)==26&&SettingsMenuDraw::Premultiply(28)==21&&SettingsMenuDraw::Premultiply(15)==11);
        static_assert(SettingsMenuDraw::Premultiply(255)==191&&SettingsMenuDraw::Premultiply(0)==0);
        for(bool srgb : {true,false}){
            draw.srgb=srgb;entryPixels=static_cast<const uint32_t*>(draw.Draw(s,game));
            const uint32_t plateAlpha=srgb?SettingsMenuDraw::ShortcutAlphaSrgb:SettingsMenuDraw::ShortcutAlphaLinear;
            unsigned solid=0,translucent=0,label=0,edge=0;
            for(int py=0;py<SettingsMenu::Height;++py)for(int px=0;px<SettingsMenu::Width;++px){
                const auto v=entryPixels[py*SettingsMenu::Width+px];if(!v)continue;
                assert(around.Has(float(px),float(py)));
                const uint32_t a=v>>24;assert(a==255||a==plateAlpha);
                // Premultiplied: no colour channel above alpha (in linear light for sRGB).
                auto c=[&](int shift){float f=((v>>shift)&255)/255.f;return srgb?lin(f):f;};
                assert(c(16)<=a/255.f+1e-3f&&c(8)<=a/255.f+1e-3f&&c(0)<=a/255.f+1e-3f);
                if(a==255){++solid;if(((v>>16)&255)>180)++label;if((v&0xffffffu)==0x735922u)++edge;}else ++translucent;
            }
            assert(translucent>unsigned(SettingsMenu::Entry.w*SettingsMenu::Entry.h/2));
            assert(label>300&&edge>500&&solid<translucent);
            // Plain plate point (right of the label, clear of the hatch): RGB(34,28,15) x 0.75.
            assert(entryPixels[(SettingsMenu::Entry.y+SettingsMenu::Entry.h/2)*SettingsMenu::Width+SettingsMenu::Entry.x+SettingsMenu::Entry.w-40]==(plateAlpha<<24|26u<<16|21u<<8|11u));
            for(int py=420;py<490;++py)for(int px=1080;px<1490;++px)assert(entryPixels[py*SettingsMenu::Width+px]==0);
        }
        draw.srgb=true;entryPixels=static_cast<const uint32_t*>(draw.Draw(s,game));
    }
    {   // Pointed at: the whole button is solid again, so the game's cursor under it stays hidden
        // behind the gold arrow exactly as before. No partly transparent pixel anywhere.
        auto pointed=s;pointed.pointer=true;pointed.x=SettingsMenu::Entry.x+SettingsMenu::Entry.w*.5f;pointed.y=SettingsMenu::Entry.y+SettingsMenu::Entry.h*.5f;
        auto p=static_cast<const uint32_t*>(draw.Draw(pointed,game));assert(p);
        unsigned solid=0;
        for(int i=0;i<SettingsMenu::Width*SettingsMenu::Height;++i){const uint32_t a=p[i]>>24;assert(a==0||a==255);if(a==255)++solid;}
        assert(solid>unsigned(SettingsMenu::Entry.w*SettingsMenu::Entry.h/2));
        assert(draw.Save((out/L"menu-entry-pointed.bmp").c_str(),pointed,game));
        entryPixels=static_cast<const uint32_t*>(draw.Draw(s,game));
    }
    draw.Draw(s,game);
    assert(SettingsMenu::Panel.x==SettingsMenu::ListPanel.x&&SettingsMenu::Panel.w==SettingsMenu::ListPanel.w);s.open=true;s.pointer=true;s.x=PX;s.y=PY;
    game.dialogueAvailable=1;assert(draw.Save((out/L"menu-panel.bmp").c_str(),s,game));
    {
        using namespace SettingsMenu;
        auto preview=s;auto live=game;live.pages={2u<<27,30,42};
        live.wristLayout=WristSettings::Stacked;live.handHud=live.activeHandHud=2;
        preview.LoadTabDrafts(live);preview.pointer=false;
        preview.handHudAvailable=preview.draftHandHud=preview.originalHandHud=true;
        preview.draftImage.wrist=WristSettings::SideBySide;
        auto labelled=[&](Rect r){
            const auto pixels=static_cast<const uint32_t*>(draw.Draw(preview,live));assert(pixels);
            unsigned bright=0;
            for(int y=r.y+10;y<r.y+r.h-10;++y)for(int x=r.x+80;x<r.x+r.w-80;++x)
                bright+=((pixels[y*Width+x]>>16)&255)>160;
            return bright>40;
        };
        assert(labelled(PageLink)); // Roomscale
        preview.tab=TabView;preview.helpRow=8;
        assert(labelled(ViewRow(6))&&labelled(ViewRow(7))&&labelled(WristRow));
        assert(draw.Save((out/L"menu-wrist-layout.bmp").c_str(),preview,live));
        puts("PASS rendered Roomscale, Reading, first-person body and wrist layout labels match their click targets");
    }
    {
        auto preview=s;auto live=game;live.menuPointer=live.menuScroll=2;live.handPointers=HandPointer::Both;
        preview.LoadTabDrafts(live);preview.pointer=false;preview.tab=SettingsMenu::TabPointers;preview.helpRow=1;
        assert(draw.Save((out/L"menu-pointers-menus.bmp").c_str(),preview,live));
        preview.helpRow=2;assert(draw.Save((out/L"menu-pointers-scroll.bmp").c_str(),preview,live));
        preview.draftMenuPointer=preview.originalMenuPointer=3;preview.helpRow=1;
        assert(draw.Save((out/L"menu-pointers-custom.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabView;preview.helpRow=4;
        assert(draw.Save((out/L"menu-pointers-parent.bmp").c_str(),preview,live));
    }
    s.draftResponse=2;assert(draw.Save((out/L"menu-gentler.bmp").c_str(),s,game));s.draftResponse=0;
    s.draftDialogue=true;assert(draw.Save((out/L"menu-dialogue.bmp").c_str(),s,game));s.draftDialogue=false;
    auto pixels=static_cast<const uint32_t*>(draw.Draw(s,game));
    assert(pixels[0]==0x90000000u);assert((pixels[300*SettingsMenu::Width+1050]>>24)==255);
    // Pointer remains visible during the approach, outside either clickable area.
    for(bool panelOpen : {false,true}){
        s.open=panelOpen;s.x=80;s.y=450;
        pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
        assert(pixels[450*SettingsMenu::Width+80]==(panelOpen?0x90000000u:0u)); // native arrow owns regular menu
        assert(pixels[440*SettingsMenu::Width+80]==(panelOpen?0x90000000u:0u));
    }
    s.x=PX;s.y=PY;
    // A successful GDI API call alone does not prove the labels reached the DIB.
    auto bright=[&](SettingsMenu::Rect rect){
        unsigned count=0;
        for(int py=rect.y;py<rect.y+rect.h;++py)for(int px=rect.x;px<rect.x+rect.w;++px)
            if(((pixels[py*SettingsMenu::Width+px]>>16)&255)>180)++count;
        return count;
    };
    for(int frame=0;frame<20;++frame){
        s.open=(frame%2)==0;pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
        if(s.open){
            assert(bright({240,60,1120,55})>500); // title text
            assert(bright({720,SettingsMenu::MainRowY(1),250,52})>100); // numeric value
            for(int i=0;i<SettingsMenu::Tabs;++i)assert(bright(SettingsMenu::Tab(i))>100); // tab labels
            assert(bright(SettingsMenu::Back)>100); // visible button and label
        }else assert(bright(SettingsMenu::Entry)>500);
    }
    s.open=true;s.draftScale=s.originalScale=game.worldScale=game.activeWorldScale=300;s.draftInteraction=s.originalInteraction=2;game.dialogueAvailable=1;assert(draw.Save((out/L"menu-panel.bmp").c_str(),s,game));
    {
        auto preview=s;auto live=game;live.menuPointer=live.menuScroll=2;live.handPointers=HandPointer::Both;
        live.shop={19,2};preview.LoadTabDrafts(live);preview.pointer=false;preview.tab=SettingsMenu::TabPointers;preview.helpRow=1;
        assert(draw.Save((out/L"menu-pointers-menus.bmp").c_str(),preview,live));
        preview.helpRow=3;assert(draw.Save((out/L"menu-shop-distance.bmp").c_str(),preview,live));
        preview.helpRow=4;assert(draw.Save((out/L"menu-shop-scroll.bmp").c_str(),preview,live));
        preview.helpRow=2;assert(draw.Save((out/L"menu-pointers-scroll.bmp").c_str(),preview,live));
        preview.draftMenuPointer=preview.originalMenuPointer=3;preview.helpRow=1;
        assert(draw.Save((out/L"menu-pointers-custom.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabView;preview.helpRow=4;
        assert(draw.Save((out/L"menu-pointers-parent.bmp").c_str(),preview,live));
    }
    s.draftResponse=2;assert(draw.Save((out/L"menu-gentler.bmp").c_str(),s,game));s.draftResponse=0;
    s.draftDialogue=true;assert(draw.Save((out/L"menu-dialogue.bmp").c_str(),s,game));s.draftDialogue=false;
    s.scalePage=true;assert(draw.Save((out/L"menu-world-scale.bmp").c_str(),s,game));{auto preview=s;preview.draftPages={0,30,42,10};preview.draftScale=316;
    assert(draw.Save((out/L"menu-standing-eye.bmp").c_str(),preview,game));}
    s.scalePage=false;
    s.tab=SettingsMenu::TabImage;s.imageAvailable=true;s.draftBrightness=s.originalBrightness=15;s.draftContrast=s.originalContrast=-10;s.draftHudSize=s.originalHudSize=85;
    assert(draw.Save((out/L"menu-tab-image.bmp").c_str(),s,game));
    {
        auto preview=s;preview.originalImage={100};preview.draftImage={110};preview.helpRow=3;
        assert(draw.Save((out/L"menu-tab-image-experimental.bmp").c_str(),preview,game));
    }
    s.imageAvailable=false;s.draftBrightness=s.originalBrightness=0;s.draftContrast=s.originalContrast=0;s.draftHudSize=s.originalHudSize=0;
    s.tab=SettingsMenu::TabHands;s.leftHandedAvailable=s.swapSticksAvailable=true;s.draftLeftHanded=true;s.draftBindings=ButtonBindings::Defaults;SettingsMenu::MoveFire(s.draftBindings,true);s.draftHandHit=s.originalHandHit=2;s.draftWeaponHit=s.originalWeaponHit=3;s.draftHitSpeed=s.originalHitSpeed=50;s.draftHitSound=s.originalHitSound=30;s.draftObjectSound=s.originalObjectSound=10;
    assert(draw.Save((out/L"menu-tab-hands.bmp").c_str(),s,game));
    s.holdPage=true;s.draftHold={300,0,0,0,150,0,0,0};assert(draw.Save((out/L"menu-hold-delays.bmp").c_str(),s,game));
    s.holdPage=false;s.draftHold={};s.draftLeftHanded=false;s.leftHandedAvailable=s.swapSticksAvailable=false;s.draftBindings=s.originalBindings;
    s.tab=SettingsMenu::TabCamera;s.draftScope=true;game.scopeZoom=4;s.draftZoom=s.originalZoom=3;assert(draw.Save((out/L"menu-scope-zoom.bmp").c_str(),s,game));
    pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    assert(bright({720,SettingsMenu::MainRowY(1),250,52})>100&&bright(SettingsMenu::ZoomMinus)>5&&bright(SettingsMenu::ZoomPlus)>20); // "3x", "-", "+" (measured 299/14/52)
    // Scope style, lens steadying and shadow (transport 40): the row cycles OFF -> FULL VIEW -> LENS;
    // the lens rows step and submit as wire values (steadying percent/5 + 1, shadow percent + 1).
    {SettingsMenu::State t;t.scopeAvailable=t.lensAvailable=t.steadyAvailable=t.shadowAvailable=true;
     t.draftScope=t.originalScope=false;t.draftLens=t.originalLens=true;t.draftSteady=t.originalSteady=200;t.draftShadow=t.originalShadow=0;
     t.NextScopeStyle();assert(t.draftScope&&!t.draftLens&&!t.LensDrafted());
     t.NextScopeStyle();assert(t.LensDrafted());
     t.NextScopeStyle();assert(!t.draftScope&&t.draftLens==t.originalLens);
     t.lensAvailable=false;t.NextScopeStyle();t.NextScopeStyle();assert(!t.draftScope); // no lens: OFF <-> FULL VIEW
     t.lensAvailable=true;t.draftScope=true;t.draftLens=false;t.draftSteady=125;t.draftShadow=50;t.Submit();
     assert(t.requestedImmersiveScope==2&&t.requestedScopeStyle==1&&t.requestedSteady==26&&t.requestedShadow==51);}
    s.draftScope=s.originalScope=s.scopeAvailable=true;s.lensAvailable=s.steadyAvailable=s.shadowAvailable=true;s.draftLens=s.originalLens=true;
    s.draftSteady=s.originalSteady=200;s.draftShadow=s.originalShadow=0;
    assert(draw.Save((out/L"menu-scope-lens.bmp").c_str(),s,game));
    pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    assert(bright({720,SettingsMenu::MainRowY(2),250,52})>100&&bright({720,SettingsMenu::MainRowY(3),250,52})>20); // "200%", "0"
    s.lensAvailable=s.steadyAvailable=s.shadowAvailable=s.draftLens=s.originalLens=false;s.draftSteady=s.originalSteady=s.draftShadow=s.originalShadow=0;
    s.tab=SettingsMenu::TabView;game.handHud=game.activeHandHud=2;s.handHudAvailable=true;s.draftHandHud=s.originalHandHud=true;
    assert(draw.Save((out/L"menu-hand-hud.bmp").c_str(),s,game));pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    assert(bright(SettingsMenu::HandHud)>100&&bright({240,SettingsMenu::MainRowY(0),470,52})>100); // "HANDS" and its label
    s.draftHandHud=s.originalHandHud=false;game.handHud=1;
    assert(draw.Save((out/L"menu-hand-hud-restart.bmp").c_str(),s,game));pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    assert(bright({240,SettingsMenu::StatusY,1120,40})>100&&SettingsMenu::StatusY+40<SettingsMenu::ListBack.y); // restart note above the buttons
    // Previews of the three tabs with the new rows (Nov 17), as the headset would show them.
    s.tab=SettingsMenu::TabView;game.handHud=game.activeHandHud=2;s.handHudAvailable=true;s.draftHandHud=s.originalHandHud=true;
    game.throwAim=3;game.throwMarker=2;game.coverFollow=2;game.immersiveScope=2;game.dialogueAvailable=1;game.sprint=5;game.handHit=2;game.weaponHit=1;game.hitSpeed=50;
    s.LoadTabDrafts(game);s.x=80;s.y=450;
    s.tab=SettingsMenu::TabMovement;assert(draw.Save((out/L"menu-tab-movement.bmp").c_str(),s,game));
    s.tab=SettingsMenu::TabControls;s.draftQuickBar=s.originalQuickBar=2;assert(draw.Save((out/L"menu-tab-controls.bmp").c_str(),s,game));pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    for(auto r:{SettingsMenu::Interaction,SettingsMenu::Remap,SettingsMenu::HoldDelaysRow,SettingsMenu::Grenades})assert(bright(r)>100);
    {
        auto preview=s;preview.draftInteraction=preview.originalInteraction=4;preview.helpRow=4;
        preview.leftHandedAvailable=preview.swapSticksAvailable=true;
        preview.originalLeftHanded=preview.draftLeftHanded=false;
        preview.originalSwapSticks=preview.draftSwapSticks=false;
        preview.x=735;preview.y=SettingsMenu::MainRowY(4)+25;
        assert(draw.Save((out/L"menu-interaction-method.bmp").c_str(),preview,game));
    }
    for(int i=0;i<4;++i)assert(bright({240,SettingsMenu::MainRowY(i),470,52})>100);
    s.tab=SettingsMenu::TabView;s.draftCrosshair=s.originalCrosshair=CoverCrosshair::Third;assert(draw.Save((out/L"menu-tab-view.bmp").c_str(),s,game));pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    for(auto r:{SettingsMenu::HandHud,SettingsMenu::QuickBarRow,SettingsMenu::CrosshairRow,SettingsMenu::Camera})assert(bright(r)>100);
    for(int i=0;i<6;++i)assert(bright({240,SettingsMenu::MainRowY(i),400,52})>100);
    s.draftThrowAim=1;s.tab=SettingsMenu::TabGrenades;assert(draw.Save((out/L"menu-tab-controls-default-throw.bmp").c_str(),s,game));
    game.throwAim=game.throwMarker=game.coverFollow=game.immersiveScope=0;s.LoadTabDrafts(game);s.tab=SettingsMenu::TabMovement;s.x=PX;s.y=PY;
    game.handHud=1;game.activeHandHud=2;s.draftHandHud=s.originalHandHud=false;
    game.handHud=game.activeHandHud=0;s.handHudAvailable=false;s.draftHandHud=s.originalHandHud=false;
    game.scopeZoom=0;s.draftZoom=s.originalZoom=0;
    s.draft=90;s.draftMovement=3;pixels=static_cast<const uint32_t*>(draw.Draw(s,game));assert(pixels);
    assert(bright(SettingsMenu::Save)>500&&bright(SettingsMenu::Discard)>500);
    assert(draw.Save((out/L"menu-dirty.bmp").c_str(),s,game));
    {
        auto preview=s;auto live=game;live.devEnabled=1;live.devConfigured=live.devStartup=0;live.hitSound=20;live.objectSound=10;
        preview.developer=true;preview.DevLoad(live);preview.devDraft=1u<<10;preview.devPage=1;preview.helpRow=4;preview.pointer=false;
        assert(draw.Save((out/L"menu-developer-diagnostics.bmp").c_str(),preview,live));
        live.devReady=1;live.devConfigured=live.devActive=DeveloperSettings::FailureBit;
        preview.DevLoad(live);preview.devPage=0;preview.helpRow=0;
        assert(draw.Save((out/L"menu-developer-first.bmp").c_str(),preview,live));
        preview.devPage=2;preview.helpRow=5;
        assert(draw.Save((out/L"menu-feature-failures.bmp").c_str(),preview,live));
        preview.devPage=5;preview.helpRow=1;assert(draw.Save((out/L"menu-developer-last.bmp").c_str(),preview,live));
        preview.developer=false;preview.tab=SettingsMenu::TabControls;preview.leftHandedAvailable=preview.swapSticksAvailable=true;preview.helpRow=0;
        preview.draftPages=preview.originalPages=live.pages={0xfff,30,42};
        preview.draftImage.wheel=preview.originalImage.wheel=live.wheel={2,24};
        assert(draw.Save((out/L"menu-player-controls.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabWheel;preview.helpRow=1;
        assert(draw.Save((out/L"menu-weapon-wheel.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabControls;preview.helpRow=0;
        preview.exitConfirm=true;assert(draw.Save((out/L"menu-unsaved-exit.bmp").c_str(),preview,live));
    }
    {
        auto preview=s;auto live=game;
        live.pages={0xfff,30,42};live.renderPercent=100;
        preview.LoadTabDrafts(live);preview.pointer=false;preview.helpRow=7;
        preview.tab=SettingsMenu::TabReading;
        assert(draw.Save((out/L"menu-reading.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabRoom;preview.helpRow=5;
        assert(draw.Save((out/L"menu-roomscale.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabGestures;preview.helpRow=4;
        live.pages.flags|=PlayerPages::augs|PlayerPages::bit(PlayerPages::AugVibration);
        preview.LoadTabDrafts(live);preview.ResetDraft();
        assert(draw.Save((out/L"menu-aug-gestures.bmp").c_str(),preview,live));
        preview.tab=SettingsMenu::TabImage;preview.helpRow=3;
        assert(draw.Save((out/L"menu-resolution.bmp").c_str(),preview,live));
        live.apartment={100,2,ApartmentSettings::raysOn};preview.LoadTabDrafts(live);preview.helpRow=6;
        assert(draw.Save((out/L"menu-apartment.bmp").c_str(),preview,live));
    }
    s.tab=SettingsMenu::TabView;s.captureF8.Toggle(123,FrameCapture::Sequence::Single);
    assert(draw.Save((out/L"menu-f8.bmp").c_str(),s,game));
    s.captureF8.Toggle(456,FrameCapture::Sequence::Burst);
    assert(draw.Save((out/L"menu-f8-burst.bmp").c_str(),s,game));
    for(unsigned ms=500;ms<=3500;ms+=100)s.captureF8.Poll(ms,true);
    assert(s.captureF8.remaining==2&&draw.Save((out/L"menu-f8-paused.bmp").c_str(),s,game));
    s.captureF8={};
    s.recenterAt=3000;s.recenterSeconds=3;
    assert(draw.Save((out/L"menu-recenter.bmp").c_str(),s,game));s.recenterAt=0;
    s.remapping=true;s.selected=0;s.draftBindings=game.bindings;s.draftBindings[0]=XINPUT_GAMEPAD_RIGHT_SHOULDER;
    game.holdMs[0]=300;game.holdMs[2]=500;
    s.draftBindings[1]=XINPUT_GAMEPAD_B;s.draftBindings[2]=XINPUT_GAMEPAD_START;
    s.draftBindings[3]=s.draftBindings[4]=XINPUT_GAMEPAD_Y;s.draftBindings[5]=XINPUT_GAMEPAD_X;
    s.draftBindings[6]=XINPUT_GAMEPAD_LEFT_SHOULDER;s.draftBindings[7]=XINPUT_GAMEPAD_RIGHT_THUMB;
    s.draftBindings[8]=1u<<16;s.draftBindings[9]=1u<<17;s.draftBindings[10]=1u<<19;s.draftBindings[12]=1u<<18;
    s.draftBindings[18]=XINPUT_GAMEPAD_A;s.draftBindings[19]=XINPUT_GAMEPAD_LEFT_THUMB;
    assert(draw.Save((out/L"menu-remap.bmp").c_str(),s,game));
    s.resetConfirm=true;assert(draw.Save((out/L"menu-reset.bmp").c_str(),s,game));s.resetConfirm=false;
    s.page=10;assert(draw.Save((out/L"menu-remap-bottom.bmp").c_str(),s,game));s.page=0;
    s.listening=true;assert(draw.Save((out/L"menu-listen.bmp").c_str(),s,game));
    s.listening=false;s.confirming=true;s.candidate=0;
    assert(draw.Save((out/L"menu-confirm.bmp").c_str(),s,game));
    #include "MenuArtworkChecks.inl"
    #include "MenuCursorChecks.inl"
    #include "MenuCursorExtractChecks.inl"
    printf("PASS %zu-bit: ABI, stale channel, panel 1 cm in front of the game screen, menu tabs (rows per tab, one save, new rows, older-DLL rows inert), pointer geometry, click/release/focus, pending requests, bounds, existing chords, persistence and native UI previews, shortcut in the top-right corner, see-through like the game's buttons\n",sizeof(void*)*8);
}
