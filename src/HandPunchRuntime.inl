// Hands and weapons touching people, included by EngineCamera.cpp before UpdateHandPush.
// The game updates every character's health each frame (0x6694E0); that call is where a
// character is compared with the hands, so every character touched is one the game itself
// is updating, and no character pointer is kept to be used later. A hit sends the game's
// own damage message, so its resistances, knockout, credit and statistics apply.
// [VR] HandPunchLog=1 writes DeusExHRVR-hand-punch.log, replaced each launch, at most
// 8000 lines. HandPunchLog=0 (the default) turns it off.
void HandPunchLine(const char* format,...) {
    if(!handPunchLog||handPunchLines>=8000)return;
    FILE* f{};
    if(LogState::open(2,&f,"DeusExHRVR-hand-punch.log",handPunchLines?"a":"w"))return;
    ++handPunchLines;
    fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    if(handPunchLines>=8000)fputs(" [log full]",f);
    fputc('\n',f);LogState::close(2,f,handPunchLines>=8000);
}
// What can touch: the two hands, then points along a held weapon from grip to muzzle.
#include "HandHitSoundRuntime.inl"
constexpr int PunchGunPoints=4,PunchStrikers=2+PunchGunPoints;
const char* const punchStrikerName[PunchStrikers]={"right","left","weaponGrip","weaponLow","weaponHigh","weaponMuzzle"};
// speed: the hand's own speed, for a weapon the hand holding it, whichever point touches.
// pointSpeed: the touching point's, for the log only.
struct PunchHand{bool valid{},weapon{};float from[3]{},to[3]{},speed{},pointSpeed{};};
struct PunchSample{uint64_t tick{};void* player{};float scale{},head[3]{};PunchHand hand[PunchStrikers];};
std::mutex punchMutex;
PunchSample punchSample; // newest hands, written by the interaction update
void PunchPublish(const PunchSample& s){std::lock_guard lock(punchMutex);punchSample=s;}
void PunchClear(){std::lock_guard lock(punchMutex);punchSample={};}
enum PunchWhy:int{PunchOk=0,PunchNotNpc,PunchDown,PunchExcluded,PunchNotEnemy,PunchProtected,PunchWall,PunchFault,PunchNoEnergy,PunchPending,PunchParityUnavailable,PunchTemporary,PunchRecoveryUnavailable,PunchStory};
const char* const punchWhyName[]={"sent","notNpc","alreadyDown","excludedKind","notEnemy","protected","wallBetween","fault","noEnergy","pending","takedownUnavailable","temporaryKnockdown","recoveryUnavailable","storyProtected"};
struct PunchTarget{unsigned tags{},objectId{},placement{};uint8_t invulnerable{},immortal{};float pool{},health{};int type{};};
// Same object descriptor as QuickOwnerTrace. No retained game pointers.
unsigned PunchObjectId(uintptr_t instance) {
    uintptr_t object{};
    unsigned id{};
    if(!ReadSprintMemory(instance+8,&object,sizeof(object))||object<0x10000||object>UINTPTR_MAX-0x14||
       !ReadSprintMemory(object+0x14,&id,sizeof(id)))return 0;
    return id;
}
bool PunchTag(void* actor,int tag){return reinterpret_cast<bool(__thiscall*)(void*,int)>(VA(0x77fa20))(actor,tag);}
// The character's actor if it is an NPC with this health object, else null.
unsigned char* PunchActor(unsigned char* health,unsigned char* instance) {
    auto* actor=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x786450))(instance);
    return actor&&*reinterpret_cast<unsigned char**>(actor+0x64)==health?actor:nullptr;
}
bool PunchIsDown(void* actor) {
    return reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea20))(actor)||
        reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea50))(actor);
}
#include "HandInteractionDiagnostics.inl"
#include "HandTakedownRuntime.inl"
// Anything solid from a to b, ignoring the player, this character and the player's weapon?
bool PunchBlocked(void* player,void* instance,const float* a,const float* b,float* at=nullptr) {
    void* ignored[3]={player,instance,nullptr};
    auto inventory=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x66af40))(player);
    auto weapon=inventory?*reinterpret_cast<unsigned char**>(inventory+0x14):nullptr;
    if(weapon&&*reinterpret_cast<uintptr_t*>(weapon)==VA(0xab1944)) {
        const auto handle=*reinterpret_cast<uint32_t*>(weapon+0x6c);
        if(handle!=0x7fffffff)ignored[2]=reinterpret_cast<void*(__cdecl*)(uint32_t)>(VA(0x6082a0))(handle);
    }
    auto world=*reinterpret_cast<void**>(VA(0x1c7bf64));
    if(!world)return true;
    using Query=bool(__thiscall*)(void*,uint32_t,const float*,const float*,void*,void**,unsigned);
    auto query=reinterpret_cast<Query>((*reinterpret_cast<uintptr_t**>(world))[0x54/4]);
    alignas(16) unsigned char hit[0x200]{};
    alignas(16) float start[4]{a[0],a[1],a[2],1};
    alignas(16) float end[4]{b[0],b[1],b[2],0};
    const bool blocked=query(world,0xc72c1ba3,start,end,hit,ignored,ignored[2]?3u:2u);
    if(blocked&&at)memcpy(at,hit+0x10,12);
    return blocked;
}
bool TemporaryKnockdownBusy(uintptr_t instance);
int BeginTemporaryKnockdown(unsigned char* health,const PunchSample& s);
bool ShoveWakeBusy(uintptr_t instance);
int BeginShoveKnockout(unsigned char* health,const PunchSample& s);
// A light shove: the game's knockout then its wake-up (HandShoveWake), or KnockDown/GetUp.
int BeginShove(unsigned char* health,const PunchSample& s) {
    return handShoveWake?BeginShoveKnockout(health,s):BeginTemporaryKnockdown(health,s);
}
// health: the character's health object. Fills what it is; sends the hit only if allowed.
// No C++ objects with destructors in here.
int PunchRaw(unsigned char* health,const PunchSample& s,const float* contact,bool weapon,bool send,PunchTarget& out,bool temporary=false) {
    int reservation=-1;
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        if(!instance||instance==s.player)return PunchNotNpc;
        auto* actor=PunchActor(health,instance);
        if(!actor)return PunchNotNpc;
        // This also gates the bump dry run, before native AI events, energy
        // reservations, routine pauses, knockout messages or damage.
        const bool protect=protectStoryCharacters.load();
        if(protect||handPunchLog) {
            out.objectId=PunchObjectId(reinterpret_cast<uintptr_t>(instance));
            out.placement=*reinterpret_cast<uint32_t*>(instance+0xc);
            if(HandPunch::StoryProtected(out.objectId,protect))return PunchStory;
        }
        for(int t=0;t<16;t++)if(PunchTag(actor,t))out.tags|=1u<<t;
        out.invulnerable=health[0x88];out.immortal=health[0x89];
        out.pool=*reinterpret_cast<float*>(health+0x58);out.health=*reinterpret_cast<float*>(health+0x5c);
        out.type=HandPunch::TypeFor(weapon,weaponHitLethal,out.tags);
        if(PunchIsDown(actor))return PunchDown;
        const int kind=HandPunch::KindOf(out.tags,handPunchCivilians);
        if(kind!=HandPunch::KindAllowed)return kind==HandPunch::KindExcluded?PunchExcluded:PunchNotEnemy;
        if(out.invulnerable||out.immortal)return PunchProtected;
        // Nothing solid between the player's head and where the hand met the person.
        if(PunchBlocked(s.player,instance,s.head,contact))return PunchWall;
        // Only a light shove waits for a person the mod is still following; a hard hit always
        // reaches the game (that wait used to refuse takedowns too: fa0c290, result=pending at
        // handMS 6.00). The follower lets go when it sees the knockout or damage.
        // HandShoveRepeat: a shove on someone still followed takes that follow over instead.
        if(temporary&&(TemporaryKnockdownBusy(reinterpret_cast<uintptr_t>(instance))||
           (!handShoveRepeat&&ShoveWakeBusy(reinterpret_cast<uintptr_t>(instance)))))return PunchPending;
        if(!send)return PunchOk;
        if(temporary)return BeginShove(health,s);
        if(handHitTakedowns) {
            const int why=BeginHandTakedown(health,actor,instance,s.player,out.type==HandPunch::TypeLethal,reservation);
            if(why==PunchNoEnergy&&handKnockdownNoEnergy)return BeginShove(health,s);
            if(why!=PunchOk)return why;
        }
        LogRewardSnapshot("hand-before-damage",actor);
        alignas(16) unsigned char event[HandPunch::EventSize]{};
        alignas(16) float source[4]{s.head[0],s.head[1],s.head[2],1};
        const int damageType=handHitTakedowns&&out.type==HandPunch::TypeLethal?0xf:out.type;
        reinterpret_cast<void*(__thiscall*)(void*,void*,int,int,float,const float*)>(VA(0x62ec80))(
            event,s.player,damageType,HandPunch::Severity,HandPunch::Amount,source);
        *reinterpret_cast<int*>(event+0x5c)=handHitTakedowns?1:0;
        *reinterpret_cast<int*>(event+0x60)=handHitTakedowns?3:HandPunch::CausePhysical;
        *reinterpret_cast<int*>(event+0x64)=damageType;
        reinterpret_cast<void(__cdecl*)(uint32_t,const void*,uint32_t,void*)>(VA(0x8207a0))(
            HandPunch::EventDamage,event,HandPunch::EventSize,instance);
        LogRewardSnapshot("hand-after-send",actor);
        return PunchOk;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        if(reservation>=0)CancelHandTakedown(reservation,"damage-send-fault");
        return PunchFault;
    }
}
// Only notifies the game's contact AI; never forces motion, an animation or ragdoll.
struct NpcBumpRecent {uintptr_t instance{};HandPunch::BumpWait wait;};
NpcBumpRecent npcBumpRecent[32]{};
int SendNpcBump(unsigned char* health,const PunchSample& s,const float* contact) {
    PunchTarget target;
    const int why=PunchRaw(health,s,contact,false,false,target);
    if(why!=PunchOk){
        if(handPunchLog&&why==PunchStory){
            static uint64_t next{};
            const auto now=GetTickCount64();
            if(now>=next){
                next=now+500;
                HandPunchLine("native-bump result=storyProtected object=%u placement=%u",target.objectId,target.placement);
            }
        }
        return why;
    }
    __try {
        auto* instance=*reinterpret_cast<void**>(health+8);
        auto* playerActor=reinterpret_cast<void*(__cdecl*)(void*)>(VA(0x77f9c0))(s.player);
        if(!playerActor)return PunchExcluded;
        NpcBumpRecent* recent=nullptr;
        for(auto& r:npcBumpRecent)if(r.instance==reinterpret_cast<uintptr_t>(instance)){recent=&r;break;}
        if(!recent) {
            recent=&npcBumpRecent[0];
            for(auto& r:npcBumpRecent)if(r.wait.touch<recent->wait.touch)recent=&r;
            *recent={};recent->instance=reinterpret_cast<uintptr_t>(instance);
        }
        if(!recent->wait.Touch(GetTickCount64()))return PunchOk;
        // Same virtual query and 16-byte event layout as native 0x689C74.
        const auto query=reinterpret_cast<bool(__thiscall*)(void*)>((*reinterpret_cast<uintptr_t**>(playerActor))[0xa8/4]);
        struct BumpEvent {uint32_t type,zero;uint8_t active,pad[3];void* source;};
        static_assert(sizeof(BumpEvent)==16);
        const BumpEvent event{0x2b,0,uint8_t(query(playerActor)),{},s.player};
        reinterpret_cast<void(__cdecl*)(uint32_t,const void*,void*)>(VA(0x820600))(0xa6,&event,instance);
        HandPunchLine("native-bump sent person=%p active=%u",instance,unsigned(event.active));
        TakedownLine("native-bump sent person=%p active=%u",instance,unsigned(event.active));
        return PunchOk;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return PunchFault;}
}
// The person's bones in the world: instance +0xB0 is an array of 64-byte matrices, and the
// model says how many. Returns how many are near the character; 0 when unavailable.
int PunchBones(uintptr_t instance,const float* foot,float scale,float* out,float& highest) {
    static unsigned char raw[HandPunch::MaxBones*64];
    uintptr_t model{},list{},matrices{};uint32_t header[2]{};
    highest=0;
    __try {model=reinterpret_cast<uintptr_t>(reinterpret_cast<void*(__thiscall*)(uintptr_t)>(VA(0x60af10))(instance+0x218));}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
    if(!model||!ReadSprintMemory(model+0x68,&list,4)||!list||!ReadSprintMemory(list,header,sizeof(header))||
       !header[0]||header[0]>unsigned(HandPunch::MaxBones)||!ReadSprintMemory(instance+0xb0,&matrices,4)||!matrices||
       !ReadSprintMemory(matrices,raw,size_t(header[0])*64))return 0;
    int count=0;
    for(uint32_t i=0;i<header[0];i++) {
        float p[3]{};memcpy(p,raw+i*64+0x30,12);
        if(!HandPunch::Finite(p))continue;
        float d=0;for(int j=0;j<3;j++)d+=(p[j]-foot[j])*(p[j]-foot[j]);
        const float limit=(HandPunch::BodyMetres+.6f)*scale; // head of a tall person above the feet
        if(d>limit*limit)continue;
        memcpy(out+3*count++,p,12);
        highest=std::max(highest,(p[2]-foot[2])/scale);
    }
    return count;
}
#include "HandKnockdownRuntime.inl"
using HealthUpdateCall=void(__thiscall*)(void*,float);
HealthUpdateCall originalHealthUpdate{};
// A character recently hit: no second hit within AgainMs, and the log reports how it went.
// Addresses here are only compared with the character being updated, never followed.
struct PunchRecent{uintptr_t instance{};uint64_t tick{};int reports{2};};
PunchRecent punchRecent[8]{};
unsigned punchRecentNext{};
// A swing that has not connected yet: its closest approach is logged when it ends.
struct PunchMiss{uintptr_t instance{};uint64_t tick{};int striker{},why{};float distance{},height{},speed{};bool body{};};
PunchMiss punchMiss;
void PunchCharacter(uintptr_t health,float dt) {
    PunchSample s;
    {std::lock_guard lock(punchMutex);s=punchSample;}
    const auto now=GetTickCount64();
    auto* raw=reinterpret_cast<unsigned char*>(health);
    uintptr_t instance{};float foot[3]{};
    if(!ReadSprintMemory(health+8,&instance,sizeof(instance))||!instance||instance==reinterpret_cast<uintptr_t>(s.player)||
       !ReadSprintMemory(instance+0x20,foot,sizeof(foot))||!HandPunch::Finite(foot))return;
    PunchRecent* recent=nullptr;
    for(auto& r:punchRecent)if(r.instance==instance)recent=&r;
    if(recent&&recent->reports<2&&now>=recent->tick+(recent->reports?1500u:300u)) {
        ++recent->reports;
        if(handTakedownLog) {
            auto* actor=PunchActor(raw,reinterpret_cast<unsigned char*>(instance));
            if(actor)LogRewardSnapshot(recent->reports==1?"hand-after-300ms":"hand-after-1500ms",actor);
        }
        float pool{},left{};int pending{};
        if(ReadSprintMemory(health+0x58,&pool,4)&&ReadSprintMemory(health+0x5c,&left,4)&&ReadSprintMemory(health+0xa8,&pending,4))
            HandPunchLine("after %llu ms: person=%08X knockoutPool=%.1f health=%.1f state=%s pending=%d",now-recent->tick,
                unsigned(instance),pool,left,left<=0?"DEAD":pool<=0?"OUT":"stillUp",pending);
    }
    if(punchMiss.instance==instance&&now>=punchMiss.tick+150) {
        const auto m=punchMiss;punchMiss={};
        PunchTarget t;
        const int why=handPunchLog?PunchRaw(raw,s,s.head,false,false,t):0;
        HandPunchLine("miss with=%s reason=%s fastestHandMS=%.2f neededMS=%.2f closestCm=%.0f to=%s heightCm=%.0f person=%08X would=%s kindBits=%04X object=%u placement=%u",
            punchStrikerName[m.striker],m.why==HandPunch::Hit?"tooSlow":HandPunch::HitName(m.why),m.speed,handPunchSpeed.load(),m.distance*100,
            m.body?"body":"position",m.height*100,unsigned(instance),punchWhyName[why],t.tags,t.objectId,t.placement);
    }
    if(!s.tick||now<s.tick||now-s.tick>HandPunch::SampleAgeMs||!s.player||s.scale<=0)return;
    // Is any striker near enough for the bones to matter?
    bool close{};
    for(const auto& h:s.hand)if(h.valid) {
        const float x=h.to[0]-foot[0],y=h.to[1]-foot[1],r=(HandPunch::BodyMetres)*s.scale;
        if(x*x+y*y<r*r)close=true;
    }
    if(!close)return;
    // Confirm the live identity even if the player never swings. Log proximity
    // separately from an actual refused contact. Store only numeric IDs.
    if(handPunchLog){
        const auto id=PunchObjectId(instance);
        if(HandPunch::StoryProtected(id,true)){
            unsigned placement{};
            if(ReadSprintMemory(instance+0xc,&placement,sizeof(placement))){
                struct Seen{unsigned id{},placement{};uint64_t next{};};
                static Seen seen[16]{};
                auto* slot=&seen[0];
                for(auto& candidate:seen){
                    if(candidate.id==id&&candidate.placement==placement){slot=&candidate;break;}
                    if(candidate.next<slot->next)slot=&candidate;
                }
                auto& entry=*slot;
                if(now>=entry.next||entry.id!=id||entry.placement!=placement){
                    entry={id,placement,now+30000};
                    HandPunchLine("story nearby object=%u placement=%u protection=%d",id,placement,int(protectStoryCharacters.load()));
                }
            }
        }
    }
    static float bones[HandPunch::MaxBones*3];
    float highest{};
    const int count=handPunchBody?PunchBones(instance,foot,s.scale,bones,highest):0;
    static_assert(HandPunch::Wait::Strikers==PunchStrikers&&HandPunch::Wait::Hands==2);
    static HandPunch::Wait wait;
    auto touch=[&](const PunchHand& h,float* contact,float& distance,float& height,bool& body) {
        int hit=HandPunch::Reaches(h.from,h.to,foot,s.scale,handPunchReach,contact,&distance,&height);
        if(hit==HandPunch::BadInput||hit==HandPunch::Hit||!handPunchBody||count<=0)return hit;
        float bodyContact[3]{},bodyDistance{};
        const int b=HandPunch::ReachesBones(h.from,h.to,bones,count,s.scale,HandPunch::BoneReachMetres,bodyContact,&bodyDistance);
        if(b==HandPunch::BadInput)return hit;
        body=true;distance=bodyDistance;height=(bodyContact[2]-foot[2])/s.scale;
        memcpy(contact,bodyContact,12);
        return b;
    };
    bool struck=false;
    for(int i=0;i<PunchStrikers&&!struck;i++) {
        const auto& h=s.hand[i];
        const bool hitEnabled=h.weapon?weaponHit.load():handPunch.load();
        const bool shoveEnabled=handKnockdown&&hitEnabled&&!h.weapon;
        const bool bumpEnabled=handNpcBump&&!h.weapon;
        if(!h.valid||!(hitEnabled||bumpEnabled)||h.speed<(bumpEnabled?.3f:shoveEnabled?HandKnockdown::ShoveSpeed(handPunchSpeed.load()):handPunchSpeed.load()*.6f))continue;
        float contact[3]{},distance{},height{};
        bool body=false;
        const int hit=touch(h,contact,distance,height,body);
        if(hit==HandPunch::BadInput)continue;
        const bool fast=h.speed>=handPunchSpeed.load();
        const bool light=HandKnockdown::LightShove(shoveEnabled,h.weapon,h.speed,handPunchSpeed.load());
        if(bumpEnabled&&hit==HandPunch::Hit&&!(hitEnabled&&(fast||light))) {
            const int why=SendNpcBump(raw,s,contact);
            if(why==PunchFault) {
                handNpcBump=false;
                HandPunchLine("native-bump fault: experiment disabled for this launch");
                TakedownLine("native-bump fault: experiment disabled for this launch");
            }
            continue;
        }
        if(!hitEnabled)continue;
        if(hit!=HandPunch::Hit||(!fast&&!light)) {
            if(handPunchLog&&distance<HandPunch::NearMetres&&!(recent&&now<recent->tick+HandPunch::AgainMs)) {
                if(punchMiss.instance==0||punchMiss.instance==instance||now>punchMiss.tick+500) {
                    if(punchMiss.instance!=instance||distance<punchMiss.distance) {
                        const float fastest=punchMiss.instance==instance?punchMiss.speed:0.f;
                        punchMiss={instance,now,i,hit,distance,height,fastest,body};
                    }
                    punchMiss.tick=now;punchMiss.speed=std::max(punchMiss.speed,h.speed);
                }
            }
            continue;
        }
        if(!wait.Ready(i,now)||(recent&&now<recent->tick+HandPunch::AgainMs))continue;
        PunchTarget t;
        const int why=PunchRaw(raw,s,contact,h.weapon,true,t,light);
        const bool landed=why==PunchOk||why==PunchTemporary;
        wait.Tried(i,h.weapon,landed,now);
        // Only a wall depends on which point touched; anything else is about this person.
        struck=why!=PunchWall;
        if(landed) {
            if(!recent)recent=&punchRecent[punchRecentNext++%8];
            recent->instance=instance;recent->tick=now;recent->reports=0;
            if(punchMiss.instance==instance)punchMiss={};
            PlayHandHitSound(true,h.weapon,contact);
            if(hitHaptics)HitHapticPulse(h.weapon?GunHapticHand():i,HitHaptics::PersonHit);
        }
        else if(why!=PunchFault) {
            // A refused touch repeats every frame it lasts; the log has it once.
            static uintptr_t refused{};static uint64_t refusedTick{};
            const bool again=refused==instance&&now<refusedTick+HandPunch::HandAgainMs;
            if(!again){refused=instance;refusedTick=now;}
            if(again)continue;
        }
        // Which points of the weapon touched at that moment, grip to muzzle.
        char touched[PunchGunPoints+1]{};
        for(int k=0;handPunchLog&&h.weapon&&k<PunchGunPoints;k++) {
            const auto& g=s.hand[2+k];float c[3]{},d{},e{};bool b{};
            touched[k]=!g.valid?'x':touch(g,c,d,e,b)==HandPunch::Hit?"GLHM"[k]:'-';
        }
        HandPunchLine("hit with=%s touched=%s result=%s type=%s handMS=%.2f pointMS=%.2f neededMS=%.2f distanceCm=%.0f to=%s heightCm=%.0f person=%08X kindBits=%04X invulnerable=%d immortal=%d pool=%.1f health=%.1f topBoneCm=%.0f object=%u placement=%u",
            punchStrikerName[i],touched[0]?touched:"-",punchWhyName[why],t.type==HandPunch::TypeLethal?"lethal":"knockout",h.speed,h.pointSpeed,handPunchSpeed.load(),distance*100,body?"body":"position",
            height*100,unsigned(instance),t.tags,int(t.invulnerable),int(t.immortal),t.pool,t.health,highest*100,t.objectId,t.placement);
        if(why==PunchFault){
            handPunchReady=false;PunchClear();
            HandPunchLine("fault: touching people turned off for this launch");
            return;
        }
    }
}
void __fastcall HealthUpdateHook(void* self,void*,float dt) {
    originalHealthUpdate(self,dt);
    if(self&&dt>0)UpdateHandTakedowns(self,dt);
    if(self&&dt>0){UpdateTemporaryKnockdowns(self,dt);UpdateShoveWakes(self,dt);}
    if(self&&dt>0&&PunchOn())PunchCharacter(reinterpret_cast<uintptr_t>(self),dt);
}
bool InstallHandPunch() {
    InitHandHitSound();
    const char* result="on";
    auto target=reinterpret_cast<void*>(VA(0x6694e0));
    const auto differs=HandPunch::Differs(base);
    if(!differs)handTakedownReady=InstallHandTakedowns();
    if(!differs)InstallTakedownDiagnostics();
    handKnockdownReady=handKnockdown&&handTakedownReady&&!HandPunch::KnockdownDiffers(base);
    if(handKnockdownReady&&!InstallOccupationSetups())handKnockdownReady=false;
    HandPunchLine("knockdown startup enabled=%d ready=%d noEnergy=%d stayPut=%d midEnd=%d shoveWake=%d shovePause=%d shoveRepeat=%d shoveIdle=%d",int(handKnockdown),int(handKnockdownReady),int(handKnockdownNoEnergy),int(handKnockdownStayPut),int(handKnockdownMidEnd),int(handShoveWake),int(handShovePause),int(handShoveRepeat),int(handShoveIdle));
    if(differs)result="off:gameCodeDiffers";
    else if(MH_CreateHook(target,(void*)&HealthUpdateHook,(void**)&originalHealthUpdate)!=MH_OK)result="off:hookFailed";
    else if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);result="off:hookNotEnabled";}
    HandPunchLine("startup touching=%s punch=%d civilians=%d body=%d weaponHit=%d lethal=%d weaponPush=%d speedMS=%.2f reachCm=%.0f base=%08X differs=%06X",
        result,int(handPunch),int(handPunchCivilians),int(handPunchBody),int(weaponHit),int(weaponHitLethal),int(weaponPush),
        handPunchSpeed.load(),handPunchReach*100,unsigned(base),unsigned(differs));
    TakedownLine("startup touching=%s nativeBump=%d punch=%d weaponHit=%d takedowns=%d parityReady=%d",result,int(handNpcBump),int(handPunch),int(weaponHit),int(handHitTakedowns),int(handTakedownReady));
    return !strcmp(result,"on");
}
// Every 5 s in the log: whether the hands could touch at all, and how fast they moved.
void PunchSummary(uint64_t now,const char* blockedBy,float right,float left,float weaponHand,float muzzle) {
    static uint64_t start{};static unsigned updates{},usable{};static float top[4]{};static const char* lastBlock="nothing";
    ++updates;if(blockedBy)lastBlock=blockedBy;else ++usable;
    const float speeds[4]{right,left,weaponHand,muzzle};
    for(int i=0;i<4;i++)top[i]=std::max(top[i],speeds[i]);
    if(!start)start=now;
    if(now<start+5000)return;
    HandPunchLine("summary updates=%u usable=%u lastBlockedBy=%s topSpeedMS right=%.2f left=%.2f weaponHand=%.2f muzzle=%.2f",updates,usable,lastBlock,top[0],top[1],top[2],top[3]);
    start=now;updates=usable=0;for(auto& t:top)t=0;lastBlock="nothing";
}
