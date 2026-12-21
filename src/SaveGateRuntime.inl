#include "SaveGateTrace.h"
#include "WaterEffects.h"
#include "QuickCleanup.h"

// Included only in the 32-bit game module. Read native state, never issue or repeat a save.
namespace SaveGateTrace {
using namespace SessionTrace;
// Use the same default at startup and when rechecking a pending removal.
static bool cleanupRequested(const wchar_t* path){
    return path&&*path&&GetPrivateProfileIntW(L"VR",L"QuickSaveCleanup",1,path)==1;
}
static uintptr_t baseAddress;
static uintptr_t va(uintptr_t preferred){return baseAddress+preferred-0x400000;}
static unsigned site(void* p){return unsigned(uintptr_t(p)-baseAddress+0x400000);}
template<class T> static T field(uintptr_t p){T x;memcpy(&x,reinterpret_cast<void*>(p),sizeof x);return x;}
static bool snapshot(State& s){
    __try{
        const auto d=s.device=field<unsigned>(va(0xe51498));
        const auto m=s.manager=field<unsigned>(va(0x1c90d20));
        s.pool=field<unsigned>(va(0x1c462a0));
        s.serial=field<unsigned>(va(0x1c46298));
        if(d){
            s.ready=field<unsigned char>(d+0x90);s.enabled=field<unsigned char>(d+0x86);
            s.key=field<unsigned char>(d+0x134);s.previous=field<unsigned char>(d+0x235);
        }
        if(m){
            s.state=field<unsigned>(m);s.job=field<unsigned>(m+4)!=0;
            auto list=field<unsigned>(m+8);
            s.listReady=list&&field<unsigned>(m+16)!=UINT32_MAX&&field<unsigned char>(m+0x2c);
            if(list)s.listState=field<unsigned>(list+0x18);
            s.pending=field<unsigned char>(m+0x14);s.kind=field<unsigned char>(m+0x15);
            s.general=field<unsigned>(m+0x20);s.counter=field<unsigned>(m+0x24);
            s.overrideWait=field<unsigned char>(m+0x2d);s.delay=field<float>(m+0x30);
            s.cancel=field<unsigned char>(m+0x34);
        }
        auto clock=field<unsigned>(va(0x1c68dd0));
        if(clock)s.clock=float(field<int64_t>(clock))*1.e-6f;
        s.last=field<float>(va(0x1c79e84));
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#include "QuickOwnerTrace.inl"
static void detail(const char* stage,const State& s,unsigned allow){
    write(Quick,"stage=%s result=%u tap=%u input=%s ready=%u/%u f5=%u/%u state=%u job=%u general=%u pending=%u kind=%u wait=%s list=%u/%u counter=%u override=%u delay=%.3f cancel=%u game=%.3f last=%.3f delta=%.3f",
        stage,allow,quickTap.load(),s.input(),s.ready,s.enabled,s.key,s.previous,s.state,s.job,s.general,s.pending,s.kind,
        s.queue(),s.listReady,s.listState,s.counter,s.overrideWait,s.delay,s.cancel,s.clock,s.last,std::fabs(s.clock-s.last));
}
using Drain=unsigned(__cdecl*)(unsigned,unsigned);
using Gate=unsigned char(__thiscall*)(void*,unsigned);
using Request=void(__thiscall*)(void*,unsigned);
using Submit=void(__thiscall*)(void*,unsigned,unsigned,unsigned);
static Drain drain{},dispatch{};
static Gate eligible{},queueGate{};
static Request request{};
static Submit submit{};
static unsigned __cdecl observeFrame(unsigned a,unsigned b){
    SlowFrame::Scene::Phase timing(SlowFrame::Scene::Cleanup);
    const unsigned result=drain(a,b);
    Owner::expire();
    if(quick&&site(_ReturnAddress())==0x6315b6){
        static thread_local History history{};
        static thread_local unsigned epoch{};
        State s{};
        if(epoch!=quickEpoch.load()){epoch=quickEpoch.load();history={};}
        if(!snapshot(s)){
            if(history.valid)write(Quick,"frame snapshot unavailable");
            history.valid=false;
        }else{
            const auto now=GetTickCount();
            const auto tap=quickTap.load();
            Owner::frame(s,now,tap);
            if(history.sample(s,now,tap)){
                write(Quick,"frame generation=%u tap=%u heldMs=%u longestMs=%u",history.generation,tap,
                    s.counter?now-history.since:0,history.longest);
                detail("before-key",s,s.edge());
            }
        }
    }
    return result;
}
static unsigned char __fastcall observeEligibility(void* self,void*,unsigned arg){
    const auto caller=site(_ReturnAddress());
    const auto ok=eligible(self,arg);
    if(quick&&(caller==0x63160b||caller==0x73cf75)){
        State s{};
        if(snapshot(s))detail(caller==0x63160b?"F5-allowed":"submission-allowed",s,ok);
    }
    return ok;
}
static unsigned char __fastcall observeWait(void* self,void*,unsigned arg){
    const auto ok=queueGate(self,arg);
    if(quick&&site(_ReturnAddress())==0x73e8ab){
        static thread_local unsigned last{};
        static thread_local const char* reason{};
        State s{};
        if(snapshot(s)&&s.kind){
            auto now=GetTickCount();
            if(ok||now-last>=1000||reason!=s.queue()){
                detail("queue-allowed",s,ok);last=now;reason=s.queue();
            }
        }
    }
    return ok;
}
static void __fastcall observeRequest(void* self,void*,unsigned arg){
    const auto caller=site(_ReturnAddress());
    State before{};
    bool trace=quick&&caller==0x631654&&snapshot(before);
    request(self,arg);
    if(trace){
        State after{};
        if(snapshot(after))detail(before.pending?"already-pending":after.pending?"queued":"not-queued",after,arg);
    }
}
static void __fastcall observeSubmit(void* self,void*,unsigned a,unsigned b,unsigned c){
    const auto caller=site(_ReturnAddress());
    State s{};
    if(quick&&snapshot(s))detail(caller==0x73d64f?"manual-entry":s.kind?"quick-entry":"auto-entry",s,c);
    submit(self,a,b,c);
    if(quick&&snapshot(s))detail("submission-return",s,s.job);
}
static unsigned __cdecl observeEvent(unsigned id,unsigned value){
    if(id<0x1c2||id>0x1c5||(!quick&&(!Owner::cleanupAvailable||id>0x1c3)))return dispatch(id,value);
    const auto caller=site(_ReturnAddress());
    State first{},second{};
    const bool valid=snapshot(first);
    const auto identity=Owner::notice(id,caller,uintptr_t(_AddressOfReturnAddress()));
    const auto result=dispatch(id,value);
    if(valid&&snapshot(second)){
        if(id==0x1c3&&identity.immediate)Owner::record(identity,first,second);
        write(Quick,"event=%x caller=%x counter=%u->%u pending=%u->%u delay=%.3f serial=%u type=%u camera=%d general=%u state=%u",
        id,caller,first.counter,second.counter,first.pending,second.pending,second.delay,
        identity.serial,identity.type,camera.load(),first.general,first.state);
    }
    return result;
}
static void install(uintptr_t base){
    baseAddress=base;
    Owner::install();
    auto VA=[base](uintptr_t x){return base+x-0x400000;};
    auto add=[](uintptr_t address,void* hook,void** original){
        auto p=reinterpret_cast<void*>(address);
        if(MH_CreateHook(p,hook,original)!=MH_OK)return;
        if(MH_EnableHook(p)==MH_OK){
            ++gateObservers;
            if(hook==(void*)&observeFrame)SlowFrame::Scene::available(SlowFrame::Scene::Cleanup);
        }
        else MH_RemoveHook(p);
    };
    if(!memcmp(reinterpret_cast<void*>(VA(0x6315b1)),"\xe8\x0a\x7c\xfd\xff\x8b\x35",7)&&
       !memcmp(reinterpret_cast<void*>(VA(0x6091c0)),"\x57\x8b\x3d",3)&&
       field<unsigned>(VA(0x6091c3))==VA(0xe04eb4)&&
       !memcmp(reinterpret_cast<void*>(VA(0x6091c7)),"\x85\xff\x0f\x84\xaa\x00\x00\x00",8))
        add(VA(0x6091c0),(void*)&observeFrame,(void**)&drain);
    if(!memcmp(reinterpret_cast<void*>(VA(0x73c590)),"\x57\x8b\xf9\x80\x7f\x34\x01\x74\x14",9)&&
       !memcmp(reinterpret_cast<void*>(VA(0x631606)),"\xe8\x85\xaf\x10\x00\x84\xc0\x74\x54",9))
        add(VA(0x73c590),(void*)&observeEligibility,(void**)&eligible);
    if(!memcmp(reinterpret_cast<void*>(VA(0x73c650)),"\xd9\xee\xd8\x59\x30\xdf\xe0\xf6\xc4\x05",10)&&
       !memcmp(reinterpret_cast<void*>(VA(0x73e8a6)),"\xe8\xa5\xdd\xff\xff\x84\xc0\x74\x29",9))
        add(VA(0x73c650),(void*)&observeWait,(void**)&queueGate);
    if(!memcmp(reinterpret_cast<void*>(VA(0x73d0c0)),"\x83\xec\x10\x53\x55\x56\x8b\xf1",8)&&
       !memcmp(reinterpret_cast<void*>(VA(0x63164f)),"\xe8\x6c\xba\x10\x00\xd9\x44\x24\x18",9))
        add(VA(0x73d0c0),(void*)&observeRequest,(void**)&request);
    if(!memcmp(reinterpret_cast<void*>(VA(0x73cf60)),"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x54\x53\x56\x57",12)&&
       !memcmp(reinterpret_cast<void*>(VA(0x73d07c)),"\xc2\x0c\x00",3))
        add(VA(0x73cf60),(void*)&observeSubmit,(void**)&submit);
    if(!memcmp(reinterpret_cast<void*>(VA(0x8205e0)),"\x8b\x44\x24\x08\x8b\x4c\x24\x04\x50\x6a\x00\x51\xe8\x2f\xfe\xff\xff",17))
        add(VA(0x8205e0),(void*)&observeEvent,(void**)&dispatch);
}
}
