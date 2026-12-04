// Included inside the x86 hand-hit runtime, after HandPunchLine.
// [VR] HandHitSound=1 enables this experimental sound-only feature; default 1 (0 turns it off).
// [VR] HandHitSoundVolume: percent of the game's own level, 50-2000, default 200.
// HandPunchLog controls its bounded diagnostics. Settings are read at launch.
// Set from the menu while playing; read on hits.
std::atomic<bool> handHitSoundEnabled{};bool handHitSoundReady{};
std::atomic<float> handHitSoundGain{1.f};std::atomic<int> handHitSoundPercent{HandHitSound::DefaultVolumePercent};
struct NativeHandHitAudio {
    void* handle{};
    bool fault{},gainSet{};
    void* Lookup(unsigned id) {
        __try {
            auto* p=reinterpret_cast<uint32_t*(__cdecl*)(unsigned)>(VA(0x5a4c80))(id);
            if(!p||p[0]!=5||p[2]!=HandHitSound::Definition||!p[1])return nullptr;
            return p;
        } __except(EXCEPTION_EXECUTE_HANDLER){fault=true;return nullptr;}
    }
    bool Create(void* definition) {
        __try {
            reinterpret_cast<void*(__cdecl*)(void**,void*)>(VA(0x5f08f0))(&handle,definition);
            return handle&&*reinterpret_cast<void**>(handle);
        } __except(EXCEPTION_EXECUTE_HANDLER){fault=true;return false;}
    }
    // Only a sound object the game made here (its type and gain as constructed) is changed.
    bool Gain(float gain) {
        __try {
            auto* sound=handle?*reinterpret_cast<unsigned char**>(handle):nullptr;
            if(!sound||*reinterpret_cast<uintptr_t*>(sound)!=VA(0xaa1010))return false;
            auto& value=*reinterpret_cast<float*>(sound+0x14);
            if(value!=1.f)return false;
            value=gain;gainSet=true;
            return true;
        } __except(EXCEPTION_EXECUTE_HANDLER){fault=true;return false;}
    }
    bool Position(const float* position) {
        __try {
            auto* sound=handle?*reinterpret_cast<void**>(handle):nullptr;
            if(!sound)return false;
            reinterpret_cast<void(__thiscall*)(void*,const float*)>(VA(0x5f2f70))(sound,position);
            return true;
        } __except(EXCEPTION_EXECUTE_HANDLER){fault=true;return false;}
    }
    void Close() {
        __try {
            if(handle)reinterpret_cast<void(__thiscall*)(void*)>(VA(0x45dad0))(&handle);
        } __except(EXCEPTION_EXECUTE_HANDLER){fault=true;}
        handle=nullptr;
    }
};
void InitHandHitSound() {
    wchar_t config[MAX_PATH]{};
    GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    handHitSoundEnabled=GetPrivateProfileIntW(L"VR",L"HandHitSound",1,config)!=0;
    handHitSoundReady=HandHitSoundNative::Matches(base);
    const int percent=int(GetPrivateProfileIntW(L"VR",L"HandHitSoundVolume",HandHitSound::DefaultVolumePercent,config));
    handHitSoundPercent=std::lround(HandHitSound::Gain(percent)*100.f);handHitSoundGain=HandHitSound::Gain(percent);
    HandPunchLine("hand-impact startup enabled=%d ready=%d definition=%u gain=%.2f",int(handHitSoundEnabled.load()),int(handHitSoundReady),HandHitSound::Definition,handHitSoundGain.load());
}
void PlayHandHitSound(bool accepted,bool weapon,const float* contact) {
    NativeHandHitAudio audio;
    const auto result=HandHitSound::Play(handHitSoundReady&&handHitSoundEnabled,accepted,weapon,contact,handHitSoundGain.load(),audio);
    if(result==HandHitSound::Result::Skipped)return;
    if(result==HandHitSound::Result::Fault)handHitSoundReady=false;
    HandPunchLine("hand-impact result=%s definition=%u gain=%s contact=(%.2f,%.2f,%.2f)",
        result==HandHitSound::Result::Queued?"queued-not-audibly-verified":
        result==HandHitSound::Result::Fault?"fault-disabled-for-launch":"resource-or-audio-unavailable",
        HandHitSound::Definition,audio.gainSet?"raised":"game",contact[0],contact[1],contact[2]);
}
