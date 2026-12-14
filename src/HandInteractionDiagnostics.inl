// Read-only comparison of physical hits and the game's own reward/energy calls.
// Included by HandPunchRuntime.inl. No hooks are installed unless requested.
std::mutex takedownLogMutex;
unsigned takedownLogLines{};
void TakedownLine(const char* format,...) {
    if(!handTakedownLog)return;
    std::lock_guard lock(takedownLogMutex);
    if(takedownLogLines>=2000)return;
    FILE* f{};
    if(LogState::open(3,&f,"DeusExHRVR-hand-takedown.log",takedownLogLines?"a":"w"))return;
    ++takedownLogLines;
    fprintf(f,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);
    if(takedownLogLines==2000)fputs(" [log full]",f);
    fputc('\n',f);LogState::close(3,f,takedownLogLines>=2000);
}
struct RewardSnapshot {
    uintptr_t instance{};unsigned baseXp{},nonlethalXp{};
    unsigned gate{},accounted{},eligibleFlag{};float health{},pool{};bool readable{};
};
RewardSnapshot ReadRewardSnapshot(void* value) {
    RewardSnapshot s;
    __try {
        const auto* a=static_cast<unsigned char*>(value);
        const auto* instance=*reinterpret_cast<unsigned char* const*>(a+0x40);
        const auto* data=*reinterpret_cast<unsigned char* const*>(instance+0x4c);
        const auto* flags=*reinterpret_cast<unsigned char* const*>(instance+0x128);
        const auto* health=*reinterpret_cast<unsigned char* const*>(a+0x64);
        s.instance=reinterpret_cast<uintptr_t>(instance);
        s.gate=a[0x130];s.accounted=a[0x13c];s.eligibleFlag=flags?((flags[8]>>5)&1):0;
        s.baseXp=*reinterpret_cast<const unsigned*>(data+0x760);
        s.nonlethalXp=*reinterpret_cast<const unsigned*>(data+0x764);
        s.health=*reinterpret_cast<const float*>(health+0x5c);
        s.pool=*reinterpret_cast<const float*>(health+0x58);s.readable=true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return s;
}
void LogRewardSnapshot(const char* stage,void* actor,int allowed=-1) {
    if(!handTakedownLog)return;
    const auto s=ReadRewardSnapshot(actor);
    TakedownLine("%s actor=%p person=%08X readable=%d allowed=%d gate=%u accounted=%u eligibleFlag=%u baseXP=%u nonlethalXP=%u health=%.1f pool=%.1f",
        stage,actor,unsigned(s.instance),int(s.readable),allowed,s.gate,s.accounted,s.eligibleFlag,s.baseXp,s.nonlethalXp,s.health,s.pool);
}
using RewardEligibleCall=bool(__thiscall*)(void*,bool*);
RewardEligibleCall originalRewardEligible{};
bool __fastcall RewardEligibleHook(void* self,void*,bool* civilian) {
    const bool allowed=originalRewardEligible(self,civilian);
    // Eligibility may be polled every frame. Keep the log for actual candidates.
    if(allowed)LogRewardSnapshot("native-eligible",self,1);
    return allowed;
}
using EnergySpendCall=bool(__thiscall*)(void*,int);
EnergySpendCall originalEnergySpend{};
bool __fastcall EnergySpendHook(void* self,void*,int index) {
    float before{},after{};
    ReadSprintMemory(reinterpret_cast<uintptr_t>(self)+4,&before,4);
    const bool result=originalEnergySpend(self,index);
    ReadSprintMemory(reinterpret_cast<uintptr_t>(self)+4,&after,4);
    if(index>=0xb&&index<=0xe)TakedownLine("native-takedown-energy index=%d allowed=%d before=%.3f after=%.3f",index,int(result),before,after);
    return result;
}
using XpReceiveCall=void(__cdecl*)(void*,const void*);
XpReceiveCall originalXpReceive{};
void __cdecl XpReceiveHook(void* self,const void* event) {
    unsigned before{},after{},amount{},quantity{};
    ReadSprintMemory(reinterpret_cast<uintptr_t>(self)+0xc,&before,4);
    ReadSprintMemory(reinterpret_cast<uintptr_t>(event)+8,&amount,4);
    ReadSprintMemory(reinterpret_cast<uintptr_t>(event)+0x10,&quantity,4);
    originalXpReceive(self,event);
    ReadSprintMemory(reinterpret_cast<uintptr_t>(self)+0xc,&after,4);
    TakedownLine("native-XP amount=%u quantity=%u totalBefore=%u totalAfter=%u",amount,quantity,before,after);
}
bool InstallTakedownDiagnostics() {
    if(!handTakedownLog)return true;
    struct Hook {uintptr_t address;void* hook;void** original;const char* bytes;size_t length;};
    const Hook hooks[]{
        {0x786a30,(void*)&RewardEligibleHook,(void**)&originalRewardEligible,"\x8b\x41\x40\x8d\x90\x20\x01\x00\x00\x56\x85\xd2\x74",13},
        {0x65e960,(void*)&EnergySpendHook,(void**)&originalEnergySpend,"\x8b\x44\x24\x04\x56\x8b\xf1\x8b\x0e\x50\xe8\x11\x8d",13},
        {0x65c890,(void*)&XpReceiveHook,(void**)&originalXpReceive,"\x8b\x44\x24\x08\x8b\x48\x08\x51\x8b\x4c\x24\x08\xe8",13},
    };
    for(const auto& h:hooks)if(memcmp(reinterpret_cast<void*>(VA(h.address)),h.bytes,h.length)) {
        TakedownLine("diagnostics off: game code differs at %06X",unsigned(h.address));return false;
    }
    unsigned created=0;
    for(const auto& h:hooks) {
        auto* at=reinterpret_cast<void*>(VA(h.address));
        if(MH_CreateHook(at,h.hook,h.original)!=MH_OK)break;
        ++created;
    }
    bool ok=created==std::size(hooks);
    if(ok)for(const auto& h:hooks)if(MH_EnableHook(reinterpret_cast<void*>(VA(h.address)))!=MH_OK){ok=false;break;}
    if(!ok)for(unsigned i=0;i<created;i++) {
        auto* at=reinterpret_cast<void*>(VA(hooks[i].address));MH_DisableHook(at);MH_RemoveHook(at);
    }
    TakedownLine("diagnostics %s; read-only, no reward or energy changes",ok?"ready":"off: hook failed");
    return ok;
}
