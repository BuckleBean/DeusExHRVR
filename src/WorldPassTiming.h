#pragma once
#include "SlowFrame.h"
#include "DeviceLighting.h"
#include <d3d11.h>

// RenderPrepLog=5. Reuse the scene's immediate-context owner, disjoint
// interval, eight-slot delay and mapped file. Never submit work to force
// a result. These are runs of consecutive known engine state bindings,
// including intervening commands, not a measure of pixel ALU time.
namespace SlowFrame::World {
enum Part : unsigned { Other, Occlusion, Lighting, Bloom };
inline unsigned classify(U shader){
    // EffectShader IDs verified against the actual DC pixel bytecode.
    if(shader==0xe95458130a0a8383ull)return Occlusion; // D44718C4
    if(shader==0x0bc8c75a0fbf2ad3ull)return Bloom;     // 29E509CF
    return DeviceLighting::identify(shader)?Lighting:Other;
}
enum Mode : unsigned { Control, Timestamps, Statistics };
inline Mode select(U frame){
    // Rotate across both the four CPU phases and the eight query slots.
    return frame%7==0?Timestamps:frame%7==3?Statistics:Control;
}
enum Status : unsigned { Allocation=1, Excess=2, Nested=4, EyeMismatch=8, Target=16,
    Unavailable=32, OutsideScene=64, Interrupted=128, Special=256, Cold=512 };
struct Errors { DWORD saved=GetLastError(); ~Errors(){SetLastError(saved);} };
struct Run {
    ID3D11Query *first{},*last{},*stats{};
    unsigned part{},eye{},scene{},states{};
    U extent{},begin{},end{},ticks{},pixels{},primitives{};
    void clear(){
        if(first)first->Release();
        if(last)last->Release();
        if(stats)stats->Release();
        *this={};
    }
    bool allocate(ID3D11Device* d,Mode mode){
        D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP,0};
        if(!first&&FAILED(d->CreateQuery(&q,&first)))return false;
        if(!last&&FAILED(d->CreateQuery(&q,&last)))return false;
        q.Query=D3D11_QUERY_PIPELINE_STATISTICS;
        return mode!=Statistics||stats||SUCCEEDED(d->CreateQuery(&q,&stats));
    }
    static U size(ID3D11DeviceContext* ctx){
        ID3D11RenderTargetView* view{};
        ctx->OMGetRenderTargets(1,&view,nullptr);
        if(!view)return 0;
        D3D11_RENDER_TARGET_VIEW_DESC v{};view->GetDesc(&v);
        ID3D11Resource* r{};view->GetResource(&r);view->Release();
        if(!r)return 0;
        D3D11_TEXTURE2D_DESC d{};
        if(v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D||v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS||
           v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DARRAY||v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY){
            static_cast<ID3D11Texture2D*>(r)->GetDesc(&d);
            if(v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D||v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DARRAY){
                const auto mip=v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D?v.Texture2D.MipSlice:v.Texture2DArray.MipSlice;
                d.Width>>=mip;d.Height>>=mip;
                if(!d.Width)d.Width=1;
                if(!d.Height)d.Height=1;
            }
        }
        r->Release();
        return d.Width|(U(d.Height)<<16)|(U(d.SampleDesc.Count)<<32);
    }
};
struct Sample;
inline thread_local Sample* active{};
struct Sample {
    static constexpr unsigned Limit=16;
    Run runs[Limit]{};
    ID3D11DeviceContext* ctx{};
    unsigned token{},status{},count{},scene{},startIndex{};
    Mode mode{};
    Run* current{};
    bool failed[3]{};
    void clear(){
        for(auto& r:runs)r.clear();
        *this={};
    }
    void reset(ID3D11Device* d,ID3D11DeviceContext* c,unsigned gen,U frame){
        token=passMode(gen)?gen:0;
        ctx=c;count=status=0;current=nullptr;
        mode=token?select(frame):Control;
        if(mode==Control)return;
        Errors guard;
        if(failed[mode]){status=Allocation;return;}
        if(!runs[0].first||(mode==Statistics&&!runs[0].stats))status|=Cold;
        for(auto& r:runs)if(!r.allocate(d,mode)){status|=Allocation;failed[mode]=true;break;}
    }
    void close(){
        if(!current)return;
        Errors guard;
        auto& r=*current;
        r.end=now();
        ctx->End(r.last);
        if(mode==Statistics)ctx->End(r.stats);
        current=nullptr;
    }
    void enter(unsigned index){
        scene=index;startIndex=count;
        if(mode!=Control&&!(status&~Cold))active=this;
    }
    void leave(unsigned mask){
        close();
        if(active==this)active=nullptr;
        for(unsigned i=startIndex;i<count;++i)if(runs[i].eye!=(mask&3))status|=EyeMismatch;
    }
    // End before applying the next unrelated state. Begin only after all
    // state setup for the first binding in a group has returned.
    unsigned before(U shader,unsigned eye,bool excluded){
        if(status&~Cold)return Other;
        const auto part=excluded?Other:classify(shader);
        if(current&&(current->part!=part||current->eye!=eye))close();
        return part;
    }
    void after(unsigned part,unsigned eye){
        if(!part||status&~Cold)return;
        if(current){++current->states;return;}
        if(count==Limit){status|=Excess;return;}
        Errors guard;
        auto& r=runs[count];
        r.extent=Run::size(ctx);
        if(!r.extent){status|=Target;return;}
        ++count;current=&r;
        r.part=part;r.eye=eye;r.scene=scene;r.states=1;
        r.pixels=r.primitives=0;
        if(mode==Statistics)ctx->Begin(r.stats);
        ctx->End(r.first);
        r.begin=now();
    }
    void publish(U frame,U seq,U start,U end,U hz,const U* bounds,unsigned scenes){
        if(!token||!seq||token!=live())return;
        Errors guard;
        constexpr UINT flags=D3D11_ASYNC_GETDATA_DONOTFLUSH;
        const auto tid=GetCurrentThreadId();
        U previous=0;
        for(unsigned i=0;i<count&&!(status&~Cold);++i){
            auto& r=runs[i];
            U a{},b{};
            D3D11_QUERY_DATA_PIPELINE_STATISTICS data{};
            if(ctx->GetData(r.first,&a,sizeof(a),flags)!=S_OK||
               ctx->GetData(r.last,&b,sizeof(b),flags)!=S_OK||
               (mode==Statistics&&ctx->GetData(r.stats,&data,sizeof(data),flags)!=S_OK)){
                status|=Unavailable;break;
            }
            if(r.scene>=scenes||a<previous||a<bounds[2*r.scene]||b<a||b>bounds[2*r.scene+1]||
               r.begin<start||r.end<r.begin||r.end>end){
                status|=OutsideScene;break;
            }
            previous=b;r.ticks=b-a;r.pixels=data.PSInvocations;r.primitives=data.IAPrimitives;
        }
        if(!(status&~Cold))for(unsigned i=0;i<count;++i){
            const auto& r=runs[i];
            record({0,PassRun,tid,r.eye|(r.part<<2)|(r.scene<<8)|(i<<16),frame,seq,r.begin,r.end,
                r.states,r.extent,r.pixels,r.primitives,r.ticks,hz},token);
        }
        record({0,PassSummary,tid,mode|(status<<8),frame,seq,start,end,count,scenes,0,0,hz,token},token);
    }
};
}
