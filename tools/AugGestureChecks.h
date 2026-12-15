#pragma once
#include "../src/GamepadMapping.h"
namespace AugGestureChecks {
using namespace PlayerPages;
using AugGestures::Right;
using AugGestures::Left;
using AugGestures::Both;
constexpr WORD Vision=XINPUT_GAMEPAD_DPAD_DOWN,Cloak=XINPUT_GAMEPAD_DPAD_UP;
inline Transport::Tracking Pose(float x=.17f,float y=-.06f,float z=-.02f,
                                Transport::Quaternion q={0,0,0,1}){
    Transport::Tracking t{};
    t.valid=t.gamepad.valid=t.rightGrip.valid=t.leftGrip.valid=1;
    t.head.orientation=q;
    t.head.position={-2.7f,1.65f,4.1f};
    auto place=[&](float side){
        const auto v=CameraMath::Rotate(q,{side,y,z});
        return Transport::Vector{v.x+t.head.position.x,v.y+t.head.position.y,v.z+t.head.position.z};
    };
    t.rightGrip.pose.position=place(x);t.leftGrip.pose.position=place(-x);
    return t;
}
struct Trial {
    AugGestures::Router router;
    GamepadMapping::Mapper mapper;
    Transport::Tracking t=Pose();
    unsigned tracked=Transport::RightTracked|Transport::LeftTracked|Transport::HeadTracked;
    WORD step(uint64_t ms,WORD side=0,unsigned options=temples,const char* blocked=nullptr,float squeeze=1){
        GamepadMapping::Input input{};
        input.active=true;input.leftGrip=(side&Left)?squeeze:0;input.rightGrip=(side&Right)?squeeze:0;
        t.gamepad=mapper.Update(input,ms);
        t.tick=ms;t.reserved=tracked|Transport::PackGrips(input.leftGrip,input.rightGrip);
        XINPUT_GAMEPAD pad{};pad.wButtons=t.gamepad.buttons;
        router.filter(pad,t,options,ms,true,blocked);
        router.finish(pad,ms,options,false);
        return pad.wButtons;
    }
};
inline void Shoulders(){
    using AugGestures::Silent;using AugGestures::Typhoon;
    const auto shoulder=Pose(-.19f,-.21f,-.03f);
    for(auto hz:{15,30,60,72,90,120,144,240}){
        for(const auto yaw:{Transport::Quaternion{0,0,0,1},Transport::Quaternion{0,.70710678f,0,.70710678f},
                            Transport::Quaternion{0,-1,0,0}}){
            Trial sim;sim.t=Pose(-.19f,-.21f,-.03f,yaw);
            sim.t.head.orientation=CameraMath::Multiply(yaw,{.38268343f,0,0,.92387953f});
            sim.step(100,0,augs);
            Check(sim.step(200,Left,augs)==Silent,"crossed left squeeze immediately sends Move Silently");
            Check(!sim.step(350,Left,augs)&&!sim.step(400,0,augs),"no repeat or release leak");
            unsigned first{};
            for(unsigned i=0;i<=unsigned(hz);++i){
                const auto ms=1000*i/hz;
                if(!first&&ms>=400)first=ms;
                const auto expected=first&&ms<first+120?Typhoon:0;
                Check(sim.step(500+ms,Right,augs)==expected,"one Typhoon after 400 ms while facing different headings");
            }
            sim.step(1550,0,augs);
            Check(!sim.step(1600,Both,augs)&&!sim.step(1800,Right,augs)&&!sim.router.holdStart,
                  "simultaneous shoulder grips choose neither action");
        }
    }
    for(auto off:{Pose(.20f,-.25f),Pose(-.04f,-.25f),Pose(-.37f,-.20f),Pose(-.22f,-.42f),
                  Pose(-.19f,-.05f),Pose(-.17f,-.22f,-.27f),Pose(-.17f,-.18f,.19f)}){
        Trial sim;sim.t=off;sim.step(100,0,shoulders);
        Check(sim.step(150,Both,shoulders)==Both,"same side, center, too high, low, far or forward keep normal controls");
        sim.t=shoulder;
        Check(sim.step(200,Both,shoulders)==Both,"crossing after squeeze cannot steal grip");
    }
    for(int cancel=0;cancel<10;++cancel){
        Trial sim;sim.t=shoulder;sim.step(100,0,augs);
        for(uint64_t ms=200;ms<=500;ms+=100)Check(!sim.step(ms,Right,augs),"no early Typhoon");
        Check(sim.router.holdStart==200,"shoulder hold armed");
        switch(cancel){
        case 0: sim.step(599,0,augs);break;
        case 1: sim.t=Pose();sim.step(580,Right,augs);break;
        case 2: sim.t.rightGrip.valid=0;sim.step(580,Right,augs);break;
        case 3: sim.step(580,Right,augs,"menu");break;
        case 4: sim.step(580,Right,temples);break;
        case 5: sim.router.interrupt();break;
        case 6: sim.step(580,Both,augs);break;
        case 7: sim.step(650,Right,augs);break;
        case 8: sim.tracked=0;sim.step(600,Right,augs);break;
        case 9: {XINPUT_GAMEPAD manual{};manual.wButtons=Vision;sim.router.finish(manual,580,augs,false);break;}
        }
        Check(!sim.router.holdStart&&!sim.router.direction,"release, movement, invalid data, competing input and interruption cancel hold");
        if(cancel!=0){
            sim.t=shoulder;
            Check(!sim.step(710,Right,augs)&&!sim.step(1100,Right,augs),"cancelled squeeze stays swallowed with no late command");
        }
    }
    Trial sim;sim.t=shoulder;sim.step(100);
    Check(sim.step(150,Both,temples)==Both,"temples alone preserve both shoulder bindings");
    sim.step(200);Check(sim.step(250,Both,bit(AugSilent))==(Silent|Right),"Move Silently enabled independently");
    sim.step(400);Check(sim.step(450,Both,bit(AugTyphoon))==Left,"Typhoon enabled independently");
    std::printf("PASS Cross-body grips: directions, timing, cancellations, original bindings and independent switches\n");
}
inline void Feedback(){
    constexpr unsigned live=augs|bit(AugVibration);
    for(auto hand:{Right,Left})for(bool across:{false,true}){
        const bool right=hand==Right;
        const bool hold=right&&across;
        const WORD action=right?(across?AugGestures::Typhoon:Vision):(across?AugGestures::Silent:Cloak);
        for(unsigned options:{augs,live}){
            Trial sim;
            if(across)sim.t=Pose(-.19f,-.22f);
            sim.step(100,0,options);
            auto& f=sim.router.feedback;
            const bool buzz=(options&bit(AugVibration))!=0;
            if(hold)for(unsigned ms=200;ms<600;ms+=100){
                Check(!sim.step(ms,hand,options)&&!f.right&&!f.left,"holding before Typhoon stays silent");
            }
            Check(sim.step(600,hand,options)==action,"live feedback independent of game command");
            Check((right?f.right:f.left)==(buzz?600u:0u)&&!(right?f.left:f.right),"only accepted hand gets feedback");
            sim.step(620,hand,options);sim.step(800,hand,options);
            Check((right?f.right:f.left)==(buzz?600u:0u),"held grip cannot repeat feedback");
        }
    }
    Trial sim;sim.step(100,0,live);sim.t=Pose(-.19f,-.22f);
    sim.step(200,Right,live);sim.step(250,0,live);
    Check(!sim.router.feedback.right,"no feedback after early release");
    sim.step(300,Left,live,"manual");
    Check(!sim.router.feedback.left,"no feedback after manual veto");
    sim.step(400,0,live);sim.step(500,Both,live);
    Check(!sim.router.feedback.left&&!sim.router.feedback.right,"no feedback on conflicting gestures");
    std::printf("PASS Aug vibration: four mappings, disabled, hold, cancellation and no repeat\n");
}
inline void RunAll(){
    for(unsigned n=0;n<625;++n){
        Values v{reading|room|gestures,30,42};
        unsigned digits=n;
        for(unsigned i=AugRight;i<AugVibration;++i,digits/=5)v.assign(i,PlayerPages::Action(digits%5));
        Check(v.valid()&&(v.flags&~gestureMask)==(reading|room)&&v.on(AugVibration),"independent assignment fields");
        digits=n;
        for(unsigned i=AugRight;i<AugVibration;++i,digits/=5){
            const unsigned a=digits%5;
            Check(unsigned(assigned(v.flags,i))==a&&v.value(i)==(!a?0:a==1+i-AugRight?1:a+1),"all 625 layouts");
        }
    }
    constexpr WORD actions[]={0,Vision,Cloak,AugGestures::Silent,AugGestures::Typhoon};
    for(unsigned i=AugRight;i<AugVibration;++i){
        const bool right=i==AugRight||i==AugTyphoon;
        const WORD hand=right?Right:Left;
        for(unsigned a=0;a<5;++a){
            Values v{gestures,30,42};v.assign(i,PlayerPages::Action(a));
            Check(v.valid()&&unsigned(assigned(v.flags,i))==a,"gesture assignment");
            Trial sim;if(i>=AugSilent)sim.t=Pose(-.19f,-.21f,-.03f);
            sim.step(100,0,v.flags);
            sim.tracked=Transport::HeadTracked|(right?Transport::RightTracked:Transport::LeftTracked);
            Check(sim.step(200,hand,v.flags)==(!a?hand:a==4?0:actions[a]),"remapped squeeze or ordinary grip");
            if(a==4){
                for(unsigned t:{300,400,500,599})Check(!sim.step(t,hand,v.flags),"no early Typhoon");
                Check(sim.step(600,hand,v.flags)==actions[a],"400 ms in any location");
            }
            const auto buzz=sim.router.feedback;
            Check((right?buzz.right:buzz.left)==(!a?0:a==4?600:200)&&!(right?buzz.left:buzz.right),"feedback follows hand");
        }
        Trial moved;Values both{augs,30,42};
        both.assign(right?AugRight:AugLeft,PlayerPages::Action::Typhoon);
        both.assign(right?AugTyphoon:AugSilent,PlayerPages::Action::Typhoon);
        moved.step(100,0,both.flags);moved.step(200,hand,both.flags);
        moved.t=Pose(-.19f,-.21f,-.03f);
        for(unsigned t:{300,400,500,600})Check(!moved.step(t,hand,both.flags),"no hold transfer");
    }
    std::printf("PASS 4 gesture positions x 5 choices, hand-specific haptics, tracking and Typhoon timing\n");
    Feedback();
    Shoulders();
    for(auto hand:{Right,Left}){
        const WORD aug=hand==Right?Vision:Cloak;
        for(auto hz:{15,30,60,72,90,120,144,240}){
            for(const auto q:{Transport::Quaternion{0,0,0,1},Transport::Quaternion{0,.70710678f,0,.70710678f},
                              Transport::Quaternion{.5f,-.5f,.5f,.5f}}){
                Trial sim;
                sim.t=Pose(.25f,-.4f,-.3f,q);sim.step(100);
                sim.t=Pose(.21f,-.12f,.05f,q);
                Check(!sim.step(300)&&!sim.step(700),"motion alone is inert");
                Check(sim.step(800,hand)==aug,"stationary grip works with rotated, translated and tilted head");
                sim.t=Pose(.25f,-.4f,-.3f,q);
                for(unsigned i=0;i<=unsigned(hz);++i){
                    const auto elapsed=1000*i/hz;
                    const WORD expected=elapsed<AugGestures::PulseMs?aug:0;
                    Check(sim.step(800+elapsed,hand)==expected,"one pulse without grip leakage on withdrawal");
                }
                sim.t=Pose(.16f,.03f,-.12f,q);
                Check(!sim.step(1900,hand,temples,nullptr,.4f)&&!sim.step(2000,hand),"partial release cannot repeat");
                Check(!sim.step(2050,hand,temples,nullptr,.1f)&&sim.step(2100,hand)==aug,
                      "release and squeeze again in place");
                Check(sim.step(2110)==aug&&!sim.step(2220),"short squeeze produces a full 120 ms press");
            }
        }
        for(auto outside:{Pose(-.16f),Pose(.05f),Pose(.35f),Pose(.18f,-.22f),Pose(.17f,.24f),
                          Pose(.18f,0,-.24f),Pose(.18f,0,.24f),Pose(.18f,0,0,{})}){
            Trial sim;sim.t=outside;sim.step(100);
            Check(sim.step(150,hand)==hand,"outside or invalid pose preserves regular binding");
            sim.t=Pose();
            Check(sim.step(300,hand)==hand,"ordinary grip remains ordinary when brought to temple");
        }
        Trial sim;
        Check(sim.step(100,hand)==hand,"held at startup requires release");
        sim.step(120);sim.t.valid=0;
        Check(sim.step(150,hand)==hand,"invalid head cannot trigger");
        sim.step(200);sim.t=Pose();sim.t.rightGrip.valid=sim.t.leftGrip.valid=0;
        Check(sim.step(250,hand)==hand,"invalid grip cannot trigger");
        sim.t=Pose();sim.step(300);
        Check(sim.step(350,hand,bit(hand==Right?AugLeft:AugRight))==hand,"disabled grip remains ordinary");
        sim.step(400);sim.tracked=0;
        Check(sim.step(450,hand,temples,"blocked")==hand&&sim.step(500,hand)==hand,"no delayed action from blocked input");
        sim.step(550);
        Check(sim.step(600,hand)==aug,"valid estimated pose accepted without tracked bits");
        sim.router.interrupt();
        Check(!sim.step(630,hand,0)&&!sim.step(900,hand),"interrupted grip remains claimed until release");
        sim.step(920);
        Check(sim.step(1000,hand)==aug,"rearmed after interruption");
    }
    Trial sim;sim.step(100);
    Check(!sim.step(150,Both)&&!sim.step(500,Right),"simultaneous temple presses choose neither");
    sim.step(550);sim.t.leftGrip.pose.position.y=0;
    Check(sim.step(600,Both)==(Vision|Left),"other hand away from head stays available");
    std::printf("PASS Aug gestures: both grips, 15-240 Hz, rotated poses, movement, hold and release\n");
}

inline void Bridge(){
    using namespace GamepadBridge;
    playerPages={temples|bit(AugVibration),30,42};
    remapActive=true;
    buttonTarget[5]=XINPUT_GAMEPAD_X;buttonTarget[4]=XINPUT_GAMEPAD_Y;
    buttonHoldMs[5]=buttonHoldMs[4]=0;
    physicalPad={};
    developerConfigured|=DeveloperSettings::AugLogBit;
    auto squeeze=[&](WORD side=0,float x=.18f,unsigned clicks=0){
        tracking=Pose(x);
        tracking.reserved=Transport::PackGrips(float(!!(side&Left)),float(!!(side&Right)));
        XINPUT_GAMEPAD vr{};vr.wButtons=side;vr.sThumbLX=10300;vr.sThumbLY=16000;
        Feed(vr,clicks);return Poll();
    };
    squeeze();
    physicalPad.sThumbRX=19000;physicalPad.bRightTrigger=55;physicalPad.wButtons=XINPUT_GAMEPAD_A;
    const auto pressed=squeeze(Right);const auto serial=packet;
    Check(pressed.wButtons==(XINPUT_GAMEPAD_A|Vision)&&pressed.sThumbLX==10300&&
          pressed.sThumbLY==16000&&pressed.sThumbRX==19000&&pressed.bRightTrigger==55,"merge preserves movement, buttons and triggers");
    Check(Poll().wButtons==pressed.wButtons&&packet==serial,"same packet for repeated polls");
    MenuTick(0);Check(transport.menu.augFeedback.right&&!transport.menu.augFeedback.left,"live feedback published to companion");
    physicalPad.wButtons=XINPUT_GAMEPAD_DPAD_LEFT;
    Check(Poll().wButtons==XINPUT_GAMEPAD_DPAD_LEFT&&packet!=serial,"real D-pad wins immediately");
    physicalPad={};Check(!Poll().wButtons,"no delayed aug or ordinary binding on manual release");
    squeeze();Check(squeeze(Left).wButtons==Cloak,"left grip by left temple requests Cloak");
    foreground=false;Check(!Poll().wButtons,"focus loss cancels pulse");
    foreground=true;Check(!Poll().wButtons,"no replay on focus return");
    squeeze();Check(squeeze(Right,.4f).wButtons==XINPUT_GAMEPAD_X&&squeeze(Right).wButtons==XINPUT_GAMEPAD_X,
                    "regular right grip keeps mapped action while moving to temple");
    squeeze();Check(squeeze(Left,.4f).wButtons==XINPUT_GAMEPAD_Y,"regular left grip keeps mapped action");
    for(auto reasons:{1u,2u,8u,16u,32u,64u,128u}){
        squeeze();Check(squeeze(Right).wButtons==Vision,"press before screen change");
        MenuTick(reasons);Check(!Poll().wButtons,"screen transition cancels pending gesture");
        MenuTick(0);
    }
    squeeze();calibrationBusy=true;Check(!(squeeze(Right).wButtons&Vision),"calibration veto");calibrationBusy=false;
    squeeze();EngineCamera::augGameplay=false;Check(!(squeeze(Right).wButtons&Vision),"inactive view veto");EngineCamera::augGameplay=true;
    squeeze();NoteDialogue(true);Check(!(squeeze(Right).wButtons&Vision),"dialogue veto");NoteDialogue(false);
    squeeze();Check(!(squeeze(Right,.18f,2).wButtons&Vision),"manual stick modifier veto");
    squeeze();squeeze(Right);menuGate.physicalRelease=true;physicalPad.wButtons=XINPUT_GAMEPAD_A;
    Check(Neutral(Poll()),"menu release gate wins");physicalPad={};
    Check(!Poll().wButtons,"release gate drops gesture");
    playerPages.flags=gestures;squeeze();
    Check(squeeze(Right).wButtons&Vision,"all gesture options enabled still send commands");
    Check(LogState::recorded.load()&DeveloperSettings::AugLogBit,"temporary log records grip decisions");
    developerConfigured&=~DeveloperSettings::AugLogBit;
    augDelivery.interrupt();squeeze();squeeze(Right);const auto token=RequestIndependentPageInput();
    Check(token&&Neutral(Poll())&&ReleaseIndependentPageInput(token),"independent page veto");
    Check(!Poll().wButtons,"no queued gesture after page close");
    std::printf("PASS Aug gestures: real input merge, grip mappings, screen and focus vetoes, logging and independent page\n");
}
}
