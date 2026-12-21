// Standalone x86. Run in a new scratch directory, never the game directory.
#include "RenderPrep.h"
#include <cassert>
#include <algorithm>
#include <vector>
using namespace SlowFrame;
namespace P=SlowFrame::Prep;
static volatile unsigned work{};
static unsigned char state[0x600]{};
static __declspec(noinline) void run(unsigned i){work=work+i+1;}
static __declspec(noinline) void issue(unsigned j){
    if(P::active)P::stateBegin(0x540217);
    run(j);
    if(P::active)P::stateEnd();
}
static __declspec(noinline) void model(unsigned j){
    if(P::active&&P::chain.last&&j%3){
        P::matrixBegin(0x540427);run(j);P::matrixEnd();
    }else if(j%3)run(j);
    if(P::active)P::model(0x540570,true);
    run(j);issue(j);run(j);
    if(P::active)P::forwarded(j%5!=0);
}
static __declspec(noinline) void upload(unsigned j){
    state[0x5c4]=j%61!=0;state[0x5c8]=j%6==0;
    if(P::active)P::flush(state,[&]{run(j);});else run(j);
}
static void render(U frame,unsigned token){
    if(token)P::begin(frame,token,false);
    for(unsigned eye:{1u,2u}){
        P::startScene(true,false);
        for(unsigned j=0;j<4505;++j)model(j);
        for(unsigned j=4505;j<6498;++j)issue(j);
        for(unsigned j=0;j<5004;++j)upload(j);
        P::endScene(eye);
        for(unsigned scene=0;scene<7;++scene){
            P::startScene(true,false);
            if(P::active)++P::active->models;
            P::endScene(eye);
        }
    }
    P::finish(frame,token,frame+99);
}
static void breaks(unsigned token){
    P::begin(1,token,false);
    P::startScene(true,false);
    P::model(0x540570,true);P::stateBegin(0x540217);P::stateEnd();P::forwarded(true);
    assert(P::chain.last);
    P::stateBegin(0x542acd);P::stateEnd();P::model(0x540570,true);
    assert(!P::active->withoutMatrix&&!P::active->withMatrix);
    P::endScene(1);
    unsigned was=serial;
    P::finish(1,token,100);assert(serial==was);
    P::begin(1,token,false);
    P::startScene(true,false);P::model(0x540570,true);P::stateBegin(0x540217);
    P::stateBegin(0x540217);P::stateEnd();P::forwarded(false);assert(!P::active->timed);
    P::endScene(1);P::startScene(true,false);P::endScene(2);
    P::finish(1,token+1,100);assert(serial==was);
    P::begin(1,token,false);P::startScene(true,false);P::model(0x540570,true);
    P::stateBegin(0x540217);P::stateEnd();P::forwarded(true);
    P::matrixBegin(0x542912);P::matrixEnd();P::model(0x540570,true);
    assert(!P::active->withoutMatrix&&!P::active->withMatrix);
    P::endScene(1);P::finish(1,token,100);assert(serial==was);
    puts("PASS missing eye, changed generation, extra state, interrupted and wrong matrix chains");
}
int main(){
    static_assert(sizeof(void*)==4);
    static File log{};
    file=&log;
    log.header={0x31465253,1,GetCurrentProcessId(),sizeof(Row),frequency(),Capacity,Good,0,0,now(),0,0,0};
    wchar_t scratch[MAX_PATH]{};
    GetFullPathNameW(L"target-test.ini",MAX_PATH,scratch,nullptr);
    auto setting=[&](const wchar_t* key,const wchar_t* value){
        assert(WritePrivateProfileStringW(L"VR",key,value,scratch));
    };
    setting(L"EarlyModelFilter",L"0");setting(L"RenderPrepLog",L"0");setting(L"SlowFrameLog",L"0");
    init(scratch);assert(!live()&&!ModelFilter::enabled);
    setting(L"EarlyModelFilter",L"1");setting(L"RenderPrepLog",L"1");reload();
    assert(targeted(live())&&ModelFilter::enabled);
    Detector a,b;
    for(U i=0;i<25;++i){
        assert(!a.sample(1+i*12,1000,true));
        assert(b.sample(1+i*12,1000,true,true)==(i==24));
    }
    const auto token=live();
    breaks(token);
    P::Distribution hist;
    for(auto i:{2,3,5,6,9,10,19,20,49,50})hist.add(i,10000000);
    for(unsigned j=0;j<6;j++)assert(hist.bins[j]==(j&&j<5?2u:1u));
    U checksum=0;
    std::vector<double> extra[2];
    for(unsigned j=0;j<144;++j){
        U frame=1+4*j;double elapsed[2]{};
        for(unsigned k=0;k<2;k++){
            const bool active=((j/2+k)%2)!=0;
            work=0;
            U t=now();render(frame,active?token:0);
            elapsed[active]=double(now()-t)*1000/frequency();
            if(!checksum)checksum=work;
            assert(work==checksum&&work);
            if(active){
                for(auto& e:P::current.eyes){
                    assert(e.models==4505&&e.states==6498&&e.calls==5004&&e.early==3604&&e.fallback==901);
                    if(j&1)assert(!e.timed&&e.upload[0].count==256&&e.upload[1].count>3800);
                    else assert(e.timed>=145&&e.timed<=146&&e.withMatrix>90&&e.withoutMatrix>40);
                }
            }
        }
        if(j>=16)extra[j%2].push_back(elapsed[1]-elapsed[0]);
    }
    for(unsigned i=0;i<2;++i){
        auto& v=extra[i];std::sort(v.begin(),v.end());
        printf("PASS 64 paired rounds, %s median incremental %.4f ms on sampled pairs\n",i?"buffers":"models",(v[31]+v[32])*.5);
    }
    setting(L"SlowFrameLog",L"1");assert(settings()&&targeted(live()));
    setting(L"RenderPrepLog",L"0");assert(settings()&&live()&&!targeted(live())&&live()!=token);
    setting(L"SlowFrameLog",L"0");setting(L"EarlyModelFilter",L"0");
    Sleep(1020);reload();assert(!live()&&!ModelFilter::enabled);
    FILE* out=nullptr;assert(!fopen_s(&out,"target-test.bin","wb")&&out);
    assert(fwrite(file,sizeof(File),1,out)==1&&!fclose(out));
    puts("PASS live settings, mode precedence, histogram boundaries, both eyes, 144 samples and identical mock calls");
}
