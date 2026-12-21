#pragma once
#include "HandKnockdown.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// Hands and weapons touching people ([VR] HandPunch, WeaponHit). Pure math
// and the executable signatures; the native calls are in HandPunchRuntime.inl. A person is
// an upright cylinder at the character's own position, and also the bones of their body,
// which follow them when they sit, lean or crouch away from that position.
namespace HandPunch {
constexpr float DefaultSpeedMetres=4.f,DefaultReachMetres=.35f;
constexpr float MinSpeedMetres=1.f,MaxSpeedMetres=14.f;
// Speed as the menu sends it: tenths of a metre per second.
inline constexpr bool ValidTenths(unsigned v){return v>=10&&v<=140;}
inline unsigned SpeedTenths(float metres){return unsigned(std::lround(std::clamp(metres,MinSpeedMetres,MaxSpeedMetres)*10.f));}
// Where on the body a hand can land, above the character's position.
constexpr float LowMetres=.2f,HighMetres=2.05f;
constexpr float MinInward=.3f;         // share of the hand's speed aimed at the body
constexpr float NearMetres=1.f;        // a fast hand this close is logged as a near miss
constexpr uint64_t SampleAgeMs=60,AgainMs=1000,HandAgainMs=400;
constexpr float BoneReachMetres=.22f;  // hand to a bone: a fist plus flesh around the bone
constexpr float BodyMetres=1.6f;       // bones farther than this from the character are ignored
constexpr int MaxBones=320;
inline bool Finite(const float* p){return std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]);}
// Hand speed in metres per second over the last few tracking samples, in tracking space,
// so walking, sprinting and turning do not count. Times are in microseconds: the headset's
// own time for each position, so neither the frame rate nor changes in it matter. It needs
// at least MinSpan of history; Size holds that at any frame rate up to 500.
struct Speed {
    static constexpr int Size=16;
    static constexpr uint64_t MinSpan=28000,MaxGap=80000;
    float p[Size][3]{};uint64_t t[Size]{};int count{};
    void Reset(){count=0;}
    float Step(const float* point,uint64_t time) {
        if(!Finite(point)){Reset();return 0;}
        if(count&&time==t[count-1])return Now();
        if(count&&(time<t[count-1]||time-t[count-1]>MaxGap))Reset();
        if(count) {
            float d=0;for(int i=0;i<3;i++){const float e=point[i]-p[count-1][i];d+=e*e;}
            if(d>.6f*.6f)Reset(); // tracking jump
        }
        if(count==Size){for(int i=1;i<Size;i++){memcpy(p[i-1],p[i],sizeof(p[0]));t[i-1]=t[i];}--count;}
        memcpy(p[count],point,sizeof(p[0]));t[count]=time;++count;
        return Now();
    }
    float Now() const {
        // Shortest stretch long enough to trust, so a fast short jab is not averaged away.
        for(int i=count-2;i>=0;i--) {
            const uint64_t span=t[count-1]-t[i];
            if(span<MinSpan)continue;
            float d=0;for(int j=0;j<3;j++){const float e=p[count-1][j]-p[i][j];d+=e*e;}
            return std::sqrt(d)*1000000.f/float(span);
        }
        return 0;
    }
};
// Where a point went since the last sample, for what it touched on the way. The end of a
// swung weapon really does move at tens of metres per second, so its speed is not limited
// the way a pushing hand's is (HandPush::Motion). World units; microseconds.
struct Path {
    static constexpr uint64_t MaxGap=80000;
    static constexpr float JumpMetres=1.5f;
    float last[3]{},from[3]{};uint64_t time{};
    void Reset(){time=0;}
    bool Step(const float* point,float scale,uint64_t now) {
        if(!Finite(point)||!std::isfinite(scale)||scale<=0){Reset();return false;}
        if(now==time)return false;
        const bool previous=time&&now>time&&now-time<=MaxGap;
        float d=0;
        for(int i=0;i<3;i++){from[i]=last[i];const float e=point[i]-last[i];d+=e*e;last[i]=point[i];}
        time=now;
        return previous&&d<=JumpMetres*JumpMetres*scale*scale;
    }
};
// After a hit, that hand (or the whole weapon) waits HandAgainMs. A touch the game would not
// count (someone already down, protected, behind a wall) starts no wait.
struct Wait {
    static constexpr int Hands=2,Strikers=6; // right, left, then points of the weapon
    uint64_t last[Strikers]{};
    bool Ready(int i,uint64_t now) const {return now>=last[i]+HandAgainMs;}
    void Tried(int i,bool weapon,bool landed,uint64_t now) {
        if(!landed)return;
        for(int k=weapon?Hands:i;k<(weapon?Strikers:i+1);k++)last[k]=now;
    }
};
// A native bump needs a new approach after contact has ended, and at least 1.5 s
// since the last notification. Each NPC has one latch shared by both hands.
struct BumpWait {
    uint64_t touch{},sent{};
    bool Touch(uint64_t now) {
        const bool newContact=!touch||(now>=touch&&now-touch>=200);
        const bool ready=newContact&&(!sent||(now>=sent&&now-sent>=1500));
        touch=now;
        if(ready)sent=now;
        return ready;
    }
};
enum HitWhy:int{Hit=0,BadInput,TooFar,TooLow,TooHigh,NotToward,HitWhyCount};
inline const char* HitName(int w){
    static const char* const n[]{"hit","badInput","tooFar","tooLow","tooHigh","notToward"};
    return w>=0&&w<HitWhyCount?n[w]:"?";
}
// Did the hand's path from a to b reach the person standing at foot? World units; scale is
// units per metre. contact: where the path came nearest. distance and height in metres.
inline int Reaches(const float* a,const float* b,const float* foot,float scale,float reachMetres,
                   float* contact,float* distance,float* height) {
    if(!Finite(a)||!Finite(b)||!Finite(foot)||!std::isfinite(scale)||scale<=0||!std::isfinite(reachMetres))return BadInput;
    const float d[2]{b[0]-a[0],b[1]-a[1]},f[2]{foot[0]-a[0],foot[1]-a[1]};
    const float flat=d[0]*d[0]+d[1]*d[1];
    float t=flat>0?(f[0]*d[0]+f[1]*d[1])/flat:1.f;
    t=std::clamp(t,0.f,1.f);
    for(int i=0;i<3;i++)contact[i]=a[i]+(b[i]-a[i])*t;
    const float x=contact[0]-foot[0],y=contact[1]-foot[1];
    *distance=std::sqrt(x*x+y*y)/scale;*height=(contact[2]-foot[2])/scale;
    if(*distance>reachMetres)return TooFar;
    if(*height<LowMetres)return TooLow;
    if(*height>HighMetres)return TooHigh;
    const float length=std::sqrt(flat+(b[2]-a[2])*(b[2]-a[2])),away=std::sqrt(f[0]*f[0]+f[1]*f[1]);
    if(length<=0||away<=0)return NotToward;
    return (d[0]*f[0]+d[1]*f[1])/(length*away)>=MinInward?Hit:NotToward;
}
// The same against the person's bones (world positions, three floats each).
inline int ReachesBones(const float* a,const float* b,const float* bones,int count,float scale,float reachMetres,
                        float* contact,float* distance) {
    if(!Finite(a)||!Finite(b)||!bones||count<=0||!std::isfinite(scale)||scale<=0)return BadInput;
    float d[3]{},best=-1;int at=-1;
    float length=0;for(int i=0;i<3;i++){d[i]=b[i]-a[i];length+=d[i]*d[i];}
    for(int k=0;k<count;k++) {
        const float* p=bones+3*k;
        if(!Finite(p))continue;
        float t=0;for(int i=0;i<3;i++)t+=(p[i]-a[i])*d[i];
        t=length>0?std::clamp(t/length,0.f,1.f):1.f;
        float q[3]{},e=0;for(int i=0;i<3;i++){q[i]=a[i]+d[i]*t;e+=(q[i]-p[i])*(q[i]-p[i]);}
        if(at<0||e<best){best=e;at=k;for(int i=0;i<3;i++)contact[i]=q[i];}
    }
    if(at<0)return BadInput;
    *distance=std::sqrt(best)/scale;
    if(*distance>reachMetres)return TooFar;
    float to=0,dot=0;for(int i=0;i<3;i++){const float f=bones[3*at+i]-a[i];to+=f*f;dot+=f*d[i];}
    if(length<=0||to<=0)return NotToward;
    return dot/std::sqrt(length*to)>=MinInward?Hit:NotToward;
}
// A point in the player's own frame, in metres, so the body's movement is taken out.
inline void Local(const float* world,const float* frame,float scale,float* out) {
    for(int r=0;r<3;r++) {
        float s=0;for(int i=0;i<3;i++)s+=(world[i]-frame[12+i])*frame[4*r+i];
        out[r]=s/scale;
    }
}
// The game's damage message (event 0x4C), as its own builder 0x62EC80 lays it out.
constexpr uint32_t EventDamage=0x4c,EventSize=0x70;
// Type 0x12 is one of the four the game treats as a knockout (0x665B00), and one its
// takedown uses. Cause 4 is what it records for a thrown object ("Physical").
// Type 0xC is what it uses for an object striking a person: ordinary damage, which kills.
constexpr int TypeKnockout=0x12,TypeLethal=0xc,CausePhysical=4,Severity=2;
constexpr float Amount=100000.f;       // empties any pool the game lets it reach
constexpr int TagCivilian=2,TagEnemy=3;
// Object definition IDs in pc-w/objectlist.txt. Never match the shared mesh,
// scene membership or a transient instance address. Both opening Megans use 938.
inline constexpr bool StoryProtected(unsigned objectId,bool enabled) {
    if(!enabled)return false;
    switch(objectId) {
    case 938: case 1006: case 2865: case 4050: // Megan Reed
    case 787: case 810: case 848: case 1412: case 2093: case 2600: // David Sarif
    case 946: case 2500: case 2541: case 2601: case 2612: // Frank Pritchard
    case 947: case 1001: case 2483: case 2542: case 2603: case 2665: // Athene Margoulis
    case 948: case 1005: // Lyle Rogers
        return true;
    default:return false;
    }
}
// Never punched: 4, 5 and 0xB are the game's own knockout exclusions; 0xD is grouped with
// them by its takedown check.
constexpr int ExcludedTags[]{4,5,0xb,0xd};
enum Kind:int{KindAllowed=0,KindExcluded,KindNotEnemy};
// bits: one bit per tag the character has. civilians ([VR] HandPunchCivilians=1) allows
// anyone not on the list above, enemy or not.
inline int KindOf(unsigned bits,bool civilians) {
    for(int t:ExcludedTags)if(bits&(1u<<t))return KindExcluded;
    if(civilians)return KindAllowed;
    if(bits&(1u<<TagCivilian))return KindExcluded;
    return bits&(1u<<TagEnemy)?KindAllowed:KindNotEnemy;
}
// A weapon kills an enemy and knocks out anyone else; a hand always knocks out.
inline int TypeFor(bool weapon,bool lethal,unsigned bits) {
    return weapon&&lethal&&(bits&(1u<<TagEnemy))&&!(bits&(1u<<TagCivilian))?TypeLethal:TypeKnockout;
}
#if defined(_M_IX86)
// Pinned to DXHRDC.exe SHA256 8266B6B4...BA510A1; read-only signature gate.
// None may cover an address the loader rewrites: the game does not always load at the same
// place. build-current/check-signatures.py checks that.
struct Signature {uintptr_t address;unsigned char bytes[13];};
// The first one that differs in the running game, or 0.
template<size_t N> uintptr_t Differs(const Signature (&list)[N],uintptr_t base) {
    for(const auto& s:list)if(std::memcmp(reinterpret_cast<const void*>(base+s.address-0x400000),s.bytes,sizeof(s.bytes)))return s.address;
    return 0;
}
// Hitting people.
inline uintptr_t Differs(uintptr_t base) {
    static constexpr Signature signatures[]{
        {0x6694e0,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0xc4,0x00,0x00,0x00,0x53}},
        {0x62ec80,{0x8b,0xc1,0xd9,0x44,0x24,0x10,0x8b,0x4c,0x24,0x14,0x33,0xd2,0xc7}},
        {0x786450,{0x56,0x8b,0x74,0x24,0x08,0x85,0xf6,0x74,0x36,0x83,0x7e,0x58,0x00}},
        {0x77ea20,{0x8b,0x49,0x64,0x85,0xc9,0x74,0x18,0xe8,0x54,0x72,0xee,0xff,0xd8}},
        {0x77ea50,{0x56,0x8b,0x71,0x64,0x85,0xf6,0x74,0x24,0x8b,0xce,0xe8,0x21,0x72}},
        {0x77fa20,{0x8b,0x49,0x40,0x56,0x51,0xe8,0x76,0xaa,0xeb,0xff,0x8b,0x50,0x04}},
        {0x669f30,{0x8b,0x44,0x24,0x08,0x85,0xc0,0x74,0x18,0x57,0x8b,0x7c,0x24,0x08}},
        {0x668890,{0x83,0xec,0x08,0x8b,0x44,0x24,0x18,0xd9,0x44,0x24,0x0c,0x56,0x57}},
        {0x6668c0,{0xd9,0xee,0x83,0xec,0x1c,0x55,0x56,0x8b,0xf1,0xd8,0x56,0x60,0x57}},
        {0x8207a0,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0xa0,0x00,0x00,0x00,0xa1}},
        // A character's model.
        {0x77f9c0,{0x56,0x8b,0x74,0x24,0x08,0x85,0xf6,0x74,0x3e,0x56,0xe8,0xe1,0x44}},
        {0x820600,{0xe9,0x1b,0xfe,0xff,0xff,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        {0x7a1d30,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x74,0x53,0x8b,0x5d,0x0c}},
        {0x60af10,{0x56,0x8b,0xf1,0x8b,0x4e,0x04,0xe8,0x65,0xc5,0xff,0xff,0x0f,0xbe}},
    };
    return Differs(signatures,base);
}

