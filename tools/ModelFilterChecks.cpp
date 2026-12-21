// Standalone x86 tests of real player routing and a busy-sized unrelated batch.
#include "BodyRender.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <algorithm>
namespace H=HandOnlyGeometry;
namespace B=BodyView;
namespace T=FullBodyTrace;
static_assert(sizeof(void*)==4);
static_assert(std::atomic<uint32_t>::is_always_lock_free);
struct Object {unsigned w[14]{};};
static unsigned char palette[85][16+131*64]{};
static unsigned group[16]{};

static auto plan(unsigned render){
    auto p=std::make_shared<H::Plan>();
    p->render=render;p->groups=uintptr_t(group);p->groupIds[0]=0;p->partBatches[0]=45;
    p->triangleCounts[0]=3;p->runs[0].push_back({0,2});p->leftRuns[0].push_back({6,1});
    return p;
}
static Object object(unsigned r,unsigned pose){
    Object o{};o.w[3]=r;o.w[8]=pose;o.w[5]=45;o.w[6]=uintptr_t(group);o.w[13]=3<<8;return o;
}
struct Result {unsigned draws{},sum{};bool suppressed{},miss{};bool operator==(const Result&)const=default;};
template<bool filter> static __declspec(noinline) Result test(Object& x,unsigned frame,void* stream){
    Result z{};
    auto send=[&](void* child,void*,void*,void*,bool){
        auto w=static_cast<unsigned*>(child);++z.draws;z.sum+=w[13]>>8;
    };
    if(!filter||!ModelFilter::unrelated(&x,DiagnosticOptions::hands||T::sampling(frame))){
        if(B::draw(&x,nullptr,nullptr,stream,false,frame,send,0)||
           T::select(&x,nullptr,nullptr,stream,false,frame,send,false,&z.miss)){
            z.suppressed=!z.draws;return z;
        }
    }else z.miss=stream!=nullptr;
    send(&x,nullptr,nullptr,stream,false);return z;
}
static void equivalence(){
    B::ready=true;
    auto a=plan(0x1000100), b=plan(0x3000400);
    unsigned checks=0,hidden=0,draws=0,miss=0;
    auto cached=[&](std::shared_ptr<H::Plan> p){if(p)H::Publish(p);else H::cached.store(nullptr);};
    auto cmp=[&](Object o,unsigned frame,void* stream){
        auto x=test<false>(o,frame,stream),y=test<true>(o,frame,stream);
        assert(x==y);++checks;hidden+=x.suppressed;draws+=x.draws==2;miss+=x.miss;return x;
    };
    for(unsigned i=0;i<512;i++){
        auto& pal=palette[i%80];auto id=uintptr_t(pal);auto p=(i%4)?a:b;
        cached(i%7==1?nullptr:(i%3?a:b));
        auto render=p->render;
        ++pal[16];++pal[16+130*64];

        H::Activate(id,80,p,pal+16+130*64,true,false);
        if(i%3==0){render=0x12346c0;H::Hide(id,80,render,pal+16);}
        if(i%5==0)H::Invalidate(id);
        if(i%9==0)++pal[16];
        if(i%11==0)++pal[16+130*64];
        for(unsigned pose:{id,uintptr_t(palette[(i+79)%80]),uintptr_t(palette[(i+5)%80]),uintptr_t(0)})
        for(unsigned actor:{render,a->render,b->render,0x7001000u,0u})
        for(unsigned frame:{79u,80u,81u,82u})for(unsigned s:{0u,1u})
            cmp(object(actor,pose),frame,s?group:nullptr);
    }
    assert(hidden>0&&draws>0&&miss>0);
    printf("PASS %u routing comparisons, %u suppressions, %u dual runs, %u misses\n",checks,hidden,draws,miss);
    auto pal=uintptr_t(palette[83]);cached(a);
    H::Activate(pal,80,b,palette[83]+16+130*64,true);
    assert(cmp(object(b->render,pal),81,group).draws==2); // stale cached-only guard would lose the hand
    H::Hide(pal,80,b->render,palette[83]+16);
    assert(cmp(object(b->render,pal),81,nullptr).suppressed);
    H::Invalidate(pal);
    auto q=std::make_shared<B::Packet>();q->resource=std::make_shared<B::Resource>();
    q->palette=pal;q->frame=80;q->submitted=true;
    auto& m=q->resource->mesh;m.render=a->render;m.part[2].count=1;m.ng=3;
    B::queued[0]=q;
    auto x=object(a->render,pal);x.w[6]+=128;
    auto before=B::refused.load();
    assert(cmp(x,82,group).suppressed&&B::refused.load()==before+2);
    B::queued[0].reset();
    puts("PASS distinct prior plan, hidden without stream, expired admitted body suppressed without a remaining hand tag");
    auto other=object(0x7001000u,pal);
    assert(ModelFilter::unrelated(&other,false)&&!ModelFilter::unrelated(&other,true));
    ModelFilter::enabled=false;assert(!ModelFilter::unrelated(&other,false));ModelFilter::enabled=true;
    ModelFilter::History race;
    std::thread writers[4];std::atomic<unsigned> done{};
    for(unsigned i=0;i<4;i++)writers[i]=std::thread([&,i]{
        for(unsigned j=0;j<10000;j++){unsigned key=0x300000+16*(i+4*j);race.remember(key);assert(race.possible(key));}
        ++done;
    });
    for(auto& t:writers)t.join();
    for(unsigned i=0;i<40000;i++)assert(race.possible(0x300000+16*i));
    for(unsigned i=0;i<1024;i++)assert(race.possible(0x140000+4*i));
    puts("PASS four overlapping writers, 40000 insertions. Saturation returns every tested key to exact selection");
}
int main(){
    equivalence();
    auto a=plan(0x1000100);H::Publish(a);
    for(auto& t:H::tags)t={};
    for(unsigned i=0;i<64;i++)H::Activate(uintptr_t(palette[i]),80,a,palette[i]+16+130*64);
    static Object objects[8974]{};
    LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
    for(unsigned used:{1u,8u,64u,256u,1024u,4096u}){
        auto& ks=ModelFilter::history;
        for(unsigned j=1;j<used;j++)ks.remember(0x1500000u+16*j+((j*7919u)&0x3ff0));
        unsigned slow=0;
        for(unsigned j=0;j<8974;j++){
            unsigned render=0x4100000+((j*37)%1053)*64;
            if(j%89==0)render=a->render;  // deliberately include same-mesh non-player draws
            objects[j]=object(render,0x1800000+j*16);slow+=ks.possible(render);
        }
        for(unsigned r=0;r<48;r++)for(unsigned s=0;s<2;s++){
            unsigned mode=(s+r)%2;
            auto gate=mode?test<true>:test<false>;
            LARGE_INTEGER t,u;QueryPerformanceCounter(&t);unsigned n=0;
            for(auto& x:objects){auto v=gate(x,80,group);n+=v.draws+v.miss;}
            QueryPerformanceCounter(&u);assert(n==2*8974);
            printf("R %u %u %u %u %.6f\n",used,slow,r,mode,1000.*(u.QuadPart-t.QuadPart)/hz.QuadPart);
        }
    }
}
