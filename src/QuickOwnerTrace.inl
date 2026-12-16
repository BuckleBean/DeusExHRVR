// Included by SaveGateRuntime.inl. Never replay messages or change the save counter.
// Slots are recycled. Correlate snapshots by pool, slot and lifetime serial, not type.
namespace Owner {
using Update=void(__cdecl*)(unsigned,unsigned);
using Message=unsigned(__cdecl*)(unsigned,unsigned);
static Update update{};
static Message message{};
static bool signatures{};
using QuickCleanup::Watch;
using QuickCleanup::Decision;
using QuickCleanup::Cursor;
static bool cleanupAvailable{},compatible{};
static wchar_t ini[MAX_PATH]{};
static bool enabled(){
    return cleanupAvailable&&ini[0]&&GetPrivateProfileIntW(L"VR",L"QuickSaveCleanup",0,ini)==1;
}
using Queue=void(__thiscall*)(void*);
static Queue queueRemoval{};
struct Sample : QuickCleanup::Sample {
    unsigned serial{},slot{};
    bool immediate{};
};
static Sample read(unsigned p){
    Sample s{};
    __try{
        const auto pool=field<unsigned>(va(0x1c462a0));
        int slot=WaterEffects::slot(pool,p);
        if(slot<0)return {};
        const unsigned lifetime=field<unsigned>(p+16);
        if(!lifetime||lifetime>=field<unsigned>(va(0x1c46298)))return {};
        s.slot=unsigned(slot);
        const auto desc=field<unsigned>(p+8),data=field<unsigned>(p+0x4c),side=field<unsigned>(p+0x2e0);
        if(desc<65536||data<65536||side<65536)return {};
        const auto c=field<unsigned>(side+8);
        if(c<65536)return {};
        s.bound=(field<unsigned>(p+0x148)==va(0x760900)?1u:0u)|
                (field<unsigned>(p+0x158)==va(0x6f3e60)?2u:0u)|
                (field<unsigned>(c+4)==va(0x7609d0)?4u:0u);
        if(!(s.bound&5))return {};
        s.key=field<unsigned short>(p+0x14);
        s.mode=field<unsigned char>(p+0x18);
        s.family=field<unsigned>(p+0x164);
        s.type=field<unsigned>(desc+0x14);
        s.refs=field<short>(p+0x1dc);
        s.flags=field<unsigned>(p+0x168);
        s.pending=field<unsigned>(p+0x70)&1;
        s.active=field<unsigned char>(c+0x4c);
        s.timer=field<float>(c+0x50);
        s.duration=field<float>(data+0xc);
        s.paused=field<unsigned char>(va(0xe23b48));
        s.global=field<unsigned>(va(0x1c7bfd4));
        s.phase=field<unsigned char>(va(0x1c7c05f));
        const auto clock=field<unsigned>(va(0x1c68dd0));
        if(clock>=65536)s.step=field<float>(clock+0x18);
        if(lifetime!=field<unsigned>(p+16)||pool!=field<unsigned>(va(0x1c462a0)))return {};
        s.id={pool,s.slot,lifetime,c,desc};
        s.serial=lifetime;
    }__except(EXCEPTION_EXECUTE_HANDLER){return {};}
    return s;
}
// Mirror the update group's bounded lookup (4eded0). At 608e84, bit 4
// skips the entire group. Unknown membership is distinct from being absent.
static int group(const Sample& s){
    __try{
        const unsigned reg=field<unsigned>(va(0xe9a43c));
        if(reg<65536||s.key>32767)return -1;
        const unsigned size=field<unsigned>(reg),buckets=field<unsigned>(reg+8);
        if(!size||buckets<65536)return -1;
        unsigned node=field<unsigned>(buckets+4*(s.key%size));
        for(unsigned i=0;i<64&&node>=65536;++i,node=field<unsigned>(node)){
            if(field<unsigned>(node+4)!=s.key)continue;
            const auto g=field<unsigned>(node+8);
            if(g<65536)return -1;
            if(field<unsigned char>(g+0x38)&4)return 2;
            const auto pool=field<unsigned>(va(0x1c462a0));
            auto current=field<unsigned>(g+0x28);
            const auto last=field<unsigned>(g+0x2c);
            if(!current)return 0;
            for(unsigned j=0;j<WaterEffects::Capacity;++j){
                const auto index=WaterEffects::slot(pool,current);
                if(index<0)return -1;
                if(unsigned(index)==s.slot)return 1;
                if(current==last)return 0;
                current=field<unsigned>(current);
            }
            return -1;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return -1;
}
static void report(const char* stage,const Sample& s,unsigned ticks=0){
    write(Quick,"owner=%s serial=%u type=%u slot=%u active=%u timer=%.5g duration=%.5g refs=%d pending=%u flags=%x updates=%u bound=%u family=%u key=%u mode=%x paused=%u global=%x phase=%u dt=%.4g camera=%d group=%d",
        stage,s.serial,s.type,s.slot,s.active,s.timer,s.duration,s.refs,s.pending,s.flags,ticks,
        s.bound,s.family,s.key,s.mode,s.paused,s.global,s.phase,s.step,camera.load(),group(s));
}
// Setup, restore and updates must be on the same thread. Overflow skips cleanup.
static thread_local Watch watches[16]{};
static bool tracking(){
    if(cleanupAvailable)for(const auto& w:watches)if(w.id.serial)return true;
    return false;
}
static void expire(){
    if(!tracking())return;
    State now{};
    const bool ok=snapshot(now);
    for(auto& w:watches)if(w.id.serial){
        if(!ok||now.pool!=w.id.pool||now.manager!=w.manager||now.serial<w.next||!now.counter){
            write(Quick,"cleanup=cancel serial=%u reason=reset",w.id.serial);
            w={};
        }else w.next=now.serial;
    }
}
static Watch* findWatch(const Sample& s){
    if(s.serial)for(auto& w:watches)if(w.id==s.id)return &w;
    return nullptr;
}
static void record(const Sample& s,const State& a,const State& b){
    if(!cleanupAvailable||!s.immediate||!s.serial||!s.emp()||s.pending||s.active||s.timer!=3.f||
       !a.manager||a.manager!=b.manager||a.pool!=s.id.pool||b.pool!=a.pool||
       b.serial<=s.serial||a.counter>=0x7fffffff||b.counter!=a.counter+1||!enabled())return;
    for(auto& w:watches)if(w.id.serial&&(w.id.pool!=b.pool||w.next>b.serial||
        w.manager!=b.manager||w.id.slot==s.slot))w={};
    for(auto& w:watches)if(!w.id.serial){
        w={s.id,b.manager,b.serial};
        write(Quick,"cleanup=hold serial=%u",s.serial);
        return;
    }
    write(Quick,"cleanup=capacity serial=%u",s.serial);
}
static Cursor cursor(unsigned msg){
    __try{
        const auto p=field<unsigned>(msg+4);
        if(p>=65536&&p<=UINT32_MAX-12)return {p,field<unsigned>(p),field<unsigned>(p+4),field<unsigned>(p+8)};
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return {};
}
static const char* verify(unsigned p,const Sample& s,const Watch& w){
    __try{
        State now{};
        if(!snapshot(now)||now.manager!=w.manager||now.pool!=w.id.pool||now.serial<w.next||
           !now.counter||now.job||now.state||s.global||s.phase)return "state";
        if(field<unsigned>(p+0x124))return "placed";
        if(field<unsigned>(p+0x1fc)||field<unsigned>(p+0x200))return "linked";
        unsigned job=field<unsigned>(va(0x16b6030));
        for(unsigned i=0;job;++i){
            if(i>=16384||job<65536||job>UINT32_MAX-16||(job&3))return "invalid-list";
            if(field<unsigned>(job+8)==p)return "job";
            job=field<unsigned>(job);
        }
        const auto check=read(p);
        if(check.id!=w.id||!check.stable()||check.active||check.refs||check.paused)return "changed";
        return nullptr;
    }__except(EXCEPTION_EXECUTE_HANDLER){return "unreadable";}
}
static void consider(unsigned p,const Sample& s){
    auto* w=findWatch(s);
    if(!w)return;
    if(!w->restored){
        write(Quick,"cleanup=skip serial=%u reason=no-restore-before-update",s.serial);
        *w={};
        return;
    }
    const auto decision=w->advance(s);
    if(decision==Decision::Cancel)write(Quick,"cleanup=cancel serial=%u flags=%x active=%u timer=%.4g",s.serial,s.flags,s.active,s.timer);
    if(decision!=Decision::Check)return;
    if(!enabled()){
        *w={};
        write(Quick,"cleanup=cancel serial=%u reason=disabled",s.serial);
        return;
    }
    if(auto reason=verify(p,s,*w)){
        write(Quick,"cleanup=defer serial=%u reason=%s",s.serial,reason);
        w->elapsed=2.5;w->idle=0;
        return;
    }
    *w={}; // consume before entering the game's removal queue, even on reentry
    queueRemoval(reinterpret_cast<void*>(p));
    write(Quick,"cleanup=request serial=%u pending=%u",s.serial,read(p).pending);
}
// Count callbacks even when a clock is paused.
struct Count {std::atomic<unsigned> serial{},ticks{};};
static Count counts[WaterEffects::Capacity]{};
static void __cdecl tick(unsigned p,unsigned context){
    if(!quick&&!tracking()){update(p,context);return;}
    const Sample before=read(p);
    update(p,context);
    if(!before.serial)return;
    auto& count=counts[before.slot];
    if(count.serial.load()!=before.serial){count.ticks=0;count.serial=before.serial;}
    unsigned n=++count.ticks;
    const Sample after=read(p);
    if(after.id!=before.id)return;
    if(cleanupAvailable)consider(p,after);
    if(!quick)return;
    if(!before.pending&&after.pending)report("pending",after,n);
    else if(n==1||(before.timer>0&&after.timer<=0))report(n==1?"first-update":"expired",after,n);
}
static unsigned codeAt(unsigned msg){
    __try{return field<unsigned>(msg);}__except(EXCEPTION_EXECUTE_HANDLER){return ~0u;}
}
static unsigned __cdecl receive(unsigned p,unsigned msg){
    const auto code=(quick||tracking())?codeAt(msg):0;
    if(code!=0x25&&code!=0x40&&code!=0x43&&code!=0x32&&code!=0x34)return message(p,msg);
    const Sample before=read(p);
    const auto start=code==0x25?cursor(msg):Cursor{};
    const auto result=message(p,msg);
    const Sample after=read(p);
    auto* w=findWatch(before);
    if(code==0x25){
        const auto finish=cursor(msg);
        const bool copied=start.copied(finish);
        const bool armed=w&&w->arm(before,after,copied);
        write(Quick,"cleanup=restore serial=%u copied=%u tracked=%u armed=%u timer=%.4g->%.4g",
            before.serial,unsigned(copied),unsigned(w!=nullptr),unsigned(armed),before.timer,after.timer);
    }else if(w&&w->restored){
        *w={};
        write(Quick,"cleanup=cancel serial=%u message=%x",before.serial,code);
    }
    write(Quick,"owner=message serial=%u type=%u code=%x active=%u->%u flags=%x->%x same=%u",
          before.serial,before.type,code,before.active,after.active,before.flags,after.flags,
          unsigned(before.serial&&before.serial==after.serial));
    return result;
}
// 6093b0 calls 4ed190, which calls setup. Only label the known frames.
// The first argument controls whether 6096eb starts the object immediately.
static bool origin(uintptr_t stack,unsigned lifetime){
    __try{
        if(field<unsigned>(stack+36)!=va(0x4ed247)||field<unsigned>(stack+52)!=va(0x6096e0))return false;
        const unsigned siteId=field<unsigned>(stack+76)-unsigned(baseAddress)+0x400000;
        if(siteId==0x609cce||siteId==0x60a1aa||siteId==0x60a6cc||siteId==0x60a99a)
            write(Quick,"owner=origin serial=%u caller=%x startNow=%u",lifetime,siteId,
                unsigned(field<unsigned char>(stack+80)!=0));
        return (siteId==0x609cce||siteId==0x60a1aa)&&field<unsigned char>(stack+80)==1;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// At the two verified cdecl call sites the outer function argument remains on
// the caller's stack. Setup also has an unpopped duplicate and listener address.
static Sample notice(unsigned id,unsigned caller,uintptr_t stack){
    if(!signatures||!((id==0x1c3&&caller==0x760b8f)||(id==0x1c2&&caller==0x760be2)))return {};
    __try{
        const bool setup=id==0x1c3;
        if(field<unsigned>(stack)!=va(caller)||field<unsigned>(stack+4)!=id||field<unsigned>(stack+8))return {};
        const auto p=field<unsigned>(stack+(setup?40:28));
        if(setup&&(field<unsigned>(stack+12)!=p||field<unsigned>(stack+16)!=va(0x7609d0)))return {};
        auto s=read(p);
        if(s.serial){
            if(setup){counts[s.slot].ticks=0;counts[s.slot].serial=s.serial;s.immediate=origin(stack,s.serial);}
            for(auto& w:watches)if(w.id.serial&&w.id.slot==s.slot)w={};
            if(quick)report(setup?"setup":"teardown",s,counts[s.slot].serial==s.serial?counts[s.slot].ticks.load():0);
        }
        return s;
    }__except(EXCEPTION_EXECUTE_HANDLER){return {};}
}
// Independent live-list census catches a controller already present when logging
// is switched on. Only compare complete scans, never follow a stale pointer.
struct Census {
    struct Row {unsigned slot,serial;};
    Row entries[64]{};
    unsigned n{},total{};
    bool has(Row r)const{
        for(unsigned i=0;i<n;++i)if(entries[i].slot==r.slot&&entries[i].serial==r.serial)return true;
        return false;
    }
};
static bool census(Census& out,const State& s){
    __try{
        const auto pool=field<WaterEffects::Pool>(va(0x1c46290));
        if(pool.used>WaterEffects::Capacity||s.pool!=pool.slots||pool.next!=s.serial)return false;
        unsigned node=pool.prefix?pool.prefix:pool.head;
        for(unsigned i=0;i<pool.used;++i){
            if(WaterEffects::slot(pool.slots,node)<0)return false;
            if(field<unsigned>(node+0x148)==va(0x760900)||field<unsigned>(node+0x164)==52){
                auto v=read(node);
                ++out.total;
                if(v.serial&&out.n<64){
                    out.entries[out.n++]={v.slot,v.serial};
                    auto& c=counts[v.slot];
                    report("live",v,c.serial==v.serial?c.ticks.load():0);
                }
            }
            node=field<unsigned>(node);
        }
        const auto check=field<WaterEffects::Pool>(va(0x1c46290));
        return !node&&memcmp(&pool,&check,sizeof pool)==0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static void frame(const State& s,unsigned now,unsigned tap){
    struct History {unsigned epoch,pool,next,counter,last,tap;Census prior;};
    static thread_local History h{};
    const unsigned epoch=quickEpoch.load();
    if(h.epoch!=epoch||h.pool!=s.pool||s.serial<h.next){
        if(h.epoch==epoch&&h.prior.n)write(Quick,"owner=reset previous=%u",h.prior.n);
        h={};h.epoch=epoch;h.pool=s.pool;
    }
    h.next=s.serial;
    if(!s.counter&&!h.counter&&!h.prior.n)return;
    if(s.counter==h.counter&&now-h.last<1000&&(tap==h.tap||now-h.last<250))return;
    h.last=now;h.tap=tap;h.counter=s.counter;
    Census current{};
    const bool valid=census(current,s);
    write(Quick,"owner=scan counter=%u seen=%u sampled=%u valid=%u next=%u general=%u state=%u camera=%d",
        s.counter,current.total,current.n,unsigned(valid),s.serial,s.general,s.state,camera.load());
    if(!valid||current.total!=current.n)return;
    for(unsigned i=0;i<h.prior.n;++i){
        auto old=h.prior.entries[i];
        if(!current.has(old))write(Quick,"owner=left-list serial=%u slot=%u",old.serial,old.slot);
    }
    h.prior=current;
}
static void install(){
    auto matches=[](unsigned a,const char* bytes,size_t n){return !memcmp(reinterpret_cast<void*>(va(a)),bytes,n);};
    signatures=matches(0x760a90,"\x55\x8b\x6c\x24\x08\x8b\x85\x68\x01\x00\x00\x56\xc1\xe8\x03\x57",16)&&
        matches(0x760b66,"\x8b\x4d\x0c\x6a\x00\x68",6)&&field<unsigned>(va(0x760b6c))==va(0x7609d0)&&
        matches(0x760b70,"\x55\x89\x8e\x80\x00\x00\x00\xc7\x46\x04\x00\x00\x00\x00\xe8\x9d\xd7\xd8\xff\x6a\x00\x68\xc3\x01\x00\x00\xe8\x51\xfa\x0b\x00",31)&&
        matches(0x760bd6,"\x6a\x00\x68\xc2\x01\x00\x00\xe8\xfe\xf9\x0b\x00",12);
    if(!signatures)return;
    auto add=[](unsigned a,void* hook,void** original){
        auto* p=reinterpret_cast<void*>(va(a));
        if(MH_CreateHook(p,hook,original)!=MH_OK)return;
        if(MH_EnableHook(p)==MH_OK)++SessionTrace::ownerObservers;
        else MH_RemoveHook(p);
    };
    if(matches(0x760900,"\x83\xec\x08\x56\x57\x8b\x7c\x24\x14\x8b\x87\xe0\x02\x00\x00",15)&&
       matches(0x608f7f,"\x56\xff\xd1\x83\xc4\x08",6)&&
       matches(0x7609b2,"\x8b\xcf\x5f\x5e\x83\xc4\x08\xe9\xa2\x74\xea\xff\x5f\x5e\x83\xc4\x08\xc3",18))
        add(0x760900,(void*)&tick,(void**)&update);
    if(matches(0x7609d0,"\x57\x8b\x7c\x24\x08\x8b\x87\xe0\x02\x00\x00\x85\xc0",13)&&
       matches(0x760a48,"\xe8\x43\xfb\xff\xff\x33\xc0\x5f",8))
        add(0x7609d0,(void*)&receive,(void**)&message);
    compatible=ownerObservers==2&&
        matches(0x760a02,"\x8b\x40\x04\x50\x57\xe8\x54\xda\xff\xff\x83\xc4\x08",13)&&
        matches(0x75e4b5,"\xf3\xa5\x81\x40\x08\x8c\x00\x00\x00\x81\x00\x8c\x00\x00\x00",15)&&
        matches(0x607e60,"\x51\xb8\x01\x00\x00\x00\x84\x41\x70\x75\x21\x8b\x91\x68\x01\x00\x00\x09\x41\x70\xc1\xea\x04\x84\xd0\x75\x11\x8d\x04\x24\x89\x0c\x24\x50\xb9",35)&&
        field<unsigned>(va(0x607e83))==va(0xe04eb4)&&
        matches(0x607e87,"\xe8\xb4\x6d\xf4\xff\x59\xc3",7)&&
        field<unsigned>(va(0x57fba5))==va(0x16b6030);
    if(compatible)queueRemoval=reinterpret_cast<Queue>(va(0x607e60));
}
}
