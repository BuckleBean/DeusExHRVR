#pragma once
#include "ScopeState.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace ScopeLaserBeam {
inline bool Scoped(ScopeState::Mode mode) {
    return mode==ScopeState::Lens||mode==ScopeState::FullView;
}
// A lens snapshot is also used for both ordinary eyes. Only its gun replay
// is magnified. In Full View the actual stereo scene is the scope.
inline bool Magnified(bool replay,bool gun,bool lensValid,bool immersive) {
    return replay ? gun&&lensValid&&!immersive : immersive;
}

// The weapon laserbeam_dx11 library has two colour variants (7756) and
// one alpha pass (7758). Require a matching beam vertex program (7757/7759).
// The dot, world lasers, reticle and emitter use different programs.
inline bool BeamPixel(uint64_t ps) {
    return ps==0xeb477c4852aea743ull||ps==0x4a9fdf99e45718c1ull||ps==0x296dc38bd843400cull;
}
inline bool BeamVertex(uint64_t vs) {
    switch(vs){
    case 0x0f1a29a1d4c8e35eull:case 0xfc0fb97b20ec8b4bull:case 0x7aa22a9574392580ull:
    case 0x9c2b86f2abe261e5ull:case 0x41d33912834ae9eaull:case 0xb1f57974f8efa511ull:
    case 0x3e868cb153feeed9ull:case 0x7eafd8eb593cd392ull:case 0x555b140bcc34656bull:
        return true;
    default:return false;
    }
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

    // Read the shader slots used by RenderStateHook only for four-triangle
    // draws with the player's exact weapon palette. No weapon or mesh ID list.
    template<class Read,class Identify>
    bool Hide(uintptr_t owner,const uint32_t* words,uintptr_t state,uint64_t frame,Read read,Identify identify) {
        if(!owner||!words||(words[13]>>8)!=4||!words[8]||state<0x10000||state>UINT32_MAX-0x1a0)return false;
        Tag match{};
        {
            std::lock_guard lock(mutex);
            for(const auto& t:tags)if(t.pose==words[8]&&t.instance==owner&&
                frame>=t.frame&&frame-t.frame<=1){match=t;break;}
        }
        if(!match.pose||match.pose>UINT32_MAX-80)return false;
        decltype(match.root) root{};
        uint32_t programs[2]{};
        return read(match.pose+16,root.data(),root.size())&&root==match.root&&
            read(state+0x198,programs,sizeof(programs))&&programs[0]&&programs[1]&&
            BeamPixel(identify(programs[0]))&&BeamVertex(identify(programs[1]));
    }
};
} // namespace ScopeLaserBeam
