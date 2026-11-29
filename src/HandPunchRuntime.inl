// Hands and weapons touching people, included by EngineCamera.cpp before UpdateHandPush.
// The game updates every character's health each frame (0x6694E0); that call is where a
// character is compared with the hands, so every character touched is one the game itself
// is updating, and no character pointer is kept to be used later. A hit sends the game's
// own damage message, so its resistances, knockout, credit and statistics apply.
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
// What can touch: the two hands, then points along a held weapon from grip to muzzle.
constexpr int PunchGunPoints=4,PunchStrikers=2+PunchGunPoints;
const char* const punchStrikerName[PunchStrikers]={"right","left","weaponGrip","weaponLow","weaponHigh","weaponMuzzle"};
struct PunchHand{bool valid{},weapon{};float from[3]{},to[3]{},velocity[3]{},speed{};};
struct PunchSample{uint64_t tick{};void* player{};float scale{},head[3]{};PunchHand hand[PunchStrikers];};
std::mutex punchMutex;
PunchSample punchSample; // newest hands, written by the interaction update
void PunchPublish(const PunchSample& s){std::lock_guard lock(punchMutex);punchSample=s;}
void PunchClear(){std::lock_guard lock(punchMutex);punchSample={};}
enum PunchWhy:int{PunchOk=0,PunchNotNpc,PunchDown,PunchExcluded,PunchNotEnemy,PunchProtected,PunchWall,PunchFault};
const char* const punchWhyName[]={"sent","notNpc","alreadyDown","excludedKind","notEnemy","protected","wallBetween","fault"};
struct PunchTarget{unsigned tags{};uint8_t invulnerable{},immortal{};float pool{},health{};int type{};};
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
// health: the character's health object. Fills what it is; sends the hit only if allowed.
// No C++ objects with destructors in here.
int PunchRaw(unsigned char* health,const PunchSample& s,const float* contact,bool weapon,bool send,PunchTarget& out) {
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        if(!instance||instance==s.player)return PunchNotNpc;
        auto* actor=PunchActor(health,instance);
        if(!actor)return PunchNotNpc;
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
        if(!send)return PunchOk;
        alignas(16) unsigned char event[HandPunch::EventSize]{};
        alignas(16) float source[4]{s.head[0],s.head[1],s.head[2],1};
        reinterpret_cast<void*(__thiscall*)(void*,void*,int,int,float,const float*)>(VA(0x62ec80))(
            event,s.player,out.type,HandPunch::Severity,HandPunch::Amount,source);
        *reinterpret_cast<int*>(event+0x60)=HandPunch::CausePhysical;
        *reinterpret_cast<int*>(event+0x64)=out.type;
        reinterpret_cast<void(__cdecl*)(uint32_t,const void*,uint32_t,void*)>(VA(0x8207a0))(
            HandPunch::EventDamage,event,HandPunch::EventSize,instance);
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
// Moves a person by d (world units) the way the game carries a character on a moving
// platform (0x783156 onward). Refused when something solid or a drop is in the way.
enum PushWhy:int{PushMoved=0,PushNotNpc,PushDown,PushExcluded,PushRagdoll,PushWall,PushDrop,PushFault,PushTouch};
const char* const pushWhyName[]={"moved","notNpc","alreadyDown","excludedKind","ragdoll","wall","drop","fault","touching"};
int PushPersonRaw(unsigned char* health,void* player,const float* d,float scale) {
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        if(!instance||instance==player)return PushNotNpc;
        auto* actor=PunchActor(health,instance);
        if(!actor)return PushNotNpc;
        if(PunchIsDown(actor))return PushDown;
        for(int t:HandPunch::ExcludedTags)if(PunchTag(actor,t))return PushExcluded;
        if(*reinterpret_cast<uintptr_t*>(instance+0x294))return PushRagdoll;
        auto* position=reinterpret_cast<float*>(instance+0x20);
        const float length=std::sqrt(d[0]*d[0]+d[1]*d[1]);
        if(!std::isfinite(length)||length<=0||length>.25f*scale)return PushNotNpc;
        // Below the knee and at the waist (a carried rifle is higher), a person's width past
        // where they would end up.
        const float beyond=(length+HandPunch::PersonRadiusMetres*scale)/length;
        for(float h:{.35f,.8f}) {
            const float a[3]{position[0],position[1],position[2]+h*scale};
            const float b[3]{a[0]+d[0]*beyond,a[1]+d[1]*beyond,a[2]};
            if(PunchBlocked(player,instance,a,b))return PushWall;
        }
        const float above[3]{position[0]+d[0],position[1]+d[1],position[2]+.4f*scale};
        const float below[3]{above[0],above[1],position[2]-.35f*scale};
        if(!PunchBlocked(player,instance,above,below))return PushDrop;
        alignas(16) float move[4]{d[0],d[1],0,0};
        for(int i=0;i<2;i++)position[i]+=move[i];
        reinterpret_cast<void(__cdecl*)(void*,const float*)>(VA(0x81f550))(instance,move);
        if(auto* mover=*reinterpret_cast<void**>(actor+0x50))reinterpret_cast<void(__thiscall*)(void*,const float*)>(VA(0x681930))(mover,move);
        auto* stored=reinterpret_cast<float*>(actor+0x110);
        for(int i=0;i<2;i++)stored[i]+=move[i];
        if(auto* proxy=*reinterpret_cast<void**>(instance+0x290))reinterpret_cast<void(__thiscall*)(void*,const float*)>(VA(0x4c50f0))(proxy,move);
        return PushMoved;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return PushFault;}
}
// Asks the game to play one of its own hit reactions on a person being pushed. Every
// character has a table of them (0x7AFEC0 picks from it when a shot lands); this takes the
// entry it would play for a medium shot and makes the same requests, with no damage message, so
// nothing is taken from their health and nobody is told they were attacked.
// direction: the way they are pushed. knock: the table's KnockDown instead, on anyone who may be
// hit. It is asked for by name and not sent as damage, because the game can turn damage of
// that kind (0x10) into a lasting knockout (0x6690D9..0x6691E1), and did every time on 4f7071f.
enum ReactWhy:int{ReactAsked=0,ReactNoAi,ReactProtected,ReactOtherKind,ReactNoTable,ReactNone,ReactBusy,ReactFault,ReactWall};
const char* const reactWhyName[]={"asked","noAi","protected","otherKind","noTable","noSuitableReaction","alreadyReacting","fault","wallBetween"};
struct ReactInfo{char name[48]{};int type{},severity{};bool interrupt{},playing{};float angle{};unsigned entries{};};
char reactList[1400]{}; // names in the last table read, for the log only
int ReactRaw(unsigned char* health,void* player,const float* direction,ReactInfo& out,bool knock,const float* head,const float* contact) {
    __try {
        reactList[0]=0;
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        if(!instance||instance==player)return ReactNoAi;
        auto* actor=PunchActor(health,instance);
        if(!actor||PunchIsDown(actor)||*reinterpret_cast<uintptr_t*>(instance+0x294))return ReactNoAi;
        for(int t:HandPunch::ExcludedTags)if(PunchTag(actor,t))return ReactProtected;
        unsigned bits=0;
        if(PunchTag(actor,HandPunch::TagCivilian))bits|=1u<<HandPunch::TagCivilian;
        if(PunchTag(actor,HandPunch::TagEnemy))bits|=1u<<HandPunch::TagEnemy;
        if(knock?HandPunch::KindOf(bits,handPunchCivilians)!=HandPunch::KindAllowed:
            !HandPunch::CanStagger(bits,*reinterpret_cast<float*>(health+0x5c)))return ReactOtherKind;
        if(health[0x88]||health[0x89])return ReactProtected; // the story may be using them
        if(knock&&PunchBlocked(player,instance,head,contact))return ReactWall;
        auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
        if(!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor)return ReactNoAi;
        auto* table=*reinterpret_cast<uintptr_t**>(ai);
        if(table[0x68/4]!=VA(0x7afec0)||table[0x58/4]!=VA(0x7aee60))return ReactOtherKind;
        auto* data=*reinterpret_cast<unsigned char**>(instance+0x4c);
        if(!data||*reinterpret_cast<unsigned char**>(actor+0x40)!=instance)return ReactNoTable;
        const unsigned count=*reinterpret_cast<unsigned*>(data+0x490);
        auto* entry=*reinterpret_cast<unsigned char**>(data+0x494);
        if(!entry||!count||count>256)return ReactNoTable;
        out.entries=count;
        int best=0;const unsigned char* pick=nullptr;const char* pickName=nullptr;
        size_t used=0;
        for(unsigned i=0;i<count;i++,entry+=0x14) {
            auto* action=*reinterpret_cast<const char***>(entry+8);
            const char* name=action?*action:nullptr;
            if(!name)continue;
            size_t length=0;while(length<47&&name[length]>=32&&name[length]<127)++length;
            if(!length||name[length])continue;
            if(handPunchLog&&used+length+48<sizeof(reactList)) {
                const int wrote=sprintf_s(reactList+used,sizeof(reactList)-used," %s(%d/%d%s%s%s)",name,*reinterpret_cast<const int*>(entry),
                    *reinterpret_cast<const int*>(entry+4),entry[0x10]?" anyType":"",entry[0x11]?" anySev":"",entry[0x12]?" lets go":"");
                if(wrote>0)used+=size_t(wrote);
            }
            const int score=knock?int(HandPunch::IsKnockDown(name)):HandPunch::ReactionScore(name);
            if(score>best){best=score;pick=entry;pickName=name;}
        }
        if(!pick)return ReactNone;
        strcpy_s(out.name,pickName);
        out.type=*reinterpret_cast<const int*>(pick);out.severity=*reinterpret_cast<const int*>(pick+4);
        // Byte 0x12 set: the game has them let go of what they are doing first (0x7AFF56). It is not
        // set for the stagger, but letting go there too is how that was tried and liked.
        out.interrupt=!knock||pick[0x12];
        uint32_t hash[2]{};
        reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,pickName);
        auto isPlaying=reinterpret_cast<bool(__thiscall*)(void*,void*)>(VA(0x780520));
        if(isPlaying(actor,hash))return ReactBusy;
        // Where it comes from, in their own frame, as 0x668AFC..0x668BCF works it out.
        alignas(16) float turn[4]{},local[4]{};
        alignas(16) float from[4]{-direction[0],-direction[1],0,1};
        reinterpret_cast<void*(__thiscall*)(void*,float*)>(VA(0x607150))(instance,turn);
        for(int i=0;i<3;i++)turn[i]=-turn[i];
        auto* turned=reinterpret_cast<const float*(__thiscall*)(void*,float*,const float*)>(VA(0x4cecb0))(turn,local,from);
        out.angle=std::atan2(turned[0],-turned[1])*57.29578f;
        if(!std::isfinite(out.angle))return ReactNone;
        *reinterpret_cast<float*>(health+0x70)=out.angle;
        if(!pick[0x11])*reinterpret_cast<int*>(health+0x34)=out.severity;
        if(!pick[0x10])*reinterpret_cast<int*>(health+0x3c)=out.type;
        if(out.interrupt)reinterpret_cast<void(__thiscall*)(void*)>(VA(0x7aee60))(ai);
        reinterpret_cast<int(__thiscall*)(void*,void*,int)>(VA(0x7aecf0))(ai,hash,0);
        // Have them think again afterwards, as the game does after a hit.
        reinterpret_cast<void(__thiscall*)(void*,int,int)>(VA(0x78cd20))(ai,0,1);
        out.playing=isPlaying(actor,hash);
        return ReactAsked;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return ReactFault;}
}
// A bystander the game fixes in place: it gives them no walking and no idle, only the pose
// their own spot has them in. Actor +0x144, read by virtual +0x40 (0x785640).
bool FixedBystander(unsigned char* actor) {
    return (*reinterpret_cast<uintptr_t**>(actor))[0x40/4]==VA(0x785640)&&actor[0x144]!=0;
}
// How a knockdown is going, for the log.
struct KnockState{bool falling{},rising{},dead{},out{},ragdoll{},idle{},occupied{},fixed{},plan{},poseOn{},posePaused{};int poses{-1};char goal[40]{};float elapsed{},length{};};
bool KnockRaw(unsigned char* health,KnockState& out) {
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        auto* actor=instance?PunchActor(health,instance):nullptr;
        if(!actor)return false;
        auto isPlaying=reinterpret_cast<bool(__thiscall*)(void*,void*)>(VA(0x780520));
        uint32_t hash[2]{};
        reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,"KnockDown");
        out.falling=isPlaying(actor,hash);
        reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,"KnockDown_GetUp");
        out.rising=isPlaying(actor,hash);
        uint32_t other[2]{};
        reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(other,"Idle");
        out.idle=isPlaying(actor,other);
        reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(other,"Occupation");
        out.occupied=isPlaying(actor,other);
        out.dead=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea20))(actor);
        out.out=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea50))(actor);
        out.ragdoll=*reinterpret_cast<uintptr_t*>(instance+0x294)!=0;
        out.fixed=FixedBystander(actor);
        auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
        if(ai&&*reinterpret_cast<unsigned char**>(ai+0x88)==actor) {
            // Their goal, whether there is a plan for it, and the standing pose's own state.
            if(auto* goal=*reinterpret_cast<const char***>(ai+0xd4))if(const char* name=*goal)
                for(int i=0;i<39&&name[i]>=32&&name[i]<127;i++)out.goal[i]=name[i];
            out.plan=*reinterpret_cast<uintptr_t*>(ai+0xdc)!=0;
            if(auto* pose=*reinterpret_cast<unsigned char**>(ai+0x2b8)) {
                out.poseOn=pose[0x54]!=0;out.posePaused=pose[0x56]!=0;
                if(auto* list=*reinterpret_cast<unsigned char**>(pose+0x10))out.poses=*reinterpret_cast<int*>(list+0x1c);
            }
        }
        // How far through: the game's own timer and limit for the action (0x655DB4).
        if(out.rising)if(auto* doing=*reinterpret_cast<unsigned char**>(actor+0x48))
            for(int i=0;i<5;i++) {
                auto* slot=doing+0xc+i*0x2c;
                if(*reinterpret_cast<uint32_t*>(slot+0xc)!=hash[0])continue;
                out.elapsed=*reinterpret_cast<float*>(slot+0x28);out.length=*reinterpret_cast<float*>(slot+0x20);
            }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Hands someone who has got up back to their own behaviour: let go of everything, which the
