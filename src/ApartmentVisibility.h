#pragma once
#include "ApartmentScene.h"
#include <bit>
#include <cstring>

namespace Apartment {
// Precompute on the room loader thread. All of this data survives graphics
// resource release, a change of sample count and a change of eye resolution.
namespace Visibility {
inline bool glass(unsigned id){return id==9087||id==9433;}

// Only large solid surfaces seed reverse-Z. Small props and the window wall
// gave more MSAA edge differences. All triangles still draw in the color pass.
inline bool occluder(V3 a,V3 b,V3 c){
    if(std::min({a.z,b.z,c.z})>7000||std::max({a.z,b.z,c.z})<3800||
       std::min({a.x,b.x,c.x})>6400||std::max({a.x,b.x,c.x})<900)return false;
    auto area2=cross(b-a,c-a);
    constexpr float minimumArea=11250;
    return dot(area2,area2)>4*minimumArea*minimumArea;
}
inline void collect(std::vector<Vertex>& depth,unsigned id,const std::vector<Vertex>& vertices){
    if(glass(id)||id==9680)return;
    for(size_t j=0;j+2<vertices.size();j+=3){
        const Vertex* tri=vertices.data()+j;
        if(occluder(tri[0].p,tri[1].p,tri[2].p))depth.insert(depth.end(),tri,tri+3);
    }
}

// Combine byte-identical vertices within a material. Preserve triangle order,
// normal and UV seams, and the exact input to the shadow and reflection passes.
inline std::vector<uint32_t> indexMesh(std::vector<Vertex>& vertices){
    static_assert(sizeof(Vertex)==32);
    require(vertices.size()<=(128u<<20)/sizeof(Vertex),"room mesh size");
    const size_t slots=std::bit_ceil(2*vertices.size());
    std::vector<uint32_t> table(slots,UINT32_MAX),indices;
    indices.reserve(vertices.size());
    uint32_t next=0;
    for(const auto& v:vertices){
        uint32_t hash=2166136261u;
        for(uint32_t word:std::bit_cast<std::array<uint32_t,8>>(v))hash=(hash^word)*16777619u;
        size_t i=(hash^(hash>>16))&(slots-1);
        while(table[i]!=UINT32_MAX&&std::memcmp(&vertices[table[i]],&v,sizeof(v))!=0)i=(i+1)&(slots-1);
        if(table[i]==UINT32_MAX){
            table[i]=next;
            vertices[next++]=v;
        }
        indices.push_back(table[i]);
    }
    vertices.resize(next);
    return indices;
}

// Match the world coordinates of the lookup in ApartmentLighting.h. Each bit
// covers the whole cell including a margin for interpolation at its boundary.
struct LampGrid {
    static constexpr unsigned width=64,height=64,depth=32;
    static constexpr float step=160;
    static constexpr V3 origin{-1600,0,1800};
    std::vector<uint32_t> masks;
    void build(const std::array<Light,12>& lights){
        masks.resize(width*height*depth);
        for(unsigned z=0;z<depth;++z)for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            V3 center=origin+V3{float(x)+.5f,float(y)+.5f,float(z)+.5f}*step;
            uint32_t mask=0;
            for(unsigned i=0;i<lights.size();++i){
                const auto& l=lights[i];
                if(!l.intensity)continue;
                auto d=l.p-center;
                auto gap=[](float v){return std::max(0.f,std::abs(v)-step*.5f);};
                V3 nearest{gap(d.x),gap(d.y),gap(d.z)};
                float radius=std::max(l.radius,1.f)+2.f;
                if(dot(nearest,nearest)<=radius*radius)mask|=1u<<i;
            }
            masks[(z*height+y)*width+x]=mask;
        }
    }
};
}
}
