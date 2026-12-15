#pragma once
#include "WaterTrial.h"

namespace WaterEffects {
// Identity is valid only in a continuous, validated pool. No previous address is followed.
struct LifetimeRow {
    unsigned id{},live{},placed{},baseline{},old{},fresh{},returned{},reused{},age{},serial{};
    unsigned held{},pending{},blocked{},jobs{},marked{},particles{},bad{};
    int refs{},timer{};
};
struct LifetimeReport {
    LifetimeRow rows[48]{};
    unsigned size{},groups{},generation{},tick{},unknown{},removed{},reused{},tracked{};
    bool valid{};
};
struct LifetimeTracker {
    struct Seen {unsigned serial{},born{},id{};bool effect{},baseline{};};
    Seen seen[Capacity]{};
    LifetimeRow table[8192]{};
    unsigned generation{},firstSerial{},rotation{};
    void clear(){
        for(auto& v:seen)v={};
        firstSerial=rotation=0;++generation;
    }
    LifetimeRow& row(unsigned id){
        unsigned n=(id*2654435769u)>>19;
        while(table[n].id&&table[n].id!=id)n=(n+1)&8191;
        table[n].id=id;return table[n];
    }
    template<class Read> bool scan(Read read,const Pool& p,const Inspector& view,unsigned tick,LifetimeReport& out){
        if(p.used>Capacity||!p.next||slot(p.slots,p.slots)!=0)return false;
        // Confirm the complete complement of the Inspector's live list before crediting a return.
        bool free[Capacity]{};
        unsigned node=p.freeHead;
        for(unsigned n=p.used;n<Capacity;++n){
            int index=slot(p.slots,node);
            if(index<0||view.graphs[index].serial||free[index]||!read(node,node))return false;
            free[index]=true;
        }
        if(node)return false;
        for(auto& r:table)r={};
        if(!firstSerial)firstSerial=p.next;
        out={};out.generation=generation;out.tick=tick;
        for(unsigned i=0;i<Capacity;++i){
            const auto& g=view.graphs[i];
            auto& v=seen[i];
            if(!g.serial&&!free[i])return false;
            const bool newSerial=v.serial!=g.serial;
            if(newSerial){
                if(v.effect){
                    if(free[i]){++row(v.id).returned;++out.removed;}
                    else {++row(v.id).reused;++out.reused;}
                }
                v={g.serial,tick,0,false,g.serial<firstSerial};
            }
            if(!g.serial)continue;
            const unsigned owner=p.slots+i*Stride;
            if(!v.id){
                unsigned desc{},name{},id{};char prefix[3]{};
                if(!read(owner+8,desc)||desc<65536||desc>UINT32_MAX-0x60||
                   !read(desc+0x14,id)||!id){++out.unknown;continue;}
                v.id=id;
                v.effect=read(desc+0x5c,name)&&read(name,prefix,3)&&!memcmp(prefix,"fx_",3);
            }
            v.effect|=g.jobs!=0;
            if(!v.effect)continue;
            unsigned placed{},pending{},flags{};int16_t refs{};
            if(!read(owner+0x124,placed)||!read(owner+0x70,pending)||
               !read(owner+0x168,flags)||!read(owner+0x1dc,refs)){++out.unknown;continue;}
            auto& r=row(v.id);
            ++r.live;++out.tracked;
            if(placed){++r.placed;continue;}
            r.baseline+=v.baseline;
            unsigned age=tick-v.born;
            r.fresh+=newSerial&&!v.baseline;
            r.old+=age>=150;
            r.held+=refs>0;r.pending+=(pending&1)!=0;r.blocked+=(flags&0x14)!=0;
            if(!r.serial||age>r.age){
                r.serial=v.serial;r.age=age;r.refs=refs;r.timer=g.timer;
                r.jobs=g.jobs;r.marked=g.marked;r.particles=g.particles;r.bad=g.bad;
            }
        }
        // Rotate if unusually many categories are active. Do not hide the small groups forever.
        unsigned next=rotation;
        for(unsigned k=0;k<8192;++k){
            unsigned i=(rotation+k)&8191;
            auto& r=table[i];
            if(!r.id)continue;
            ++out.groups;
            if(out.size<48){out.rows[out.size++]=r;next=(i+1)&8191;}
        }
        rotation=out.groups>out.size?next:0;
        out.valid=true;return true;
    }
};
}
