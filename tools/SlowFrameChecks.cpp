// Offline only. Run in a scratch folder. The two optional inputs are archived
// game FrameTimingLog v1 CSVs for sessions 25024 and 5316, respectively.
#include "SlowFrameGpu.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>
#include <wrl/client.h>
using namespace SlowFrame;
using Microsoft::WRL::ComPtr;
static void check(bool ok,const char* name){
    printf("%s %s\n",ok?"PASS":"FAIL",name);if(!ok)exit(1);
}
static void replay(const char* archive,double low,double high){
    std::ifstream input(archive);
    std::string line;
    std::getline(input,line);
    check(line.find("qpcHz=10000000")!=std::string::npos,"archived clock");
    Detector d;U last=0,elapsed=0;
    unsigned accepted=0,good=0,bad=0,triggers=0;
    while(std::getline(input,line)){
        if(!line.starts_with("C,"))continue;
        U col[23]{};
        const char* p=line.c_str()+2;
        for(int i=1;i<23;++i){
            char* end{};
            col[i]=strtoull(p,&end,10);
            if(end==p||(i<22&&*end!=','))exit(2);
            p=end+1;
        }
        const U t=col[12];
        if(last&&col[3]-last<=5000000)elapsed+=col[3]-last;
        last=col[3];
        if(d.until&&t>=d.until)d.rotate();
        const bool play=col[10]&&col[22]&&!col[21]&&!(col[17]&(7|128|256));
        const double sec=double(elapsed)/1e7;
        if(d.sample(t,10000000,play)){
            printf("  trigger %.3f s mean %.3f ms\n",sec,double(d.peak)/240000.);
            ++triggers;if(sec>=low-2&&sec<high)++accepted;
            if(sec>=52&&sec<60)++bad;
        }
        if(sec>=52&&sec<60&&d.steady)++good;
    }
    check(accepted>0&&triggers>0&&good>100&&!bad,"archived slow incident and smooth comparison");
}
static void thresholds(){
    Detector d;U t=1000000;
    auto feed=[&](unsigned count,U us,bool play=true){
        unsigned n=0;
        for(unsigned i=0;i<count;++i){
            t+=us;
            if(d.until&&t>=d.until)d.rotate();
            n+=d.sample(t,1000000,play);
        }
        return n;
    };
    check(!feed(144,6944)&&d.steady,"144 Hz steady");
    check(!feed(1,90000)&&!feed(48,7500),"single hitch");
    check(!feed(100,25000,false)&&!feed(8,200000),"paused and loading");
    check(!feed(240,11111),"90 Hz stable");
    check(feed(240,21000)==1&&d.saved==1,"one sustained episode with no repeated triggers");
    feed(72,8000);
    check(feed(220,16000)==1&&d.saved==2,"second episode");
    feed(72,8000);
    check(!feed(220,15000),"keep both worse episodes");
    feed(72,8000);
    check(feed(220,26000)==1&&d.saved==2&&d.savedPeak[(d.bank+1)%3]>=504000&&
          d.savedPeak[(d.bank+2)%3]>=504000,"replace only the milder episode");
}
static void graphics(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    check(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
          D3D11_SDK_VERSION,&d,nullptr,&c)),"standalone WARP device");
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=512;desc.Height=512;desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> a,b;
    check(SUCCEEDED(d->CreateTexture2D(&desc,nullptr,&a))&&SUCCEEDED(d->CreateTexture2D(&desc,nullptr,&b)),
          "scratch targets");
    gpu.attach(d.Get(),c.Get());
    check(!gpu.beginDraw(0,0,false)&&!gpu.beginDraw(0,1,true),"no camera and scope probe exclusions");
    gpu.arrive(1,live());
    bool foreign=false;
    std::thread other([&]{foreign=gpu.beginDraw(0,1,false);});other.join();
    check(!foreign,"ignore foreign render thread");
    unsigned issued=0;
    for(unsigned n=1;n<=80;++n){
        sourceCamera=900+n;
        for(unsigned eye=0;eye<2;++eye){
            if(!gpu.beginDraw(n-1,sourceCamera,false))continue;
            if(gpu.beginDraw(n-1,sourceCamera,false))exit(3);
            c->CopyResource(b.Get(),a.Get());gpu.endDraw(1u<<eye);
        }
        gpu.arrive(n,live());
        if(gpu.startCopy()){c->CopyResource(a.Get(),b.Get());gpu.endCopy();++issued;}
        // Test harness supplies the flush already performed by the game.
        c->Flush();Sleep(2);
    }
    unsigned scene=0,copy=0,missing=0,probed=0;
    for(auto& r:file->bank[detector.bank]){
        if(r.kind==GpuReady&&r.flags<=1&&r.a<=r.start&&r.sequence==900+r.frame)++probed;
        if(r.kind==GpuMissing)++missing;
        if(r.kind!=GpuScene&&r.kind!=GpuCopy)continue;
        if(!r.b||r.sequence!=900+r.frame||r.frame>72||r.end<r.start)exit(4);
        if(r.kind==GpuScene&&r.flags==515)++scene;
        if(r.kind==GpuCopy)++copy;
    }
    printf("  GPU issued %u scenes %u copies %u missing %u\n",issued,scene,copy,missing);
    check(scene>0&&scene==copy&&issued>=scene+8,"delayed two-eye GPU results and source IDs");
    check(probed>0,"GPU completion tested without a forced flush");
    const auto before=serial;
    for(unsigned j=0;j<5;++j)if(gpu.beginDraw(80,981,false))gpu.endDraw(3);
    check(gpu.open&&gpu.open->overflow&&serial>before,"excess scenes marked incomplete");
    gpu.close();gpu.arrive(81,live());
    gpu.beginDraw(80,981,false);
    configure(false);gpu.arrive(81,0);
    check(!gpu.open&&!gpu.slots[0].disjoint&&!gpu.beginDraw(81,982,false),"disable with pending GPU queries");
    gpu.reset();configure(true);
}
int main(int argc,char** argv){
    thresholds();
    if(argc==3){replay(argv[1],68,80);replay(argv[2],80,86);}
    {Span disabled(Camera);check(!disabled.token&&!file,"disabled default");}
    wchar_t scratch[MAX_PATH]{};
    GetFullPathNameW(L"slow-check.ini",MAX_PATH,scratch,nullptr);
    check(WritePrivateProfileStringW(L"VR",L"SlowFrameLog",L"0",scratch)!=0,"local off fixture");
    init(scratch);check(!live()&&!file,"off fixture creates no recording");
    WritePrivateProfileStringW(L"VR",L"SlowFrameLog",L"1",scratch);
    reload();check(file&&live()&&file->header.frequency==frequency(),"live on and bounded mapped recording");
    const auto initial=live();
    {Span x(Desktop,4,8);x.end(DWORD(DXGI_ERROR_WAS_STILL_DRAWING));}
    auto r=file->bank[0][1];
    check(r.serial==2&&r.flags==DWORD(DXGI_ERROR_WAS_STILL_DRAWING)&&r.start<=r.end&&
          r.cycles0&&r.cycles1>=r.cycles0&&r.cpu1>=r.cpu0,"CPU counters and raw desktop result");
    gate.test_and_set();mark(Actor,initial);gate.clear();
    check(drops==1&&serial==2,"contention drops instead of blocking");
    configure(false);auto old=serial;mark(Desktop,initial);check(serial==old,"live off");
    configure(true);old=serial;mark(Desktop,initial);check(serial==old&&live()!=initial,"no stale events on rearm");
    const auto at=cursor[0];
    {Span idle(Desktop,5);Sleep(48);}
    {
        Span busy(Desktop,6);
        const auto limit=now()+frequency()/20;
        while(now()<limit){}
    }
    auto idle=file->bank[0][at],busy=file->bank[0][at+1];
    check(busy.end>busy.start&&idle.end>idle.start&&busy.cpu1>busy.cpu0&&
          busy.cycles1-busy.cycles0>idle.cycles1-idle.cycles0,
          "same-thread CPU activity differs during sleep and busy work");
    graphics();
    U start=now();
    for(unsigned i=0;i<5000;++i){Span x(Actor,i);}
    printf("  %0.3f us per CPU span in scratch test\n",double(now()-start)*1e6/(double(frequency())*5000));
    U t=now();const auto hz=frequency();
    auto camera=[&](unsigned count,U ms){
        for(unsigned j=0;j<count;++j){
            t+=ms*hz/1000;
            record({0,Camera,GetCurrentThreadId(),1,j,j,t,t+1,0,0,0,0,0,0},live());
        }
    };
    camera(90,7);camera(160,22);
    check(detector.saved==1&&file->normal[0].serial&&file->header.saved==1,"persist baseline and triggered bank");
    auto saved=file->bank[0][0].serial;
    for(unsigned j=0;j<Capacity*3;++j)mark(Actor,live(),j);
    check(file->bank[0][0].serial==saved&&file->header.drops==1,"rolling over never erases saved bank");
    Sleep(1020);
    WritePrivateProfileStringW(L"VR",L"SlowFrameLog",L"0",scratch);
    reload();check(!live(),"live INI off");
    return 0;
}
