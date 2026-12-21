#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <memory>

// One producer on the companion render thread. Only coarse sectors relative to the TV
// leave the process. No screenshots, raw poses or controller data.
namespace ApartmentTiming {
using U=uint64_t;
inline U now(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart;}
inline U frequency(){static const U hz=[](){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return U(f.QuadPart);}();return hz;}
inline unsigned us(U first,U last){
    if(!first||last<=first)return 0;
    return unsigned(double(last-first)*1e6/double(frequency())+.5);
}
// Host.cpp writes these on the same thread as the subsequent Present.
struct Handoff {bool watch{}; U start{},acquired{};uint32_t offer{};};
inline Handoff input;
inline U reconstruct(uint32_t low,U acquired){
    const uint32_t age=uint32_t(acquired)-low;
    return low&&age<frequency()*2&&acquired>=age?acquired-age:0;
}

struct Row {
    U stamp{},source{},offer{},signal{};
    unsigned game{},visit{},frame{},elapsed{},period{},gap{},fresh{},sector{8},moving{},focused{},should{},layers{},ok{};
    unsigned width{},height{},samples{},options{},room{},panel{},reused{},hostWait{},transfer{},waitXR{},setup{},nativeWait{},nativeCPU{},roomWait{},roomCPU{},uiCPU{},endXR{},total{};
    unsigned valid{},baseGPU{},roomGPU{},reflectGPU{},uploadGPU{},lost{};
};

// No file opens, allocations or locks on the per-frame write path. A bounded
// queue drops diagnostic rows rather than stalling a frame on disk access.
class Writer {
    static constexpr unsigned N=2048;
    Row rows[N]{};
    std::atomic<unsigned> in{},out{};
    std::atomic<bool> stopping{};
    HANDLE wake{};
    std::thread worker;
    unsigned lost{};
    bool write(FILE* f,const Row& r){
        return fprintf(f,"%llu,%llu,%llu,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,"
            "%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
            r.stamp,r.source,r.offer,r.signal,r.game,r.visit,r.frame,r.elapsed,r.period,r.gap,r.fresh,r.sector,r.moving,r.focused,r.should,r.layers,r.ok,
            r.width,r.height,r.samples,r.options,r.room,r.panel,r.reused,r.hostWait,r.transfer,r.waitXR,r.setup,r.nativeWait,r.nativeCPU,
            r.roomWait,r.roomCPU,r.uiCPU,r.endXR,r.total,r.valid,r.baseGPU,r.roomGPU,r.reflectGPU,r.uploadGPU,r.lost)>0;
    }
    void run(){
        char path[120];sprintf_s(path,"DeusExHRVR-apartment-%lu-%llu.csv",GetCurrentProcessId(),now());
        FILE* f{};
        if(fopen_s(&f,path,"wb")||!f){error=true;return;}
        fprintf(f,"# apartment v1 qpcHz=%llu times=us elapsed=ms\n",frequency());
        fputs("qpc,source,offerQpc,signalQpc,game,visit,frame,elapsed,period,gap,fresh,sector,moving,focused,should,layers,ok,"
              "width,height,samples,options,room,panel,reused,hostWait,transfer,waitXR,setup,nativeWait,nativeCPU,"
              "roomWait,roomCPU,uiCPU,endXR,total,valid,baseGPU,roomGPU,reflectGPU,uploadGPU,lost\n",f);
        for(;;){
            WaitForSingleObject(wake,INFINITE);
            const bool closing=stopping.load();
            unsigned at=out.load(),end=in.load();
            while(at!=end){if(!write(f,rows[at%N])){error=true;break;}++at;}
            out.store(at);
            if(fflush(f)||ferror(f))error=true;
            if(error||closing)break;
        }
        if(fclose(f))error=true;
    }
public:
    std::atomic<bool> error{};
    bool start(){
        wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!wake)return false;
        try{worker=std::thread([this]{run();});}catch(...){return false;}
        return true;
    }
    ~Writer(){
        if(worker.joinable()){stopping=true;SetEvent(wake);worker.join();}
        if(wake)CloseHandle(wake);
    }
    void flush(){if(wake)SetEvent(wake);}
    void push(Row r){
        const unsigned n=in.load();
        if(n-out.load()>=N){++lost;return;}
        r.lost=lost;rows[n%N]=r;in.store(n+1);
        if(!(n%128))flush();
    }
};

// All reads are delayed. Never request a GPU flush or wait for a result.
// 0..1 native TV image, 2..4 left eye, 4..6 right eye. Mark 7..8 only
// around a real settings upload, before its flush. A stamp after the last
// flush can sit queued until the next frame and include the idle period.
// 3 and 5 split reflections from the main pass inside QualityRenderer.
struct Sample {
    using Query=Microsoft::WRL::ComPtr<ID3D11Query>;
    Query range,t[9];
    bool valid{},uploaded{};
    bool create(ID3D11Device* dev){
        D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
        if(FAILED(dev->CreateQuery(&d,&range)))return false;
        d.Query=D3D11_QUERY_TIMESTAMP;
        for(auto& q:t)if(FAILED(dev->CreateQuery(&d,&q)))return false;
        return true;
    }
    void mark(ID3D11DeviceContext* ctx,unsigned n){ctx->End(t[n].Get());}
    bool read(ID3D11DeviceContext* ctx,Row& r){
        constexpr unsigned flags=D3D11_ASYNC_GETDATA_DONOTFLUSH;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};
        HRESULT hr=ctx->GetData(range.Get(),&d,sizeof(d),flags);
        if(hr==S_FALSE)return false;
        if(hr!=S_OK||d.Disjoint||!d.Frequency||!valid)return true;
        U ts[9]{};
        for(unsigned j=0;j<(uploaded?9u:7u);++j){
            hr=ctx->GetData(t[j].Get(),ts+j,sizeof(U),flags);
            if(hr==S_FALSE)return false;
            if(hr!=S_OK||(j&&ts[j]<ts[j-1]))return true;
        }
        auto delta=[&](int a,int b){return unsigned(double(ts[b]-ts[a])*1e6/double(d.Frequency)+.5);};
        r.valid=1;r.baseGPU=delta(0,1);r.roomGPU=delta(2,6);
        r.reflectGPU=delta(2,3)+delta(4,5);r.uploadGPU=uploaded?delta(7,8):0;
        return true;
    }
};

