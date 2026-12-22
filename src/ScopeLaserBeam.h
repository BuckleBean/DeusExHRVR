#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>

// Equipped sniper models. The beam is two crossed strips (4 triangles).
// Its neighbouring emitter cap and the separate laser contact are kept.
namespace ScopeLaserBeam {
struct Layout {
    uint32_t key,indices,groups,bones,beam,first;
};
inline constexpr Layout rifles[]={
    {0x52b8,29808,7,5,5,29772},
    {0x72a2,25347,11,4,9,25311}
};
inline const Layout* Find(uint32_t key) {
    for(const auto& r:rifles)if(r.key==key)return &r;
    return nullptr;
}
struct Target {
    uintptr_t instance{};
    const Layout* layout{};
};
inline Target Select(bool enabled,bool lens,uint32_t key,uintptr_t instance) {
    if(!enabled||!lens||!instance)return {};
    return {instance,Find(key)};
}

// Builder and replay can straddle Present. Match the player's exact palette
// and root transform as well as its instance. Addresses are identities only.
class Tracker {
    struct Tag {
        uintptr_t instance{},pose{};
        uint64_t frame{};
        std::array<unsigned char,64> root{};
    };
    std::array<Tag,8> tags{};
    unsigned cursor{};
    std::mutex mutex;
public:
    void Remember(uintptr_t instance,uintptr_t pose,uint64_t frame,const void* root) {
        if(!instance||!pose||!root)return;
        std::lock_guard lock(mutex);
        for(auto& tag:tags)if(tag.pose==pose)tag={};
        auto& tag=tags[cursor++%tags.size()];
        tag={instance,pose,frame};
        std::memcpy(tag.root.data(),root,tag.root.size());
    }

    // Same live render, batch, group and pose slots as HandOnlyGeometry.
    // Follow no pointers until a candidate matches the held weapon's pose.
    template<class Read>
    bool Hide(Target target,const uint32_t* words,uint64_t frame,Read read) {
        if(!target.layout||!target.instance||!words||(words[13]>>8)!=4||!words[8]||!words[3]||!words[5]||!words[6])return false;
        Tag match{};
        {
            std::lock_guard lock(mutex);
            for(const auto& t:tags)if(t.pose==words[8]&&t.instance==target.instance&&
                frame>=t.frame&&frame-t.frame<=1){match=t;break;}
        }
        if(!match.pose)return false;
        const auto& r=*target.layout;
        auto copy=[&](uintptr_t base,uint32_t offset,void* out,size_t bytes){
            return base>=0x10000&&base<=UINT32_MAX-offset&&read(base+offset,out,bytes);
        };
        uint32_t mesh{},h[27]{},group[7]{};
        decltype(match.root) root{};
        return copy(match.pose,16,root.data(),root.size())&&root==match.root&&
            copy(words[3],0x18,&mesh,sizeof(mesh))&&copy(mesh,0,h,sizeof(h))&&
            h[0]==0x6873654d&&h[3]==r.indices&&h[25]==(2u<<16|r.groups)&&uint16_t(h[26])==r.bones&&
            h[21]>=0x10000&&words[6]>=h[21]&&words[6]-h[21]==64*r.beam&&
            h[22]>=0x10000&&words[5]>=h[22]&&words[5]-h[22]==96&&
            copy(words[6],0,group,sizeof(group))&&group[4]==r.first&&group[5]==4&&group[6]==8;
    }
};
} // namespace ScopeLaserBeam
