// Single-target takedown accounting without creating a cinematic controller.
// Pending records keep identities, never blindly dereference retained pointers.
struct HandTakedownPending {
    uintptr_t instance{},actor{},health{},player{},playerActor{},world{};
    uint32_t targetId{},playerId{},baseXp{},nonlethalXp{};
    uint64_t started{};float charged{},age{};
    bool eligible{},lethal{},delivered{},contested{};
};
HandTakedownPending handTakedowns[16]{};
uint64_t takedownNoEnergyUntil{};
unsigned char* TakedownFind(uint32_t id) {
    return reinterpret_cast<unsigned char*(__cdecl*)(uint32_t)>(VA(0x6082a0))(id);
}
uintptr_t TakedownWorld(){return *reinterpret_cast<uintptr_t*>(VA(0x1c7bf64));}
unsigned char* TakedownPlayer(const HandTakedownPending& r) {
    if(TakedownWorld()!=r.world)return nullptr;
    auto* instance=TakedownFind(r.playerId);
    if(reinterpret_cast<uintptr_t>(instance)!=r.player)return nullptr;
    auto* actor=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x77f9c0))(instance);
    return reinterpret_cast<uintptr_t>(actor)==r.playerActor?actor:nullptr;
}
void CancelHandTakedown(int index,const char* reason) {
    const auto r=handTakedowns[index];handTakedowns[index]={}; // close before native callbacks
    if(!r.instance)return;
    __try {
        auto* player=TakedownPlayer(r);
        if(player&&r.charged>0)
            reinterpret_cast<void(__thiscall*)(void*,float)>(VA(0x65e9b0))(player+0x278,r.charged);
        TakedownLine("takedown cancelled reason=%s person=%08X refund=%.3f samePlayer=%d",reason,unsigned(r.instance),player?r.charged:0.f,int(player!=nullptr));
    } __except(EXCEPTION_EXECUTE_HANDLER) {TakedownLine("takedown cancellation fault; record closed");}
}
int BeginHandTakedown(unsigned char* health,unsigned char* actor,unsigned char* instance,void* playerValue,bool lethal,int& slot) {
    if(!handTakedownReady)return PunchParityUnavailable;
    int freeSlot=-1;
    for(int i=0;i<int(std::size(handTakedowns));i++) {
        if(handTakedowns[i].instance==reinterpret_cast<uintptr_t>(instance))return PunchPending;
        if(!handTakedowns[i].instance&&freeSlot<0)freeSlot=i;
    }
    if(freeSlot<0)return PunchPending; // never evict an unsettled energy reservation
    if(GetTickCount64()<takedownNoEnergyUntil)return PunchNoEnergy;
    auto* player=static_cast<unsigned char*>(playerValue);
    auto* playerActor=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x77f9c0))(player);
    if(!playerActor)return PunchParityUnavailable;
    HandTakedownPending r;
    r.targetId=*reinterpret_cast<uint32_t*>(instance+0xc);
    r.playerId=*reinterpret_cast<uint32_t*>(player+0xc);
    if(TakedownFind(r.targetId)!=instance||TakedownFind(r.playerId)!=player)return PunchParityUnavailable;
    r.instance=reinterpret_cast<uintptr_t>(instance);r.actor=reinterpret_cast<uintptr_t>(actor);
    r.health=reinterpret_cast<uintptr_t>(health);r.player=reinterpret_cast<uintptr_t>(player);
    r.playerActor=reinterpret_cast<uintptr_t>(playerActor);r.world=TakedownWorld();
    if(!r.world)return PunchParityUnavailable;
    bool civilian=false;
    r.eligible=reinterpret_cast<bool(__thiscall*)(void*,bool*)>(VA(0x786a30))(actor,&civilian);
    auto* data=*reinterpret_cast<unsigned char**>(instance+0x4c);
    r.baseXp=*reinterpret_cast<uint32_t*>(data+0x760);
    r.nonlethalXp=*reinterpret_cast<uint32_t*>(data+0x764);
    r.lethal=lethal;r.started=GetTickCount64();
    const float before=*reinterpret_cast<float*>(playerActor+0x27c);
    if(!std::isfinite(before)||before<0)return PunchParityUnavailable;
    // The native function checks affordability, honors no-cost mode, resets the
    // recharge clock, and provides the native insufficient-energy notification.
    if(!reinterpret_cast<bool(__thiscall*)(void*,int)>(VA(0x65e960))(playerActor+0x278,lethal?0xb:0xc)) {
        takedownNoEnergyUntil=GetTickCount64()+400;return PunchNoEnergy;
    }
    r.charged=std::max(0.f,before-*reinterpret_cast<float*>(playerActor+0x27c));
    handTakedowns[freeSlot]=r;slot=freeSlot;
    TakedownLine("takedown reserved person=%08X lethal=%d charged=%.3f eligible=%d baseXP=%u nonlethalXP=%u",unsigned(r.instance),int(lethal),r.charged,int(r.eligible),r.baseXp,r.nonlethalXp);
    return PunchOk;
}
struct TakedownXpEvent {uint32_t type,zero,amount;const void* description;uint32_t quantity;};
static_assert(sizeof(TakedownXpEvent)==20);
void TakedownAward(uint32_t amount,const void* description) {
    if(!amount)return;
    const TakedownXpEvent event{0x36,0,amount,description,1};
    reinterpret_cast<void(__cdecl*)(uint32_t,const void*,void*)>(VA(0x820600))(6,&event,nullptr);
}
void CompleteHandTakedown(int index,unsigned char* actor) {
    const auto r=handTakedowns[index];
    auto* globals=*reinterpret_cast<unsigned char**>(VA(0x1cadf38));
    auto* rewards=*reinterpret_cast<unsigned char**>(globals+0x160);
    if(!rewards)return; // keep the reservation until the table is available
    const bool nativePaid=actor[0x13c]!=0;
    const bool rewarded=r.eligible&&(r.baseXp||(!r.lethal&&r.nonlethalXp));
    // Mark before publishing events, matching the cinematic's accounting guard.
    // If normal outcome XP got here first, leave it intact and add only bonuses.
    if(rewarded&&!nativePaid)reinterpret_cast<void(__thiscall*)(void*)>(VA(0x7859d0))(actor);
    handTakedowns[index]={}; // prevents reentrant or repeated completion
    if(rewarded) {
        if(!nativePaid) {
            TakedownAward(r.baseXp,rewards+0x14);
            if(!r.lethal)TakedownAward(r.nonlethalXp,rewards+0x20);
        }
        TakedownAward(*reinterpret_cast<uint32_t*>(rewards+0xc),rewards+0x50);
        // Native completion also selects a count-specific bonus. A hand hit is
        // one victim; never copy a stale multi-takedown count from the controller.
        const auto count=*reinterpret_cast<uint32_t*>(rewards+0x100);
        const auto* entries=*reinterpret_cast<unsigned char**>(rewards+0x104);
        if(entries&&count<=64)for(uint32_t i=0;i<count;i++) {
            const auto* entry=entries+i*0x14;
            if(entry[0]==1){TakedownAward(*reinterpret_cast<const uint32_t*>(entry+0x10),entry+4);break;}
        }
    }
    TakedownLine("takedown completed person=%08X lethal=%d nativeAlreadyPaid=%d rewardEligible=%d charged=%.3f",unsigned(r.instance),int(r.lethal),int(nativePaid),int(rewarded),r.charged);
}
void UpdateHandTakedowns(void* updatedHealth,float dt) {
    for(int i=0;i<int(std::size(handTakedowns));i++) {
        auto& r=handTakedowns[i];
        if(!r.instance)continue;
        __try {
            if(!TakedownPlayer(r)){CancelHandTakedown(i,"player-or-world-changed");continue;}
            auto* instance=TakedownFind(r.targetId);
            if(reinterpret_cast<uintptr_t>(instance)!=r.instance){CancelHandTakedown(i,"target-unloaded");continue;}
            // Resolve through the game before touching any target memory.
            auto* actor=reinterpret_cast<unsigned char*(__cdecl*)(void*)>(VA(0x786450))(instance);
            if(reinterpret_cast<uintptr_t>(actor)!=r.actor||*reinterpret_cast<uintptr_t*>(actor+0x64)!=r.health) {
                CancelHandTakedown(i,"target-replaced");continue;
            }
            if(r.health!=reinterpret_cast<uintptr_t>(updatedHealth))continue;
            const bool dead=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea20))(actor);
            const bool out=reinterpret_cast<bool(__thiscall*)(void*)>(VA(0x77ea50))(actor);
            if(dead||out) {
                if(r.delivered&&(r.contested||(r.lethal?!dead:dead))) {
                    // Our damage landed, but another hit contributed or the
                    // outcome changed. Keep the cost; do not invent bonus credit.
                    TakedownLine("takedown ambiguous outcome person=%08X; no extra XP",unsigned(r.instance));
                    r={};
                }
                else if(r.delivered&&(r.lethal?dead:(!dead&&out)))CompleteHandTakedown(i,actor);
                else CancelHandTakedown(i,"different-outcome");
                continue;
            }
            if(std::isfinite(dt)&&dt>0)r.age+=std::min(dt,.25f);
            // Game time, not wall time: opening a menu must not cancel a queued KO.
            auto* health=static_cast<unsigned char*>(updatedHealth);
            if(r.age>=3.f&&!*reinterpret_cast<uint32_t*>(health+0xa8))CancelHandTakedown(i,"no-outcome");
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            CancelHandTakedown(i,"settlement-fault");handTakedownReady=false;
        }
    }
}
using TakedownDamageCall=void(__thiscall*)(void*,const void*);
TakedownDamageCall originalTakedownDamage{};
void NoteTakedownDamage(void* health,const void* value) {
    __try {
        const auto* event=static_cast<const unsigned char*>(value);
        for(auto& r:handTakedowns)if(r.instance&&r.health==reinterpret_cast<uintptr_t>(health)) {
            const bool ours=!r.delivered&&*reinterpret_cast<const uintptr_t*>(event+0x40)==r.player&&
                *reinterpret_cast<const int*>(event+0x30)==(r.lethal?0xf:0x12)&&
                *reinterpret_cast<const float*>(event+0x38)==HandPunch::Amount&&
                *reinterpret_cast<const int*>(event+0x5c)==1&&*reinterpret_cast<const int*>(event+0x60)==3;
            if(ours)r.delivered=true;else r.contested=true;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {handTakedownReady=false;}
}
void __fastcall TakedownDamageHook(void* self,void*,const void* event) {
    NoteTakedownDamage(self,event);
    originalTakedownDamage(self,event);
    UpdateHandTakedowns(self,0); // lethal damage can finish inside this call
}
bool InstallHandTakedowns() {
    if(!handHitTakedowns)return false;
    // Check these before the optional diagnostic hooks modify their entries.
    if(memcmp(reinterpret_cast<void*>(VA(0x786a30)),"\x8b\x41\x40\x8d\x90\x20\x01\x00\x00\x56\x85\xd2\x74",13)||
       memcmp(reinterpret_cast<void*>(VA(0x65e960)),"\x8b\x44\x24\x04\x56\x8b\xf1\x8b\x0e\x50\xe8\x11\x8d",13)||
       memcmp(reinterpret_cast<void*>(VA(0x65e9b0)),"\x51\xd9\x44\x24\x08\x56\x8b\xf1\xd8\x46\x04\x8b\x0e",13)||
       memcmp(reinterpret_cast<void*>(VA(0x7859d0)),"\xc6\x81\x3c\x01\x00\x00\x01\xc3",8)||
       memcmp(reinterpret_cast<void*>(VA(0x6082a0)),"\x8b\x4c\x24\x04\x33\xd2\x8b\xc1",8)||
       memcmp(reinterpret_cast<void*>(VA(0x668990)),"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x94\x00\x00\x00\x53",13))return false;
    auto* target=reinterpret_cast<void*>(VA(0x668990));
    if(MH_CreateHook(target,(void*)&TakedownDamageHook,(void**)&originalTakedownDamage)!=MH_OK)return false;
    if(MH_EnableHook(target)!=MH_OK){MH_RemoveHook(target);return false;}
    return true;
}
