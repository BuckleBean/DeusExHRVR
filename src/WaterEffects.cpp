#include "ImpactTrial.h"
#include "ScenePrep.h"
#include "EffectLifetime.h"
#include <mutex>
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


using FxUpdate=void(__cdecl*)(uint32_t);
FxUpdate update{};
std::atomic<bool> fxReady{},resetFx{},mixed{};
std::atomic<DWORD> fxThread{};
Tracker simulation{};
unsigned ticks{};
struct Attempt {
    Choice candidate{},request{};
    Report report{};
    Pool last{};
    unsigned lastCheck{},started{},checks{},invalid{},startMs{};
    bool valid{},watch{},marked{},decrement{},queued{},dirty{};
    const char* outcome{"none"};
};
Attempt trial{};
Inspector inspector{};
bool stopCode(){
    auto VA=[](uint32_t x){return image+(x-0x400000);};
    return !memcmp(reinterpret_cast<void*>(VA(0x57f060)),"\x8b\x44\x24\x04\x0f\xb6\x48\x10\x56\x83\xf9\x01\x75\x30\x8a\x88\x94\x01\x00\x00\x84\xc9\x74\x1c",24)&&
        !memcmp(reinterpret_cast<void*>(VA(0x57f094)),"\x5e\x89\x44\x24\x04\xe9\x82\xf8\xff\xff",10)&&
        !memcmp(reinterpret_cast<void*>(VA(0x57e920)),"\x56\x8b\x74\x24\x08\x85\xf6\x74\x44\x8a\x46\x10\xa8\x40\x75\x3d\x0f\xb6\xc0\x83\xf8\x06\x74\x22\x83\xf8\x0a\x75\x2c",29)&&
        !memcmp(reinterpret_cast<void*>(VA(0x57e969)),"\x80\x4e\x10\x40\x5e\xc3",6);
}
bool inspect(const Pool& p,Report& r){
    Pool after{};
    return inspector.inspect(Reader{},p,image,image+(0x16b6030-0x400000),simulation,ticks,r)&&
           Reader{}(poolVA,after)&&!memcmp(&after,&p,sizeof p);
}
void finish(const char* outcome){
    trial.outcome=outcome;trial.watch=false;trial.dirty=true;
}
void follow(const Pool& p){
    auto& t=trial;
    if(!t.watch)return;
    const auto& c=t.request;
    Reader read;
    const auto where=locate(read,p,c);
    if(where==Location::Returned){finish("returned");return;}
    if(where==Location::Reused){finish("reused-inconclusive");return;}
    uint32_t pending{};int16_t count{};
    if(where!=Location::Live||!read(c.owner+0x70,pending)||!read(c.owner+0x1dc,count)){
        finish("unreadable");return;
    }
    t.decrement|=count==0;t.queued|=(pending&1)!=0;
    if(ticks-t.started>=90||GetTickCount()-t.startMs>=10000)finish("timeout");
}
ImpactTrial impacts{};
LifetimeTracker lifetime{};
LifetimeReport currentLife{},publishedLife{};
std::atomic<bool> resetLife{};
struct Keys {unsigned counts[17]{},other{};};
Keys observedKeys{},publishedKeys{};
std::atomic<bool> variantReady{},foreign{};
using Variant=uint32_t(__cdecl*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
Variant variant{};
uint32_t __cdecl variantHook(uint32_t owner,uint32_t desc,uint32_t key,uint32_t a,uint32_t b,
                             uint32_t c,uint32_t d,uint32_t e,uint32_t f){
    const auto caller=uintptr_t(_ReturnAddress());
    const auto result=variant(owner,desc,key,a,b,c,d,e,f);
    if(!(options.load()&(TraceBit|ImpactBit))||caller!=image+(0x58156c-0x400000))return result;
    if(GetCurrentThreadId()!=fxThread.load()){
        if(key==88050&&fxThread.load())foreign=true;
        return result;
    }
    Reader read;
    uint32_t type{};
    if(desc<65536||desc>0xffffff9f||!read(desc+0x14,type)||type!=4066)return result;
    auto& s=impacts.stats;
    ++s.variants;s.lastKey=key;
    if(options.load()&TraceBit){
        if(key>=88048&&key<=88064)++observedKeys.counts[key-88048];
        else ++observedKeys.other;
    }
    if(key!=88050)return result;
    ++s.matched;
    Pool p{};Job h{};uint32_t actual{},parent{};
    if(!read(poolVA,p)||slot(p.slots,owner)<0||p.slots!=trial.last.slots||
       result<65536||result>0xffffff9f||!read(result,h)||h.type!=10||h.owner!=owner||
       !h.serial||h.serial>=p.next||h.update!=image+(0x58cff0-0x400000)||
       !read(result+0x34,actual)||actual!=key||!read(result+0x28,parent)||parent!=desc||
       a||b||c||d||e||f){++s.invalid;return result;}
    Choice id{owner,h.serial,desc,0,0,0,ticks};
    if(impactOwner(read,id))impacts.track(id,GetTickCount());
    else ++s.invalid;
    return result;
}
void impactStep(const Pool& p,bool before){
    if(!impacts.count)return;
    Report r{};
    if(mixed.load()||foreign.load()||resetFx.load()||!inspect(p,r)){
        ++impacts.stats.invalid;impacts.clear();return;
    }
    Reader read;
    auto* pick=impacts.observe(read,p,inspector,ticks,GetTickCount());
    if(!before||!pick||!impacts.control||!(options.load()&ImpactBit)||trial.watch||
       p.used>Capacity-StartBelow)return;
    uint32_t time{};float delta{};
    if(!read(image+(0x1c68dd0-0x400000),time)||time<65536||time>0xffffffdf||
       !read(time+0x18,delta)||!(delta>0&&delta<=.1f))return;
    const auto prior=pick->id;
    if(!stopCode()||!inspect(p,r)){impacts.clear();return;}
    const auto now=GetTickCount();
    if(impacts.observe(read,p,inspector,ticks,now)!=pick||prior!=pick->id||
       mixed.load()||foreign.load()||resetFx.load()||
       !takeImpact(options,impacts.control,Capacity-p.used))return;
    impacts.requested(*pick,ticks,now);
    LogState::note(Impact);
    reinterpret_cast<void(__cdecl*)(uint32_t)>(image+(0x57f060-0x400000))(prior.emitter);
    uint8_t type{};
    if(read(prior.emitter+0x10,type)&&type==0x41){
        pick->marked=true;impacts.stats.markSeen=true;++impacts.stats.marks;
    }else {impacts.end(*pick,"mark-unconfirmed");LogState::error(Impact);}
}
void beforeFx(unsigned mode){
    Reader read;
    Pool p{};
    auto& t=trial;
    bool valid=read(poolVA,p)&&p.next&&p.used<=Capacity&&slot(p.slots,p.slots)==0;
    const bool discontinuity=t.last.slots&&(!valid||p.slots!=t.last.slots||p.next<t.last.next);
    const bool reset=resetFx.exchange(false);
    if(resetLife.exchange(false)||reset||discontinuity){
        lifetime.clear();currentLife={};
    }
    if(reset||discontinuity||!valid){
        simulation.clear();t.candidate={};t.valid=false;t.report={};
        if(t.watch)finish("reset");
        impacts.clear(); // Discard evidence on load, never consume an unused arm.
    }
    t.last=valid?p:Pool{};
    if(!valid)return;
    follow(p);
    if(mode&(ImpactBit|TraceBit))impactStep(p,true);
    if(t.watch||!(mode&ObserveBits))return;
    const unsigned now=GetTickCount(),free=Capacity-p.used;
    if(!t.candidate.owner&&now-t.lastCheck<(free<StartBelow?200u:1000u))return;
    t.lastCheck=now;++t.checks;
    Report r{};
    t.valid=inspect(p,r);t.report=r;
    if(mode&TraceBit){
        Pool after{};
        if(!t.valid||mixed.load()||!lifetime.scan(read,p,inspector,ticks,currentLife)||
            !read(poolVA,after)||memcmp(&p,&after,sizeof p)){
            lifetime.clear();currentLife={};
        }
    }
    if(!t.valid){++t.invalid;t.candidate={};return;}
    if(!(mode&TrialBit)||free>=StartBelow||!r.pick.owner||mixed.load()){
        t.candidate={};return;
    }
    // A menu or paused simulation must never trigger a request.
    uint32_t gameTime{};float delta{};
    if(!read(image+(0x1c68dd0-0x400000),gameTime)||gameTime<65536||gameTime>0xffffffdf||
       !read(gameTime+0x18,delta)||!(delta>0&&delta<=0.1f)){t.candidate={};return;}
    if(!confirm(mode,free,t.candidate,r.pick)){t.candidate=r.pick;return;}
    t.candidate={};
    // Rebuild from the head once more, then consume permission before the sole call.
    Report recheck{};
    if(!stopCode()||!inspect(p,recheck)||r.pick!=recheck.pick||mixed.load()||resetFx.load())return;
    if(!(options.fetch_and(~TrialBit)&TrialBit))return;
    t.request=r.pick;t.started=ticks;t.startMs=now;t.decrement=t.queued=false;
    t.outcome="requested";t.dirty=true;
    LogState::note(Trial);
    reinterpret_cast<void(__cdecl*)(uint32_t)>(image+(0x57f060-0x400000))(r.pick.emitter);
    uint8_t type{};
    t.marked=read(r.pick.emitter+0x10,type)&&type==0x41;
    if(t.marked)t.watch=true;
    else {finish("mark-unconfirmed");LogState::error(Trial);}
}
std::mutex snapshotLock;
Attempt snapshot{};
ImpactStats impactSnapshot{};
std::atomic<bool> reportChanged{};
void publish(){
    std::lock_guard lock(snapshotLock);
    snapshot=trial;
    impactSnapshot=impacts.stats;
    publishedKeys=observedKeys;publishedLife=currentLife;
    if(trial.dirty||impacts.stats.dirty)reportChanged=true;
    impacts.stats.dirty=false;
    trial.dirty=false;
}
void __cdecl fxHook(uint32_t context){
    SlowFrame::Scene::Phase timing(SlowFrame::Scene::Effects);
    auto mode=options.load();
    const DWORD id=GetCurrentThreadId();
    DWORD none=0;
    fxThread.compare_exchange_strong(none,id);
    static thread_local bool nested=false;
    if(fxThread.load()!=id||nested||context!=image+(0x16b60b8-0x400000)||
       uintptr_t(_ReturnAddress())!=image+(0x631574-0x400000)){
        mixed=true;update(context);return;
    }
    if(!(mode&ObserveBits)&&!trial.watch){update(context);return;}
    nested=true;
    const auto checks=trial.checks;
    beforeFx(mode);
    update(context);
    uint32_t step{};Pool p{};
    if(Reader{}(image+(0x16b6018-0x400000),step)&&step<=3)ticks+=step;
    else resetFx=true;
    if(trial.watch&&Reader{}(poolVA,p)&&p.slots==trial.last.slots&&p.next>=trial.last.next)follow(p);
    if(impacts.count&&(mode&(ImpactBit|TraceBit))){
        if(Reader{}(poolVA,p)&&p.slots==trial.last.slots&&p.next>=trial.last.next)impactStep(p,false);
        else impacts.clear();
    }
    if((mode&TraceBit)&&(trial.dirty||impacts.stats.dirty||checks!=trial.checks))publish();
    nested=false;
}
void setupFx(uintptr_t base){
    auto VA=[base](uintptr_t preferred){return base+preferred-0x400000;};
    auto* fx=reinterpret_cast<void*>(VA(0x57f610));
    uint32_t list{},clock{},arg{},timePtr{};
    if(stopCode()&&
       !memcmp(reinterpret_cast<void*>(VA(0x57f610)),"\x55\x8b\xec\x83\xe4\xf0\x81\xec\x34\x02\x00\x00\x53\x8b\x5d\x08\x56",17)&&
       !memcmp(reinterpret_cast<void*>(VA(0x63156f)),"\xe8\x9c\xe0\xf4\xff\x83\xc4\x04",8)&&
       Reader{}(VA(0x57f623),timePtr)&&timePtr==VA(0x1c68dd0)&&
       Reader{}(VA(0x63156b),arg)&&arg==VA(0x16b60b8)&&
       Reader{}(VA(0x57fba5),list)&&list==VA(0x16b6030)&&
       Reader{}(VA(0x57f665),clock)&&clock==VA(0x16b6018)&&
       MH_CreateHook(fx,(void*)&fxHook,(void**)&update)==MH_OK){
        if(MH_EnableHook(fx)==MH_OK){
            fxReady=true;
            SlowFrame::Scene::available(SlowFrame::Scene::Effects);
        }
        else MH_RemoveHook(fx);
    }
    auto* target=reinterpret_cast<void*>(VA(0x58d290));
    if(fxReady&&syntheticImpactCheck()&&
       !memcmp(reinterpret_cast<void*>(VA(0x58d290)),"\x57\x8b\x7c\x24\x10\x85\xff\x75\x04\x33\xc0\x5f\xc3",13)&&
       !memcmp(reinterpret_cast<void*>(VA(0x581567)),"\xe8\x24\xbd\x00\x00\x83\xc4\x24",8)&&
       MH_CreateHook(target,(void*)&variantHook,(void**)&variant)==MH_OK){
        if(MH_EnableHook(target)==MH_OK)variantReady=true;
        else MH_RemoveHook(target);
    }
}

// Leave all other callers and channels on the native path, including the
// second channel at the same call site. The caller tests for null at 592de5.
uint32_t __cdecl hook(uint32_t state,uint32_t hit,uint32_t kind,uint32_t flags,uint32_t channel){
    const unsigned mode=options.load();
    Reader read;
    const auto caller=uintptr_t(_ReturnAddress())-image+0x400000;
    const auto route=mode?classify(read,caller,state,channel):Route::Other;
    const bool trace=(mode&ObserveBits)!=0;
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
            if(index>=0&&read(result+16,serial)&&serial){
                tracker.mark(index,serial,GetTickCount());
                if(GetCurrentThreadId()==fxThread.load())simulation.mark(index,serial,ticks);
                else if(fxThread.load())mixed=true;
            }
            else ++untagged;
        }
    }
    return result;
}
constexpr char fileName[]="DeusExHRVR-water.log";
}
unsigned active(){return ready?options.load():0;}
void configure(unsigned changed,unsigned saved){
    changed&=GuardBit|ObserveBits;
    if(!changed||!ready)return;
    if(!fxReady&&(saved&changed&TrialBit)){saved&=~TrialBit;LogState::error(Trial);}
    if(!variantReady&&(saved&changed&ImpactBit)){saved&=~ImpactBit;LogState::error(Impact);}
    auto prior=options.load();
    while(!options.compare_exchange_weak(prior,(prior&~changed)|(saved&changed))){}
    if((!(prior&ObserveBits)&&(saved&changed&ObserveBits))||
       (!(prior&(ImpactBit|TraceBit))&&(saved&changed&(ImpactBit|TraceBit))))resetFx=true;
    if(changed&TraceBit){restart=true;resetLife=true;}
}
void install(const wchar_t* path,bool developer,uintptr_t base){
    unsigned desired=(GetPrivateProfileIntW(L"VR",L"WaterEffectReserve",GuardDefault,path)?GuardBit:0)|
                           (GetPrivateProfileIntW(L"VR",L"WaterCleanupLog",0,path)?TraceBit:0);
    // Consume a startup arm before any effect can be marked. A failed write leaves observation only.
    if(GetPrivateProfileIntW(L"VR",L"WaterCleanupTrial",0,path)==1){
        if(WritePrivateProfileStringW(L"VR",L"WaterCleanupTrial",L"0",path)&&
           GetPrivateProfileIntW(L"VR",L"WaterCleanupTrial",1,path)==0)desired|=TrialBit;
        else LogState::error(Trial);
    }
    if(GetPrivateProfileIntW(L"VR",L"ImpactCleanupTrial",0,path)==1){
        if(WritePrivateProfileStringW(L"VR",L"ImpactCleanupTrial",L"0",path)&&
           GetPrivateProfileIntW(L"VR",L"ImpactCleanupTrial",1,path)==0)desired|=ImpactBit;
        else LogState::error(Impact);
    }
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
    if(ready&&(developer||(desired&ObserveBits)))setupFx(base);
    configure(GuardBit|ObserveBits,desired);
    if(desired&TraceBit){
        FILE* f{};
        if(!LogState::open(Trace,&f,fileName,"a")){
            fprintf(f,"start pid=%lu tick=%lu hook=%d reserve=%u guard=%d fxHook=%d trial=%d synthetic=%d impactHook=%d impactArm=%d\n",
                    GetCurrentProcessId(),GetTickCount(),int(ready.load()),Reserve,int((active()&GuardBit)!=0),int(fxReady.load()),int((active()&TrialBit)!=0),
                    int(syntheticImpactCheck()),int(variantReady.load()),int((active()&ImpactBit)!=0));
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
    if(!reportChanged.exchange(false)&&lines&&now-last<(valid&&p.used>Capacity-Reserve?200u:1000u)&&!(drops&&!lastSkip))return;
    last=now;
    lastSkip=drops;
    Summary s{};
    static Population pop{};
    memset(pop.table,0,sizeof pop.table);pop.since=previous.next;
    const bool stable=valid&&tracker.scan(read,p,now,s,&pop)&&read(poolVA,after)&&!memcmp(&p,&after,sizeof p);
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
    Attempt a{};
    ImpactStats v{};
    LifetimeReport life{};Keys keys{};
    {std::lock_guard lock(snapshotLock);a=snapshot;v=impactSnapshot;life=publishedLife;keys=publishedKeys;}
    const auto& r=a.report;
    fprintf(f," fxHook=%d mixed=%d trial=%d fxChecks=%u invalid=%u graph=%d scanned=%u simAged=%u refs=%u noTimeline=%u finished=%u cleanup=%u emitters=%u marked=%u other=%u nested=%u particles=%u delay=%u eligible=%u oldestTicks=%u elapsed=%u timelineFlags=%u repeats=%u timer=%d count=%d jobs=%u target=%u outcome=%s stopSeen=%d zeroSeen=%d queuedSeen=%d",
        int(fxReady.load()),int(mixed.load()),int((mode&TrialBit)!=0),a.checks,a.invalid,int(a.valid),r.scanned,r.aged,r.held,r.missing,r.finished,r.cleanup,r.emitters,r.marked,r.other,r.nested,r.particles,r.delayed,r.eligible,r.oldest,r.elapsed,r.flags,r.repeats,r.timer,r.count,r.jobs,a.request.serial,a.outcome,int(a.marked),int(a.decrement),int(a.queued));
    fprintf(f," impactHook=%d foreign=%d impactArm=%d variants=%u lastKey=%u key88050=%u rejected=%u overflow=%u resets=%u reused=%u lost=%u timeout=%u noParent=%u complex=%u blocked=%u two=%u one=%u marks=%u zero=%u pendingVisual=%u controls=%u visualTarget=%u stamp=%u generation=%u attemptGeneration=%u visualOutcome=%s marker=%d dropped=%d pendingSeen=%d ticks=%u ms=%u",
        int(variantReady.load()),int(foreign.load()),int((mode&ImpactBit)!=0),v.variants,v.lastKey,v.matched,v.invalid,v.overflow,
        v.resets,v.reused,v.lost,v.timeout,v.noParent,v.complex,v.blocked,v.twos,v.ones,v.marks,v.zero,v.pending,v.controls,
        v.target,v.stamp,v.generation,v.attemptGeneration,v.outcome,int(v.markSeen),int(v.zeroSeen),int(v.pendingSeen),v.elapsed,v.ms);
    fprintf(f," keyTotals=%u",keys.other);
    for(unsigned k=0;k<17;++k)if(keys.counts[k])fprintf(f,",%u:%u",88048+k,keys.counts[k]);
    fprintf(f," life=%d epoch=%u simTick=%u owners=%u unread=%u freed=%u recycled=%u groups=%u/%u",
        int(life.valid),life.generation,life.tick,life.tracked,life.unknown,life.removed,life.reused,life.size,life.groups);
    for(unsigned i=0;i<life.size;++i){
        const auto& x=life.rows[i];
        fprintf(f," fx%u=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%u,%d,%u,%u,%u",
            x.id,x.live,x.placed,x.baseline,x.fresh,x.old,x.returned,x.reused,x.held,x.pending,x.blocked,
            x.serial,x.age,x.refs,x.jobs,x.timer,x.marked,x.particles,x.bad);
    }
    if(stable){
        for(const auto& row:pop.table)if(row.count&&(row.id==1325||row.id==198||row.id==200||row.id==621||row.id==4066))
            fprintf(f," family%u=%u/%u",row.id,row.count,row.fresh);
        for(int k=0;k<2;++k){
            const Population::Bucket* top[5]{};
            for(const auto& b:pop.table){
                const auto size=k?b.fresh:b.count;
                if(!size)continue;
                for(int i=0;i<5;++i){
                    if(top[i]&&size<=(k?top[i]->fresh:top[i]->count))continue;
                    for(int n=4;n>i;--n)top[n]=top[n-1];
                    top[i]=&b;break;
                }
            }
            fprintf(f,k?" fresh=":" top=");
            for(int i=0;i<5&&top[i];++i)fprintf(f,"%s%u:%u",i?",":"",top[i]->id,k?top[i]->fresh:top[i]->count);
        }
    }
    fputc('\n',f);
    LogState::close(Trace,f,lines>=limit);
}
}
