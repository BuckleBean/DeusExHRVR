// Included after PunchBones. No damage message, goal reset, occupation stop,
// saved bone palettes, or raw restoration of engine-owned activity pointers.
struct TemporaryKnockdown {
    uintptr_t instance{},actor{},health{},world{},occupation{},context{};
    uint32_t id{};
    float scale{},before{},healthBefore{},poolBefore{};int bones{},reports{};
    bool occupied{};
    // After the get-up: 1 = routine asked to start again, 2 = rebuilt from its setup.
    int stage{},tries{};float checkAt{};
    // The routine is queued once the get-up starts (mode 1) and the get-up left to finish on
    // its own. Log of the hand-back: every 250 ms late in the get-up, every frame for 0.5 s after.
    bool queued{},endSeen{};float traceUntil{},nextTrace{};
    float queuedAt[3]{};bool hasQueuedAt{};
    // HandKnockdownStayPut: the routine's "move to its spot on start" byte (context +0xB8),
    // switched off for this person while the routine restarts, and its value to put back.
    bool spotOff{};unsigned char spotWas{};
    // HandKnockdownMidEnd: get-up ended by the mod once they stand steady (not cancelled).
    HandKnockdown::Standing standing;float lateUpright{};bool midEnded{};
    HandKnockdown::Recovery recovery;
};
TemporaryKnockdown temporaryKnockdowns[16]{};
// Puts back the routine's move-to-spot byte, only while the same routine context is still
// this person's (r.context, checked through the occupation component).
void KnockdownSpotBack(TemporaryKnockdown& r,const char* why) {
    if(!r.spotOff)return;
    r.spotOff=false;
    __try {
        auto* occupation=reinterpret_cast<unsigned char*>(r.occupation);
        auto* context=occupation?*reinterpret_cast<unsigned char**>(occupation+0x10):nullptr;
        if(context&&reinterpret_cast<uintptr_t>(context)==r.context) {
            context[0xb8]=r.spotWas;
            HandPunchLine("temporary-knockdown person=%08X routine spot move restored (%s)",unsigned(r.instance),why);
        } else HandPunchLine("temporary-knockdown person=%08X routine spot move not restored: routine changed (%s)",unsigned(r.instance),why);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        HandPunchLine("temporary-knockdown person=%08X routine spot move not restored: unreadable (%s)",unsigned(r.instance),why);
    }
}
bool TemporaryKnockdownBusy(uintptr_t instance) {
    for(const auto& r:temporaryKnockdowns)if(r.instance==instance)return true;
    return false;
}
// Each person's routine as the game first set it up (0x6526E0), so it can be rebuilt.
std::mutex occupationSetupMutex;
HandKnockdown::Setups occupationSetups;
using OccupationFill=bool(__thiscall*)(void*,const void*,uint32_t,const float*,const float*,uint32_t);
OccupationFill originalOccupationFill{};
// The two vectors are read as the game passed them; false if they cannot be read.
bool CopySetupVectors(const float* a,const float* b,float* toA,float* toB) {
    __try{if(a)memcpy(toA,a,16);if(b)memcpy(toB,b,16);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool __fastcall OccupationFillHook(void* component,void*,const void* data,uint32_t a2,const float* a,const float* b,uint32_t a5) {
    const bool ok=originalOccupationFill(component,data,a2,a,b,a5);
    if(ok) {
        HandKnockdown::Setup s;s.component=reinterpret_cast<uintptr_t>(component);s.data=data;s.a2=a2;s.a5=a5;
        s.hasA=a!=nullptr;s.hasB=b!=nullptr;
        if(CopySetupVectors(a,b,s.a,s.b)){std::lock_guard lock(occupationSetupMutex);occupationSetups.Save(s);}
    }
    return ok;
}
bool InstallOccupationSetups() {
    auto* target=reinterpret_cast<void*>(VA(0x6526e0));
    // Set up from its data; refuses while on (+0x54/+0x56).
    if(memcmp(reinterpret_cast<const void*>(base+0x6526e0-0x400000),"\x55\x8b\xe9\x80\x7d\x54\x00\x75\x78\x80\x7d\x56\x00",13))return false;
    if(MH_CreateHook(target,(void*)&OccupationFillHook,(void**)&originalOccupationFill)!=MH_OK)return false;
    if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);return false;}
    return true;
}
// Build the routine again as the game first did: stop what is left of it the game's own
// way (0x651FB0), set it up from the same data (0x6526E0), and ask for "Occupation", as
// 0x78D000 does. Returns false with nothing changed when no setup was seen.
int KnockdownRequest(void* ai,const char* name,int mode=0);
bool RebuildOccupation(unsigned char* ai,unsigned char* occupation,uintptr_t instance) {
    HandKnockdown::Setup s;
    {std::lock_guard lock(occupationSetupMutex);
        const auto* found=occupationSetups.Find(reinterpret_cast<uintptr_t>(occupation));
        if(!found){HandPunchLine("temporary-knockdown person=%08X rebuild: no setup seen for this routine",unsigned(instance));return false;}
        s=*found;}
    const bool wasOn=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x652100))(occupation);
    if(wasOn)reinterpret_cast<void(__thiscall*)(void*)>(VA(0x651fb0))(occupation);
    const bool filled=originalOccupationFill(occupation,s.data,s.a2,s.hasA?s.a:nullptr,s.hasB?s.b:nullptr,s.a5);
    const bool has=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x6520b0))(occupation);
    const bool on=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x652100))(occupation);
    if(filled&&has&&!on)KnockdownRequest(ai,"Occupation");
    HandPunchLine("temporary-knockdown person=%08X rebuild: wasOn=%d filled=%d routine=%d asked=%d",
        unsigned(instance),int(wasOn),int(filled),int(has),int(filled&&has&&!on));
    return filled&&has&&!on;
}
// Ends a named action the game's ordinary way: the slot loop of 0x655E70 without its
// cancelled mark (slot +0x25 bit 2, 0x655E90), so 0x655B90 queues the authored next step
// (GetUp -> Stand, 0x655139) and then drains the queue (0x655900). True if a slot matched.
bool KnockdownEndOrdinary(unsigned char* actor,const char* name) {
    auto* doing=*reinterpret_cast<unsigned char**>(actor+0x48);
    if(!doing)return false;
    uint32_t hash[2]{};
    reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,name);
    bool ended=false;
    for(int i=0;i<5;i++) {
        auto* slot=doing+0xc+i*0x2c;
        if(!reinterpret_cast<bool(__thiscall*)(void*,const void*)>(VA(0x654480))(slot,hash))continue;
        reinterpret_cast<void(__thiscall*)(void*,void*)>(VA(0x655b90))(doing,slot);
        ended=true;
    }
    return ended;
}
bool KnockdownPlaying(void* actor,const char* name) {
    uint32_t hash[2]{};
    reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,name);
    return reinterpret_cast<bool(__thiscall*)(void*,void*)>(VA(0x780520))(actor,hash);
}
// Asks for an action by name (0x7AECF0); returns the request's result field. Mode 0 drops a
// request that cannot start now; mode 1 queues it (0x6558CA -> 0x654FE0, result 4), and the
// queue is tried again as soon as an action ends (0x655B90 -> 0x655900).
int KnockdownRequest(void* ai,const char* name,int mode) {
    uint32_t hash[2]{};
    reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,name);
    return reinterpret_cast<int(__thiscall*)(void*,void*,int)>(VA(0x7aecf0))(ai,hash,mode);
}
// Reads only. The action system (actor +0x48) has five slots from +0xC, 0x2C apart (+8 in
// use, +0xC name hash, +0x25 end flags: 2 = cancelled), and a queue at +0xE8: a ring whose
// nodes hold next at +0 and a request copy at +8, its name hash at node +0x14 (0x654FE0).
const char* const knockdownNames[]{"KnockDown","KnockDown_GetUp","Stand","Occupation","Idle","WakeUp","WakeUpRagdoll"};
const char* KnockdownName(uint32_t hash) {
    constexpr int count=sizeof knockdownNames/sizeof *knockdownNames;
    static uint32_t hashes[count]{};static bool ready{};
    if(!ready) {
        for(int i=0;i<count;i++) {
            uint32_t h[2]{};
            reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(h,knockdownNames[i]);
            hashes[i]=h[0];
        }
        ready=true;
    }
    for(int i=0;i<count;i++)if(hashes[i]==hash)return knockdownNames[i];
    return nullptr;
}
void KnockdownAppend(char* out,size_t size,size_t& n,const char* format,...) {
    if(n>=size)return;
    va_list args;va_start(args,format);
    const int wrote=vsnprintf(out+n,size-n,format,args);
    va_end(args);
    n=wrote<0?size:std::min(size,n+size_t(wrote));
}
// "slots=KnockDown_GetUp/00 queue=Occupation"; queuedRoutine counts Occupation waiting.
void KnockdownActions(unsigned char* actor,char* out,size_t size,int& queuedRoutine) {
    size_t n=0;out[0]=0;queuedRoutine=0;
    __try {
        auto* system=*reinterpret_cast<unsigned char**>(actor+0x48);
        if(!system){KnockdownAppend(out,size,n,"slots=none");return;}
        KnockdownAppend(out,size,n,"slots=");
        bool any=false;
        for(int i=0;i<5;i++) {
            auto* slot=system+0xc+i*0x2c;
            if(!*reinterpret_cast<uintptr_t*>(slot+8))continue;
            const uint32_t hash=*reinterpret_cast<uint32_t*>(slot+0xc);
            const char* name=KnockdownName(hash);
            if(name)KnockdownAppend(out,size,n,"%s%s/%02X",any?",":"",name,unsigned(slot[0x25]));
            else KnockdownAppend(out,size,n,"%s%08X/%02X",any?",":"",unsigned(hash),unsigned(slot[0x25]));
            any=true;
        }
        if(!any)KnockdownAppend(out,size,n,"-");
        KnockdownAppend(out,size,n," queue=");
        any=false;
        auto* ring=*reinterpret_cast<unsigned char**>(system+0xe8);
        auto* node=ring?*reinterpret_cast<unsigned char**>(ring):nullptr;
        for(int k=0;node&&node!=ring&&k<8;k++,node=*reinterpret_cast<unsigned char**>(node)) {
            const uint32_t hash=*reinterpret_cast<uint32_t*>(node+0x14);
            const char* name=KnockdownName(hash);
            if(name==knockdownNames[3])++queuedRoutine;
            if(name)KnockdownAppend(out,size,n,"%s%s",any?",":"",name);
            else KnockdownAppend(out,size,n,"%s%08X",any?",":"",unsigned(hash));
            any=true;
        }
        if(!any)KnockdownAppend(out,size,n,"-");
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        n=0;KnockdownAppend(out,size,n,"actions unreadable");
    }
}
// Reads only. Where they stand, and the routine's own spot: context +0x90 (saved position),
// +0xB8 (move there on a fresh start, 0x6531F4..0x653251 event 0x5F), routine +0x56 (paused).
void KnockdownPlace(const TemporaryKnockdown& r,unsigned char* occupation,char* out,size_t size) {
    size_t n=0;out[0]=0;
    float at[3]{};
    const bool hasAt=ReadSprintMemory(r.instance+0x20,at,12)&&HandPunch::Finite(at);
    const float cm=r.scale>0?100.f/r.scale:0.f;
    if(hasAt)KnockdownAppend(out,size,n,"pos=%.0f,%.0f,%.0f",at[0],at[1],at[2]);
    else KnockdownAppend(out,size,n,"pos=?");
    if(hasAt&&r.hasQueuedAt) {
        const float dx=at[0]-r.queuedAt[0],dy=at[1]-r.queuedAt[1];
        KnockdownAppend(out,size,n," movedCm=%.0f",std::sqrt(dx*dx+dy*dy)*cm);
    }
    __try {
        auto* context=occupation?*reinterpret_cast<unsigned char**>(occupation+0x10):nullptr;
        if(context) {
            const auto* spot=reinterpret_cast<const float*>(context+0x90);
            KnockdownAppend(out,size,n," spotFlag=%d spot=%.0f,%.0f,%.0f paused=%d",int(context[0xb8]),spot[0],spot[1],spot[2],int(occupation[0x56]));
            if(hasAt&&std::isfinite(spot[0])&&std::isfinite(spot[1])) {
                const float dx=at[0]-spot[0],dy=at[1]-spot[1];
                KnockdownAppend(out,size,n," toSpotCm=%.0f",std::sqrt(dx*dx+dy*dy)*cm);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        KnockdownAppend(out,size,n," spot unreadable");
    }
}
// These are the prerequisites checked by native Occupation start (650B80),
// plus its stored list. The same context must still be owned by this NPC.
bool KnockdownOccupation(unsigned char* occupation,uintptr_t expected=0) {
    if(!occupation)return false;
    auto* context=*reinterpret_cast<unsigned char**>(occupation+0x10);
    if(!context||(expected&&reinterpret_cast<uintptr_t>(context)!=expected))return false;
    const auto count=*reinterpret_cast<uint32_t*>(context+0x1c);
    if(!count||count>256)return false;
    for(int offset:{0x28,0x34,0x3c,0x40,0x44,0x70})
        if(!*reinterpret_cast<uintptr_t*>(context+offset))return false;
    return true;
}
float KnockdownHeight(uintptr_t instance,float scale,int& count) {
    float foot[3]{},top{};
    if(!ReadSprintMemory(instance+0x20,foot,12)||!HandPunch::Finite(foot)){count=0;return 0;}
    static float bones[HandPunch::MaxBones*3];
    count=PunchBones(instance,foot,scale,bones,top);
    float sum=0;
    for(int i=0;i<count;i++)sum+=std::max(0.f,(bones[i*3+2]-foot[2])/scale);
    return count?sum/count:0.f;
}
int BeginTemporaryKnockdown(unsigned char* health,const PunchSample& s) {
    if(!handKnockdownReady)return PunchRecoveryUnavailable;
    TemporaryKnockdown* pending=nullptr;
    for(auto& r:temporaryKnockdowns)if(!r.instance){pending=&r;break;}
    if(!pending)return PunchPending;
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        auto* actor=PunchActor(health,instance);
        auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
        if(!actor||!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor)return PunchRecoveryUnavailable;
        if(*reinterpret_cast<uintptr_t*>(instance+0x294)||KnockdownPlaying(actor,"KnockDown")||
           KnockdownPlaying(actor,"KnockDown_GetUp"))return PunchPending;
        // Never overlap an unsettled takedown, including its delayed damage.
        for(const auto& r:handTakedowns)if(r.instance==reinterpret_cast<uintptr_t>(instance))return PunchPending;
        if(*reinterpret_cast<uint32_t*>(health+0xa8))return PunchPending;
        TemporaryKnockdown r;
        r.id=*reinterpret_cast<uint32_t*>(instance+0xc);
        r.world=TakedownWorld();
        if(!r.world||TakedownFind(r.id)!=instance)return PunchRecoveryUnavailable;
        r.instance=reinterpret_cast<uintptr_t>(instance);r.actor=reinterpret_cast<uintptr_t>(actor);
        r.health=reinterpret_cast<uintptr_t>(health);r.scale=s.scale;
        r.healthBefore=*reinterpret_cast<float*>(health+0x5c);r.poolBefore=*reinterpret_cast<float*>(health+0x58);
        r.occupied=KnockdownPlaying(actor,"Occupation");
        auto* occupation=*reinterpret_cast<unsigned char**>(ai+0x2b8);
        if(r.occupied) {
            if(!KnockdownOccupation(occupation))return PunchRecoveryUnavailable;
            r.occupation=reinterpret_cast<uintptr_t>(occupation);
            r.context=*reinterpret_cast<uintptr_t*>(occupation+0x10);
        } else if(actor[0x144]||!KnockdownPlaying(actor,"Idle"))return PunchRecoveryUnavailable;
        r.before=KnockdownHeight(r.instance,s.scale,r.bones);
        if(r.bones<16||!std::isfinite(r.before)||r.before<.35f)return PunchRecoveryUnavailable;
        *pending=r; // reserve before synchronous game callbacks; never evict a recovery
        KnockdownRequest(ai,"KnockDown");
        const bool accepted=KnockdownPlaying(actor,"KnockDown")||KnockdownPlaying(actor,"KnockDown_GetUp");
        HandPunchLine("temporary-knockdown person=%08X accepted=%d restore=%s beforeCm=%.0f bones=%d",
            unsigned(r.instance),int(accepted),r.occupied?"Occupation":"Idle",r.before*100,r.bones);
        if(!accepted){*pending={};return PunchRecoveryUnavailable;}
        return PunchTemporary;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        handKnockdownReady=false;
        // Keep any reserved identity so an already-started fall can still be followed.
        HandPunchLine("temporary-knockdown start fault; new shoves disabled");
        return PunchRecoveryUnavailable;
    }
}
void UpdateTemporaryKnockdowns(void* updatedHealth,float dt) {
    for(auto& r:temporaryKnockdowns) {
        if(!r.instance)continue;
        __try {
            if(r.world!=TakedownWorld()||reinterpret_cast<uintptr_t>(TakedownFind(r.id))!=r.instance){r={};continue;}
            if(r.health!=reinterpret_cast<uintptr_t>(updatedHealth))continue;
            auto* instance=reinterpret_cast<unsigned char*>(r.instance);
            auto* actor=PunchActor(static_cast<unsigned char*>(updatedHealth),instance);
            if(reinterpret_cast<uintptr_t>(actor)!=r.actor){KnockdownSpotBack(r,"person changed");r={};continue;}
            if(r.queued&&!r.endSeen&&handPunchLog&&(PunchIsDown(actor)||*reinterpret_cast<float*>(static_cast<unsigned char*>(updatedHealth)+0x5c)!=r.healthBefore||
               *reinterpret_cast<float*>(static_cast<unsigned char*>(updatedHealth)+0x58)!=r.poolBefore||*reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(updatedHealth)+0xa8))) {
                // Dropped while the routine waits in the queue: show whether it is still there.
                char now[160];int waiting{};
                KnockdownActions(actor,now,sizeof now,waiting);
                HandPunchLine("temporary-knockdown person=%08X dropped with the routine queued; still queued=%d [%s]",unsigned(r.instance),waiting,now);
            }
            if(PunchIsDown(actor)) {
                HandPunchLine("temporary-knockdown person=%08X stopped: native death/knockout; recovery NOT confirmed",unsigned(r.instance));
                KnockdownSpotBack(r,"knocked out");r={};continue;
            }
            auto* health=static_cast<unsigned char*>(updatedHealth);
            if(*reinterpret_cast<float*>(health+0x5c)!=r.healthBefore||*reinterpret_cast<float*>(health+0x58)!=r.poolBefore||
               *reinterpret_cast<uint32_t*>(health+0xa8)) {
                HandPunchLine("temporary-knockdown person=%08X superseded by native damage; no activity override",unsigned(r.instance));
                KnockdownSpotBack(r,"damaged");r={};continue;
            }
            const bool falling=KnockdownPlaying(actor,"KnockDown");
            const bool rising=KnockdownPlaying(actor,"KnockDown_GetUp");
            const bool activity=KnockdownPlaying(actor,r.occupied?"Occupation":"Idle");
            int count{};const float height=KnockdownHeight(r.instance,r.scale,count)/r.before;
            const bool valid=count>=r.bones*4/5&&std::isfinite(height);
            if(r.reports<4&&r.recovery.age>=float(r.reports==0?1:r.reports==1?3:r.reports==2?6:10)) {
                ++r.reports;
                HandPunchLine("temporary-knockdown person=%08X age=%.2f falling=%d rising=%d activity=%d heightPercent=%.0f bones=%d",
                    unsigned(r.instance),r.recovery.age,int(falling),int(rising),int(activity),height*100,count);
            }
            const bool wasRising=r.recovery.sawRising;
            const auto step=r.recovery.Update(dt,falling,rising,activity,valid,height);
            auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
            if(!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor) {
                if(step==HandKnockdown::Step::Restore||r.stage)
                    HandPunchLine("temporary-knockdown person=%08X no AI to hand back to",unsigned(r.instance));
                if(step==HandKnockdown::Step::Restore||r.stage){KnockdownSpotBack(r,"no AI");r={};continue;}
            }
            auto* occupation=ai?*reinterpret_cast<unsigned char**>(ai+0x2b8):nullptr;
            // Queue the routine once the get-up starts and let the get-up finish on its own. Ending
            // it early (0x655E70) marks it cancelled, which skips its authored Stand step
            // (0x655139) and left every later knockdown standing frozen (26 of 26 on d3def65,
            // 5afcb5a and 9344e0f). The queue is tried again the moment the get-up ends, after
            // Stand (0x655B90 -> 0x655900), so the routine is not left for a later update (the
            // heap, then the pop, on fa0c290 when it was asked for only after the end).
            if(!r.queued&&r.occupied&&rising&&!falling&&ai&&
               reinterpret_cast<uintptr_t>(occupation)==r.occupation&&KnockdownOccupation(occupation,r.context)) {
                r.queued=true;
                r.hasQueuedAt=ReadSprintMemory(r.instance+0x20,r.queuedAt,12)&&HandPunch::Finite(r.queuedAt);
                // a71a8d4 log: in all 14 hand-backs with +0xB8 set, the routine's start moved the
                // person onto its saved spot (0x6531F4..0x653251, event 0x5F) and the body dropped
                // to about 20% height and popped up; the one with it clear did not. Stay where
                // they stood up: clear it for this start only, put it back once the routine plays.
                auto* context=reinterpret_cast<unsigned char*>(r.context);
                if(handKnockdownStayPut&&context[0xb8]) {
                    r.spotWas=context[0xb8];context[0xb8]=0;r.spotOff=true;
                    HandPunchLine("temporary-knockdown person=%08X routine spot move off for this restart",unsigned(r.instance));
                }
                char before[160],after[160],place[192];int waitingBefore{},waitingAfter{};
                KnockdownActions(actor,before,sizeof before,waitingBefore);
                const int result=KnockdownRequest(ai,"Occupation",1);
                KnockdownActions(actor,after,sizeof after,waitingAfter);
                KnockdownPlace(r,occupation,place,sizeof place);
                HandPunchLine("temporary-knockdown person=%08X routine queued during get-up result=%d playingNow=%d before[%s] after[%s] %s",
                    unsigned(r.instance),result,int(KnockdownPlaying(actor,"Occupation")),before,after,place);
            }
            // Ending the get-up mid-way (when they stand steady, as d3def65/5afcb5a did) left no
            // drop in 31 of 32 hand-backs; letting it run to its end dropped them to about 20%
            // (22 of 22, a71a8d4/03f6a01). Those builds ended it marked cancelled, which skips
            // Stand and froze every repeat knockdown; this ends it the ordinary way instead.
            if(handKnockdownMidEnd&&r.queued&&!r.endSeen&&!r.midEnded&&rising&&!falling&&valid&&height>=.92f&&r.recovery.risingAge>=2.f)r.lateUpright+=dt;
            else r.lateUpright=0;
            const bool steady=handKnockdownMidEnd&&r.queued&&!r.endSeen&&!r.midEnded&&rising&&!falling&&
                r.standing.Update(r.recovery.age,r.recovery.risingAge,height,valid);
            if(handKnockdownMidEnd&&r.queued&&!r.endSeen&&!r.midEnded&&(steady||r.lateUpright>=.15f)) {
                r.midEnded=true;
                char before[160],after[160];int waitingBefore{},waitingAfter{};
                KnockdownActions(actor,before,sizeof before,waitingBefore);
                const bool ended=KnockdownEndOrdinary(actor,"KnockDown_GetUp");
                KnockdownActions(actor,after,sizeof after,waitingAfter);
                HandPunchLine("temporary-knockdown person=%08X get-up ended mid-way, not cancelled (%s) matched=%d heightPercent=%.0f getUpNow=%d routineNow=%d before[%s] after[%s]",
                    unsigned(r.instance),steady?"standing steady":"upright",int(ended),height*100,
                    int(KnockdownPlaying(actor,"KnockDown_GetUp")),int(KnockdownPlaying(actor,"Occupation")),before,after);
            }
            if(wasRising&&!rising&&!r.endSeen) {
                r.endSeen=true;r.traceUntil=r.recovery.age+.5f;r.nextTrace=0;
                char now[160],place[192];int waiting{};
                KnockdownActions(actor,now,sizeof now,waiting);
                KnockdownPlace(r,occupation,place,sizeof place);
                HandPunchLine("temporary-knockdown person=%08X get-up ended %s; routine playing=%d queued=%d heightPercent=%.0f [%s] %s",
                    unsigned(r.instance),r.midEnded?"(by the mod)":"on its own",int(activity),waiting,height*100,now,place);
            }
            // Log of the hand-back: what plays and waits, how high, where, and the routine's state.
            const bool frames=r.endSeen&&r.recovery.age<r.traceUntil;
            if(handPunchLog&&(frames||(!r.endSeen&&r.recovery.risingAge>=2.f))&&r.recovery.age>=r.nextTrace) {
                r.nextTrace=frames?0.f:r.recovery.age+.25f;
                int on54=-1,on56=-1,state=-1;
                if(occupation) {
                    on54=occupation[0x54];on56=occupation[0x56];
                    auto* context=*reinterpret_cast<unsigned char**>(occupation+0x10);
                    if(context)state=*reinterpret_cast<int*>(context+0xbc);
                }
                char now[160],place[192];int waiting{};
                KnockdownActions(actor,now,sizeof now,waiting);
                KnockdownPlace(r,occupation,place,sizeof place);
                HandPunchLine("temporary-knockdown person=%08X trace age=%.3f falling=%d rising=%d activity=%d heightPercent=%.0f stage=%d routineOn=%d state=%d [%s] %s",
                    unsigned(r.instance),r.recovery.age,int(falling),int(rising),int(activity),height*100,r.stage,on54,state,now,place);
            }
            if(step==HandKnockdown::Step::Restore) {
                if(r.occupied) {
                    // Started from the queue: nothing to ask. Otherwise ask, as before (mode 0),
                    // or build it again if it is no longer whole.
                    if(activity) {
                        r.stage=1;r.tries=1;r.checkAt=r.recovery.age+.5f;
                        HandPunchLine("temporary-knockdown person=%08X restore=Occupation from queue heightPercent=%.0f",unsigned(r.instance),height*100);
                    } else if(reinterpret_cast<uintptr_t>(occupation)==r.occupation&&KnockdownOccupation(occupation,r.context)) {
                        const int result=KnockdownRequest(ai,"Occupation");r.stage=1;r.tries=1;r.checkAt=r.recovery.age+.5f;
                        HandPunchLine("temporary-knockdown person=%08X restore=Occupation not started from queue; asked result=%d heightPercent=%.0f rising=%d",unsigned(r.instance),result,height*100,int(rising));
                    } else {
                        r.stage=2;
                        if(!occupation||!RebuildOccupation(ai,occupation,r.instance))
                            HandPunchLine("temporary-knockdown person=%08X routine could not be rebuilt",unsigned(r.instance));
                    }
                } else {
                    KnockdownRequest(ai,"Idle");r.stage=2;
                    HandPunchLine("temporary-knockdown person=%08X restore=Idle heightPercent=%.0f rising=%d",unsigned(r.instance),height*100,int(rising));
                }
            } else if(r.stage==1&&r.recovery.age>=r.checkAt&&!activity&&occupation&&(falling||rising)) {
                r.checkAt=r.recovery.age+.25f; // still getting up: ask again once it has ended
            } else if(r.stage==1&&r.recovery.age>=r.checkAt&&!activity&&occupation&&r.tries<4) {
                KnockdownRequest(ai,"Occupation");++r.tries;r.checkAt=r.recovery.age+.5f;
                HandPunchLine("temporary-knockdown person=%08X routine not playing; asked again (%d) heightPercent=%.0f",unsigned(r.instance),r.tries,height*100);
            } else if(r.stage==1&&r.recovery.age>=r.checkAt&&!activity&&occupation) {
                // Asked four times, and the routine did not start (the game refuses one whose
                // place in it was lost): build it again from how the game first set it up.
                r.stage=2;
                HandPunchLine("temporary-knockdown person=%08X routine did not start; rebuilding",unsigned(r.instance));
                if(!RebuildOccupation(ai,occupation,r.instance))
                    HandPunchLine("temporary-knockdown person=%08X routine could not be rebuilt",unsigned(r.instance));
            } else if(step==HandKnockdown::Step::Recovered||step==HandKnockdown::Step::Failed) {
                HandPunchLine("temporary-knockdown person=%08X result=%s heightPercent=%.0f activity=%d stage=%d",
                    unsigned(r.instance),step==HandKnockdown::Step::Recovered?"pose-restored":"recovery-unconfirmed",height*100,int(activity),r.stage);
                KnockdownSpotBack(r,step==HandKnockdown::Step::Recovered?"recovered":"gave up");r={};
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            HandPunchLine("temporary-knockdown recovery fault; new shoves disabled");
            handKnockdownReady=false;KnockdownSpotBack(r,"fault");r={};
        }
    }
}

// HandShoveWake: a light shove uses the game's own knockout, then the game's own wake-up.
// The health component wakes a knocked-out person when the action "WakeUp" starts on them:
// its event-0x6E listener 0x667D50 (registered at 0x66A00D) calls 0x6671D0 -> 0x6668C0,
// which refills the knockout pool (+0x58) and sends event 0x4E (0x6669CF). Every fall is
// then the game's own, which repeats (6 of 6 hard hits on people knocked down before) where
// the KnockDown/GetUp pair did not. No takedown accounting: no energy is spent.
struct ShoveWake {
    uintptr_t instance{},actor{},health{},world{},occupation{};
    uint32_t id{};float scale{},before{};int bones{};
    bool occupied{},downSeen{},awake{},routineAsked{};
    int stage{},tries{},reports{};float age{},checkAt{},awakeAt{},nextTrace{};
    // Diagnostic (HandPunchLog): when the wake-up action was last seen ending, and how many
    // of the dumps after it were written (0, 0.3, 1 and 2 s).
    bool wakeSeen{},wakeEnded{};float wakeEndAt{};int endDumps{};
    bool paused{}; // HandShovePause: the routine was paused before the knockout
};
ShoveWake shoveWakes[16]{};
// Diagnostic only, with HandPunchLog=1; reads only. Raw bytes of the actor, its animation
// component (+0x44, used by 0x780520), the component at +0x50 (0x79B930 tests it on a
// get-up) and the health component, at chosen moments, so the field that changes when a
// body with nothing playing sinks (7d686c3: 103% to 1% in about 2 s) can be found offline.
void ShoveDumpBlock(const ShoveWake& w,const char* label,const char* what,uintptr_t at,size_t size) {
    if(!at){HandPunchLine("shove-dump person=%08X at=%s obj=%s missing",unsigned(w.instance),label,what);return;}
    unsigned char buf[0x300]{};
    if(size>sizeof buf)size=sizeof buf;
    if(!ReadSprintMemory(at,buf,size)){HandPunchLine("shove-dump person=%08X at=%s obj=%s unreadable",unsigned(w.instance),label,what);return;}
    for(size_t o=0;o<size;o+=0x40) {
        char hex[0x40*2+1]{};
        for(size_t k=0;k<0x40&&o+k<size;k++)snprintf(hex+k*2,3,"%02x",buf[o+k]);
        HandPunchLine("shove-dump person=%08X at=%s obj=%s off=%03X %s",unsigned(w.instance),label,what,unsigned(o),hex);
    }
}
void ShoveDump(const ShoveWake& w,const char* label) {
    if(!handPunchLog)return;
    uintptr_t anim{},c50{};
    ReadSprintMemory(w.actor+0x44,&anim,4);ReadSprintMemory(w.actor+0x50,&c50,4);
    HandPunchLine("shove-dump person=%08X at=%s actor=%08X anim=%08X c50=%08X health=%08X",unsigned(w.instance),label,unsigned(w.actor),unsigned(anim),unsigned(c50),unsigned(w.health));
    ShoveDumpBlock(w,label,"actor",w.actor,0x200);
    ShoveDumpBlock(w,label,"anim",anim,0x300);
    ShoveDumpBlock(w,label,"c50",c50,0x200);
    ShoveDumpBlock(w,label,"health",w.health,0x100);
}
// Where the bones are relative to the root (instance +0x20): lowest and highest bone and how
// far their centre sits from the root, in cm; and the routine component's on/paused/state.
void ShovePose(const ShoveWake& w,char* out,size_t size) {
    float foot[3]{};
    if(!ReadSprintMemory(w.instance+0x20,foot,12)||!HandPunch::Finite(foot)){snprintf(out,size,"pose=?");return;}
    static float bones[HandPunch::MaxBones*3];float top{};
    const int n=PunchBones(w.instance,foot,w.scale,bones,top);
    float lo=1e9f,hi=-1e9f,cx=0,cy=0;
    for(int i=0;i<n;i++){const float z=(bones[i*3+2]-foot[2])/w.scale;lo=std::min(lo,z);hi=std::max(hi,z);cx+=bones[i*3];cy+=bones[i*3+1];}
    if(n){cx/=n;cy/=n;}else lo=hi=0;
    int on=-1,paused=-1,state=-1;
    __try {
        auto* occupation=reinterpret_cast<unsigned char*>(w.occupation);
        if(occupation) {
            on=occupation[0x54];paused=occupation[0x56];
            auto* context=*reinterpret_cast<unsigned char**>(occupation+0x10);
            if(context)state=*reinterpret_cast<int*>(context+0xbc);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    const float cm=100.f/w.scale;
    snprintf(out,size,"root=%.0f,%.0f,%.0f bonesLowCm=%.0f bonesHighCm=%.0f centreOffCm=%.0f,%.0f n=%d routineOn=%d paused=%d state=%d",
        foot[0],foot[1],foot[2],lo*100,hi*100,(cx-foot[0])*cm,(cy-foot[1])*cm,n,on,paused,state);
}
constexpr float ShoveWakeDelay=4.f;
const char* const shoveWakeNames[]{"WakeUp","WakeUpRagdoll"};
bool ShoveWakeBusy(uintptr_t instance) {
    for(const auto& w:shoveWakes)if(w.instance==instance)return true;
    return false;
}
float ShovePool(uintptr_t health){return *reinterpret_cast<float*>(health+0x58);}
// HandPunchLog only: every 0.5 s from a shove until 60 s after the latest one, the left stick
// the game was last given and what the headset sent (2d826ac: Mark's left stick stopped working
// after shoves with the routine pause; this places such a loss in the mod or in the game).
uint64_t shoveStickUntil{},shoveStickNext{},shoveStickPolls{};
void ShoveStickFrom(){if(handPunchLog)shoveStickUntil=GetTickCount64()+60000;}
// HandPunchLog only, with each 'stick' line: the player's own state as the game's save check
// sees it (0x73C590, read here field by field, not called): the player's action slots, whether
// any holds an action tagged 0x1A, 0x63 or 0x67 (0x7804E0, as that check asks), and the other
// blockers. ae8b94f: after the routine pause the game ignored the stick and refused saves.
void* ShovePlayer(){std::lock_guard lock(punchMutex);return punchSample.player;}
void ShovePlayerLog() {
    void* player=ShovePlayer();
    char slots[200]{};int q{};int tags[3]{-1,-1,-1};
    uintptr_t actor{};
    __try {
        if(player) {
            actor=reinterpret_cast<uintptr_t>(reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x788070))(player));
            if(actor) {
                KnockdownActions(reinterpret_cast<unsigned char*>(actor),slots,sizeof slots,q);
                const int want[3]{0x1a,0x63,0x67};
                for(int i=0;i<3;i++)tags[i]=reinterpret_cast<bool(__thiscall*)(void*,int)>(VA(0x7804e0))(reinterpret_cast<void*>(actor),want[i]);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){snprintf(slots,sizeof slots,"fault");}
    uintptr_t save{};uint32_t state{},count{},global{};unsigned char flag34{};
    const bool haveSave=ReadSprintMemory(VA(0x1c90d20),&save,4)&&save&&ReadSprintMemory(save,&state,4)&&
        ReadSprintMemory(save+0x34,&flag34,1)&&ReadSprintMemory(save+0x20,&count,4);
    const bool haveGlobal=ReadSprintMemory(VA(0x1c79da0),&global,4);
    HandPunchLine("player-state player=%08X actor=%08X [%s] tag1A=%d tag63=%d tag67=%d save:+34=%d state=%u count20=%u global=%d (read=%d,%d)",
        unsigned(reinterpret_cast<uintptr_t>(player)),unsigned(actor),slots,tags[0],tags[1],tags[2],int(flag34),state,count,int(global),int(haveSave),int(haveGlobal));
}
void ShoveStickLog() {
    const auto now=GetTickCount64();
    if(!handPunchLog||!shoveStickUntil||now>shoveStickUntil||now<shoveStickNext)return;
    shoveStickNext=now+500;
    const auto s=GamepadBridge::LastStick();
    if(!s.valid){HandPunchLine("stick busy");return;}
    HandPunchLine("stick sentLeft=%d,%d headsetLeft=%d,%d headsetFresh=%d headsetValid=%d gamePolls+%llu menuBlocked=%d calibrationBlocked=%d swapped=%d enabled=%d connected=%d",
        s.sentX,s.sentY,s.headsetX,s.headsetY,int(s.fresh),int(s.headsetValid),s.polls-shoveStickPolls,int(s.menuBlocked),int(s.calibrationBlocked),int(s.swapped),int(s.enabled),int(s.connected));
    shoveStickPolls=s.polls;
    ShovePlayerLog();
}
int BeginShoveKnockout(unsigned char* health,const PunchSample& s) {
    if(!handKnockdownReady)return PunchRecoveryUnavailable;
    ShoveWake* slot=nullptr;
    for(auto& w:shoveWakes)if(!w.instance){slot=&w;break;}
    if(!slot)return PunchPending;
    __try {
        auto* instance=*reinterpret_cast<unsigned char**>(health+8);
        auto* actor=PunchActor(health,instance);
        auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
        if(!actor||!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor)return PunchRecoveryUnavailable;
        for(const auto& r:handTakedowns)if(r.instance==reinterpret_cast<uintptr_t>(instance))return PunchPending;
        if(*reinterpret_cast<uint32_t*>(health+0xa8))return PunchPending;
        ShoveWake w;
        w.id=*reinterpret_cast<uint32_t*>(instance+0xc);w.world=TakedownWorld();
        if(!w.world||TakedownFind(w.id)!=instance)return PunchRecoveryUnavailable;
        w.instance=reinterpret_cast<uintptr_t>(instance);w.actor=reinterpret_cast<uintptr_t>(actor);
        w.health=reinterpret_cast<uintptr_t>(health);w.scale=s.scale;
        w.occupied=KnockdownPlaying(actor,"Occupation");
        w.occupation=*reinterpret_cast<uintptr_t*>(ai+0x2b8);
        w.before=KnockdownHeight(w.instance,s.scale,w.bones);
        // Pause the routine the way the game interrupts one (0x78C1A0 -> 0x653490(1, name, -1)),
        // so the knockout's stop keeps its data (0x651FB0 paused path) instead of wiping it.
        // The name is sent as an action request to the NPC AND the player (0x652D70 ->
        // 0x651B80, the conversation mechanism). 'KnockDown' (2d826ac, ae8b94f) left the player
        // stuck playing KnockDown: no movement, no saves. No action has this name, so both
        // requests should find nothing to start; any name but PlayerInteract still pauses.
        if(handShovePause&&w.occupied&&w.occupation) {
            uint32_t why[2]{};
            reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(why,"DeusExHRVR_ShovePause");
            reinterpret_cast<void(__thiscall*)(void*,int,uint32_t,uint32_t,int)>(VA(0x653490))(reinterpret_cast<void*>(w.occupation),1,why[0],why[1],-1);
            w.paused=reinterpret_cast<unsigned char*>(w.occupation)[0x56]!=0;
        }
        *slot=w; // reserve before the synchronous damage event
        ShoveDump(w,"before");
        LogRewardSnapshot("shove-before-knockout",actor);
        alignas(16) unsigned char event[HandPunch::EventSize]{};
        alignas(16) float source[4]{s.head[0],s.head[1],s.head[2],1};
        reinterpret_cast<void*(__thiscall*)(void*,void*,int,int,float,const float*)>(VA(0x62ec80))(
            event,s.player,HandPunch::TypeKnockout,HandPunch::Severity,HandPunch::Amount,source);
        *reinterpret_cast<int*>(event+0x5c)=0;
        *reinterpret_cast<int*>(event+0x60)=HandPunch::CausePhysical;
        *reinterpret_cast<int*>(event+0x64)=HandPunch::TypeKnockout;
        reinterpret_cast<void(__cdecl*)(uint32_t,const void*,uint32_t,void*)>(VA(0x8207a0))(
            HandPunch::EventDamage,event,HandPunch::EventSize,instance);
        ShoveStickFrom();
        HandPunchLine("shove-wake person=%08X knockout sent poolNow=%.1f down=%d routine=%s routinePaused=%d beforeCm=%.0f bones=%d",
            unsigned(w.instance),ShovePool(w.health),int(PunchIsDown(actor)),w.occupied?"Occupation":"none",int(w.paused),w.before*100,w.bones);
        return PunchTemporary;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        HandPunchLine("shove-wake start fault; new shoves disabled");
        handKnockdownReady=false;
        return PunchRecoveryUnavailable;
    }
}
void UpdateShoveWakes(void* updatedHealth,float dt) {
    ShoveStickLog();
    for(auto& w:shoveWakes) {
        if(!w.instance||w.health!=reinterpret_cast<uintptr_t>(updatedHealth))continue;
        __try {
            if(w.world!=TakedownWorld()||reinterpret_cast<uintptr_t>(TakedownFind(w.id))!=w.instance){w={};continue;}
            auto* instance=reinterpret_cast<unsigned char*>(w.instance);
            auto* health=static_cast<unsigned char*>(updatedHealth);
            auto* actor=PunchActor(health,instance);
            if(reinterpret_cast<uintptr_t>(actor)!=w.actor){w={};continue;}
            if(!std::isfinite(dt)||dt<=0)continue;
            w.age+=std::min(dt,.1f);
            const float pool=ShovePool(w.health),left=*reinterpret_cast<float*>(health+0x5c);
            const bool down=PunchIsDown(actor);
            int count{};const float height=w.before>0?KnockdownHeight(w.instance,w.scale,count)/w.before:0.f;
            if(left<=0) {
                HandPunchLine("shove-wake person=%08X stopped: dead",unsigned(w.instance));
                w={};continue;
            }
            auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
            const bool aiOk=ai&&*reinterpret_cast<unsigned char**>(ai+0x88)==actor;
            if(down)w.downSeen=true;
            if(w.reports<2&&w.age>=(w.reports?3.f:1.f)) {
                if(!w.reports)ShoveDump(w,"out");
                ++w.reports;
                HandPunchLine("shove-wake person=%08X age=%.2f down=%d pool=%.1f heightPercent=%.0f bones=%d",
                    unsigned(w.instance),w.age,int(down),pool,height*100,count);
            }
            if(w.stage==0) {
                if(!w.downSeen&&w.age>=1.5f) {
                    HandPunchLine("shove-wake person=%08X not knocked out after 1.5 s (pool=%.1f); nothing to wake",unsigned(w.instance),pool);
                    w={};continue;
                }
                if(w.downSeen&&w.age>=ShoveWakeDelay) {
                    if(!aiOk) {
                        HandPunchLine("shove-wake person=%08X no AI to wake; left knocked out",unsigned(w.instance));
                        w={};continue;
                    }
                    const char* name=shoveWakeNames[w.tries%2];
                    if(!w.tries)ShoveDump(w,"wake-ask");
                    char before[160],after[160];int q0{},q1{};
                    KnockdownActions(actor,before,sizeof before,q0);
                    const int result=KnockdownRequest(ai,name);
                    KnockdownActions(actor,after,sizeof after,q1);
                    HandPunchLine("shove-wake person=%08X asked %s result=%d playing=%d poolNow=%.1f downNow=%d heightPercent=%.0f before[%s] after[%s]",
                        unsigned(w.instance),name,result,int(KnockdownPlaying(actor,name)),ShovePool(w.health),int(PunchIsDown(actor)),height*100,before,after);
                    ++w.tries;w.stage=1;w.checkAt=w.age+.5f;
                }
            } else if(w.stage==1&&w.age>=w.checkAt) {
                if(!down) {
                    w.stage=2;w.awake=true;w.awakeAt=w.age;w.nextTrace=0;
                    HandPunchLine("shove-wake person=%08X awake after %s pool=%.1f heightPercent=%.0f",
                        unsigned(w.instance),shoveWakeNames[(w.tries-1)%2],pool,height*100);
                } else if(w.tries<4) {
                    w.stage=0; // ask again at once, alternating WakeUp and WakeUpRagdoll
                } else {
                    HandPunchLine("shove-wake person=%08X did not wake after %d asks; left knocked out",unsigned(w.instance),w.tries);
                    w={};continue;
                }
            } else if(w.stage==2) {
                const float since=w.age-w.awakeAt;
                const bool wakePlaying=KnockdownPlaying(actor,"WakeUp")||KnockdownPlaying(actor,"WakeUpRagdoll");
                if(wakePlaying)w.wakeSeen=true;
                else if(w.wakeSeen&&!w.wakeEnded){w.wakeEnded=true;w.wakeEndAt=w.age;}
                if(w.wakeEnded&&w.endDumps<4&&w.age-w.wakeEndAt>=std::array<float,4>{0.f,.3f,1.f,2.f}[w.endDumps]) {
                    static const char* const labels[]{"wake-end+0","wake-end+0.3","wake-end+1","wake-end+2"};
                    ShoveDump(w,labels[w.endDumps++]);
                }
                if(down) {
                    HandPunchLine("shove-wake person=%08X knocked out again %.2f s after waking (pool=%.1f); stop following",unsigned(w.instance),since,pool);
                    w={};continue;
                }
                if(!w.routineAsked&&!wakePlaying&&aiOk) {
                    w.routineAsked=true;
                    const int result=w.occupied?KnockdownRequest(ai,"Occupation",1):-1;
                    char now[160];int q{};KnockdownActions(actor,now,sizeof now,q);
                    HandPunchLine("shove-wake person=%08X wake-up finished %.2f s after waking; routine %s result=%d playing=%d heightPercent=%.0f [%s]",
                        unsigned(w.instance),since,w.occupied?"asked":"not had",result,int(w.occupied&&KnockdownPlaying(actor,"Occupation")),height*100,now);
                }
                if(handPunchLog&&since>=w.nextTrace&&since<8.f) {
                    w.nextTrace=since+.1f;
                    char now[160],pose[200];int q{};KnockdownActions(actor,now,sizeof now,q);
                    ShovePose(w,pose,sizeof pose);
                    HandPunchLine("shove-wake person=%08X trace since=%.2f heightPercent=%.0f pool=%.1f [%s] %s",unsigned(w.instance),since,height*100,pool,now,pose);
                }
                if(since>=8.f) {
                    const bool routine=w.occupied&&KnockdownPlaying(actor,"Occupation");
                    if(w.occupied&&!routine&&aiOk) {
                        const int result=KnockdownRequest(ai,"Occupation");
                        HandPunchLine("shove-wake person=%08X routine not playing 8 s after waking; asked result=%d",unsigned(w.instance),result);
                        auto* occupation=*reinterpret_cast<unsigned char**>(ai+0x2b8);
                        if(!KnockdownPlaying(actor,"Occupation")&&occupation&&reinterpret_cast<uintptr_t>(occupation)==w.occupation) {
                            if(w.paused)HandPunchLine("shove-wake person=%08X routine was paused; not rebuilt",unsigned(w.instance));
                            else RebuildOccupation(ai,occupation,w.instance);
                        }
                    }
                    HandPunchLine("shove-wake person=%08X done routine=%d heightPercent=%.0f",unsigned(w.instance),int(w.occupied&&KnockdownPlaying(actor,"Occupation")),height*100);
                    w={};continue;
                }
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            HandPunchLine("shove-wake fault; new shoves disabled");
            handKnockdownReady=false;w={};
        }
    }
}
