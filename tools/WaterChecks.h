#include "ImpactTrial.h"
#include "EffectLifetime.h"
#include "SaveGateTrace.h"
#include "QuickCleanup.h"
#include "AugView.h"
namespace WaterTest {
    struct Memory{
        unsigned char* data;
        bool operator()(unsigned p,void* out,size_t n)const{
            if(p<0x10000||p-0x10000>4096-n)return false;
            memcpy(out,data+(p-0x10000),n);return true;
        }
        template<class T> bool operator()(unsigned p,T& out)const{return (*this)(p,&out,sizeof out);}
    };
    inline void CheckWaterEffects(){
    using namespace WaterEffects;
    constexpr uint32_t state=0x10000,desc=0x10200,name=0x10300,slots=0x10400;
    unsigned char bytes[4096]{};
    auto put=[&](unsigned p,unsigned v){memcpy(bytes+(p-state),&v,4);};
    Memory read{bytes};
    put(state+0x100,12170);put(state+0x108,6<<10);put(state+0x11c,desc);
    put(desc+0x14,253);put(desc+0x5c,name);
    auto match=[&](){return classify(read,0x592dcd,state,0)==Route::Match;};
    strcpy_s(reinterpret_cast<char*>(bytes+768),32,"fx_water_droplets_line_10cm");
    Check(match(),"short water");
    put(desc+0x14,254);Check(!match(),"water name mismatch");
    strcpy_s(reinterpret_cast<char*>(bytes+768),32,"fx_water_droplets_line_100cm");
    Check(match()&&classify(read,0x592dcc,state,0)==Route::Other&&
          classify(read,0x592dcd,state,1)==Route::Other,"long water and channel");
    put(desc+0x14,621);Check(!match(),"other effect");put(desc+0x14,254);
    put(state+0x108,5<<10);Check(!match(),"other mode");put(state+0x108,6<<10);
    put(state+0x100,12171);Check(!match(),"other child");put(state+0x100,12170);
    put(state+0x11c,0x20000);Check(!match(),"unreadable descriptor");put(state+0x11c,desc);
    for(unsigned used=0;used<=3001;++used){
        Check(refuse(true,Route::Match,used)==(used>=2489&&used<=2850)&&
            !refuse(false,Route::Match,used)&&!refuse(true,Route::Unknown,used)&&
            !refuse(true,Route::Other,used),"reserve boundaries and opt out");
    }
    Tracker tracker{};
    Pool pool{2,slots,4,0,slots,slots+Stride,slots+Stride};
    put(slots+Stride,slots);put(slots+Stride+8,desc);put(slots+Stride+12,22);put(slots+Stride+16,1);
    put(slots+8,desc);put(slots+16,2);put(slots+0x70,1);put(slots+0x168,4);put(slots+0x1dc,2);
    tracker.mark(0,2,500);
    Summary s{};
    Check(tracker.scan(read,pool,5500,s)&&s.water==2&&s.extra==1&&s.matched==1&&s.oldest==5000&&
          s.agedHeld==1&&s.agedBlocked==1&&s.agedPending==1,"water cleanup age and prefix");
    put(slots+16,3);
    Check(tracker.scan(read,pool,5501,s)&&!s.matched&&!s.aged,"recycled slot");
    put(slots,slots);Check(!tracker.scan(read,pool,5502,s),"cycle");
    pool.used=3001;Check(!tracker.scan(read,pool,5503,s)&&slot(slots,slots+1)<0,"invalid pool");
    // Synthetic complete list. The placed object stays excluded, even when older.
    put(slots,0);put(slots+0x70,0);put(slots+0x168,0);put(slots+0x1dc,1);
    pool.used=2;
    constexpr unsigned list=state+0x80,tl=state+0xA80,em=state+0xB00;
    put(list,tl);put(tl,em);put(tl+4,0x58cff0);put(tl+8,slots);put(tl+12,3);
    put(tl+16,10);put(tl+0x20,170);put(tl+0x3c,3u<<16);
    put(em+4,0x5933f0);put(em+8,slots);put(em+12,3);put(em+16,1);put(em+0x64,15);
    tracker.mark(0,3,20);tracker.mark(1,1,10);
    static Inspector inspector{};
    Report r{};
    auto inspect=[&](unsigned tick=170){r={};return inspector.inspect(read,pool,0x400000,list,tracker,tick,r);};
    Check(inspect(169)&&!r.eligible&&inspect()&&r.eligible==1&&r.pick.owner==slots&&r.pick.emitter==em,"simulation age and exact owner");
    const Choice first=r.pick;
    for(auto address:{tl+4,tl+8,tl+12,tl+16,tl+0x20,tl+0x3c,em+4,em+8,em+12,em+16,em+0x64}){
        unsigned prior{};read(address,prior);put(address,0);
        Check(inspect()&&!r.eligible,"missing required evidence");put(address,prior);
    }
    auto reject=[&](unsigned address,unsigned replacement){
        unsigned prior{};read(address,prior);put(address,replacement);
        Check(inspect()&&!r.eligible,"unsafe job must be excluded");put(address,prior);
    };
    reject(slots+16,2);reject(em+0x84,1);reject(em+0x180,1);reject(em+0x194,1);reject(em+16,0x41);
    reject(em+16,0x101);reject(em+16,0x10001);reject(em+16,0x87);
    reject(tl+0x50,1);reject(tl+0x3c,0x30100);reject(tl+0x3c,0x20000);reject(tl+0x3c,0x10000);
    reject(slots+0x1dc,2);reject(slots+0x70,1);reject(slots+0x168,0x10);reject(slots+12,5);
    put(em,tl);Check(!inspect(),"cycle in job list");put(em,0);
    put(em+0x64,16);Check(inspect()&&!confirm(TrialBit,639,first,r.pick),"recycled emitter");
    put(em+0x64,15);Check(inspect(),"complete graph");
    for(unsigned mask=0;mask<8;++mask){
        const unsigned mode=(mask&1?TrialBit:0)|(mask&2?TraceBit:0)|(mask&4?GuardBit:0);
        Check(confirm(mode,639,first,r.pick)==bool(mask&1)&&!confirm(mode,640,first,r.pick),"armed and pressure only");
    }
    Pool almostFull{Capacity-1,0,4,slots+Stride,slots};
    put(slots+Stride,0);
    Check(locate(read,almostFull,first)==Location::Live,"still held");
    put(slots+16,4);Check(locate(read,almostFull,first)==Location::Reused,"reuse is inconclusive");
    almostFull.freeHead=slots;Check(locate(read,almostFull,first)==Location::Returned,"free list proof");
    put(slots,slots);Check(locate(read,almostFull,first)==Location::Unknown,"corrupt free list");
    Check(syntheticImpactCheck(),"isolated impact control");
    ImpactTrial test{};
    std::atomic<unsigned> bits{GuardBit|TrialBits|TraceBit};
    test.clear();
    Check(!takeImpact(bits,test.control,900)&&!takeImpact(bits,true,639)&&
          takeImpact(bits,true,640)&&bits==(GuardBit|TrialBit|TraceBit),"one shot is independent");
    test.clear();
    Check(!takeImpact(bits,true,640),"reload keeps consumed arm off");
    put(slots+Stride,slots);put(slots,0);put(slots+16,3);put(slots+12,22);
    put(desc+0x14,4066);put(desc,state);put(state+4,0x80000);
    strcpy_s(reinterpret_cast<char*>(bytes+768),32,"fx_bullet_hit_master");
    Check(impactOwner(read,first),"dynamic impact may have id");
    put(slots+0x124,1);Check(!impactOwner(read,first),"placed rejected");put(slots+0x124,0);
    put(tl+0x28,desc);put(tl+0x34,UINT32_MAX);
    auto observe=[&](unsigned timer){
        put(em+16,(timer<<16)|1);
        Check(inspect(),"graph");
        return test.observe(read,pool,inspector,175,1);
    };
    Choice impact{slots,3,desc,0,0,0,170};
    test.track(impact,1);
    Check(!observe(1)&&!observe(2),"requires countdown");
    put(em+0x64,17);Check(!observe(1),"reject changed stamp");
    Check(!observe(2)&&observe(1)&&observe(1),"countdown across repeated frames");
    put(em+16,0x41);Check(inspect(),"marked");
    test.observe(read,pool,inspector,176,2);
    Check(test.stats.marks==1&&!test.control,"marker only");
    put(tl,0);put(slots+0x1dc,0);put(slots+0x70,1);Check(inspect(),"queued");
    test.observe(read,pool,inspector,177,3);
    Check(test.stats.zero==1&&test.stats.pending==1&&!test.control,"pending alone insufficient");
    inspector.graphs[0]={};
    test.observe(read,almostFull,inspector,178,4);
    Check(test.control&&test.stats.controls==1&&!test.count,"natural free list proof");
    test.track(impact,4);test.requested(test.entries[0],179,5);test.clear();
    Check(!test.count&&!test.control&&!strcmp(test.stats.outcome,"reset-inconclusive"),"break on reset");
    AugView::sample(260,100);Check(AugView::read(101).stance==1&&AugView::read(351).stance==0,"crouch and stale");
    AugView::sample(566,500);Check(AugView::read(510).stance==2,"standing");
    AugView::sample(0,510);Check(!AugView::read(511).stance,"unknown");
    {
        using namespace SaveGateTrace;
        History history{};
        State st{};st.manager=1;st.device=1;st.pool=1;st.serial=2;
        st.ready=st.enabled=st.key=1;
        Check(st.edge()&&!strcmp(st.input(),"edge")&&history.sample(st,10,1),"F5 edge");
        st.previous=1;
        Check(!st.edge()&&!strcmp(st.input(),"held")&&history.sample(st,20,1),"held key");
        st.pending=1;st.listReady=1;st.listState=3;st.counter=2;
        Check(!strcmp(st.queue(),"counter")&&history.sample(st,40,1),"deferred save");
        st.overrideWait=1;Check(!strcmp(st.queue(),"eligibility"),"override");
        st.delay=1;Check(!strcmp(st.queue(),"timer"),"timer");
        st.state=2;Check(!strcmp(st.queue(),"busy"),"busy");
        st.state=0;st.counter=0;Check(history.sample(st,940,1)&&history.longest==900,"counter duration");
        st.serial=1;Check(history.sample(st,950,1)&&history.longest==0&&history.generation==2,"history reset");
        Check(!history.sample(st,960,1)&&history.sample(st,970,2),"bounded sampling and absent input edge");
        puts("PASS save key edge, deferred queue, counter timing, reload and no-edge tap");
    }
    {
        using namespace QuickCleanup;
        Cursor a{0x10000,12,152,0x20000},b{0x10000,152,152,0x2008c};
        Check(a.copied(b),"complete restore");
        b.data--;Check(!a.copied(b),"short restore");b.data++;
        a.used=UINT32_MAX;Check(!a.copied(b),"invalid restore offset");
        QuickCleanup::Sample s{};
        s.id={0x10000,781,782,0x20000,0x30000};
        s.type=562;s.bound=7;s.family=s.key=52;s.flags=0x401;s.duration=s.timer=3.f;
        auto on=s;on.active=1;
        Watch first{s.id,1,783};
        auto w=first;
        Check(!w.arm(on,s,false),"no restore proof");
        w=first;Check(!w.arm(s,s,true),"inactive before restore");
        w=first;Check(!w.arm(on,on,true),"still active after restore");
        auto other=s;other.type=559;
        w=first;Check(!w.arm(on,other,true),"unverified type");
        w=first;Check(w.arm(on,s,true)&&!w.arm(on,s,true),"second restore cancels");
        for(int hz:{30,60,90,120,144}){
            w=first;Check(w.arm(on,s,true),"matching restore");
            s.step=1.f/hz;s.paused=1;
            for(int i=0;i<4*hz;++i)Check(w.advance(s)==Decision::Wait,"paused");
            s.paused=0;
            for(int i=0;i<3*hz-1;++i)Check(w.advance(s)==Decision::Wait,"early expiry");
            s.refs=3;
            for(int i=0;i<3*hz;++i)Check(w.advance(s)==Decision::Wait,"outstanding work");
            s.refs=0;
            Check(w.advance(s)==Decision::Wait&&w.advance(s)==Decision::Check,"drained");
            auto expired=w;
            for(int change=0;change<6;++change){
                auto x=s;
                if(change==0)++x.id.serial;
                if(change==1)x.pending=1;
                if(change==2)x.active=1;
                if(change==3)x.flags|=16;
                if(change==4)x.timer=0;
                if(change==5)x.id.controller++;
                w=expired;
                Check(w.advance(x)==Decision::Cancel&&w.advance(s)==Decision::Ignore,"invalidated");
            }
        }
        puts("PASS quicksave cleanup restore identity, inactive timer, paused, held, recycled and reactivated");
    }
    {
        static unsigned char data[Stride*Capacity+0x200]{};
        static LifetimeTracker life{};
        static Inspector view{};
        struct TestMemory {
            bool operator()(unsigned p,void* out,size_t n)const{
                if(p<0x10000||p-0x10000>sizeof(data)-n)return false;
                memcpy(out,data+p-0x10000,n);return true;
            }
            bool operator()(unsigned p,unsigned& v)const{return (*this)(p,&v,4);}
            bool operator()(unsigned p,int16_t& v)const{return (*this)(p,&v,2);}
        } memory;
        auto set=[](unsigned p,unsigned val){memcpy(data+p-0x10000,&val,4);};
        const unsigned base=0x10000,def=base+Stride*Capacity;
        Pool pop{2,base,3,base+2*Stride,base};
        for(unsigned j=0;j<Capacity;++j){
            const auto addr=base+j*Stride;
            set(addr,j+1<Capacity?addr+Stride:0);set(addr+8,def);
        }
        set(def+0x14,198);set(def+0x5c,def+0x80);memcpy(data+Stride*Capacity+0x80,"fx_",3);
        set(base+0x124,1);set(base+Stride+0x1dc,2);
        view.graphs[0].serial=1;view.graphs[1].serial=2;
        LifetimeReport out{};
        auto scan=[&](unsigned tick){return life.scan(memory,pop,view,tick,out);};
        Check(scan(1)&&scan(151)&&out.size==1&&out.rows[0].old==1&&out.rows[0].placed==1&&
            out.rows[0].held==1&&out.rows[0].baseline==1,"distinguish placement from aged effect");
        view.graphs[1].serial=3;pop.next=4;
        Check(scan(180)&&out.reused==1&&!out.removed&&!out.rows[0].old&&out.rows[0].fresh==1,"slot reuse");
        Check(scan(180)&&!out.rows[0].fresh,"paused tick cannot count the same arrival twice");
        view.graphs[1]={};pop.freeHead=base+Stride;pop.used=1;
        Check(scan(182)&&out.removed==1&&!out.reused&&out.rows[0].returned==1,"verified return");
        life.clear();Check(scan(200)&&!out.removed&&!out.reused,"reload forgets lifetime");
        set(base+Stride,base+Stride);Check(!scan(201),"corrupt free list");
        puts("PASS effect lifetime, placement, held refs, verified return, reuse and reload");
    }
    puts("PASS impact countdown, owner identity, release, reset, independent arm and stance samples");
    puts("PASS water one-shot eligibility, effect graph exclusions, rollover, free list and switches");
    puts("PASS water effect routing, reserve, cleanup and slot reuse");
}
}
