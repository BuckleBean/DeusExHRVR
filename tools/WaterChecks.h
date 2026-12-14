#include "WaterEffects.h"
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
    puts("PASS water effect routing, reserve, cleanup and slot reuse");
}
}
