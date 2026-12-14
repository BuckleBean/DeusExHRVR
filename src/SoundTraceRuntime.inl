// Included in EngineCamera.cpp. [VR] SoundTraceLog=1 writes DeusExHRVR-sound-trace.log,
// replaced each launch, at most SoundTrace::MaxLines lines: every sound the game starts
// (its definition and the code that asked for it), where it is placed, and every object
// sound-table event. Observation only: arguments pass through unchanged. 0 (the
// default) installs nothing. Read at launch.
namespace SoundTraceRuntime {
std::mutex mutex;FILE* file{};unsigned lines{};std::atomic<bool> on{};bool ready{};
void Line(const char* format,...) {
    std::lock_guard lock(mutex);
    if(!on||lines>=SoundTrace::MaxLines)return;
    if(!file&&fopen_s(&file,"DeusExHRVR-sound-trace.log","w")){LogState::error(18);return;}
    ++lines;
    fprintf(file,"%llu ",GetTickCount64());
    va_list args;va_start(args,format);vfprintf(file,format,args);va_end(args);
    if(lines>=SoundTrace::MaxLines)fputs(" [log full]",file);
    fputc('\n',file);if(fflush(file))LogState::error(18);else LogState::note(18,lines>=SoundTrace::MaxLines);
}
uintptr_t Preferred(uintptr_t v){return v-base+0x400000;}
// Up to four return addresses into the game's code found on the stack above `from`.
void Callers(const void* from,char* out,size_t size) {
    out[0]=0;size_t used=0;int found=0;
    __try {
        auto* p=static_cast<const uintptr_t*>(from);
        for(int i=0;i<64&&found<4;i++) {
            const uintptr_t v=p[i],pv=Preferred(v);
            if(pv<SoundTrace::TextStart+7||pv>=SoundTrace::TextEnd)continue;
            if(!SoundTrace::AfterCall(reinterpret_cast<const unsigned char*>(v-7)))continue;
            const int n=sprintf_s(out+used,size-used,"%s%06X",found?",":"",unsigned(pv));
            if(n<0)break;used+=size_t(n);++found;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){}
}
// Definition id (+8) and type (+0) as 0x5A4C80 returns them; 0 if unreadable.
void Definition(const void* d,unsigned& type,unsigned& id) {
    type=id=0;
    __try{if(d){type=static_cast<const uint32_t*>(d)[0];id=static_cast<const uint32_t*>(d)[2];}}
    __except(EXCEPTION_EXECUTE_HANDLER){type=id=0;}
}
// An instance's position (+0x20), as the hits use for a character.
bool Where(uintptr_t instance,float* at){return instance&&ReadSprintMemory(instance+0x20,at,12);}
bool Point(const void* p,float* at){return p&&ReadSprintMemory(reinterpret_cast<uintptr_t>(p),at,12);}

using Create=void**(__thiscall*)(void*,void**,void*,float,uint32_t,uint32_t);
Create originalCreate{};
void** __fastcall CreateHook(void* self,void*,void** out,void* definition,float delay,uint32_t a4,uint32_t a5) {
    if(!on)return originalCreate(self,out,definition,delay,a4,a5);
    char callers[64];Callers(&out,callers,sizeof(callers));
    const uintptr_t from=Preferred(reinterpret_cast<uintptr_t>(_ReturnAddress()));
    auto* r=originalCreate(self,out,definition,delay,a4,a5);
    unsigned type{},id{};Definition(definition,type,id);
    void* sound{};__try{sound=out&&*out?*reinterpret_cast<void**>(*out):nullptr;}__except(EXCEPTION_EXECUTE_HANDLER){sound=nullptr;}
    Line("create definition=%u type=%u sound=%p delay=%.2f from=%06X callers=%s",id,type,sound,delay,unsigned(from),callers);
    return r;
}
using Place=void(__thiscall*)(void*,const float*);
Place originalPlace{};
void __fastcall PlaceHook(void* sound,void*,const float* position) {
    originalPlace(sound,position);
    if(!on)return;
    float at[3]{};
    if(Point(position,at))Line("place sound=%p at=%.0f,%.0f,%.0f from=%06X",sound,at[0],at[1],at[2],unsigned(Preferred(reinterpret_cast<uintptr_t>(_ReturnAddress()))));
}
// 0x605370(reference, instance, position, switch, ?, flag, strength, flag, ?): cdecl.
using Play=void(__cdecl*)(const unsigned char*,uintptr_t,const float*,uint32_t,uint32_t,uint32_t,float,uint32_t,uint32_t);
Play originalPlay{};
void __cdecl PlayHook(const unsigned char* reference,uintptr_t instance,const float* position,uint32_t switchValue,uint32_t a5,uint32_t a6,float strength,uint32_t a8,uint32_t a9) {
    if(!on)return originalPlay(reference,instance,position,switchValue,a5,a6,strength,a8,a9);
    unsigned kind=0xff;uintptr_t definition{};
    __try{if(reference){kind=reference[0];definition=*reinterpret_cast<const uintptr_t*>(reference+4);}}__except(EXCEPTION_EXECUTE_HANDLER){kind=0xfe;}
    unsigned type{},id{};if(kind==0)Definition(reinterpret_cast<const void*>(definition),type,id);
    float at[3]{},object[3]{};const bool placed=Point(position,at),known=Where(instance,object);
    Line("object-sound kind=%u definition=%u instance=%08X object=%.0f,%.0f,%.0f%s switch=%u a5=%u flag=%u strength=%.3f flag2=%u a9=%u at=%s%.0f,%.0f,%.0f from=%06X",
        kind,id,unsigned(instance),object[0],object[1],object[2],known?"":"(unknown)",switchValue&0xffff,a5,a6&0xff,strength,a8&0xff,a9,placed?"":"none ",at[0],at[1],at[2],
        unsigned(Preferred(reinterpret_cast<uintptr_t>(_ReturnAddress()))));
    originalPlay(reference,instance,position,switchValue,a5,a6,strength,a8,a9);
}
// 0x605820(instance, data, event, ?, position, table): cdecl.
using EventA=void(__cdecl*)(uintptr_t,uintptr_t,uint32_t,uint32_t,const float*,uint32_t);
EventA originalEventA{};
void __cdecl EventAHook(uintptr_t instance,uintptr_t data,uint32_t event,uint32_t a4,const float* position,uint32_t table) {
    if(!on)return originalEventA(instance,data,event,a4,position,table);
    float at[3]{};const bool placed=Point(position,at);
    char callers[64];Callers(&instance,callers,sizeof(callers));
    Line("object-event A instance=%08X event=%u a4=%u table=%08X at=%s%.0f,%.0f,%.0f callers=%s",unsigned(instance),event,a4,table,placed?"":"none ",at[0],at[1],at[2],callers);
    originalEventA(instance,data,event,a4,position,table);
}
// 0x605B00(table, instance, event, position): cdecl.
using EventB=void(__cdecl*)(uintptr_t,uintptr_t,uint32_t,const float*);
EventB originalEventB{};
void __cdecl EventBHook(uintptr_t table,uintptr_t instance,uint32_t event,const float* position) {
    if(!on)return originalEventB(table,instance,event,position);
    float at[3]{};const bool placed=Point(position,at);
    char callers[64];Callers(&table,callers,sizeof(callers));
    Line("object-event B instance=%08X event=%u table=%08X at=%s%.0f,%.0f,%.0f callers=%s",unsigned(instance),event,table,placed?"":"none ",at[0],at[1],at[2],callers);
    originalEventB(table,instance,event,position);
}
// 0x605950: cdecl, its arguments are logged raw (meaning not yet known).
using EventC=void(__cdecl*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
EventC originalEventC{};
void __cdecl EventCHook(uint32_t a1,uint32_t a2,uint32_t a3,uint32_t a4,uint32_t a5,uint32_t a6,uint32_t a7,uint32_t a8) {
    if(!on)return originalEventC(a1,a2,a3,a4,a5,a6,a7,a8);
    char callers[64];Callers(&a1,callers,sizeof(callers));
    Line("object-event C args=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X callers=%s",a1,a2,a3,a4,a5,a6,a7,a8,callers);
    originalEventC(a1,a2,a3,a4,a5,a6,a7,a8);
}
}
void InstallSoundTrace() {
    using SoundTraceRuntime::on;using SoundTraceRuntime::Line;
    wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    on=GetPrivateProfileIntW(L"VR",L"SoundTraceLog",0,config)!=0;
    if(!on&&!devObservers)return;
    if(!SoundTrace::Matches(base)){Line("startup off:gameCodeDiffers");on=false;return;}
    struct Target{uintptr_t address;void* hook;void** original;const char* name;};
    const Target targets[]{
        {0x5f3710,(void*)&SoundTraceRuntime::CreateHook,(void**)&SoundTraceRuntime::originalCreate,"create"},
        {0x5f2f70,(void*)&SoundTraceRuntime::PlaceHook,(void**)&SoundTraceRuntime::originalPlace,"place"},
        {0x605370,(void*)&SoundTraceRuntime::PlayHook,(void**)&SoundTraceRuntime::originalPlay,"objectSound"},
        {0x605820,(void*)&SoundTraceRuntime::EventAHook,(void**)&SoundTraceRuntime::originalEventA,"eventA"},
        {0x605b00,(void*)&SoundTraceRuntime::EventBHook,(void**)&SoundTraceRuntime::originalEventB,"eventB"},
        {0x605950,(void*)&SoundTraceRuntime::EventCHook,(void**)&SoundTraceRuntime::originalEventC,"eventC"},
    };
    char result[160]{};size_t used=0;
    bool complete=true;
    for(const auto& t:targets) {
        auto* at=reinterpret_cast<void*>(VA(t.address));
        bool ok=MH_CreateHook(at,t.hook,t.original)==MH_OK;
        if(ok&&MH_EnableHook(at)!=MH_OK){MH_RemoveHook(at);ok=false;}
        complete&=ok;
        const int n=sprintf_s(result+used,sizeof(result)-used," %s=%d",t.name,int(ok));
        if(n>0)used+=size_t(n);
    }
    SoundTraceRuntime::ready=complete;
    if(!complete)on=false;
    Line("startup base=%08X hooks:%s",unsigned(base),result);
}
