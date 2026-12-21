// x86 isolated checks. Only synthetic functions in this executable are hooked.
// Optional DXHRDC.exe argument is read for signatures as data, never loaded.
#include "EyeStageHooks.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>
using namespace SlowFrame;
namespace E=SlowFrame::Eyes;
namespace N=E::Native;
static unsigned obj{},calls{};
static __declspec(noinline) unsigned char __fastcall setup(void* p,void*,unsigned a,unsigned b,unsigned c){
    assert(p==&obj&&a==7&&b==12&&c==34);++calls;SetLastError(781);return 251;
}
static __declspec(noinline) unsigned char __fastcall terrain(void* p,void*,unsigned a){
    assert(p==&obj&&a==81);++calls;SetLastError(782);return 254;
}
static __declspec(noinline) unsigned __fastcall submit(void* p,void*,unsigned a,unsigned b,unsigned c){
    assert(p==&obj&&a==22&&b==45&&c==33);++calls;SetLastError(783);return 0x81234567;
}
static void detours(){
    using Scene::Native::attach;
    assert(MH_Initialize()==MH_OK);
    assert(attach((void*)&setup,(void*)N::modelHook,(void**)&N::model));
    assert(attach((void*)&terrain,(void*)N::groundHook,(void**)&N::ground));
    assert(attach((void*)&submit,(void*)N::submitHook,(void**)&N::submit));
    for(int i=0;i<96;++i){
        if(i==32)E::active=&E::trace;
        if(i==64)E::active=nullptr;
        assert(setup(&obj,nullptr,7,12,34)==251&&GetLastError()==781);
        assert(terrain(&obj,nullptr,81)==254&&GetLastError()==782);
        assert(submit(&obj,nullptr,22,45,33)==0x81234567&&GetLastError()==783);
    }
    assert(calls==288&&E::trace.costs[E::ModelPrep].count==32&&E::trace.costs[E::TerrainSubmit].count==32);
    assert(MH_Uninitialize()==MH_OK);
}
static void signatures(const char* game){
    unsigned char bytes[0x3000];FILE* f{};
    assert(!fopen_s(&f,game,"rb")&&f&&!fseek(f,0x540000-0x400c00,SEEK_SET));
    assert(fread(bytes,1,sizeof(bytes),f)==sizeof(bytes)&&!fclose(f));
    N::Sites s{{uintptr_t(bytes)+0x400000u-0x540000u}};
    assert(s.valid());
    unsigned checked=0;
    for(auto& b:bytes){b^=1;checked+=!s.valid();b^=1;}
    assert(checked==12+11+11+6*3+24*5);
    printf("PASS installed game signatures and %u single-byte mismatch checks\n",checked);
}
static __declspec(noinline) void work(unsigned i){obj=(obj*17)^i;}
static __declspec(noinline) void chain(unsigned i){
    const bool land=(i/128)%3==1;
    const auto site=land?0x542bb2u:0x540507u;
    {E::Scope prep(land?E::TerrainPrep:E::ModelPrep,&obj,site);work(i);}
    work(i);
    E::Scope model(land?E::TerrainSubmit:E::ModelSubmit,&obj,E::partner(site));
    work(i);
    {
        E::Scope state(E::StateHook);work(i);
        E::Scope engine(E::NativeState);work(i);
        if(E::active){E::Scope flush(E::Upload);work(i);}else work(i);
    }
    if(E::active){E::Scope indexed(E::Indexed,nullptr,i%512);work(i);}else work(i);
}
static void pairRun(U q,U frame,unsigned n,bool enable){
    for(unsigned eye=1;eye<=2;++eye){
        Span lock(SceneLock,frame,q);lock.end();
        Span draw(SceneDraw,frame,q);
        Loop::Eye resource(draw);
        E::Eye timing(draw);
        assert(bool(E::active)==enable);
        for(unsigned i=0;i<n;++i)chain(i);
        timing.stop();
        draw.end(eye);resource.finish(eye);timing.finish(eye);
        assert(!E::active);
    }
}
static void timing(){
    std::vector<double> ms[3];
    for(unsigned i=0;i<205;++i)for(unsigned j=0;j<3;++j){
        const unsigned mode=(i+j)%3;
        // Same dummy work, mode 3, mode 4 control pair, mode 4 sampled pair.
        configure(true,true,false,true,mode!=0);
        E::observe(live(),&obj,false);
        const auto start=now();
        pairRun(1000+i*3+j,4*i+(mode==2?1:0),6500,mode!=0);
        if(i>=5)ms[mode].push_back((now()-start)*1000./frequency());
    }
    for(auto& v:ms)std::sort(v.begin(),v.end());
    printf("Synthetic 13000 chains, 200 pairs per mode, median ms %.4f control %.4f detail %.4f, weighted increment %.4f ms, work %u\n",
        ms[0][100],ms[1][100],ms[2][100],(ms[1][100]+3*ms[2][100])/4-ms[0][100],obj);
}
static void triggers(){
    Detector d;
    for(unsigned i=1;i<=9;++i)assert(!d.sample(i*36,1000,true,true,true,true));
    assert(d.sample(346,1000,true,true,true,true)&&d.single);
    d.rotate();assert(!d.sample(350,1000,false,true,true,true)&&!d.warm);
    for(unsigned i=1;i<33;++i)assert(!d.sample(400+i*13,1000,true,true,true,true));
    assert(d.sample(400+33*13,1000,true,true,true,true)&&!d.single);
    assert(!d.sample(1100,1000,true,true,true,true)&&!d.warm);
    detector={};detector.warm=8;detector.previous=100;
    const auto hz=frequency();
    record({0,EyeSummary,1,5,1,2,102,102+hz*12/1000},live());
    assert(detector.until&&detector.single);
    record({0,Camera,1,1,2,3,3*hz,3*hz},live());
    assert(detector.saved==1&&detector.bank==1);
}
int main(int argc,char** argv){
    if(argc==2)signatures(argv[1]);
    detours();
    static File data{};file=&data;
    data.header={0x31465253,1,GetCurrentProcessId(),sizeof(Row),frequency(),Capacity,Good,0,0,now(),0,0,0};
    wchar_t ini[MAX_PATH]{};assert(GetFullPathNameW(L"eye-test.ini",MAX_PATH,ini,nullptr));
    assert(WritePrivateProfileStringW(L"VR",L"RenderPrepLog",L"4",ini));
    init(ini);assert(eyeMode(live())&&loopMode(live())&&targeted(live())&&!sceneMode(live()));
    E::coverage=31;Loop::coverage=8191;
    E::observe(live(),&obj,false);
    unsigned phases[32]{};
    for(unsigned q=1;q<=65;++q){
        Loop::nextCamera();
        Span cam(Camera,q,q);cam.end(1);
        Loop::arm(live(),q,q,1);
        Span scene(SceneCreate,q,q);scene.end();
        Loop::created(live(),q);
        pairRun(q,q,389,true);
        if(q<65&&q%4)++phases[E::phase(q)];
        Span offer(Offer,q,q);offer.end(259);
    }
    for(auto n:phases)assert(n);
    assert(WritePrivateProfileStringW(L"VR",L"RenderPrepLog",L"0",ini));
    reload();assert(!live()&&!E::active);
    FILE* out{};assert(!fopen_s(&out,"eye-test.bin","wb")&&fwrite(file,sizeof(File),1,out)==1&&!fclose(out));
    configure(true,true,false,true,true);
    triggers();
    E::trace={};E::active=&E::trace;
    {E::Scope s(E::ModelPrep,&obj,0x540507);}
    {E::Scope s(E::ModelSubmit,&calls,0x540570);}
    {E::Scope s(E::ModelPrep,&obj,0x540507);}
    {E::Scope s(E::ModelSubmit,&obj,0x54063f);}
    assert(!E::trace.costs[E::ModelMaterial].count);
    E::active=nullptr;
    Span stale(SceneDraw,1,777);E::Eye t(stale);
    {E::Eye inner(stale);assert(!E::active);}
    assert(E::active&&E::active->invalid);
    configure(false);t.stop();const auto saved=serial;t.finish(1);assert(serial==saved&&!E::active);
    timing();
    puts("PASS x86 calls, argument and return preservation, on/off, nested and stale draws, mismatches, all phases, warmup, hitches and sustained selection");
}
