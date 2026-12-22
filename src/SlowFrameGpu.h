#pragma once
#include "SlowFrame.h"
#include "WorldPassTiming.h"
#include <d3d11.h>

namespace SlowFrame {
// Only the existing render thread can submit queries. Borrow the producer's
// immediate context until ClearTexture. Never flush or wait for a result.
struct Gpu {
    // Ordinary stereo has eight scene draws per eye. Leave headroom for
    // extra tracked passes and retain an explicit incomplete marker.
    static constexpr unsigned Slots=8, Draws=24;
    enum Missing : DWORD { Unsupported=1, Busy, Disjoint, Invalid, Overflow, NoScene, Probe, WrongThread };
    struct Slot {
        World::Sample passes;
        ID3D11Query* disjoint{};
        ID3D11Query* stamps[2*Draws+2]{};
        U frame{},seq{},start{},end{};
        unsigned token{},count{},eyes{};
        unsigned masks[Draws]{};
        bool copy{},pending{},overflow{};
        void clear(){
            passes.clear();
            if(disjoint)disjoint->Release();
            for(auto q:stamps)if(q)q->Release();
            *this={};
        }
        bool allocate(ID3D11Device* device){
            if(disjoint)return true;
            D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
            if(FAILED(device->CreateQuery(&d,&disjoint)))return false;
            d.Query=D3D11_QUERY_TIMESTAMP;
            for(auto& q:stamps)if(FAILED(device->CreateQuery(&d,&q))){clear();return false;}
            return true;
        }
        void result(Kind kind,DWORD flags,U ticks,U hz){
            record({0,kind,GetCurrentThreadId(),flags,frame,seq,start,end,0,0,0,0,ticks,hz},token);
        }
        void read(ID3D11DeviceContext* ctx){
            if(!pending)return;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};
            constexpr UINT flags=D3D11_ASYNC_GETDATA_DONOTFLUSH;
            HRESULT hr=ctx->GetData(disjoint,&d,sizeof(d),flags);
            if(hr==S_FALSE)return;
            pending=false;
            if(FAILED(hr)||d.Disjoint||!d.Frequency){
                result(GpuMissing,FAILED(hr)?Invalid:Disjoint,0,0);return;
            }
            U values[2*Draws+2]{};
            for(unsigned i=0;i<2*(count+unsigned(copy));++i){
                hr=ctx->GetData(stamps[i],&values[i],sizeof(U),flags);
                if(hr==S_FALSE){pending=true;return;}
                if(FAILED(hr)||(i&&values[i]<values[i-1])){result(GpuMissing,Invalid,0,0);return;}
            }
            U ticks=0;
            for(unsigned i=0;i<count;++i)ticks+=values[i*2+1]-values[i*2];
            if(count&&!overflow){
                result(GpuScene,(count<<8)|eyes,ticks,d.Frequency);
                passes.publish(frame,seq,start,end,d.Frequency,values,count);
                unsigned seen=0;
                for(unsigned i=0;i<count;++i){
                    const auto eye=masks[i];
                    if((eye==1||eye==2)&&!(seen&eye)){
                        result(GpuEye,eye,values[i*2+1]-values[i*2],d.Frequency);
                        seen|=eye;
                    }
                }
            }
            if(copy)result(GpuCopy,0,values[count*2+1]-values[count*2],d.Frequency);
        }
    } slots[Slots];
    ID3D11DeviceContext* ctx{};
    ID3D11Device* device{};
    std::atomic<DWORD> owner{};
    Slot* open{};
    unsigned next{};
    bool inside{},failed{},skip{};
    void close(){
        if(open&&inside){open->passes.status|=World::Interrupted;open->passes.leave(0);}
        if(open){ctx->End(open->disjoint);open->end=now();open->pending=true;open=nullptr;}
        inside=false;
    }
    void reset(){
        owner.store(0);
        close();
        for(auto& s:slots)s.clear();
        device=nullptr;ctx=nullptr;next=0;failed=skip=false;
    }
    void attach(ID3D11Device* d,ID3D11DeviceContext* c){
        reset();device=d;ctx=c;owner.store(GetCurrentThreadId());
    }
    bool beginDraw(U previous,U camera,bool otherProbe){
        const auto token=live();
        if(!token||!camera||owner.load()!=GetCurrentThreadId()||inside||skip)return false;
        if(otherProbe||failed){
            skip=true;mark(GpuMissing,token,previous+1,camera,otherProbe?Probe:Unsupported);return false;
        }
        if(!open){
            // Is the preceding frame's GPU work through the shared copy
            // already complete at this scene? A single non-flushing poll.
            auto& last=slots[(next+Slots-1)%Slots];
            if(last.pending&&last.copy&&last.frame==previous&&last.token==token){
                const HRESULT status=ctx->GetData(last.disjoint,nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH);
                mark(GpuReady,token,last.frame,last.seq,DWORD(status),last.end);
            }
            auto& s=slots[next++%Slots];
            s.read(ctx);
            if(s.pending||!s.allocate(device)){
                failed=!s.pending;skip=true;
                mark(GpuMissing,token,previous+1,camera,failed?Unsupported:Busy,s.frame);return false;
            }
            open=&s;s.frame=previous+1;s.seq=camera;s.token=token;
            s.count=s.eyes=0;s.copy=s.overflow=false;
            s.passes.reset(device,ctx,token,s.frame);
            s.start=now();
            ctx->Begin(s.disjoint);
        }
        if(open->seq!=camera)open->seq=0;
        if(open->count==Draws){
            open->overflow=true;
            mark(GpuMissing,token,previous+1,camera,Overflow);skip=true;return false;
        }
        inside=true;
        open->passes.enter(open->count);
        ctx->End(open->stamps[open->count*2]);return true;
    }
    void endDraw(unsigned mask){
        if(!open||!inside)return;
        open->passes.leave(mask);
        ctx->End(open->stamps[open->count*2+1]);
        open->masks[open->count]=mask&3;
        ++open->count;open->eyes|=mask&3;inside=false;
    }
    void arrive(U frame,unsigned token){
        if(!token&&!open&&!next)return;
        if(owner.load()!=GetCurrentThreadId()){mark(GpuMissing,token,frame,0,WrongThread);return;}
        if(!token){
            close();for(auto& s:slots)s.clear();next=0;failed=skip=false;return;
        }
        if(open)open->frame=frame;
        else if(!skip&&sourceCamera)mark(GpuMissing,token,frame,sourceCamera,NoScene);
        skip=false;
    }
    bool startCopy(){
        if(owner.load()!=GetCurrentThreadId()||!open||inside)return false;
        ctx->End(open->stamps[open->count*2]);return true;
    }
    void endCopy(){
        ctx->End(open->stamps[open->count*2+1]);open->copy=true;close();
    }
};
inline Gpu gpu;
struct OfferGuard {
    Span span;
    explicit OfferGuard(U frame):span(Offer,frame){offered=frame;sourceCamera=0;}
    ~OfferGuard(){
        if(gpu.owner.load()==GetCurrentThreadId())gpu.close();
        span.seq=sourceCamera;
    }
};
}