// game ends by asking for Idle (0x655B16), then choose what to do at once, even if it is what
// they were doing before (AI +0x252). Ending the get-up alone (c28f1ed) left them doing
// nothing at all, and with nothing playing a body has no pose. A fixed bystander gets no Idle
// (0x655B10) and keeps a goal the AI will not restart (0x78CD70), so the goal is dropped as
// the game drops one (0x79B4A0) and their pose stopped if it counts as on, and the AI sets
// both up again as it did to begin with.
bool GetUpDoneRaw(unsigned char* health,bool letGo) {
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        auto* actor=instance?PunchActor(health,instance):nullptr;
        if(!actor||PunchIsDown(actor)||*reinterpret_cast<uintptr_t*>(instance+0x294))return false;
        auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
        if(!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor)return false;
        auto* table=*reinterpret_cast<uintptr_t**>(ai);
        if(table[0x58/4]!=VA(0x7aee60))return false;
        if(FixedBystander(actor)) {
            reinterpret_cast<void(__thiscall*)(void*,int)>(VA(0x79b4a0))(ai,2);
            auto* pose=*reinterpret_cast<unsigned char**>(ai+0x2b8);
            if(pose&&(pose[0x54]||pose[0x56]))reinterpret_cast<void(__thiscall*)(void*)>(VA(0x651fb0))(pose);
        }
        else letGo=true;
        if(letGo)reinterpret_cast<void(__thiscall*)(void*)>(VA(0x7aee60))(ai);
        reinterpret_cast<void(__thiscall*)(void*,int,int)>(VA(0x78cd20))(ai,1,1);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Tells the person they were touched, exactly as when the player's body bumps into them
// (0x689C74): the game decides what they make of it.
struct TouchEvent{int kind,zero;unsigned char hidden,pad[3];void* who;};
bool TouchRaw(void* player,void* instance) {
    __try {
        auto* actor=reinterpret_cast<uintptr_t**(__cdecl*)(void*)>(VA(0x77f9c0))(player);
        TouchEvent event{0x2b,0,0,{},player};
        if(actor)event.hidden=reinterpret_cast<unsigned char(__thiscall*)(void*)>((*actor)[0xa8/4])(actor);
        reinterpret_cast<void(__cdecl*)(uint32_t,const void*,void*)>(VA(0x820600))(0xa6,&event,instance);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Asks them to walk away from the player, the way their own AI does (0x7976E0). The game
// refuses when they are doing something it does not let go of. stepping: they are doing it.
enum StepWhy:int{StepAsked=0,StepNoAi,StepProtected,StepAlready,StepFault,StepNoLegs};
const char* const stepWhyName[]={"asked","noAi","protected","already","fault","cannotWalk"};
int StepRaw(unsigned char* health,void* player,float scale,bool ask,bool& stepping) {
    stepping=false;
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        if(!instance||instance==player||!player)return StepNoAi;
        auto* actor=PunchActor(health,instance);
        if(!actor||PunchIsDown(actor)||*reinterpret_cast<uintptr_t*>(instance+0x294))return StepNoAi;
        auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
        if(!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor)return StepNoAi;
        // The game gives some people no movement system at all (0x784873); they never walk.
        if(!*reinterpret_cast<void**>(actor+0x50))return StepNoLegs;
        alignas(16) unsigned char message[0x30]{};
        reinterpret_cast<void*(__thiscall*)(void*)>(VA(0x67c6c0))(message);
        auto isPlaying=reinterpret_cast<bool(__thiscall*)(void*,void*)>(VA(0x780520));
        stepping=isPlaying(actor,message+8);
        if(stepping)return StepAlready;
        if(!ask)return StepNoAi;
        for(int t:HandPunch::ExcludedTags)if(PunchTag(actor,t))return StepProtected;
        if(health[0x88]||health[0x89])return StepProtected; // the story may be using them
        auto* at=reinterpret_cast<const float*>(instance+0x20);
        auto* me=reinterpret_cast<const float*>(static_cast<unsigned char*>(player)+0x20);
        const float x=at[0]-me[0],y=at[1]-me[1];
        const float away=HandPunch::StepDistance(std::sqrt(x*x+y*y)/scale)*scale;
        if(!std::isfinite(away))return StepNoAi;
        *reinterpret_cast<void**>(message+0x10)=player;
        *reinterpret_cast<float*>(message+0x1c)=away;
        *reinterpret_cast<float*>(message+0x20)=away+2.f*scale;
        // Let go of what they are doing first, as the game does for a hit (0x7AFF5C).
        auto* table=*reinterpret_cast<uintptr_t**>(ai);
        if(table[0x58/4]!=VA(0x7aee60))return StepNoAi;
        reinterpret_cast<void(__thiscall*)(void*)>(VA(0x7aee60))(ai);
        reinterpret_cast<void(__thiscall*)(void*,void*)>(VA(0x78c1d0))(ai,message);
        stepping=isPlaying(actor,message+8);
        return StepAsked;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return StepFault;}
}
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
// A person being pushed: keeps moving for PushHoldMs after a contact.
struct PushPerson{uintptr_t instance{};uint64_t contact{},logged{};float velocity[2]{},start[3]{};int striker{},lastWhy{},reports{2};float moved{},hand{};HandPunch::Contact touch[2];uint64_t reacted{},refused{},stepped{},steppedReport{},shoved{};bool stepping{};int knockReports{8};float peak[2]{},contactAt[3]{};};
PushPerson pushPeople[8]{};
unsigned pushPeopleNext{};
// Someone knocked down, until they are up again. Addresses are only compared, as above.
struct KnockPerson{uintptr_t instance{};uint64_t shoved{},rising{},standing{},tried{},up{};int tries{},points{};float before{};};
KnockPerson knockPeople[8]{};
unsigned knockPeopleNext{};
void FollowKnockDown(unsigned char* health,uintptr_t instance,const float* foot,float scale,uint64_t now) {
    for(auto& k:knockPeople) {
        if(k.instance!=instance)continue;
        if(now>k.shoved+HandPunch::GetUpForgetMs) {
            HandPunchLine("getUp person=%08X result=gaveUp tries=%d rose=%d",unsigned(instance),k.tries,int(k.rising!=0));
            k={};return;
        }
        KnockState state;
        if(!KnockRaw(health,state))return;
        if(state.dead||state.out) {
            HandPunchLine("getUp person=%08X result=%s",unsigned(instance),state.dead?"DEAD":"OUT");
            k={};return;
        }
        static float points[HandPunch::MaxBones*3];
        float top{};
        const int found=scale>0?PunchBones(instance,foot,scale,points,top):0;
        const bool lost=scale>0&&HandPunch::LostPose(found,k.points);
        const auto height=scale>0?HandPunch::MeanHeight(points,found,foot[2],scale):0.f;
        const int percent=k.before>0?int(height*100/k.before):0;
        if(k.up) {
            const bool again=state.fixed?!state.occupied&&!state.idle:lost;
            if(again&&k.tries<HandPunch::GetUpTries&&now>=k.tried+(state.fixed?HandPunch::FixedUpAgainMs:HandPunch::GetUpAgainMs)) {
                k.tried=k.up=now;++k.tries;
                const bool asked=GetUpDoneRaw(health,false);
                HandPunchLine("getUp person=%08X again: heightPercent=%d points=%d of %d idle=%d occupied=%d goal=%s plan=%d poseOn=%d paused=%d poses=%d handBack=%s try=%d",
                    unsigned(instance),percent,found,k.points,int(state.idle),int(state.occupied),state.goal,int(state.plan),int(state.poseOn),
                    int(state.posePaused),state.poses,asked?"asked":"refused",k.tries);
                return;
            }
            if(now<k.up+3000)return;
            HandPunchLine("getUp person=%08X result=after3s heightPercent=%d points=%d of %d idle=%d occupied=%d goal=%s plan=%d poseOn=%d paused=%d poses=%d",
                unsigned(instance),percent,found,k.points,int(state.idle),int(state.occupied),state.goal,int(state.plan),int(state.poseOn),
                int(state.posePaused),state.poses);
            k={};return;
        }
        if(state.rising) {
            if(!k.rising)k.rising=now;
            if(!HandPunch::Stands(height,k.before))k.standing=0;
            else if(!k.standing)k.standing=now;
            const bool over=state.fixed?HandPunch::FixedOver(k.rising,now,lost):HandPunch::GetUpOver(k.standing,k.rising,now,lost);
            if(k.tries<HandPunch::GetUpTries&&over&&now>=k.tried+(state.fixed?HandPunch::FixedAgainMs:HandPunch::GetUpAgainMs)) {
                k.tried=now;++k.tries;
                const bool asked=GetUpDoneRaw(health,HandPunch::FixedLetGo(lost,state.elapsed));
                HandPunchLine("getUp person=%08X risingMs=%llu heightPercent=%d beforeCm=%.0f standing=%d points=%d of %d gameSeconds=%.2f fixed=%d goal=%s plan=%d poseOn=%d paused=%d poses=%d handBack=%s try=%d",
                    unsigned(instance),now-k.rising,percent,k.before*100,int(k.standing!=0),found,k.points,state.elapsed,int(state.fixed),state.goal,int(state.plan),
                    int(state.poseOn),int(state.posePaused),state.poses,asked?"asked":"refused",k.tries);
            }
        }
        else if(k.rising&&!state.falling) {
            HandPunchLine("getUp person=%08X result=up shovedMs=%llu risingMs=%llu heightPercent=%d idle=%d occupied=%d goal=%s plan=%d poseOn=%d poses=%d tries=%d",unsigned(instance),
                now-k.shoved,now-k.rising,percent,int(state.idle),int(state.occupied),state.goal,int(state.plan),int(state.poseOn),state.poses,k.tries);
            k.up=now;
        }
        return;
    }
}
void PunchCharacter(uintptr_t health,float dt) {
    PunchSample s;
    {std::lock_guard lock(punchMutex);s=punchSample;}
    const auto now=GetTickCount64();
    auto* raw=reinterpret_cast<unsigned char*>(health);
    uintptr_t instance{};float foot[3]{};
    if(!ReadSprintMemory(health+8,&instance,sizeof(instance))||!instance||instance==reinterpret_cast<uintptr_t>(s.player)||
       !ReadSprintMemory(instance+0x20,foot,sizeof(foot))||!HandPunch::Finite(foot))return;
    FollowKnockDown(raw,instance,foot,s.scale,now);
    PunchRecent* recent=nullptr;
    for(auto& r:punchRecent)if(r.instance==instance)recent=&r;
    if(recent&&recent->reports<2&&now>=recent->tick+(recent->reports?1500u:300u)) {
        ++recent->reports;
        float pool{},left{};int pending{};
        if(ReadSprintMemory(health+0x58,&pool,4)&&ReadSprintMemory(health+0x5c,&left,4)&&ReadSprintMemory(health+0xa8,&pending,4))
            HandPunchLine("after %llu ms: person=%08X knockoutPool=%.1f health=%.1f state=%s pending=%d",now-recent->tick,
                unsigned(instance),pool,left,left<=0?"DEAD":pool<=0?"OUT":"stillUp",pending);
    }
    if(punchMiss.instance==instance&&now>=punchMiss.tick+150) {
        const auto m=punchMiss;punchMiss={};
        PunchTarget t;
        const int why=handPunchLog?PunchRaw(raw,s,s.head,false,false,t):0;
        HandPunchLine("miss with=%s reason=%s fastestMS=%.2f closestCm=%.0f to=%s heightCm=%.0f person=%08X would=%s kindBits=%04X",
            punchStrikerName[m.striker],m.why==HandPunch::Hit?"tooSlow":HandPunch::HitName(m.why),m.speed,m.distance*100,
            m.body?"body":"position",m.height*100,unsigned(instance),punchWhyName[why],t.tags);
    }
    PushPerson* pushing=nullptr;
    for(auto& p:pushPeople)if(p.instance==instance)pushing=&p;
    if(pushing&&pushing->reports<2&&now>=pushing->contact+(pushing->reports?3000u:1000u)) {
        ++pushing->reports;
        const float x=foot[0]-pushing->start[0],y=foot[1]-pushing->start[1];
        HandPunchLine("pushed %llu ms ago: person=%08X pushedCm=%.0f nowFromStartCm=%.0f last=%s",now-pushing->contact,unsigned(instance),
            s.scale>0?pushing->moved*100/s.scale:0.f,s.scale>0?std::sqrt(x*x+y*y)*100/s.scale:0.f,pushWhyName[pushing->lastWhy]);
    }
    static constexpr uint64_t knockTimes[]{250,750,1500,3000,5000,8000};
    if(handPunchLog&&handPushKnock&&pushing&&pushing->knockReports<6&&pushing->shoved&&s.scale>0&&now>=pushing->shoved+knockTimes[pushing->knockReports]) {
        ++pushing->knockReports;
        static float bonesNow[HandPunch::MaxBones*3];
        float top{};const int found=PunchBones(instance,foot,s.scale,bonesNow,top);
        KnockState k;const bool known=KnockRaw(raw,k);
        const float x=foot[0]-pushing->start[0],y=foot[1]-pushing->start[1];
        HandPunchLine("shoved %llu ms ago: person=%08X known=%d playing=%s topBoneCm=%.0f bones=%d state=%s ragdoll=%d nowFromStartCm=%.0f",
            now-pushing->shoved,unsigned(instance),int(known),k.falling?"KnockDown":k.rising?"KnockDown_GetUp":"neither",top*100,found,
            k.dead?"DEAD":k.out?"OUT":"awake",int(k.ragdoll),std::sqrt(x*x+y*y)*100/s.scale);
    }
    if(pushing&&pushing->steppedReport&&now>=pushing->steppedReport) {
        pushing->steppedReport=0;
        bool walking=false;
        if(handPushStep&&s.scale>0)StepRaw(raw,s.player,s.scale,false,walking);
        const float x=foot[0]-pushing->start[0],y=foot[1]-pushing->start[1];
        HandPunchLine("step after 300 ms: person=%08X walking=%d nowFromStartCm=%.0f",unsigned(instance),int(walking),
            s.scale>0?std::sqrt(x*x+y*y)*100/s.scale:0.f);
    }
    if(!s.tick||now<s.tick||now-s.tick>HandPunch::SampleAgeMs||!s.player||s.scale<=0)return;
    // Is any striker near enough for the bones to matter?
    bool close{};
    for(const auto& h:s.hand)if(h.valid) {
        const float x=h.to[0]-foot[0],y=h.to[1]-foot[1],r=(HandPunch::BodyMetres)*s.scale;
        if(x*x+y*y<r*r)close=true;
    }
    if(!close)return;
    static float bones[HandPunch::MaxBones*3];
    float highest{};
    const int count=handPunchBody||handPushPeople?PunchBones(instance,foot,s.scale,bones,highest):0;
    static uint64_t handLast[PunchStrikers]{};
    bool struck=false;
    for(int i=0;i<PunchStrikers&&!struck;i++) {
        const auto& h=s.hand[i];
        if(!h.valid||!(h.weapon?weaponHit:handPunch)||h.speed<handPunchSpeed*.6f)continue;
        float contact[3]{},distance{},height{},bodyContact[3]{},bodyDistance{};
        int hit=HandPunch::Reaches(h.from,h.to,foot,s.scale,handPunchReach,contact,&distance,&height);
        if(hit==HandPunch::BadInput)continue;
        bool body=false;
        if(hit!=HandPunch::Hit&&handPunchBody&&count>0) {
            const int b=HandPunch::ReachesBones(h.from,h.to,bones,count,s.scale,HandPunch::BoneReachMetres,bodyContact,&bodyDistance);
            if(b!=HandPunch::BadInput) {
                body=true;hit=b;distance=bodyDistance;height=(bodyContact[2]-foot[2])/s.scale;
                memcpy(contact,bodyContact,sizeof(contact));
            }
        }
        const bool fast=h.speed>=handPunchSpeed;
        if(hit!=HandPunch::Hit||!fast) {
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
        if(now<handLast[i]+HandPunch::HandAgainMs||(recent&&now<recent->tick+HandPunch::AgainMs))continue;
        if(pushing&&pushing->touch[HandPunch::SideOf(i)].Pushing(now)) {
            if(now>=pushing->refused+500) {
                pushing->refused=now;
                HandPunchLine("held with=%s speedMS=%.2f person=%08X contactMs=%llu: pushing, not a hit",punchStrikerName[i],h.speed,
                    unsigned(instance),pushing->touch[HandPunch::SideOf(i)].Held());
            }
            continue;
        }
        PunchTarget t;
        const int why=PunchRaw(raw,s,contact,h.weapon,true,t);
        // Every point of the weapon is one weapon.
        for(int k=h.weapon?2:i;k<(h.weapon?PunchStrikers:i+1);k++)handLast[k]=now;
        struck=true;
        if(why==PunchOk) {
            if(!recent)recent=&punchRecent[punchRecentNext++%8];
            recent->instance=instance;recent->tick=now;recent->reports=0;
            if(punchMiss.instance==instance)punchMiss={};
        }
        HandPunchLine("hit with=%s result=%s type=%s speedMS=%.2f distanceCm=%.0f to=%s heightCm=%.0f person=%08X kindBits=%04X invulnerable=%d immortal=%d pool=%.1f health=%.1f topBoneCm=%.0f",
            punchStrikerName[i],punchWhyName[why],t.type==HandPunch::TypeLethal?"lethal":"knockout",h.speed,distance*100,body?"body":"position",
            height*100,unsigned(instance),t.tags,int(t.invulnerable),int(t.immortal),t.pool,t.health,highest*100);
        if(why==PunchFault){
            handPunchReady=false;PunchClear();
            HandPunchLine("fault: touching people turned off for this launch");
            return;
        }
    }
    if(!handPushPeople||struck||(recent&&now<recent->tick+HandPunch::AgainMs))return;
    // Gentle contact: a touching hand slower than a swing moves a standing person aside.
    if(count>0&&highest>=HandPunch::StandingMetres)for(int i=0;i<PunchStrikers;i++) {
        const auto& h=s.hand[i];
        if(!h.valid||h.speed>=handPunchSpeed)continue;
        float contact[3]{},distance{},velocity[3]{};
        const int hit=HandPunch::ReachesBones(h.from,h.to,bones,count,s.scale,HandPunch::PushReachMetres,contact,&distance);
        if(hit!=HandPunch::Hit&&hit!=HandPunch::NotToward)continue;
        if(!HandPunch::PushVelocity(h.from,h.velocity,foot,s.scale,handPushPeopleSpeed,velocity))continue;
        if(!pushing||now>pushing->contact+4000) {
            // Someone shoved is remembered, so the next one waits its turn.
            const uint64_t shoved=pushing?pushing->shoved:0;const int reports=pushing?pushing->knockReports:8;
            if(!pushing)pushing=&pushPeople[pushPeopleNext++%8];
            *pushing={};pushing->instance=instance;memcpy(pushing->start,foot,sizeof(foot));
            pushing->shoved=shoved;pushing->knockReports=reports;
        }
        const int side=HandPunch::SideOf(i);
        pushing->touch[side].Touch(now);pushing->hand=h.speed;
        if(pushing->touch[side].start==now)pushing->peak[side]=0;
        pushing->peak[side]=std::max(pushing->peak[side],h.speed);
        memcpy(pushing->contactAt,contact,sizeof(contact));
        pushing->contact=now;pushing->reports=0;pushing->striker=i;
        for(int j=0;j<2;j++)pushing->velocity[j]=velocity[j];
        break;
    }
    if(!pushing||pushing->instance!=instance||now>pushing->contact+HandPunch::PushHoldMs||dt>.1f)return;
    const float move[3]{pushing->velocity[0]*dt,pushing->velocity[1]*dt,0};
    const int touchSide=HandPunch::SideOf(pushing->striker);
    // A firm shove, once for each contact; nothing else is asked of them along with it.
    if(handPushKnock&&HandPunch::Shoves(pushing->touch[touchSide],pushing->peak[touchSide],handShoveSpeed,pushing->shoved,now)) {
        pushing->shoved=now;pushing->reacted=now+HandPunch::ShoveAgainMs;
        ReactInfo r;
        KnockState was;
        if(handPunchLog)KnockRaw(raw,was);
        const int why=ReactRaw(raw,s.player,move,r,true,s.head,pushing->contactAt);
        pushing->knockReports=why==ReactAsked?0:8;
        if(why==ReactAsked) {
            KnockPerson* k=nullptr;
            for(auto& p:knockPeople)if(p.instance==instance)k=&p;
            if(!k)for(auto& p:knockPeople)if(!p.instance)k=&p;
            if(!k)k=&knockPeople[knockPeopleNext++%8];
            *k={};k->instance=instance;k->shoved=now;
            k->before=HandPunch::MeanHeight(bones,count,foot[2],s.scale);k->points=count;
        }
        if(why!=ReactAsked)pushing->reacted=0;
        const float peak=pushing->peak[touchSide];
        pushing->peak[touchSide]=0; // a hand left there has to shove again
        HandPunchLine("shove with=%s result=%s reaction=%s letsGo=%d playing=%d angle=%.0f person=%08X peakMS=%.2f contactMs=%llu wasIdle=%d wasOccupied=%d fixed=%d goal=%s plan=%d poseOn=%d poses=%d",
            punchStrikerName[pushing->striker],reactWhyName[why],r.name,int(r.interrupt),int(r.playing),r.angle,unsigned(instance),
            peak,pushing->touch[touchSide].Held(),int(was.idle),int(was.occupied),
            int(was.fixed),was.goal,int(was.plan),int(was.poseOn),was.poses);
        if(why==ReactFault){handPushKnock=false;HandPunchLine("fault: knocking down turned off for this launch");}
        if(why==ReactAsked)return;
    }
    // Nothing more until a knockdown has had time to play.
    if(pushing->shoved&&now<pushing->shoved+HandPunch::ShoveAgainMs&&pushing->knockReports<8)return;
    const bool real=HandPunch::Notices(pushing->touch[touchSide])||
        HandPunch::Stumbles(pushing->touch[touchSide],handPushSlide?pushing->hand:0.f,pushing->moved/s.scale);
    if(handPushStep) {
        const bool ask=real&&now>=pushing->stepped+HandPunch::StepAgainMs;
        const int why=StepRaw(raw,s.player,s.scale,ask,pushing->stepping);
        if(ask) {
            pushing->stepped=now;pushing->steppedReport=now+300;
            HandPunchLine("step result=%s stepping=%d person=%08X handMS=%.2f pushedCm=%.0f",stepWhyName[why],int(pushing->stepping),
                unsigned(instance),pushing->hand,pushing->moved*100/s.scale);
        }
        if(why==StepFault){handPushStep=false;pushing->stepping=false;HandPunchLine("fault: walking away turned off for this launch");}
    }
    // Feet that are walking them out of the way do not also need sliding.
    if(!pushing->stepping)pushing->lastWhy=handPushSlide?PushPersonRaw(raw,s.player,move,s.scale):PushTouch;
    if(!pushing->stepping&&pushing->lastWhy==PushMoved)pushing->moved+=std::sqrt(move[0]*move[0]+move[1]*move[1]);
    if(handPushReact&&pushing->lastWhy!=PushFault&&now>=pushing->reacted+HandPunch::ReactAgainMs&&real) {
        pushing->reacted=now;
        const bool told=TouchRaw(s.player,reinterpret_cast<void*>(instance));
        if(!told){handPushReact=false;HandPunchLine("fault: noticing a push turned off for this launch");}
        ReactInfo r;
        const int why=ReactRaw(raw,s.player,move,r,false,nullptr,nullptr);
        HandPunchLine("react result=%s reaction=%s type=%d severity=%d interrupt=%d playing=%d angle=%.0f person=%08X handMS=%.2f pushedCm=%.0f",
            reactWhyName[why],r.name,r.type,r.severity,int(r.interrupt),int(r.playing),r.angle,unsigned(instance),pushing->hand,pushing->moved*100/s.scale);
        static unsigned listed{};
        static char last[sizeof(reactList)]{};
        if(handPunchLog&&listed<6&&reactList[0]&&strcmp(last,reactList)) {
            ++listed;strcpy_s(last,reactList);
            HandPunchLine("reactions person=%08X count=%u:%s",unsigned(instance),r.entries,reactList);
        }
        if(why==ReactFault){handPushReact=false;HandPunchLine("fault: stumbling turned off for this launch");}
    }
    if(handPunchLog&&now>=pushing->logged+300) {
        pushing->logged=now;
        HandPunchLine("push with=%s result=%s speedMS=%.2f person=%08X topBoneCm=%.0f bones=%d",punchStrikerName[pushing->striker],pushWhyName[pushing->lastWhy],
            std::sqrt(pushing->velocity[0]*pushing->velocity[0]+pushing->velocity[1]*pushing->velocity[1])/s.scale,unsigned(instance),highest*100,count);
    }
    if(pushing->lastWhy==PushFault){
        handPushPeople=false;
        HandPunchLine("fault: pushing people turned off for this launch");
    }
}
void __fastcall HealthUpdateHook(void* self,void*,float dt) {
    originalHealthUpdate(self,dt);
    if(handPunchReady&&self&&dt>0)PunchCharacter(reinterpret_cast<uintptr_t>(self),dt);
}
bool InstallHandPunch() {
    const char* result="on";
    auto target=reinterpret_cast<void*>(VA(0x6694e0));
    const auto differs=HandPunch::Differs(base),reactDiffers=HandPunch::ReactDiffers(base);
    if(reactDiffers)handPushReact=handPushStep=handPushKnock=false;
    if(differs)result="off:gameCodeDiffers";
    else if(MH_CreateHook(target,(void*)&HealthUpdateHook,(void**)&originalHealthUpdate)!=MH_OK)result="off:hookFailed";
    else if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);result="off:hookNotEnabled";}
    HandPunchLine("startup touching=%s punch=%d civilians=%d body=%d weaponHit=%d lethal=%d weaponPush=%d pushPeople=%d react=%d step=%d slide=%d knockDown=%d shoveMS=%.2f speedMS=%.2f reachCm=%.0f pushMS=%.2f base=%08X differs=%06X reactDiffers=%06X",
        result,int(handPunch),int(handPunchCivilians),int(handPunchBody),int(weaponHit),int(weaponHitLethal),int(weaponPush),int(handPushPeople),int(handPushReact),int(handPushStep),int(handPushSlide),int(handPushKnock),handShoveSpeed,
        handPunchSpeed,handPunchReach*100,handPushPeopleSpeed,unsigned(base),unsigned(differs),unsigned(reactDiffers));
    return !strcmp(result,"on");
}
// Every 5 s in the log: whether the hands could touch at all, and how fast they moved.
void PunchSummary(uint64_t now,const char* blockedBy,float right,float left,float muzzle) {
    static uint64_t start{};static unsigned updates{},usable{};static float top[3]{};static const char* lastBlock="nothing";
    ++updates;if(blockedBy)lastBlock=blockedBy;else ++usable;
    const float now3[3]{right,left,muzzle};
    for(int i=0;i<3;i++)top[i]=std::max(top[i],now3[i]);
    if(!start)start=now;
    if(now<start+5000)return;
    HandPunchLine("summary updates=%u usable=%u lastBlockedBy=%s topSpeedMS right=%.2f left=%.2f muzzle=%.2f",updates,usable,lastBlock,top[0],top[1],top[2]);
    start=now;updates=usable=0;for(auto& t:top)t=0;lastBlock="nothing";
}
