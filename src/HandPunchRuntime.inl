// Hand punches, included by EngineCamera.cpp before UpdateHandPush. The game updates every
// character's health each frame (0x6694E0); that call is where a character is compared with
// the hands, so every character touched is one the game itself is updating, and no
// character pointer is kept to be used later. A hit sends the game's own damage message,
// so its resistances, knockout, credit and statistics apply.
// [VR] HandPunchLog=1 writes DeusExHRVR-hand-punch.log, replaced each launch, at most
// 3000 lines. HandPunchLog=0 (the default) turns it off.
void HandPunchLine(const char* format,...) {
    if(!handPunchLog||handPunchLines>=3000)return;
    FILE* f{};
    if(fopen_s(&f,"DeusExHRVR-hand-punch.log",handPunchLines?"a":"w"))return;
    ++handPunchLines;
    fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    if(handPunchLines>=3000)fputs(" [log full]",f);
    fputc('\n',f);fclose(f);
}
struct PunchHand{bool valid{};float from[3]{},to[3]{},speed{};};
struct PunchSample{uint64_t tick{};void* player{};float scale{},head[3]{};PunchHand hand[2];};
std::mutex punchMutex;
PunchSample punchSample; // newest hands, written by the interaction update
void PunchPublish(const PunchSample& s){std::lock_guard lock(punchMutex);punchSample=s;}
void PunchClear(){std::lock_guard lock(punchMutex);punchSample={};}
enum PunchWhy:int{PunchOk=0,PunchNotNpc,PunchDown,PunchExcluded,PunchNotEnemy,PunchProtected,PunchWall,PunchFault};
const char* const punchWhyName[]={"sent","notNpc","alreadyDown","excludedKind","notEnemy","protected","wallBetween","fault"};
struct PunchTarget{unsigned tags{};uint8_t invulnerable{},immortal{};float pool{},health{};};
bool PunchTag(void* actor,int tag){return reinterpret_cast<bool(__thiscall*)(void*,int)>(VA(0x77fa20))(actor,tag);}
// health: the character's health object. Fills what it is; sends the hit only if allowed.
// No C++ objects with destructors in here.
int PunchRaw(unsigned char* health,const PunchSample& s,const float* contact,bool send,PunchTarget& out) {
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        if(!instance||instance==s.player)return PunchNotNpc;
        auto* actor=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x786450))(instance);
        if(!actor||*reinterpret_cast<unsigned char**>(actor+0x64)!=health)return PunchNotNpc;
        for(int t=0;t<16;t++)if(PunchTag(actor,t))out.tags|=1u<<t;
        out.invulnerable=health[0x88];out.immortal=health[0x89];
        out.pool=*reinterpret_cast<float*>(health+0x58);out.health=*reinterpret_cast<float*>(health+0x5c);
        if(reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea20))(actor)||
           reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea50))(actor))return PunchDown;
        const int kind=HandPunch::KindOf(out.tags,handPunchCivilians);
        if(kind!=HandPunch::KindAllowed)return kind==HandPunch::KindExcluded?PunchExcluded:PunchNotEnemy;
        if(out.invulnerable||out.immortal)return PunchProtected;
        // Nothing solid between the player's head and where the hand met the person.
        void* ignored[3]={s.player,instance,nullptr};
        auto inventory=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x66af40))(s.player);
        auto weapon=inventory?*reinterpret_cast<unsigned char**>(inventory+0x14):nullptr;
        if(weapon&&*reinterpret_cast<uintptr_t*>(weapon)==VA(0xab1944)) {
            const auto handle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
            if(handle!=0x7fffffff)ignored[2]=reinterpret_cast<void*(__cdecl*)(uint32_t)>(VA(0x6082a0))(handle);
        }
        auto world=*reinterpret_cast<void**>(VA(0x1c7bf64));
        if(!world)return PunchFault;
        using Query=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void**,unsigned);
        auto query=reinterpret_cast<Query>((*reinterpret_cast<uintptr_t**>(world))[0x54/4]);
        alignas(16) unsigned char wall[0x200]{};
        alignas(16) float start[4]{s.head[0],s.head[1],s.head[2],1};
        alignas(16) float end[4]{contact[0],contact[1],contact[2],0};
        if(query(world,0xc72c1ba3,start,end,wall,ignored,ignored[2]?3u:2u))return PunchWall;
        if(!send)return PunchOk;
        alignas(16) unsigned char event[HandPunch::EventSize]{};
        reinterpret_cast<void*(__thiscall*)(void*,void*,int,int,float,const float*)>(VA(0x62ec80))(
            event,s.player,HandPunch::TypeKnockout,HandPunch::Severity,HandPunch::Amount,start);
        *reinterpret_cast<int*>(event+0x60)=HandPunch::CausePhysical;
        *reinterpret_cast<int*>(event+0x64)=HandPunch::TypeKnockout;
        reinterpret_cast<void(__cdecl*)(uint32_t,const void*,uint32_t,void*)>(VA(0x8207a0))(
            HandPunch::EventDamage,event,HandPunch::EventSize,instance);
        return PunchOk;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return PunchFault;}
}
using HealthUpdateCall=void(__thiscall*)(void*,float);
HealthUpdateCall originalHealthUpdate{};
// A character recently hit: no second hit within AgainMs, and the log reports how it went.
// The address is only compared with the character being updated, never followed.
struct PunchRecent{uintptr_t instance{};uint64_t tick{};int reports{2};};
PunchRecent punchRecent[8]{};
unsigned punchRecentNext{};
void PunchCharacter(uintptr_t health) {
    PunchSample s;
    {std::lock_guard lock(punchMutex);s=punchSample;}
    const auto now=GetTickCount64();
    uintptr_t instance{};float foot[3]{};
    if(!ReadSprintMemory(health+8,&instance,sizeof(instance))||!instance||instance==reinterpret_cast<uintptr_t>(s.player)||
       !ReadSprintMemory(instance+0x20,foot,sizeof(foot)))return;
    PunchRecent* recent=nullptr;
    for(auto& r:punchRecent)if(r.instance==instance)recent=&r;
    if(recent&&recent->reports<2&&now>=recent->tick+(recent->reports?1500u:300u)) {
        ++recent->reports;
        float pool{},left{};int pending{};
        if(ReadSprintMemory(health+0x58,&pool,4)&&ReadSprintMemory(health+0x5c,&left,4)&&ReadSprintMemory(health+0xa8,&pending,4))
            HandPunchLine("after %llu ms: person=%08X knockoutPool=%.1f health=%.1f state=%s pending=%d",now-recent->tick,
                unsigned(instance),pool,left,left<=0?"DEAD":pool<=0?"OUT":"stillUp",pending);
    }
    if(!s.tick||now<s.tick||now-s.tick>HandPunch::SampleAgeMs||!s.player)return;
    static uint64_t handLast[2]{},missLast{};
    for(int hand=0;hand<2;hand++) {
        const auto& h=s.hand[hand];
        const bool fast=h.speed>=handPunchSpeed;
        if(!h.valid||h.speed<handPunchSpeed*.6f)continue;
        float contact[3]{},distance{},height{};
        const int hit=HandPunch::Reaches(h.from,h.to,foot,s.scale,handPunchReach,contact,&distance,&height);
        if(hit==HandPunch::BadInput||distance>HandPunch::NearMetres)continue;
        const char* side=hand?"left":"right";
        if(hit!=HandPunch::Hit||!fast) {
            if(handPunchLog&&now>=missLast+200) {
                missLast=now;PunchTarget t;
                const int why=PunchRaw(reinterpret_cast<unsigned char*>(health),s,contact,false,t);
                HandPunchLine("near-miss hand=%s reason=%s speedMS=%.2f distanceCm=%.0f heightCm=%.0f person=%08X would=%s kindBits=%04X pool=%.1f health=%.1f",
                    side,hit!=HandPunch::Hit?HandPunch::HitName(hit):"tooSlow",h.speed,distance*100,height*100,unsigned(instance),
                    punchWhyName[why],t.tags,t.pool,t.health);
            }
            continue;
        }
        if(now<handLast[hand]+HandPunch::HandAgainMs||(recent&&now<recent->tick+HandPunch::AgainMs))continue;
        PunchTarget t;
        const int why=PunchRaw(reinterpret_cast<unsigned char*>(health),s,contact,true,t);
        handLast[hand]=now;
        if(why==PunchOk) {
            if(!recent)recent=&punchRecent[punchRecentNext++%8];
            recent->instance=instance;recent->tick=now;recent->reports=0;
        }
        HandPunchLine("punch hand=%s result=%s speedMS=%.2f distanceCm=%.0f heightCm=%.0f person=%08X kindBits=%04X invulnerable=%d immortal=%d pool=%.1f health=%.1f",
            side,punchWhyName[why],h.speed,distance*100,height*100,unsigned(instance),t.tags,int(t.invulnerable),int(t.immortal),t.pool,t.health);
        if(why==PunchFault){
            handPunchReady=false;PunchClear();
            HandPunchLine("fault: punching turned off for this launch");
            return;
        }
    }
}
void __fastcall HealthUpdateHook(void* self,void*,float dt) {
    originalHealthUpdate(self,dt);
    if(handPunchReady&&self&&dt>0)PunchCharacter(reinterpret_cast<uintptr_t>(self));
}
bool InstallHandPunch() {
    const char* result="on";
    auto target=reinterpret_cast<void*>(VA(0x6694e0));
    if(!HandPunch::Matches(base))result="off:gameCodeDiffers";
    else if(MH_CreateHook(target,(void*)&HealthUpdateHook,(void**)&originalHealthUpdate)!=MH_OK)result="off:hookFailed";
    else if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);result="off:hookNotEnabled";}
    HandPunchLine("startup punching=%s civilians=%d speedMS=%.2f reachCm=%.0f type=%02X amount=%.0f",result,int(handPunchCivilians),handPunchSpeed,handPunchReach*100,
        HandPunch::TypeKnockout,HandPunch::Amount);
    return !strcmp(result,"on");
}
// Every 5 s in the log: whether the hands could punch at all, and how fast they moved.
void PunchSummary(uint64_t now,const char* blockedBy,float right,float left) {
    static uint64_t start{};static unsigned updates{},usable{};static float top[2]{};static const char* lastBlock="nothing";
    ++updates;if(blockedBy)lastBlock=blockedBy;else ++usable;
    top[0]=std::max(top[0],right);top[1]=std::max(top[1],left);
    if(!start)start=now;
    if(now<start+5000)return;
    HandPunchLine("summary updates=%u usable=%u lastBlockedBy=%s topSpeedMS right=%.2f left=%.2f",updates,usable,lastBlock,top[0],top[1]);
    start=now;updates=usable=0;top[0]=top[1]=0;lastBlock="nothing";
}
