#include "WaterEffects.h"
#include "LogState.h"
#include <MinHook.h>
#include <intrin.h>

namespace WaterEffects {
namespace {
struct Reader {
    bool operator()(uint32_t p,void* dst,size_t n)const{
        if(p<65536||p>UINT32_MAX-n)return false;
        __try{memcpy(dst,reinterpret_cast<const void*>(p),n);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    template<class T> bool operator()(uint32_t p,T& v)const{return (*this)(p,&v,sizeof v);}
};
using Spawn=uint32_t(__cdecl*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
Spawn original{};
uint32_t image{},poolVA{};
std::atomic<unsigned> options{};
std::atomic<bool> ready{},restart{};
Tracker tracker{};
std::atomic<unsigned> requests{},unknown{},skipped{},created{},declined{},untagged{},low{Capacity};
void observe(unsigned used){
    if(used>Capacity)return;
    unsigned last=low.load();
    while(Capacity-used<last&&!low.compare_exchange_weak(last,Capacity-used)){}
}

// Leave all other callers and channels on the native path, including the
// second channel at the same call site. The caller tests for null at 592de5.
uint32_t __cdecl hook(uint32_t state,uint32_t hit,uint32_t kind,uint32_t flags,uint32_t channel){
    const unsigned mode=options.load();
    Reader read;
    const auto caller=uintptr_t(_ReturnAddress())-image+0x400000;
    const auto route=mode?classify(read,caller,state,channel):Route::Other;
    const bool trace=(mode&TraceBit)!=0;
    if(trace&&route==Route::Unknown)++unknown;
    if(route!=Route::Match)return original(state,hit,kind,flags,channel);
    uint32_t used{};
    const bool known=read(poolVA,used)&&used<=Capacity;
    if(trace){
        ++requests;
        if(known)observe(used);
    }
    if(known&&refuse((mode&GuardBit)!=0,route,used)){
        if(trace)++skipped;
        return 0;
    }
    const auto result=original(state,hit,kind,flags,channel);
    if(trace){
        if(!result)++declined;
        else{
            ++created;
            uint32_t slots{},serial{};
            const int index=read(poolVA+16,slots)?slot(slots,result):-1;
            if(index>=0&&read(result+16,serial)&&serial)tracker.mark(index,serial,GetTickCount());
            else ++untagged;
        }
    }
    return result;
}
constexpr char fileName[]="DeusExHRVR-water.log";
}
unsigned active(){return ready?options.load():0;}
void configure(unsigned changed,unsigned saved){
    changed&=GuardBit|TraceBit;
    if(!changed||!ready)return;
    options=(options.load()&~changed)|(saved&changed);
    restart=true;
}
void install(const wchar_t* path,bool developer,uintptr_t base){
    const unsigned desired=(GetPrivateProfileIntW(L"VR",L"WaterEffectReserve",GuardDefault,path)?GuardBit:0)|
                           (GetPrivateProfileIntW(L"VR",L"WaterCleanupLog",0,path)?TraceBit:0);
    if(!developer&&!desired)return;
    auto VA=[base](uintptr_t preferred){return base+preferred-0x400000;};
    image=base;
    poolVA=VA(0x1c46290);
    uint32_t operand{};
    auto* target=reinterpret_cast<void*>(VA(0x590df0));
    if(!memcmp(reinterpret_cast<void*>(VA(0x590df0)),"\x55\x8b\xec\x83\xe4\xf0\x83\xec\x34\x8b\x45\x0c\x53\x8b\x5d\x08\x56\x57\x89\x44\x24\x18\xe8\x25\x60\x07\x00\x3d\x96\x00\x00\x00\x73\x09\x33\xc0\x5f\x5e\x5b\x8b\xe5\x5d\xc3",43)&&
       !memcmp(reinterpret_cast<void*>(VA(0x592dc8)),"\xe8\x23\xe0\xff\xff\x83\xc4\x14\x0f\xb7\x96\x08",12)&&
       !memcmp(reinterpret_cast<void*>(VA(0x606e30)),"\xb8\xb8\x0b\x00\x00\x2b\x05",7)&&
       Reader{}(VA(0x606e37),operand)&&operand==poolVA&&
       !memcmp(reinterpret_cast<void*>(VA(0x606e3b)),"\xc3",1)&&
       !memcmp(reinterpret_cast<void*>(VA(0x590f42)),"\x8b\x93\x1c\x01\x00\x00\x8b\x4c\x24\x18",10)&&
       !memcmp(reinterpret_cast<void*>(VA(0x590f69)),"\xe8\x72\x5b\x08\x00\x8b\xf0\x83\xc4\x2c\x85\xf6\x0f\x84\x97\xfe\xff\xff",18)&&
       MH_CreateHook(target,(void*)&hook,(void**)&original)==MH_OK){
        if(MH_EnableHook(target)==MH_OK)ready=true;
        else MH_RemoveHook(target);
    }
    configure(GuardBit|TraceBit,desired);
    if(desired&TraceBit){
        FILE* f{};
        if(!LogState::open(Trace,&f,fileName,"a")){
            fprintf(f,"start pid=%lu tick=%lu hook=%d reserve=%u guard=%d\n",
                    GetCurrentProcessId(),GetTickCount(),int(ready.load()),Reserve,int((active()&GuardBit)!=0));
            LogState::close(Trace,f);
        }
    }
}

// Game update thread only. No file I/O or linked-list walks in the spawn hook.
// Counts are cumulative per process. A reset breaks the release estimate.
void sample(){
    const unsigned mode=active();
    if(!(mode&TraceBit))return;
    static unsigned lines{},last{},lastSkip{};
    static Pool previous{},observed{};
    constexpr unsigned limit=12000;
    if(lines>=limit)return;
    Reader read;
    Pool p{},after{};
    const auto now=GetTickCount();
    const bool valid=read(poolVA,p)&&p.used<=Capacity&&p.next&&slot(p.slots,p.slots)==0;
    const bool reset=restart.exchange(false)||!valid||observed.slots!=p.slots||p.next<observed.next;
    if(reset){
        if(observed.slots)tracker.clear();
        previous={};
        low=Capacity;
    }
    observed=valid?p:Pool{};
    if(valid)observe(p.used);
    const unsigned drops=skipped.load();
    if(lines&&now-last<(valid&&p.used>Capacity-Reserve?200u:1000u)&&!(drops&&!lastSkip))return;
    last=now;
    lastSkip=drops;
    Summary s{};
    const bool stable=valid&&tracker.scan(read,p,now,s)&&read(poolVA,after)&&!memcmp(&p,&after,sizeof p);
    const int released=stable&&previous.slots?int(p.next-previous.next+previous.used)-int(p.used):-1;
    previous=stable?p:Pool{};
    FILE* f{};
    ++lines;
    if(LogState::open(Trace,&f,fileName,"a"))return;
    fprintf(f,"tick=%lu guard=%d valid=%d free=%d minFree=%u next=%u released=%d requests=%u unknown=%u skipped=%u created=%u nativeNull=%u untagged=%u",
        now,int((mode&GuardBit)!=0),int(stable),valid?int(Capacity-p.used):-1,low.exchange(Capacity),
        p.next,released,requests.load(),unknown.load(),drops,created.load(),declined.load(),untagged.load());
    if(stable)fprintf(f," water=%u nameMismatch=%u zeroId=%u tracked=%u aged5s=%u oldestMs=%u pending=%u held=%u flags=%u agedPending=%u agedHeld=%u agedFlags=%u impact=%u gas=%u",
        s.water,s.unknownWater,s.extra,s.matched,s.aged,s.oldest,s.pending,s.held,s.blocked,
        s.agedPending,s.agedHeld,s.agedBlocked,s.impact,s.gas);
    fputc('\n',f);
    LogState::close(Trace,f,lines>=limit);
}
}
