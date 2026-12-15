#pragma once
// Included by the private gamepad bridge harness. No XR device or game needed.
namespace AugGestureChecks {
using namespace PlayerPages;
using Transport::Vector;
enum class Path {Tap,Side,Hold,TwoHands,Front,Pass,HeadOnly,Jump,Loss,Gap,Focus,Manual,Reset,Invalid};
inline float Blend(float ms,float length,float dwell){
    const float f=std::clamp(std::min(ms-250.f,250.f+length*2+dwell-ms)/length,0.f,1.f);
    return .5f-.5f*std::cos(f*3.14159265f);
}
inline int Run(Path path,int xr,int poll,int phase,bool right,float duration,unsigned flags=temples){
    AugGestures::Recognizer recognizer;
    AugGestures::Delivery delivery;
    Transport::AugTap tap{};
    int frame=0,events=0;
    WORD held=0;
    for(int i=0;i<poll*2;++i){
        const double now=(i+phase/12.)/poll;
        for(;frame<=int(now*xr);++frame){
            const float ms=1000.f*float(frame)/float(xr);
            Transport::Tracking t{};
            t.displayTime=1000000000ull+uint64_t(frame)*1000000000ull/xr;
            t.tick=1000+uint64_t(frame)*1000/xr;
            t.gamepad.valid=t.valid=t.rightGrip.valid=t.leftGrip.valid=1;
            // Turn, walk and roll the headset. Transform both hands into tracking space.
            const float yaw=ms*.00035f,roll=right?-.35f:.35f;
            t.head.orientation=CameraMath::Multiply(Transport::Quaternion{0,std::sin(yaw),0,std::cos(yaw)},
                                                    {0,0,std::sin(roll),std::cos(roll)});
            t.head.position={ms*.00014f,1.6f,0};
            const float f=Blend(ms,duration,path==Path::Hold?580.f:35.f);
            if(path==Path::Jump||path==Path::HeadOnly)t.head={{0,0,0,1},{path==Path::HeadOnly?.17f*f:0.f,0,0}};
            auto hand=[&](bool isRight){
                const float a=right==isRight?f:path==Path::TwoHands?Blend(ms-100.f,duration,35.f):0;
                Vector p{.30f-.135f*a,-.38f+.38f*a,-.21f+.19f*a};
                if(isRight==right){
                    if(path==Path::Side)p={.40f-.19f*a,0,-.02f};
                    if(path==Path::Front)p={.06f,-.32f+.32f*a,-.23f+.18f*a};
                    if(path==Path::Pass)p={.16f,-.32f+.62f*std::min(1.f,ms/650.f),-.02f};
                    if(path==Path::HeadOnly)return Vector{.33f,0,-.02f};
                    if(path==Path::Jump)return Vector{a>.8f?.16f:.35f,0,-.02f};
                }
                if(!isRight)p.x=-p.x;
                const auto v=CameraMath::Rotate(t.head.orientation,p);
                return Vector{v.x+t.head.position.x,v.y+t.head.position.y,v.z+t.head.position.z};
            };
            t.rightGrip.pose.position=hand(true);t.leftGrip.pose.position=hand(false);
            const bool atHead=f>.95f;
            if(path==Path::Manual&&atHead)t.controllerButtons=2;
            if(path==Path::Invalid&&atHead)t.head.position.z=NAN;
            if(path==Path::Gap&&ms>=450&&ms<550)continue;
            if(path==Path::Reset&&ms>=500)t.displayTime-=450000000;
            const bool tracked=path!=Path::Loss||!atHead;
            for(int duplicate=0;duplicate<2;++duplicate)
                tap=recognizer.update(t,flags,path!=Path::Focus||!atHead,tracked,tracked);
            if(tap.finished)Check(ms>=250.f+duration,"no command on approach");
        }
        const WORD value=delivery.poll(tap,1000+uint64_t(now*1000),flags,true);
        if(value&&!held)++events;
        if(value)Check(value==(right?XINPUT_GAMEPAD_DPAD_DOWN:XINPUT_GAMEPAD_DPAD_UP),"physical temple matches aug");
        held=value;
    }
    Check(!held,"gesture releases on its own");
    return events;
}
inline void RunAll(){
    unsigned cases=0;
    for(bool right:{false,true})for(int xr:{72,90,120})for(int poll:{15,30,60,90,144,240})
        for(int phase=0;phase<12;++phase)for(float ms:{120.f,240.f}){
            Check(Run(Path::Tap,xr,poll,phase,right,ms)==1,"one tap across independent XR and game clocks");
            ++cases;
        }
    std::printf("PASS Aug gestures: %u synthetic quick and standard taps while walking, turning and tilting, 15-240 polls/s\n",cases);
    for(bool right:{false,true}){
        Check(Run(Path::Side,90,30,0,right,240)==1,"side approach up to 21 cm");
        Check(!Run(Path::Tap,90,30,0,right,240,bit(right?AugLeft:AugRight)),"other temple only");
        Check(!Run(Path::Tap,90,30,0,right,240,0),"disabled");
        Check(!Run(Path::TwoHands,90,30,0,right,240,bit(right?AugRight:AugLeft)),"disabled side still protects headset adjustment");
        for(auto path:{Path::Hold,Path::TwoHands,Path::Front,Path::Pass,Path::Loss,Path::Gap,
                       Path::Focus,Path::Manual,Path::Reset,Path::Invalid})
            Check(!Run(path,90,30,0,right,240),"reject non-taps, interruption or lost tracking");
    }
    Check(!Run(Path::Jump,30,30,0,true,240)&&!Run(Path::HeadOnly,90,30,0,true,240),"isolated jump or head motion");
    AugGestures::Delivery gate;
    Transport::AugTap tap{1040,1100,AugLeft,temples};
    gate.poll({},1000,temples,true);gate.poll({},1050,temples,true);
    Check(gate.poll(tap,1100,temples,true)==XINPUT_GAMEPAD_DPAD_UP,"press begins");
    Check(gate.poll(tap,1160,temples,true)&&gate.poll(tap,1199,temples,true)&&
          !gate.poll(tap,1200,temples,true),"pulse lasts 100 ms regardless of repeated polls");
    gate.poll({},1250,temples,false);
    Check(!gate.poll({1230,1260,AugLeft,temples},1260,temples,true),"blocked approach cannot finish on resume");
    Check(!gate.poll({1300,1370,AugLeft,temples},1370,temples,true),"no replay across a polling gap");
    std::printf("PASS Aug gestures: withdrawal, isolation, interruptions, inferred positions, two-hand adjustment and expiry\n");
}

// Exercise the actual XInput hook with its private mailbox and fake physical pad.
inline void Bridge(){
    using namespace GamepadBridge;
    const auto now=GetTickCount64();
    tracking={};tracking.tick=now;tracking.valid=tracking.gamepad.valid=1;
    tracking.gamepad.leftX=10300;tracking.gamepad.leftY=16000;
    physicalPad={};physicalPad.sThumbRX=19000;physicalPad.bRightTrigger=55;
    physicalPad.wButtons=XINPUT_GAMEPAD_A;
    playerPages={temples,30,42};
    auto offer=[&](unsigned option){
        augDelivery.since=now-500;augDelivery.lastPoll=now;
        Transport::WriteTracking(&transport,tracking,{now-160,now,option,playerPages.flags&gestures});
    };
    offer(AugRight);
    const auto pressed=Poll();const auto serial=packet;
    Check(pressed.wButtons==(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_DPAD_DOWN)&&pressed.sThumbLX==10300&&
          pressed.sThumbLY==16000&&pressed.sThumbRX==19000&&pressed.bRightTrigger==55,"merge preserves movement, buttons and triggers");
    Check(Poll().wButtons==pressed.wButtons&&packet==serial,"same packet for repeated polls");
    physicalPad.wButtons=XINPUT_GAMEPAD_DPAD_LEFT;
    Check(Poll().wButtons==XINPUT_GAMEPAD_DPAD_LEFT&&packet!=serial,"real D-pad wins immediately");
    physicalPad.wButtons=0;Check(!Poll().wButtons,"no delayed tap on manual release");
    offer(AugLeft);Check(Poll().wButtons==XINPUT_GAMEPAD_DPAD_UP,"left temple requests Cloak");
    foreground=false;Check(!Poll().wButtons,"focus loss cancels pulse");
    foreground=true;Check(!Poll().wButtons,"no replay on focus return");
    for(auto reasons:{1u,2u,8u,16u,32u,64u,128u}){
        offer(AugRight);MenuTick(reasons);Check(!Poll().wButtons,"screen transition cancels pending gesture");
    }
    MenuTick(0);
    offer(AugRight);calibrationBusy=true;Check(!Poll().wButtons,"calibration veto");calibrationBusy=false;
    offer(AugRight);EngineCamera::augGameplay=false;Check(!Poll().wButtons,"inactive view veto");EngineCamera::augGameplay=true;
    offer(AugRight);NoteDialogue(true);Check(!Poll().wButtons,"dialogue veto");NoteDialogue(false);
    offer(AugRight);menuGate.physicalRelease=true;Check(Neutral(Poll()),"menu release gate wins");
    physicalPad={};Check(!Poll().wButtons,"release gate drops event");
    playerPages.flags=gestures;offer(AugRight);
    Check(!Poll().wButtons&&!Poll().wButtons&&augDelivery.practiceRight==1&&!augDelivery.practiceLeft,
          "practice counts once and sends no game button");
    MenuTick(0);Check(transport.menu.practiceRight==1,"practice count acknowledged to companion");
    playerPages.flags=temples;Check(!Poll().wButtons,"practice event cannot become live");
    offer(AugRight);const auto token=RequestIndependentPageInput();
    Check(token&&Neutral(Poll())&&ReleaseIndependentPageInput(token),"independent page veto");
    Check(!Poll().wButtons,"no queued gesture after page close");
    std::printf("PASS Aug gestures: real input merge, screen and focus vetoes, practice and independent page\n");
}
}
