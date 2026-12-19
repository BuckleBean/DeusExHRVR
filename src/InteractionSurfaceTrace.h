#pragma once
#include "ForgivingAim.h"
#include <cstdio>

// Owned by the player's sense update. Copy values while valid, never retain
// engine pointers for dereferencing. Only format geometry when an event fires.
namespace InteractionSurfaceTrace {
using namespace ForgivingAim;
struct Vec {
    float v[3]{};
    void set(const float* p){for(int j=0;j<3;j++)v[j]=p[j];}
    float distance(const float* p) const {
        float d[3]{v[0]-p[0],v[1]-p[1],v[2]-p[2]};
        return std::sqrt(Dot(d,d));
    }
    float angle(const float* p,const float* dir) const {
        float d[3]{v[0]-p[0],v[1]-p[1],v[2]-p[2]};
        if(!Normalize(d))return -1;
        const float c=Dot(d,dir);
        return std::acos(c>1?1.f:c< -1?-1.f:c)*57.29578f;
    }
};
struct Hit {
    uintptr_t id{};
    Vec raw,ref;
    float shell{},range{},score{};
    int slot{};
    bool refWon{};
    const char* mergedGate{"absent"};
};
struct Side {
    Vec palm,origin,dir;
    float reach{};
    unsigned total{},slot58{},slot5c{},full{},used{},omitted{};
    Hit hits[10]{};
    // Mirror the queue's basic gates on merged candidates. Holding, ranking
    // and retries can still choose a different plan.
    void merged(const HandInput& hand,const ViewInput& view,uintptr_t held){
        if(!hand.valid)return;
        for(unsigned j=0;j<hand.count;j++){
            const auto& c=hand.list[j];
            const bool touch=reach>0&&c.handDistance<=reach*(held==c.owner?ContactKeep:1.f);
            const float* p=touch?c.contactPoint:c.point;
            float d[]{p[0]-view.eye[0],p[1]-view.eye[1],p[2]-view.eye[2]};
            const bool outside=view.valid&&Normalize(d)&&Dot(d,view.forward)<ViewCos;
            for(unsigned k=0;k<used;k++)if(hits[k].id==c.owner)
                hits[k].mergedGate=!touch&&!(c.score<=1.f)?"score":outside?"view":touch?"touch":"point";
        }
    }
    void add(uintptr_t id,const float* raw,const float* ref,float shell,float range,float score,int slot,bool refWon){
        // Keep the first (smallest shell) and broad search separately.
        for(unsigned i=0;i<used;i++)if(hits[i].id==id&&(hits[i].shell>0)==(shell>0))return;
        if(used>=10){++omitted;return;}
        auto& h=hits[used++];
        h.id=id;h.raw.set(raw);h.ref.set(ref);h.shell=shell;h.range=range;h.score=score;h.slot=slot;h.refWon=refWon;
    }
};
struct Sample {
    uint64_t tick{},frame{};
    bool controller{},down{},ready{},seen{};
    float scale{};
    int mode{};
    ViewInput view{};
    Side sides[2]{};
    Plan plan{};
    bool counter{};
    uintptr_t held{},line{},selected{};
    unsigned through{};
    void write(FILE* f) const {
        fprintf(f,"%llu frame=%llu mode=%d source=%s ready=%d view=%d down=%d held=%p plan=%s hand=%d eye=%d target=%p seen=%d line=%p through=%u selected=%p\n",
            tick,frame,mode,controller?"controller":"head",ready,view.valid,down,(void*)held,
            counter?"counter":plan.aimed?(plan.touch?"touch":"point"):"plain",plan.hand,plan.fromEye,(void*)plan.owner,seen,(void*)line,through,(void*)selected);
        if(!(scale>0))return;
        const float cm=100.f/scale;
        for(int i=0;i<2;i++){
            const auto& s=sides[i];
            if(!s.total&&!s.reach&&!s.full)continue;
            fprintf(f," h=%d touchCm=%.2f rawHits=%u query58=%u query5c=%u full=%u omitted=%u\n",
                i,s.reach*cm,s.total,s.slot58,s.slot5c,s.full,s.omitted);
            for(unsigned k=0;k<s.used;k++){
                const auto& h=s.hits[k];
                const float ref=h.ref.distance(s.palm.v);
                const float weight=h.shell>0?ContactDistance(h.shell,ref):ref;
                const char* gate=!s.reach?"off":!std::isfinite(weight)?"invalid":weight>h.range?"range":
                    weight>s.reach*ContactKeep?"far":weight>s.reach?"keepOnly":"near";
                fprintf(f,"  id=%p slot=%d merged=%s shellCm=%.2f rangeCm=%.1f rawPalm=%.2f refPalm=%.2f weighted=%.2f gate=%s rawHeadDeg=%.1f refHeadDeg=%.1f rawAimDeg=%.1f refAimDeg=%.1f score=%.3g point=%s\n",
                    (void*)h.id,h.slot,h.mergedGate,h.shell*cm,h.range*cm,s.reach?h.raw.distance(s.palm.v)*cm:-1.f,
                    s.reach?ref*cm:-1.f,s.reach?weight*cm:-1.f,gate,
                    view.valid?h.raw.angle(view.eye,view.forward):-1.f,view.valid?h.ref.angle(view.eye,view.forward):-1.f,
                    h.raw.angle(s.origin.v,s.dir.v),h.ref.angle(s.origin.v,s.dir.v),h.score,h.score<0?"none":h.refWon?"ref":"raw");
            }
        }
    }
};
struct Recorder {
    static constexpr unsigned Limit=256;
    static constexpr const char* Path="DeusExHRVR-interaction-surface.log";
    bool enabled{},wasDown{};
    int hand{};
    unsigned events{},next{};
    uint64_t lastSample{},lastLadder{},follow{};
    Sample live{},history[5]{};
    void start(bool on){
        if(!on)return;
        FILE* f{};
        if(fopen_s(&f,Path,"w"))return;
        fprintf(f,"InteractionSurfaceLog v1 cm degrees hand=0 right/primary 1 left slot=1 query58 2 query5c 0 neither limit=%u\n",Limit);
        fclose(f);enabled=true;
    }
    void finish(uint64_t ladder){
        const auto now=live.tick;
        const bool press=live.down&&!wasDown,enter=ladder!=lastLadder;
        wasDown=live.down;lastLadder=ladder;
        if(press||enter||(follow&&now>=follow)){
            FILE* f{};
            if(fopen_s(&f,Path,"a")){enabled=false;return;}
            fprintf(f,"event=%u tick=%llu press=%d ladderTick=%llu\n",++events,now,press,enter?ladder:0ULL);
            if(press||enter)for(unsigned j=0;j<5;j++){
                const auto& old=history[(next+j)%5];
                if(old.tick&&now-old.tick<=450)old.write(f);
            }
            live.write(f);
            follow=press?now+150:0;
            if(events>=Limit){fprintf(f,"limit reached\n");enabled=false;}
            fclose(f);
        }
        if(now-lastSample>=60){history[next]=live;next=(next+1)%5;lastSample=now;}
    }
};
}
