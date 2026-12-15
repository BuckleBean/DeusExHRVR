#pragma once
#include <cstdint>
#include <cstring>
#include <atomic>

namespace WaterEffects {
constexpr bool GuardDefault=true;
constexpr unsigned Guard=24, Trace=25, GuardBit=1u<<Guard, TraceBit=1u<<Trace;
constexpr unsigned Trial=27, TrialBit=1u<<Trial, Impact=28, ImpactBit=1u<<Impact;
constexpr unsigned TrialBits=TrialBit|ImpactBit, ObserveBits=TraceBit|TrialBits;
constexpr uint32_t Capacity=3000, Stride=0x310, Reserve=512;
void install(const wchar_t* path,bool developer,uintptr_t base);
void configure(unsigned changed,unsigned saved);
unsigned active();
void sample();

// Every failed check leaves the request with the game's original routine.
template<class Read> bool water(Read read,uint32_t desc) {
    uint32_t id{},name{};
    if(desc<65536||desc>0xffffff9f||!read(desc+0x14,id)||(id!=253&&id!=254)||
       !read(desc+0x5c,name)||name<65536||name>0xffffffdf)return false;
    constexpr char shortLine[]="fx_water_droplets_line_10cm";
    constexpr char longLine[]="fx_water_droplets_line_100cm";
    char label[sizeof(longLine)]{};
    const auto n=id==253?sizeof(shortLine):sizeof(longLine);
    return read(name,label,n)&&!memcmp(label,id==253?shortLine:longLine,n);
}
enum class Route { Other, Unknown, Match };
template<class Read> Route classify(Read read,uint32_t caller,uint32_t state,uint32_t channel) {
    if(caller!=0x592dcd||channel)return Route::Other;
    uint32_t child{},desc{};uint16_t flags{};
    if(state<65536||state>0xfffffedf||!read(state+0x100,child))return Route::Unknown;
    if(child!=12170)return Route::Other;
    if(!read(state+0x108,flags)||((flags>>10)&7)!=6||
       !read(state+0x11c,desc)||!water(read,desc))return Route::Unknown;
    return Route::Match;
}
inline bool refuse(bool enabled,Route route,uint32_t used){
    // At <150 free the original declines the request itself (0x590e0b).
    return enabled&&route==Route::Match&&used>Capacity-Reserve&&used<=Capacity-150;
}

struct Pool {uint32_t used,head,next,freeHead,slots,prefix,tail;};
inline int slot(uint32_t base,uint32_t p){
    if(base<65536||base>UINT32_MAX-Capacity*Stride||p<base||
       p-base>=Capacity*Stride||(p-base)%Stride)return -1;
    return int((p-base)/Stride);
}
struct Population {
    // Exact counts for all descriptor IDs present in one stable snapshot.
    struct Bucket {unsigned id{},count{},fresh{};};
    Bucket table[4096]{};
    unsigned since{};
    void add(unsigned id,unsigned serial){
        unsigned i=(id*2654435769u)>>20;
        while(table[i].count&&table[i].id!=id)i=(i+1)&4095;
        auto& b=table[i];b.id=id;++b.count;b.fresh+=since&&serial>=since;
    }
};
struct Summary {
    unsigned water{},extra{},matched{},pending{},held{},blocked{},oldest{},aged{},impact{},gas{};
    unsigned agedPending{},agedHeld{},agedBlocked{},unknownWater{};
};
struct Tracker {
    // Publish the birth tick and serial together. Never follow a saved pointer.
    std::atomic<uint64_t> birth[Capacity]{};
    void mark(int index,uint32_t serial,uint32_t tick){
        if(index>=0&&index<int(Capacity)&&serial)birth[index]=(uint64_t(serial)<<32)|tick;
    }
    void clear(){for(auto& b:birth)b=0;}
    template<class Read> bool scan(Read read,const Pool& pool,uint32_t now,Summary& out,Population* pop=nullptr){
        if(pool.used>Capacity||!pool.next||slot(pool.slots,pool.slots)!=0)return false;
        uint32_t p=pool.prefix?pool.prefix:pool.head;
        bool seen[Capacity]{};
        Summary s{};
        for(unsigned i=0;i<pool.used;++i){
            const int idx=slot(pool.slots,p);
            if(idx<0||seen[idx])return false;
            seen[idx]=true;
            struct Node {uint32_t next,prev,desc,id,serial;} node{};
            if(!read(p,node)||!node.serial||node.serial>=pool.next)return false;
            uint32_t type{};
            if(node.desc>=65536&&node.desc<=0xffffff9f&&read(node.desc+0x14,type)){
                if(pop)pop->add(type,node.serial);
                if(type==4066)++s.impact;
                if(type==621)++s.gas;
                if(type==253||type==254){
                    if(!water(read,node.desc))++s.unknownWater;
                    ++s.water;
                    if(!node.id){
                        ++s.extra;
                        const uint64_t tag=birth[idx].load();
                        bool aged=false;
                        if(uint32_t(tag>>32)==node.serial){
                            ++s.matched;
                            const unsigned age=now-uint32_t(tag);
                            if(age>s.oldest)s.oldest=age;
                            aged=age>=5000&&age<0x80000000u;
                            if(aged)++s.aged;
                        }
                        uint32_t flags{},pending{};int16_t count{};
                        if(!read(p+0x70,pending)||!read(p+0x168,flags)||!read(p+0x1dc,count))return false;
                        s.pending+=(pending&1)!=0;
                        s.held+=count>0;
                        s.blocked+=(flags&0x14)!=0;
                        if(aged){
                            s.agedPending+=(pending&1)!=0;
                            s.agedHeld+=count>0;
                            s.agedBlocked+=(flags&0x14)!=0;
                        }
                    }
                }
            }
            p=node.next;
        }
        if(p)return false;
        out=s;return true;
    }
};
}
