// Included after PunchBones. No damage message, goal reset, occupation stop,
// saved bone palettes, or raw restoration of engine-owned activity pointers.
struct TemporaryKnockdown {
    uintptr_t instance{},actor{},health{},world{},occupation{},context{};
    uint32_t id{};
    float scale{},before{},healthBefore{},poolBefore{};int bones{},reports{};
    bool occupied{};
    HandKnockdown::Recovery recovery;
};
TemporaryKnockdown temporaryKnockdowns[16]{};
bool TemporaryKnockdownBusy(uintptr_t instance) {
    for(const auto& r:temporaryKnockdowns)if(r.instance==instance)return true;
    return false;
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
                handKnockdownReady=false;r={};continue;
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
            const auto step=r.recovery.Update(dt,falling,rising,activity,valid,height);
            if(step==HandKnockdown::Step::Restore) {
                auto* ai=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x63a8f0))(instance);
                auto* occupation=ai?*reinterpret_cast<unsigned char**>(ai+0x2b8):nullptr;
                if(!ai||*reinterpret_cast<unsigned char**>(ai+0x88)!=actor||
                   (r.occupied&&(reinterpret_cast<uintptr_t>(occupation)!=r.occupation||!KnockdownOccupation(occupation,r.context)))) {
                    HandPunchLine("temporary-knockdown person=%08X recovery context lost; no reset attempted",unsigned(r.instance));
                    handKnockdownReady=false;r={};continue;
                }
                // Deliberately bypass 78D000's stale poseOn shortcut by requesting
                // the native action, retaining all of its current owned context.
                KnockdownRequest(ai,r.occupied?"Occupation":"Idle");
                HandPunchLine("temporary-knockdown person=%08X restore=%s heightPercent=%.0f rising=%d",
                    unsigned(r.instance),r.occupied?"Occupation":"Idle",height*100,int(rising));
            } else if(step==HandKnockdown::Step::Recovered||step==HandKnockdown::Step::Failed) {
                HandPunchLine("temporary-knockdown person=%08X result=%s heightPercent=%.0f activity=%d",
                    unsigned(r.instance),step==HandKnockdown::Step::Recovered?"pose-restored":"recovery-unconfirmed",height*100,int(activity));
                if(step==HandKnockdown::Step::Failed)handKnockdownReady=false;
                r={};
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            HandPunchLine("temporary-knockdown recovery fault; new shoves disabled");
            handKnockdownReady=false;r={};
        }
    }
}
