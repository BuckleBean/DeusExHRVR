#pragma once
#include "TerminalKeyboardPolicy.h"
#include "TerminalKeyboardPointerState.h"
#include <string>
inline void CheckTerminalKeyboard(){
    using namespace TerminalKeyboard;
    Check(Preserve(true,true,0)&&!Preserve(true,true,1)&&!Preserve(false,true,0)&&!Preserve(true,false,0),"keyboard mode only for identified active login, including opening tween");
    Check(LoginFieldFace(0,37)&&LoginFieldFace(-181.15,8.5)&&LoginFieldFace(93.95,65.55),"entry strip includes padding inside the box");
    Check(!LoginFieldFace(94,37)&&!LoginFieldFace(94.65,37)&&!LoginFieldFace(95.2,37)&&!LoginFieldFace(144,37),"the field never borrows the Enter button");
    Check(!LoginFieldFace(-181.2,37)&&!LoginFieldFace(0,8.45)&&!LoginFieldFace(0,65.6)&&
        !LoginFieldFace(0,-30)&&!LoginFieldFace(NAN,37)&&!LoginFieldFace(0,INFINITY),"outside, username and invalid hits refused");
    puts("PASS login field boundaries, submit exclusion and invalid coordinates");
    CursorLease lease;lease.keyboard=100;lease.ray=100;
    Check(!lease.visible(100),"disabled keyboard cannot acquire cursor");lease.enabled=true;
    Check(lease.visible(100)&&lease.visible(350)&&!lease.visible(351)&&!lease.visible(99),"cursor lease expires and rejects backwards time");
    lease.ray=0;Check(!lease.visible(100),"ray loss restores native visibility");lease.ray=100;lease.keyboard=0;
    Check(!lease.visible(100),"keyboard close restores native visibility");
    lease.keypad=100;Check(lease.visible(100),"keypad alone keeps cursor visible");
    lease.keyboard=0;Check(lease.visible(100),"closing keyboard cannot clear keypad visibility");
    lease.keypad=0;lease.keyboard=100;Check(lease.visible(100),"closing keypad cannot clear keyboard visibility");
    lease.keyboard=0;lease.keypad=100;Check(!lease.visible(351),"hidden/destroyed keypad with no updates expires");
    lease.enabled=false;Check(!lease.visible(100),"failed hook installation disables both leases");
    ClickQueue q;q.press(11,100);
    Check(!q.take(12,101)&&q.take(11,101)&&!q.take(11,101),"click belongs to one movie and is consumed once");
    q.press(11,100);q.move();Check(!q.take(11,101),"next movie movement cancels abandoned click");
    q.press(11,100);Check(!q.take(11,351),"stalled click expires");
    q.press(11,100);Check(!q.take(11,99),"backwards time rejects click");
    struct Fake {
        bool enabled=true,coords=true;int row=-1,col=-1;std::string target,action;unsigned actions{};
        bool ready(){return enabled;}bool mouse(double& x,double& y){x=500;y=300;return coords;}
        bool hit(const char* p,double,double){return target==p;}
        bool enterHit(){return target=="m_keyboard_mc.keyValidate_mc";}
        bool keyHit(unsigned r,unsigned c,double,double){return int(r)==row&&int(c)==col;}
        bool keyCharacter(unsigned r,unsigned c){++actions;action=std::to_string(r)+":"+std::to_string(c);return true;}
        bool character(const char* s){++actions;action=s;return true;}
        bool button(unsigned n){++actions;action=std::to_string(n);return true;}
    } f;
    Check(!Click(f)&&!f.actions,"background click does not type or close keyboard");
    for(int r=0;r<4;++r)for(int c=0;c<10;++c){f.row=r;f.col=c;f.actions=0;
        Check(Click(f)&&f.actions==1&&f.action==std::to_string(r)+":"+std::to_string(c),"live key hit dispatches one existing character action");}
    f.target="m_keyboard_mc.keyValidate_mc";f.row=2;f.col=7;
    Check(Click(f)&&f.action=="2:7","K takes priority even when Enter bounds overlap");
    f.col=8;Check(Click(f)&&f.action=="2:8","L takes priority over Enter");
    Check(!EnterFace(32,32)&&!EnterFace(96,32)&&!EnterFace(-1,80),"Enter transparent K/L/margin areas excluded");
    Check(EnterFace(160,32)&&EnterFace(32,96)&&EnterFace(160,96),"Enter vertical and horizontal faces clickable");
    Check(!EnterFace(188,96)&&!EnterFace(160,124)&&!EnterFace(NAN,80),"Enter outside and invalid coordinates rejected");
    f.row=f.col=-1;
    f.target="m_keyboard_mc.keyValidate_mc";Check(Click(f)&&f.action=="\n","Enter uses keyboard validation action");
    f.target="buttonLT";Check(Click(f)&&f.action=="\b","delete uses existing backspace action");
    f.target="buttonB";Check(Click(f)&&f.action=="66","cancel uses Xbox cancel action");
    f.target="buttonA";Check(Click(f)&&f.action=="65","footer select retains Xbox action");
    f.actions=0;f.enabled=false;Check(!Click(f)&&!f.actions,"opening, closing and inactive keyboard reject click");
    f.enabled=true;f.coords=false;Check(!Click(f)&&!f.actions,"unavailable cursor fails closed");
    puts("PASS terminal keyboard scope, click lifetime, all key positions, Enter/delete/cancel and failed-query safety");
}
