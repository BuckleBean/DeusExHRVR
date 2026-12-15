#pragma once
#include "WaterEffects.h"
namespace WaterEffects {
// All addresses below are numeric identity tokens. Rebuild the complete list from
// the engine head before using a job. Never dereference a previous frame's token.
struct Choice {
    uint32_t owner{},serial{},desc{},timeline{},emitter{},stamp{},born{};
    bool operator==(const Choice&)const=default;
};
struct Job {
    uint32_t next,update,owner,serial;
    uint8_t type,subtype;
    int16_t timer;
};
static_assert(sizeof(Job)==20);
struct Graph {
    uint32_t serial{},timeline{},emitter{},stamp{},elapsed{};
    int16_t timer{};
    uint32_t parent{},key{},markedEmitter{},markedStamp{};
    unsigned jobs{},marked{},other{},nested{},particles{},delayed{},repeats{},flags{},bad{};
};
struct Report {
    unsigned scanned{},aged{},held{},missing{},finished{},cleanup{},emitters{},marked{},other{},nested{},particles{},delayed{},eligible{};
    unsigned oldest{},elapsed{},flags{},repeats{},jobs{};
    int timer{},count{};
    Choice pick{};
};
constexpr unsigned StartBelow=640;
inline bool qualifies(const Graph& g,int holds){
    return g.jobs==2&&g.timeline&&g.emitter&&g.stamp&&holds==1&&
           (g.flags&3)==3&&!g.repeats&&!g.bad&&!g.marked&&!g.other&&!g.nested&&
           !g.particles&&!g.delayed&&g.timer<=0&&g.elapsed>=150;
}
inline bool confirm(unsigned mode,unsigned free,const Choice& first,const Choice& second){
    return (mode&TrialBit)&&free<StartBelow&&first.owner&&first==second;
}
struct Inspector {
    Graph graphs[Capacity]{};
    template<class Read> bool inspect(Read read,const Pool& p,uint32_t image,uint32_t list,
                                      const Tracker& tracker,uint32_t clock,Report& out){
        if(p.used>Capacity||slot(p.slots,p.slots)!=0||!p.next)return false;
        uint32_t head{};
        if(!read(list,head))return false;
        uint32_t node=p.prefix?p.prefix:p.head;
        // Validate membership independently of the FX list. No stale slot can qualify.
        for(auto& g:graphs)g={};
        for(unsigned i=0;i<p.used;++i){
            int idx=slot(p.slots,node);
            uint32_t serial{};
            if(idx<0||graphs[idx].serial||!read(node+16,serial)||!serial||serial>=p.next||!read(node,node))return false;
            graphs[idx].serial=serial;
        }
        if(node)return false;
        Report r{};
        for(uint32_t j=head;j;){
            Job h{};
            if(++r.scanned>16384||j<65536||j>UINT32_MAX-0x260||(j&3)||!read(j,h)||h.next==j)return false;
            const int idx=slot(p.slots,h.owner);
            const auto address=j;j=h.next;
            if(idx<0)continue;
            auto& g=graphs[idx];
            if(!g.serial||h.serial!=g.serial){++g.bad;continue;}
            ++g.jobs;
            if(h.type&0x40){
                ++g.marked;
                if(h.type==0x41&&h.update==image+(0x5933f0-0x400000)){
                    uint16_t stamp{};
                    if(!read(address+0x64,stamp))return false;
                    g.markedEmitter=address;g.markedStamp=stamp;
                }
                continue;
            }
            if(h.type==10&&h.update==image+(0x58cff0-0x400000)){
                uint8_t repeat{},flags{};uint32_t callback{};
                if(!read(address+0x28,g.parent)||!read(address+0x34,g.key)||
                   !read(address+0x20,g.elapsed)||!read(address+0x3d,repeat)||
                   !read(address+0x3e,flags)||!read(address+0x50,callback))return false;
                g.timeline=address;g.repeats=repeat;g.flags=flags;
                if(callback)++g.bad;
            }else if(h.type==1&&h.update==image+(0x5933f0-0x400000)){
                uint32_t nested{},particles{};uint8_t delay{};uint16_t stamp{};
                if(!read(address+0x84,nested)||!read(address+0x180,particles)||
                   !read(address+0x194,delay)||!read(address+0x64,stamp))return false;
                g.emitter=address;g.stamp=stamp;g.timer=h.timer;
                g.nested+=nested!=0;g.particles+=particles!=0;g.delayed+=delay!=0;
                if(h.subtype)++g.bad;
            }else ++g.other;
        }
        unsigned best{};
        for(unsigned i=0;i<Capacity;++i){
            const auto& g=graphs[i];
            if(!g.serial)continue;
            const uint64_t tag=tracker.birth[i].load();
            if(uint32_t(tag>>32)!=g.serial)continue;
            const unsigned age=clock-uint32_t(tag);
            if(age<150||age>=0x80000000u)continue;
            const auto owner=p.slots+i*Stride;
            uint32_t id{},serial{},desc{},pending{},flags{};int16_t count{};
            if(!read(owner+8,desc)||!read(owner+12,id)||!read(owner+16,serial)||
               !read(owner+0x70,pending)||!read(owner+0x168,flags)||!read(owner+0x1dc,count))return false;
            if(id||serial!=g.serial||!water(read,desc))continue;
            ++r.aged;r.held+=count>0;r.missing+=!g.timeline;r.finished+=(g.flags&1)!=0;
            r.cleanup+=(g.flags&2)!=0;r.emitters+=g.emitter!=0;r.marked+=g.marked;
            r.other+=g.other+g.bad;r.nested+=g.nested;r.particles+=g.particles;r.delayed+=g.delayed;
            if(age>r.oldest){
                r.oldest=age;r.elapsed=g.elapsed;r.flags=g.flags;r.repeats=g.repeats;
                r.timer=g.timer;r.count=count;r.jobs=g.jobs;
            }
            if((pending&1)||(flags&0x14)||!qualifies(g,count))continue;
            ++r.eligible;
            if(age>best){
                best=age;r.pick={owner,serial,desc,g.timeline,g.emitter,g.stamp,uint32_t(tag)};
            }
        }
        uint32_t end{};
        if(!read(list,end)||end!=head)return false;
        out=r;return true;
    }
};
enum class Location { Live, Returned, Reused, Unknown };
template<class Read> Location locate(Read read,const Pool& p,const Choice& c){
    if(p.used>Capacity||slot(p.slots,c.owner)<0)return Location::Unknown;
    uint32_t node=p.freeHead;bool found=false;
    for(unsigned i=p.used;i<Capacity;++i){
        if(slot(p.slots,node)<0)return Location::Unknown;
        found|=node==c.owner;
        if(!read(node,node))return Location::Unknown;
    }
    if(node)return Location::Unknown;
    if(found)return Location::Returned;
    uint32_t serial{};
    if(!read(c.owner+16,serial))return Location::Unknown;
    return serial==c.serial?Location::Live:Location::Reused;
}
}