struct Recorder {
    using Logger=void(*)(const char*,...);
    static constexpr unsigned slots=16;
    struct Pending { Sample gpu; Row row; bool started{}; };
    Pending ring[slots]{};
    unsigned head{},count{},visit{},frame{};
    std::unique_ptr<Writer> writer;
    bool cache=true,on{},inTitle{},gpuReady{},gpuFailed{},failed{},hasAngle{};
    U nextRead{},origin{},previous{},previousEnd{};
    float lastAngle{};
    Row* row{};
    Sample* sample{};
    void drain(ID3D11DeviceContext* ctx,bool finish){
        while(count&&(finish||count>=4)){
            auto& slot=ring[head];
            if(slot.started&&ctx&&!slot.gpu.read(ctx,slot.row)&&!finish&&count<slots)break;
            writer->push(slot.row);
            head=(head+1)%slots;--count;
        }
    }
    void leave(ID3D11DeviceContext* ctx){
        if(inTitle&&writer){
            drain(ctx,true);
            writer->flush();
        }
        inTitle=input.watch=false;row=nullptr;sample=nullptr;
    }
    void reset(){
        // A failed XR call may leave an unfinished CPU row. It was never queued.
        leave(nullptr);
        writer.reset();for(auto& p:ring)p={};
        gpuReady=gpuFailed=failed=on=false;nextRead=0;cache=true;
    }
    void configure(U tick,bool title){
        if(!title){nextRead=0;return;}
        if(tick<nextRead)return;
        wchar_t file[MAX_PATH]{};const auto n=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,file,nullptr);
        if(n&&n<MAX_PATH){
            cache=GetPrivateProfileIntW(L"VR",L"MenuShortcutCache",1,file)!=0;
            on=GetPrivateProfileIntW(L"VR",L"ApartmentTimingLog",0,file)!=0;
        }
        nextRead=tick+500;
    }
    Row* begin(bool title,ID3D11Device* dev,ID3D11DeviceContext* ctx,unsigned game,U source,bool fresh,Logger log){
        configure(GetTickCount64(),title);
        if(!title||!on||failed){
            leave(ctx);
            if(!on&&writer)writer.reset();
            return nullptr;
        }
        if(!writer){
            try{writer=std::make_unique<Writer>();}catch(...){}
            if(!writer||!writer->start()){log("Apartment timing writer unavailable");failed=true;writer.reset();return nullptr;}
            log("Apartment timing enabled, host=%lu game=%u",GetCurrentProcessId(),game);
        }
        if(writer->error){log("Apartment timing write failed");failed=true;leave(ctx);return nullptr;}
        if(!gpuReady&&!gpuFailed){
            gpuReady=true;
            for(auto& p:ring)if(!p.gpu.create(dev)){
                gpuReady=false;gpuFailed=true;log("Apartment timing GPU queries unavailable, recording CPU only");break;
            }
        }
        if(!inTitle){
            inTitle=true;hasAngle=false;origin=now();previous=previousEnd=0;frame=0;++visit;
        }
        drain(ctx,false);
        auto& slot=ring[(head+count)%slots];
        slot.started=false;row=&slot.row;*row={};sample=nullptr;
        row->stamp=now();row->source=source;row->fresh=fresh;row->game=game;row->visit=visit;
        row->frame=++frame;row->elapsed=us(origin,row->stamp)/1000;
        if(input.watch){
            row->hostWait=us(input.start,input.acquired);
            if(fresh){
                row->offer=reconstruct(input.offer,input.acquired);
                row->transfer=us(row->offer,input.acquired);
            }
        }
        input.watch=true;
        return row;
    }
    void direction(float x,float z){
        if(!row||!(x*x+z*z>.001f)||!std::isfinite(x)||!std::isfinite(z)){hasAngle=false;return;}
        constexpr float pi=3.141592654f;
        float a=std::atan2(x,z);
        row->sector=unsigned(std::floor(a*(4.f/pi)+8.5f))%8;
        const unsigned dt=us(previous,row->stamp);
        row->moving=hasAngle&&dt&&std::abs(std::remainder(a-lastAngle,2*pi))*1.e6f>dt*.35f;
        lastAngle=a;hasAngle=true;
    }
    void startGPU(ID3D11DeviceContext* ctx){
        if(!row||!gpuReady)return;
        auto& p=ring[(head+count)%slots];p.started=true;sample=&p.gpu;
        sample->valid=sample->uploaded=false;ctx->Begin(sample->range.Get());sample->mark(ctx,0);
    }
    void endGPU(ID3D11DeviceContext* ctx){
        if(sample){ctx->End(sample->range.Get());sample=nullptr;}
    }
    void finish(U submit,U end,unsigned layers,bool ok){
        if(!row)return;
        row->layers=layers;row->ok=ok;row->endXR=us(submit,end);row->total=us(row->stamp,end);
        row->gap=us(previousEnd,end);
        previous=row->stamp;previousEnd=end;
        ++count;row=nullptr;
    }
};
}