inline uintptr_t KnockdownDiffers(uintptr_t base) {
    static constexpr Signature signatures[]{
        {0x63a8f0,{0x8b,0x44,0x24,0x04,0x56,0x50,0xe8,0x55,0xbb,0x14,0x00,0x83,0xc4}},
        {0x656160,{0x8b,0x54,0x24,0x04,0x56,0x8b,0xf1,0x8b,0xc2,0x57,0x89,0x56,0x04}},
        {0x780520,{0x8b,0x49,0x44,0x85,0xc9,0x74,0x05,0xe9,0xf4,0xed,0x02,0x00,0x32}},
        {0x7aecf0,{0x83,0xec,0x30,0x8b,0x54,0x24,0x34,0xd9,0xe8,0x8b,0x89,0x8c,0x00}},
        // A fresh routine start hands the person to the step's object when +0xB0 is set
        // (0x653D50 sends it event 0xA3): the snap back to their spot.
        {0x650be7,{0x80,0xbe,0xb0,0x00,0x00,0x00,0x00,0x74,0x08,0x8b,0x4e,0x18,0xe8}},
        {0x653d50,{0x83,0xec,0x0c,0x80,0x79,0x30,0x00,0x74,0x48,0x8b,0x41,0x04,0x8b}},
        // End an action by name in any of the five slots (actor +0x48).
        {0x655e70,{0x55,0x56,0x8b,0xe9,0x57,0x8d,0x75,0x0c,0xbf,0x05,0x00,0x00,0x00}},
        // Its two parts: does a slot hold this name (slot +0xC), and the ordinary end of one
        // slot (also event 0x72's receiver), which 0x655E70 calls after marking it cancelled.
        {0x654480,{0x8b,0x44,0x24,0x04,0x8b,0x10,0x33,0xc0,0x3b,0x51,0x0c,0x0f,0x94}},
        {0x655b90,{0x8b,0x54,0x24,0x04,0x56,0x8b,0xf1,0x0f,0xbe,0x4a,0x24,0x83,0xf9}},
        // The player's actor, and "is an action with this tag playing" (the save check's test);
        // read-only, for the HandPunchLog 'player-state' lines.
        // Pause a routine for an interrupting action, as conversations do (0x78C1A0); HandShovePause.
        {0x6534b6,{0x80,0x7c,0x24,0x0c,0x00,0x8b,0x44,0x24,0x10,0x8b,0x4c,0x24,0x14}}, // inside 0x653490: interrupt flag and the action's name
        // Occupation: stop, has a routine, is on. (Its setup, 0x6526E0, is checked where it is hooked.)
        {0x651fb0,{0x51,0x56,0x8b,0xf1,0x80,0x7e,0x57,0x00,0x74,0x15,0x8b,0x46,0x04}},
        {0x6520b0,{0x8b,0x49,0x10,0x85,0xc9,0x74,0x0f,0xe8,0x74,0xc9,0xff,0xff,0x84}},
        {0x652100,{0x80,0x79,0x54,0x00,0x75,0x09,0x80,0x79,0x56,0x00,0x75,0x03,0x33}},
    };
    return Differs(signatures,base);
}
#endif
}
