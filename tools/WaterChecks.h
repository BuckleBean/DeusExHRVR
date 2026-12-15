#include "WaterTrial.h"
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
    puts("PASS water one-shot eligibility, effect graph exclusions, rollover, free list and switches");
    puts("PASS water effect routing, reserve, cleanup and slot reuse");
}
}
