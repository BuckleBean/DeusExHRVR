#pragma once
#include "PhysicalFollow.h"
#include "DialogueCamera.h"
#include <vector>

namespace RoomOrientation {
// A genuine ladder camera or a native third-person animation gets its own
// horizontal origin once, retaining calibrated height and subsequent free look.
struct Entry {
    uintptr_t actor{};
    int kind{};
    uint64_t sequenceUntil{};
    void sequence(bool start,bool end,uint64_t now){
        if(start)sequenceUntil=now+15000;
        if(end||now>=sequenceUntil)sequenceUntil=0;
    }
    bool update(int next,uintptr_t player,const Transport::Pose& levelHead,Transport::Pose& ref,
                HeadCenteredTurning::Pivot& pivot){
        bool enter=next&&player&&(next!=kind||actor!=player);
        kind=next;actor=player;
        if(enter){
            ref.orientation=levelHead.orientation;
            ref.position.x=levelHead.position.x;ref.position.z=levelHead.position.z;
            pivot.reset(ref);
        }
        return enter;
    }
};

// Only a held conversation may bridge an interaction screen. Never use its
// old time stamp to authorize a new dialogue or a different player.
struct Conversation {
    uintptr_t token{},owner{},manager{};
    float scale{};
    Transport::Vector body{};
    CameraMath::Matrix held{};
    bool interrupted{};
    void screen(unsigned reasons,uintptr_t conversation){
        if(!token)return;
        if(token!=conversation||(reasons&~1u)){*this={};return;}
        if(reasons==1)interrupted=true;
    }
    bool resume(DialogueCamera::State& state,uintptr_t conversation,uintptr_t player,uintptr_t mgr,
                float units,Transport::Vector at,uint64_t now){
        if(!token)return false;
        if(token!=conversation||owner!=player||manager!=mgr||scale!=units||
           !(std::hypot(at.x-body.x,at.y-body.y,at.z-body.z)<.25f*units)){
            *this={};return false;
        }
        if(!interrupted)return false;
        interrupted=false;
        state.cached=held;state.owner=player;state.holding=state.wasDialogue=state.valid=true;
        state.lastUpdate=now;
        return true;
    }
    void remember(uintptr_t conversation,uintptr_t player,uintptr_t mgr,float units,
                  Transport::Vector at,const CameraMath::Matrix& view){
        *this={conversation,player,mgr,units,at,view,false};
    }
};

// RenderInfo.handPointerState bits 0-1 retain their existing meanings.
// Bits 8-23 are signed body-minus-view yaw in centidegrees, bit 24 is valid.
constexpr uint32_t Visible=1u<<24,Size=128;
inline uint32_t arrow(float actorYaw,const CameraMath::Matrix& view){
    const float x=view.m[8],y=view.m[9];
    if(!std::isfinite(actorYaw)||!(std::hypot(x,y)>.25f))return 0;
    const float a=std::remainder(actorYaw+PhysicalFollow::Tau*.5f-std::atan2(-x,y),PhysicalFollow::Tau);
    if(!std::isfinite(a))return 0;
    return Visible|((uint32_t(std::lround(a*100/PhysicalFollow::Deg))&0xffffu)<<8);
}
inline float angle(uint32_t bits){
    return float(int((bits>>8)&65535u)^32768)-32768.f;
}
inline Transport::Pose panel(Transport::Pose head,uint32_t bits){
    const auto d=CameraMath::Rotate(head.orientation,{0,-.39f,-1.2f});
    head.position.x+=d.x;head.position.y+=d.y;head.position.z+=d.z;
    const float half=angle(bits)*PhysicalFollow::Deg/200;
    head.orientation=CameraMath::Multiply(head.orientation,{0,0,std::sin(half),std::cos(half)});
    return head;
}
inline std::vector<uint32_t> pixels(){
    std::vector<uint32_t> out(Size*Size);
    for(unsigned y=0;y<Size;++y)for(unsigned x=0;x<Size;++x){
        const float u=std::abs(float(x)-63.5f),v=float(y)-63.5f;
        const float r=std::hypot(u,v);
        // Premultiplied RGBA, north at the tip.
        if(r<60)out[y*Size+x]=r>57?0xff607488u:0xb0100c09u;
        if(v>2*u-45&&v<.55f*u+19)out[y*Size+x]=0xff47c3ffu;
    }
    return out;
}
}
