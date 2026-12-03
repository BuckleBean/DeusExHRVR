// Included after PunchBones. No damage message, goal reset, occupation stop,
// saved bone palettes, or raw restoration of engine-owned activity pointers.
struct TemporaryKnockdown {
    uintptr_t instance{},actor{},health{},world{},occupation{},context{};
    uint32_t id{};
    float scale{},before{},healthBefore{},poolBefore{};int bones{},reports{};
    bool occupied{};
    // After the get-up: 1 = routine asked to start again, 2 = rebuilt from its setup.
    int stage{},tries{};float checkAt{};
    // Upright late in the get-up; frame log of the hand-back (every 50 ms until 2 s after).
    float lateUpright{},traceUntil{},nextTrace{};
    HandKnockdown::Standing standing;
    HandKnockdown::Recovery recovery;
};
TemporaryKnockdown temporaryKnockdowns[16]{};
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
void KnockdownRequest(void* ai,const char* name);
// Ask for the routine where the person now stands. A step that uses an object (a wall, a
// bench) is marked at context +0xB0; a fresh start then hands the person to that object,
// which puts them back on its spot (5afcb5a: "teleport to a reset position"). The game
// clears the same mark itself when a step stops using its object (0x64F0DE, 0x650D5D).
void AskRoutine(void* ai,unsigned char* occupation,uintptr_t instance) {
    auto* context=occupation?*reinterpret_cast<unsigned char**>(occupation+0x10):nullptr;
    if(context&&context[0xb0]) {
        context[0xb0]=0;
        HandPunchLine("temporary-knockdown person=%08X routine object released; starts where they stand",unsigned(instance));
    }
    KnockdownRequest(ai,"Occupation");
}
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
    if(filled&&has&&!on)AskRoutine(ai,occupation,instance);
    HandPunchLine("temporary-knockdown person=%08X rebuild: wasOn=%d filled=%d routine=%d asked=%d",
        unsigned(instance),int(wasOn),int(filled),int(has),int(filled&&has&&!on));
    return filled&&has&&!on;
}
// Ends a named action the way the game ends any action (0x655E70, actor +0x48).
void KnockdownEnd(unsigned char* actor,const char* name) {
    auto* doing=*reinterpret_cast<unsigned char**>(actor+0x48);
    if(!doing)return;
    uint32_t hash[2]{};
    reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,name);
    reinterpret_cast<void(__thiscall*)(void*,uint32_t,uint32_t)>(VA(0x655e70))(doing,hash[0],hash[1]);
}
bool KnockdownPlaying(void* actor,const char* name) {
    uint32_t hash[2]{};
    reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,name);
    return reinterpret_cast<bool(__thiscall*)(void*,void*)>(VA(0x780520))(actor,hash);
}
void KnockdownRequest(void* ai,const char* name) {
    uint32_t hash[2]{};
    reinterpret_cast<void*(__thiscall*)(void*,const char*)>(VA(0x656160))(hash,name);
    reinterpret_cast<int(__thiscall*)(void*,void*,int)>(VA(0x7aecf0))(ai,hash,0);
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
            if(reinterpret_cast<uintptr_t>(actor)!=r.actor){r={};continue;}
            if(PunchIsDown(actor)) {
                HandPunchLine("temporary-knockdown person=%08X stopped: native death/knockout; recovery NOT confirmed",unsigned(r.instance));
                r={};continue;
            }
            auto* health=static_cast<unsigned char*>(updatedHealth);
            if(*reinterpret_cast<float*>(health+0x5c)!=r.healthBefore||*reinterpret_cast<float*>(health+0x58)!=r.poolBefore||
               *reinterpret_cast<uint32_t*>(health+0xa8)) {
                HandPunchLine("temporary-knockdown person=%08X superseded by native damage; no activity override",unsigned(r.instance));
                r={};continue;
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
            // A knockdown that never makes them fall (5afcb5a: every repeat on someone handed back
            // stood frozen in it for 15 s, untouchable): end it and hand the routine back.
            if(!r.stage&&!r.recovery.sawRising&&falling&&r.recovery.age>=1.5f&&valid&&height>=.85f) {
                auto* back=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
                if(back&&*reinterpret_cast<unsigned char**>(back+0x88)==actor) {
                    KnockdownEnd(actor,"KnockDown");
                    if(r.occupied)AskRoutine(back,*reinterpret_cast<unsigned char**>(back+0x2b8),r.instance);
                    else KnockdownRequest(back,"Idle");
                    r.recovery.requested=true;r.stage=1;r.tries=1;r.checkAt=r.recovery.age+.5f;r.traceUntil=r.recovery.age+2.f;
                    HandPunchLine("temporary-knockdown person=%08X did not fall in 1.5 s; knockdown ended, routine asked heightPercent=%.0f",unsigned(r.instance),height*100);
                }
            }
            const auto step=r.recovery.Update(dt,falling,rising,activity,valid,height);
            auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
            if(!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor) {
                if(step==HandKnockdown::Step::Restore||r.stage)
                    HandPunchLine("temporary-knockdown person=%08X no AI to hand back to",unsigned(r.instance));
                if(step==HandKnockdown::Step::Restore||r.stage){r={};continue;}
            }
            auto* occupation=ai?*reinterpret_cast<unsigned char**>(ai+0x2b8):nullptr;
            // The game will not start the routine while the get-up plays, and once the get-up
            // ends there is nothing to play until it starts (the heap, then the pop, on
            // fa0c290). So once they stand upright late in the get-up, end it the game's own
            // way and ask for the routine in the same moment.
            if(!r.stage&&r.occupied&&rising&&!falling&&valid&&height>=.92f&&r.recovery.risingAge>=2.f)r.lateUpright+=dt;
            else if(!r.stage)r.lateUpright=0;
            const bool steady=!r.stage&&r.occupied&&rising&&!falling&&r.standing.Update(r.recovery.age,r.recovery.risingAge,height,valid);
            bool handedOver=false;
            if(!r.stage&&r.occupied&&(r.lateUpright>=.15f||steady)&&ai&&
               reinterpret_cast<uintptr_t>(occupation)==r.occupation&&KnockdownOccupation(occupation,r.context)) {
                KnockdownEnd(actor,"KnockDown_GetUp");
                AskRoutine(ai,occupation,r.instance);
                r.recovery.requested=true;r.stage=1;r.tries=1;r.checkAt=r.recovery.age+.5f;r.traceUntil=r.recovery.age+2.f;
                handedOver=true;
                HandPunchLine("temporary-knockdown person=%08X handover: get-up ended %s, routine asked heightPercent=%.0f",unsigned(r.instance),steady?"standing steady":"upright",height*100);
            }
            // Frame log of the hand-back: what plays, how high, and the routine's own state.
            if(r.recovery.risingAge>=2.f&&(!r.stage||r.recovery.age<r.traceUntil)&&r.recovery.age>=r.nextTrace) {
                r.nextTrace=r.recovery.age+.05f;
                int on54=-1,on56=-1,state=-1;
                if(occupation) {
                    on54=occupation[0x54];on56=occupation[0x56];
                    auto* context=*reinterpret_cast<unsigned char**>(occupation+0x10);
                    if(context)state=*reinterpret_cast<int*>(context+0xbc);
                }
                HandPunchLine("temporary-knockdown person=%08X trace age=%.2f falling=%d rising=%d activity=%d heightPercent=%.0f stage=%d routineOn=%d paused=%d state=%d",
                    unsigned(r.instance),r.recovery.age,int(falling),int(rising),int(activity),height*100,r.stage,on54,on56,state);
            }
            if(step==HandKnockdown::Step::Restore&&!handedOver) {
                if(r.occupied) {
                    // The routine is still whole: ask for it, as the game would. Else build it again.
                    if(reinterpret_cast<uintptr_t>(occupation)==r.occupation&&KnockdownOccupation(occupation,r.context)) {
                        AskRoutine(ai,occupation,r.instance);r.stage=1;r.tries=1;r.checkAt=r.recovery.age+.5f;r.traceUntil=r.recovery.age+2.f;
                        HandPunchLine("temporary-knockdown person=%08X restore=Occupation heightPercent=%.0f rising=%d",unsigned(r.instance),height*100,int(rising));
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
                AskRoutine(ai,occupation,r.instance);++r.tries;r.checkAt=r.recovery.age+.5f;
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
                r={};
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            HandPunchLine("temporary-knockdown recovery fault; new shoves disabled");
            handKnockdownReady=false;r={};
        }
    }
}
