#pragma once
#include "WaterTrial.h"

namespace WaterEffects {
template<class Read> bool impactOwner(Read read,const Choice& c){
    uint32_t desc{},serial{},placed{},name{},id{},record{},bits{};
    constexpr char expected[]="fx_bullet_hit_master";
    char text[sizeof expected]{};
    return read(c.owner+8,desc)&&desc==c.desc&&desc>=65536&&desc<=0xffffff9f&&
        read(c.owner+16,serial)&&serial==c.serial&&read(c.owner+0x124,placed)&&!placed&&
        read(desc+0x14,id)&&id==4066&&read(desc+0x5c,name)&&read(name,text,sizeof text)&&
        !memcmp(text,expected,sizeof text)&&read(desc,record)&&record>=65536&&record<=0xfffffff8&&
        read(record+4,bits)&&(bits&0x80000);
}
struct ImpactStats {
    unsigned variants{},lastKey{},matched{},invalid{},overflow{},resets{},reused{},lost{},timeout{};
    unsigned noParent{},complex{},blocked{},twos{},ones{},marks{},zero{},pending{},controls{};
    unsigned target{},stamp{},start{},startMs{},elapsed{},ms{},generation{},attemptGeneration{};
    bool markSeen{},zeroSeen{},pendingSeen{},dirty{};
    const char* outcome{"waiting"};
};
struct Visual {
    Choice id{};
    unsigned ms{};
    bool two{},one{},marked{},zero{},pending{},requested{};
    // Preserve evidence over multiple render frames at a single simulation tick.
    bool countdown(const Graph& g,int refs,unsigned queue,unsigned flags,ImpactStats& s){
        if(!g.timeline||g.parent!=id.desc||g.key!=UINT32_MAX||(g.flags&3)!=3)++s.noParent;
        else if(g.jobs!=2||!g.emitter||!g.stamp||g.bad||g.other||g.marked||g.repeats||
                g.nested||g.particles||g.delayed)++s.complex;
        else if(refs!=1||(queue&1)||(flags&0x14))++s.blocked;
        else {
            if(g.timer==2){
                if(!two)++s.twos;
                id.timeline=g.timeline;id.emitter=g.emitter;id.stamp=g.stamp;
                two=true;one=false;return false;
            }
            if(two&&id.timeline==g.timeline&&id.emitter==g.emitter&&id.stamp==g.stamp){
                if(g.timer==1){
                    if(!one)++s.ones;
                    one=true;return true;
                }
                if(one&&g.timer==0)return false;
            }
        }
        two=one=false;
        return false;
    }
};
struct ImpactTrial {
    // Only the verified FX thread writes this bounded set. A lost history cannot qualify.
    Visual entries[64]{};
    ImpactStats stats{};
    bool control{};
    unsigned count{};
    void end(Visual& v,const char* reason){
        if(v.requested){stats.outcome=reason;stats.dirty=true;}
        v={};--count;
    }
    void clear(){
        for(auto& v:entries)if(v.id.owner)end(v,"reset-inconclusive");
        control=false;++stats.resets;++stats.generation;
    }
    void track(Choice c,unsigned now){
        Visual* empty=nullptr;
        for(auto& v:entries){
            if(v.id.owner==c.owner){
                if(v.id.serial==c.serial){++stats.invalid;end(v,"duplicate-inconclusive");return;}
                ++stats.reused;end(v,"reuse-inconclusive");
            }
            if(!empty&&!v.id.owner)empty=&v;
        }
        if(!empty){++stats.overflow;return;}
        ++count;empty->id=c;empty->ms=now;
    }
    void requested(Visual& v,unsigned tick,unsigned now){
        v.requested=true;
        stats.outcome="requested";stats.dirty=true;
        stats.target=v.id.serial;stats.stamp=v.id.stamp;stats.attemptGeneration=stats.generation;
        stats.start=tick;stats.startMs=now;stats.elapsed=stats.ms=0;
        stats.markSeen=stats.zeroSeen=stats.pendingSeen=false;
    }
    void returned(Visual& v){
        if(!v.marked||!v.zero||!v.pending){++stats.lost;end(v,"incomplete-return");return;}
        if(!v.requested){control=true;++stats.controls;stats.dirty=true;}
        end(v,"verified-return");
    }
    template<class Read> Visual* observe(Read read,const Pool& p,const Inspector& inspector,unsigned tick,unsigned now){
        Visual* best=nullptr;
        for(auto& v:entries){
            auto& c=v.id;
            if(!c.owner)continue;
            if(v.requested){stats.elapsed=tick-stats.start;stats.ms=now-stats.startMs;}
            if(tick-c.born>=150||now-v.ms>=10000){++stats.timeout;end(v,"timeout");continue;}
            const int idx=slot(p.slots,c.owner);
            if(idx<0){++stats.lost;end(v,"invalid-slot");continue;}
            const auto& g=inspector.graphs[idx];
            if(!g.serial){
                if(locate(read,p,c)==Location::Returned)returned(v);
                else {++stats.lost;end(v,"unknown-return");}
                continue;
            }
            if(g.serial!=c.serial){++stats.reused;end(v,"reuse-inconclusive");continue;}
            uint32_t pending{},flags{};int16_t refs{};
            if(!impactOwner(read,c)||!read(c.owner+0x70,pending)||!read(c.owner+0x168,flags)||
                !read(c.owner+0x1dc,refs)||g.bad){
                ++stats.invalid;end(v,"identity-lost");continue;
            }
            if(!v.marked&&v.one&&g.markedEmitter==c.emitter&&g.markedStamp==c.stamp&&
               g.jobs==2&&g.marked==1&&g.timeline==c.timeline&&refs==1){
                v.marked=true;++stats.marks;
            }
            if(v.marked){
                if(g.emitter||g.other||g.jobs>2||(g.timeline&&g.timeline!=c.timeline)||refs>1||
                   (g.markedEmitter&&(g.markedEmitter!=c.emitter||g.markedStamp!=c.stamp))){
                    ++stats.lost;end(v,"changed-jobs");continue;
                }
                if(!v.zero&&refs==0&&!g.markedEmitter){v.zero=true;++stats.zero;}
                if(v.zero&&!v.pending&&(pending&1)){v.pending=true;++stats.pending;}
                if(v.requested){stats.zeroSeen=v.zero;stats.pendingSeen=v.pending;}
                continue;
            }
            if(v.countdown(g,refs,pending,flags,stats)&&(!best||c.serial<best->id.serial))best=&v;
        }
        return best;
    }
};
inline bool syntheticImpactCheck(){
    ImpactTrial mock{};
    Choice id{1,2,3};
    mock.track(id,0);
    auto& v=mock.entries[0];
    Graph g{};
    g.jobs=2;g.parent=3;g.key=UINT32_MAX;g.timeline=4;g.emitter=5;g.stamp=6;g.flags=3;
    g.timer=1;
    if(v.countdown(g,1,0,0,mock.stats))return false;
    g.timer=2;
    if(v.countdown(g,1,0,0,mock.stats))return false;
    g.timer=1;
    if(!v.countdown(g,1,0,0,mock.stats))return false;
    v.marked=v.zero=v.pending=true;
    mock.returned(v);
    if(!mock.control||mock.count)return false;
    mock.clear();
    return !mock.control;
}
inline bool takeImpact(std::atomic<unsigned>& bits,bool control,unsigned free){
    return control&&free>=StartBelow&&free<=Capacity&&(bits.fetch_and(~ImpactBit)&ImpactBit);
}
}
