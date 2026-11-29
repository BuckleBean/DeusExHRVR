#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// Hands and weapons touching people ([VR] HandPunch, WeaponHit, HandPushPeople). Pure math
// and the executable signatures; the native calls are in HandPunchRuntime.inl. A person is
// an upright cylinder at the character's own position, and also the bones of their body,
// which follow them when they sit, lean or crouch away from that position.
namespace HandPunch {
constexpr float DefaultSpeedMetres=5.f,DefaultReachMetres=.35f;
// Where on the body a hand can land, above the character's position.
constexpr float LowMetres=.2f,HighMetres=2.05f;
constexpr float MinInward=.3f;         // share of the hand's speed aimed at the body
constexpr float NearMetres=1.f;        // a fast hand this close is logged as a near miss
constexpr uint64_t SampleAgeMs=60,AgainMs=1000,HandAgainMs=400;
constexpr float BoneReachMetres=.22f;  // hand to a bone: a fist plus flesh around the bone
constexpr float BodyMetres=1.6f;       // bones farther than this from the character are ignored
constexpr int MaxBones=320;
// Gentle contact moves a person aside ([VR] HandPushPeople=1).
constexpr float PushReachMetres=.2f,PushFallbackMetres=.25f,PushMinMetres=.1f,DefaultPushMetres=1.5f;
constexpr uint64_t PushHoldMs=120;     // how long one contact keeps moving them
constexpr float StandingMetres=1.4f;   // highest bone lower than this: sitting or lying, not pushed
constexpr float PersonRadiusMetres=.35f;
// A swing is fast before it arrives and lands at once. A hand already touching someone for
// this long is pushing: however fast it then goes, it cannot strike them until it has been
// off them for PushClearMs. How hard alone decides: a light touch moves them, DefaultShoveMetres
// knocks them down, DefaultSpeedMetres knocks them out.
constexpr uint64_t PushHeldMs=40,PushClearMs=500,PushGapMs=200;
// A hand resting on them is noticed ([VR] HandPushReact=1). A firm shove knocks them down
// ([VR] HandPushKnockDown=1): slower than a punch, and touching long enough that a punch would
// already have landed.
constexpr uint64_t ReactHeldMs=50,ReactAgainMs=1500,StepAgainMs=600,NoticeHeldMs=150;
constexpr uint64_t ShoveHeldMs=30,ShoveAgainMs=8000;
constexpr float DefaultShoveMetres=3.5f;
// Someone getting up is handed back to their own behaviour once their body is nearly as high
// as it was before the shove and has stayed so, or when the
// body has lost its pose (fewer points near them), or after GetUpMs; at most GetUpTries times.
constexpr uint64_t GetUpMs=7000,GetUpLeastMs=800,GetUpStandingMs=250,GetUpAgainMs=700,GetUpForgetMs=20000;
constexpr int GetUpTries=8;
// A fixed bystander's get-up runs 4.25 s and they have no idle to fall back on: they are told
// to choose again just before it ends, and from its end on are let go of as well.
constexpr uint64_t FixedMs=3800,FixedAgainMs=400,FixedUpAgainMs=1200;
constexpr float FixedEndSeconds=4.2f;
inline bool FixedOver(uint64_t rising,uint64_t now,bool lost){return lost||now>=rising+FixedMs;}
inline bool FixedLetGo(bool lost,float seconds){return lost||seconds>=FixedEndSeconds;}
constexpr float GetUpShare=.9f;
inline bool Stands(float height,float before){return before>.2f&&std::isfinite(height)&&height>=before*GetUpShare;}
inline bool LostPose(int points,int before){return before>=20&&points<before;}
// standing: since when they have been standing, 0 for not.
inline bool GetUpOver(uint64_t standing,uint64_t rising,uint64_t now,bool lost) {
    return lost||now>=rising+GetUpMs||(standing&&now>=standing+GetUpStandingMs&&now>=rising+GetUpLeastMs);
}
// Mean height of the body's points above the feet, in metres; 0 without enough of them.
inline float MeanHeight(const float* points,int count,float foot,float scale) {
    if(!points||count<20||!(scale>0))return 0;
    float s=0;for(int i=0;i<count;i++)s+=points[3*i+2]-foot;
    return s/(float(count)*scale);
}
constexpr float ReactSpeedMetres=1.f,ReactMovedMetres=.1f;
// One side's contact with a person; Touch is called on each update it is touching.
struct Contact {
    uint64_t start{},last{};
    void Touch(uint64_t now){if(!last||now<last||now-last>PushGapMs)start=now;last=now;}
    uint64_t Held() const {return last-start;}
    bool Pushing(uint64_t now) const {return last&&now>=last&&now-last<PushClearMs&&Held()>=PushHeldMs;}
};
inline bool Stumbles(const Contact& c,float handMetres,float movedMetres) {
    return c.last&&c.Held()>=ReactHeldMs&&(handMetres>=ReactSpeedMetres||movedMetres>=ReactMovedMetres);
}
inline bool Notices(const Contact& c){return c.last&&c.Held()>=NoticeHeldMs;}
// shoved: when they were last shoved, 0 for never.
inline bool Shoves(const Contact& c,float peakMetres,float needMetres,uint64_t shoved,uint64_t now) {
    return c.last&&c.Held()>=ShoveHeldMs&&peakMetres>=needMetres&&!(shoved&&now<shoved+ShoveAgainMs);
}
// The right hand and the weapon in it are one side; the left hand is the other.
inline int SideOf(int striker){return striker==1?1:0;}
inline bool Finite(const float* p){return std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]);}
// Hand speed in metres per second over the last few tracking samples, in tracking space,
// so walking, sprinting and turning do not count. The sample clock is coarse (about
// 16 ms), so one interval alone is too noisy: it needs at least MinSpanMs of history.
struct Speed {
    static constexpr int Size=4;
    static constexpr uint64_t MinSpanMs=28,MaxGapMs=80;
    float p[Size][3]{};uint64_t t[Size]{};int count{};
    void Reset(){count=0;}
    float Step(const float* point,uint64_t time) {
        if(!Finite(point)){Reset();return 0;}
        if(count&&time==t[count-1])return Now();
        if(count&&(time<t[count-1]||time-t[count-1]>MaxGapMs))Reset();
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
            if(span<MinSpanMs)continue;
            float d=0;for(int j=0;j<3;j++){const float e=p[count-1][j]-p[i][j];d+=e*e;}
            return std::sqrt(d)*1000.f/float(span);
        }
        return 0;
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
// How a touching hand moves a person: its sideways velocity (world units per second),
// only while it moves toward them, at most limitMetres. False when it should not.
inline bool PushVelocity(const float* a,const float* velocity,const float* foot,float scale,float limitMetres,float* out) {
    if(!Finite(a)||!Finite(velocity)||!Finite(foot)||!std::isfinite(scale)||scale<=0||!(limitMetres>0))return false;
    const float f[2]{foot[0]-a[0],foot[1]-a[1]};
    const float speed=std::sqrt(velocity[0]*velocity[0]+velocity[1]*velocity[1]),away=std::sqrt(f[0]*f[0]+f[1]*f[1]);
    if(!std::isfinite(speed)||speed<PushMinMetres*scale||away<=0)return false;
    if((velocity[0]*f[0]+velocity[1]*f[1])/(speed*away)<MinInward)return false;
    const float k=std::min(1.f,limitMetres*scale/speed);
    out[0]=velocity[0]*k;out[1]=velocity[1]*k;out[2]=0;
    return true;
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
// Which of a character's own hit reactions suits a shove: the stagger it plays for a
// medium shot, else the flinch for a light one. Exact names only. Choosing by resemblance
// picked HitMelee, which has no animation, and left people in a T-pose.
inline int ReactionScore(const char* name) {
    if(!name)return 0;
    return !strcmp(name,"MediumHit")?2:!strcmp(name,"Hit")?1:0;
}
// The one a firm shove uses, exactly.
inline bool IsKnockDown(const char* name){return name&&!strcmp(name,"KnockDown");}
// Only characters who can be shot and survive are expected to have those animations.
inline bool CanStagger(unsigned bits,float health) {
    return (bits&(1u<<TagEnemy))&&!(bits&(1u<<TagCivilian))&&health>=10;
}
// How far from the player someone being pushed walks off to, in metres.
inline float StepDistance(float nowMetres){return std::clamp(nowMetres+.7f,1.2f,2.2f);}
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
// Hitting and pushing people.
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
        // A character's model, and how the game carries a character on a moving platform.
        {0x60af10,{0x56,0x8b,0xf1,0x8b,0x4e,0x04,0xe8,0x65,0xc5,0xff,0xff,0x0f,0xbe}},
        {0x81f550,{0x56,0x8b,0x74,0x24,0x08,0x57,0x8b,0x7c,0x24,0x10,0x57,0x56,0xe8}},
        {0x681930,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x0c,0x56,0x8b,0xf1,0x8b}},
        {0x4c50f0,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x8b,0x55,0x08,0x0f,0x28,0x0a,0x0f}},
        {0x783156,{0x8b,0x43,0x40,0x0f,0x28,0x40,0x20,0x83,0xc0,0x20,0x0f,0x58,0xc8}},
        {0x78317e,{0x8d,0x54,0x24,0x20,0x52,0xe8,0xa8,0xe7,0xef,0xff,0x0f,0x28,0x83}},
        {0x7831a7,{0x85,0xc9,0x74,0x0a,0x8d,0x54,0x24,0x20,0x52,0xe8,0x3b,0x1f,0xd4}},
    };
    return Differs(signatures,base);
}
// What people do when pushed: walking away, noticing, staggering. Checked apart, so that
// these being unavailable leaves hits and pushes working.
inline uintptr_t ReactDiffers(uintptr_t base) {
    static constexpr Signature signatures[]{
        // The game's hit reaction: the character's AI, its reaction table, the request.
        {0x63a8f0,{0x8b,0x44,0x24,0x04,0x56,0x50,0xe8,0x55,0xbb,0x14,0x00,0x83,0xc4}},
        {0x7afec0,{0x83,0xec,0x08,0x53,0x55,0x56,0x57,0x8b,0xd9,0x8b,0x8b,0x88,0x00}},
        {0x7aee60,{0x8b,0x81,0x8c,0x00,0x00,0x00,0x50,0x6a,0x4f,0xe8,0x72,0x17,0x07}},
        {0x7aecf0,{0x83,0xec,0x30,0x8b,0x54,0x24,0x34,0xd9,0xe8,0x8b,0x89,0x8c,0x00}},
        {0x78cd20,{0x33,0xc0,0x56,0x8b,0xf1,0x38,0x44,0x24,0x08,0x74,0x06,0x89,0x86}},
        {0x656160,{0x8b,0x54,0x24,0x04,0x56,0x8b,0xf1,0x8b,0xc2,0x57,0x89,0x56,0x04}},
        {0x780520,{0x8b,0x49,0x44,0x85,0xc9,0x74,0x05,0xe9,0xf4,0xed,0x02,0x00,0x32}},
        {0x607150,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x4c,0x83,0xc1,0x30,0x56}},
        {0x4cecb0,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x5c,0x8b,0x45,0x0c,0xd9}},
        {0x668b5c,{0x8d,0x44,0x24,0x30,0x50,0x51,0x0f,0x14,0xd9,0x8d,0x8c,0x24,0x88}},
        // Letting go of everything, which ends by asking for Idle.
        {0x6559f0,{0x83,0xec,0x3c,0x53,0x55,0x56,0x57,0x8b,0xf9,0x33,0xed,0xc6,0x44}},
        // Dropping the goal and plan, stopping a standing pose, and the mark of a fixed bystander.
        {0x79b4a0,{0x83,0xec,0x08,0x56,0x8b,0xf1,0x8b,0x86,0xd4,0x00,0x00,0x00,0x85}},
        {0x651fb0,{0x51,0x56,0x8b,0xf1,0x80,0x7e,0x57,0x00,0x74,0x15,0x8b,0x46,0x04}},
        {0x785640,{0x8a,0x81,0x44,0x01,0x00,0x00,0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        // Walking away from someone, and what the game sends when the player bumps into them.
        {0x67c6cb,{0xc7,0x06,0x13,0x00,0x00,0x00,0xc7,0x46,0x04,0x00,0x00,0x00,0x00}},
        {0x78c1d0,{0x8b,0x54,0x24,0x04,0x8b,0x42,0x10,0x56,0x8b,0x70,0x20,0x83,0xc0}},
        {0x67cb10,{0x8b,0x44,0x24,0x08,0x83,0xec,0x30,0x85,0xc0,0x74,0x43,0x53,0x8b}},
        {0x689c8e,{0x08,0x56,0x8d,0x94,0x24,0x94,0x00,0x00,0x00,0x52,0x68,0xa6,0x00}},
        {0x7a1d30,{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x74,0x53,0x8b,0x5d,0x0c}},
    };
    return Differs(signatures,base);
}
#endif
}
