// Included inside the x86 hand-hit runtime, after HandPunchLine.
// [VR] HandHitSound=1 enables this experimental sound-only feature; default 0.
// HandPunchLog controls its bounded diagnostics. Settings are read at launch.
bool handHitSoundEnabled{},handHitSoundReady{};
struct NativeHandHitAudio {
    void* handle{};
    bool fault{};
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
    handHitSoundEnabled=GetPrivateProfileIntW(L"VR",L"HandHitSound",0,config)!=0;
    handHitSoundReady=handHitSoundEnabled&&HandHitSoundNative::Matches(base);
    HandPunchLine("hand-impact startup enabled=%d ready=%d definition=%u",int(handHitSoundEnabled),int(handHitSoundReady),HandHitSound::Definition);
}
void PlayHandHitSound(bool accepted,bool weapon,const float* contact) {
    NativeHandHitAudio audio;
    const auto result=HandHitSound::Play(handHitSoundReady,accepted,weapon,contact,audio);
    if(result==HandHitSound::Result::Skipped)return;
    if(result==HandHitSound::Result::Fault)handHitSoundReady=false;
    HandPunchLine("hand-impact result=%s definition=%u contact=(%.2f,%.2f,%.2f)",
        result==HandHitSound::Result::Queued?"queued-not-audibly-verified":
        result==HandHitSound::Result::Fault?"fault-disabled-for-launch":"resource-or-audio-unavailable",
        HandHitSound::Definition,contact[0],contact[1],contact[2]);
}
