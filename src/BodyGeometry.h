#pragma once
#include "BodyLayout.h"
#include "BodyPose.h"
#include <cstring>
#include <map>
#include <span>
#include <vector>
#include <set>

namespace BodyView {
using Bytes=std::vector<unsigned char>;
struct Part {unsigned first{},count{},batch{};};
struct Vertex {
    V rest;unsigned char bone[4]{},weight[4]{};
    bool arm{},leg{},rim{},cap{};
};
struct Batch {
    unsigned stride{},chest{};
    Bytes source;
    std::vector<unsigned> nodes;
};
struct Cap {std::vector<unsigned> rim;unsigned center{};};
struct Edge {unsigned a,b;float length;};
struct Mesh {
    unsigned mode{},count{},nb{},ng{};
    uintptr_t model{},render{},mesh{},groups{},batches{},table{};
    std::array<V,223> bind{};
    std::array<Batch,9> batch;
    Part part[25]{};
    unsigned original[25]{},batchOf[25]{},visibility[25]{};
    std::vector<Vertex> nodes;
    std::vector<Edge> edges;
    std::vector<uint16_t> indices;
    std::vector<Cap> caps;
    unsigned hands()const{return count==223?21:7;}
    bool hand(unsigned id)const{return id>=hands()&&id<hands()+(count==223?2:3);}
};
inline uint32_t fingerprint(const uint16_t* p,unsigned n){
    auto b=reinterpret_cast<const unsigned char*>(p);
    uint32_t h=2166136261u;
    for(unsigned i=0;i<n*2;i++)h=(h^b[i])*16777619u;
    return h;
}
inline bool format(const uint32_t* attrs,unsigned n,unsigned stride){
    const uint32_t layout[][2]={{0xd2f7d823,0x20000},{0x36f5e414,0x5000c},{0x3e7f6149,0x20010},
        {0x48e691c0,0x6001c},{0x5156d8d3,0x70020},{0x64a86f01,0x50000+stride-8},{0xf1ed11c3,0x50000+stride-4}};
    for(auto& a:layout){
        bool found=false;
        for(unsigned k=0;k<n;k++)if(attrs[2*k]==a[0]&&attrs[2*k+1]==a[1])found=true;
        if(!found)return false;
    }
    return true;
}
// All addresses here are game pointers on x86 and fixture offsets in the offline test.
template<class Read> bool prepare(Mesh& out,Read read){
    uint32_t h[27]{},g[25][16]{},b[9][24]{};
    if(!read(out.mesh,h,sizeof h)||h[0]!=0x6873654d||h[26]!=out.count||
       (out.count!=223&&out.count!=162)||!out.mode||out.mode>2)return false;
    const bool coat=out.count==223;
    if(h[25]!=(coat?0x90019u:0x50013u)||h[3]!=(coat?76857u:98868u)||!h[21]||!h[22]||!h[24])return false;
    out.groups=h[21];out.batches=h[22];out.ng=h[25]&65535;out.nb=h[25]>>16;
    std::vector<uint16_t> index(h[3]);
    if(!read(out.groups,g,out.ng*64)||!read(out.batches,b,out.nb*96)||
       !read(h[24],index.data(),index.size()*2))return false;
    unsigned gi=0;
    for(unsigned ba=0;ba<out.nb;++ba){
        if(b[ba][12]>out.ng-gi)return false;
        for(unsigned j=0;j<b[ba][12];++j,++gi){
            if(uint64_t(g[gi][4])+3ull*g[gi][5]>h[3]||!g[gi][5])return false;
            out.original[gi]=g[gi][5];out.batchOf[gi]=ba;out.visibility[gi]=g[gi][8];
            bool fp=coat?gi>=21:(gi==4||(gi>=6&&gi<=9));
            if(g[gi][8]!=(fp?1u:2u))return false;
        }
    }
    if(gi!=out.ng)return false;
    const std::span<const Group> groups=coat?std::span<const Group>(groupsCoat):std::span<const Group>(groupsShirt);
    const std::span<const Run> runs=coat?std::span<const Run>(runsCoat):std::span<const Run>(runsShirt);
    const Ring* rings=coat?ringsCoat:ringsShirt;
    std::map<std::array<int,3>,unsigned> weld;
    std::set<std::pair<unsigned,unsigned>> edges;
    unsigned prev=99;Bytes raw;
    std::vector<int> compact;
    std::vector<uint32_t> bones;
    for(auto& group:groups){
        const unsigned id=group.id,ba=group.batch;
        const auto s=b[ba];const auto q=g[id];auto& batch=out.batch[ba];
        if(out.batchOf[id]!=ba||q[4]!=group.start||q[5]!=group.count||q[8]!=group.visibility||
           s[20]!=group.vertices||fingerprint(index.data()+q[4],q[5]*3)!=group.hash)return false;
        if(std::none_of(runs.begin(),runs.end(),[&](Run r){return r.group==id&&r.mode==out.mode;}))continue;
        if(ba!=prev){
            prev=ba;
            uint32_t fmt[4]{},attrs[32]{};
            if(!read(s[19],fmt,sizeof fmt)||(fmt[2]&65535)>16||((fmt[2]>>16)&255)!=group.stride||
               !read(s[19]+16,attrs,(fmt[2]&65535)*8)||!format(attrs,fmt[2]&65535,group.stride))return false;
            const unsigned n=s[13]&65535;
            if(!n||n>out.count||!s[14]||!s[15])return false;
            batch.stride=group.stride;raw.resize(s[20]*batch.stride);compact.assign(s[20],-1);bones.resize(n);
            if(!read(s[14],bones.data(),n*4)||!read(s[15],raw.data(),raw.size()))return false;
            auto chest=std::find(bones.begin(),bones.end(),15u);
            if(chest==bones.end())return false;
            batch.chest=unsigned(chest-bones.begin());
        }
        auto& part=out.part[id];part={unsigned(out.indices.size()),0,ba};
        for(auto run:runs)if(run.mode==out.mode&&run.group==id){
            if(run.first+run.count>group.count)return false;
            for(unsigned k=0;k<3*run.count;++k){
                unsigned i=index[group.start+3*run.first+k];
                if(i>=compact.size())return false;
                if(compact[i]<0){
                    const auto data=raw.data()+i*batch.stride;Vertex v{};
                    std::memcpy(&v.rest,data,12);
                    if(!(len(v.rest)<1600))return false;
                    unsigned sum=0;
                    for(unsigned l=0;l<4;l++)if(data[28+l]){
                        unsigned a=data[32+l];
                        if(a>=bones.size()||bones[a]>=out.count)return false;
                        v.weight[l]=data[28+l];sum+=v.weight[l];v.bone[l]=uint8_t(bones[a]);
                        v.arm|=bones[a]>=95&&bones[a]<=152;
                    }
                    if(sum!=255)return false;
                    v.leg=id==(coat?13u:14u);
                    // The shirt has four nearly coincident armhole vertices.
                    V pos=v.rest;
                    if(!coat&&id==15&&(i==3649||i==3648||i==3450||i==3451)){
                        float best=.51f;
                        for(auto& n:out.nodes)if(n.arm&&len(v.rest-n.rest)<best){best=len(v.rest-n.rest);pos=n.rest;}
                    }
                    auto key=std::array<int,3>{int(std::nearbyint(pos.x*100)),int(std::nearbyint(pos.y*100)),int(std::nearbyint(pos.z*100))};
                    auto [at,fresh]=weld.emplace(key,unsigned(out.nodes.size()));
                    if(fresh)out.nodes.push_back(v);
                    auto& node=out.nodes[at->second];node.arm|=v.arm;node.leg|=v.leg;
                    compact[i]=int(batch.nodes.size());batch.nodes.push_back(at->second);
                    batch.source.insert(batch.source.end(),data,data+batch.stride);
                }
                out.indices.push_back(uint16_t(compact[i]));
            }
            part.count+=run.count;
        }
        for(unsigned k=0;k<part.count;k++)for(unsigned l=0;l<3;l++){
            unsigned a=batch.nodes[out.indices[part.first+k*3+l]],d=batch.nodes[out.indices[part.first+k*3+(l+1)%3]];
            if(a>d)std::swap(a,d);
            if((out.nodes[a].arm||out.nodes[d].arm)&&edges.emplace(a,d).second){
                float distance=len(out.nodes[a].rest-out.nodes[d].rest);
                if(distance>.05f)out.edges.push_back({a,d,distance});
            }
        }
        for(int k=0;k<2;k++)if(rings[k].group==id){
            auto& ring=rings[k];Cap cap{};
            for(unsigned n=0;n<ring.count;n++){
                if(ring.ids[n]>=compact.size()||compact[ring.ids[n]]<0)return false;
                auto slot=batch.nodes[compact[ring.ids[n]]];out.nodes[slot].rim=true;
                cap.rim.push_back(slot);
            }
            if(out.mode==1){
                cap.center=unsigned(out.nodes.size());Vertex v{};v.cap=true;out.nodes.push_back(v);
                const auto hub=uint16_t(batch.nodes.size());batch.nodes.push_back(cap.center);
                const auto source=raw.data()+ring.ids[0]*batch.stride;
                batch.source.insert(batch.source.end(),source,source+batch.stride);
                for(unsigned n=0;n<ring.count;n++){
                    out.indices.push_back(uint16_t(compact[ring.ids[(n+1)%ring.count]]));
                    out.indices.push_back(uint16_t(compact[ring.ids[n]]));out.indices.push_back(hub);
                    ++part.count;
                }
                out.caps.push_back(std::move(cap));
            }
        }
    }
    unsigned total=out.mode==1?(coat?1352:5656):(coat?7507:11247);
    return out.indices.size()==3*total&&out.caps.size()==(out.mode==1?2u:0u);
}

// Keep the original vertex splits for UVs and shading, but solve positions once
// per welded node. Physical hand geometry is never put in these buffers.
struct Shape {
    std::vector<V> position;
    std::vector<Frame> rotation;
    std::array<Bytes,9> vertices;
};
inline V rotateSkin(const Vertex& v,const Pose& p,V a){
    V r{};
    for(unsigned k=0;k<4;k++)if(v.weight[k])
        r=r+p.bone[v.bone[k]].rotate(a)*(v.weight[k]/255.f);
    return r;
}
inline Frame blended(const Vertex& v,const Pose& p){
    V x=unit(rotateSkin(v,p,{1,0,0})),y=rotateSkin(v,p,{0,1,0});
    return basis(x,cross(x,y));
}
inline void packDirection(unsigned char* d,V n){
    auto byte=[](float v){return uint8_t(std::clamp(128+int(127*v),0,255));};
    d[0]=byte(n.x);d[1]=byte(n.y);d[2]=byte(n.z);
}
inline V unpack(const unsigned char* d){return {d[0]/127.5f-1,d[1]/127.5f-1,d[2]/127.5f-1};}
inline bool shape(const Mesh& m,const Input& in,const Pose& p,Shape& s){
    auto& pos=s.position;pos.resize(m.nodes.size());s.rotation.resize(pos.size());
    const Frame localChest=p.world.relative(in.chest);
    if(!localChest.rigid())return false;
    float ground[2]={1000,1000};
    // Recover the palm's roll progressively, then bend toward the palm.
    // Interpolate nearby rotations so a large bend can't flatten the wrist.
    Frame band[2][33];
    for(int j=0;j<2;j++){
        const auto& arm=p.arm[j];
        const int h=j?101:130;
        const V axis=unit(arm.wrist-arm.elbow);
        const V goal=unit(p.bone[h].rotate(m.bind[h]-m.bind[h-2]));
        const V hinge=unit(cross(axis,goal),basis(axis,{0,0,1}).z);
        const float angle=std::acos(std::clamp(dot(axis,goal),-1.f,1.f));
        for(int k=0;k<32;k++){
            float t=k/32.f;
            auto lower=rotateAbout(p.bone[h-2],axis,arm.relief*ramp(1.1f*t));
            band[j][k]=rotateAbout(lower,hinge,angle*std::log(73/(73-58*t))*.63224f);
        }
        band[j][32]=p.bone[h];
    }
    std::vector<float> mobility(pos.size());
    for(unsigned k=0;k<pos.size();k++){
        const auto& node=m.nodes[k];
        if(node.cap)continue;
        const auto v=node.rest;
        const int side=v.x>0;const float sign=side?1.f:-1.f,x=std::abs(v.x);
        const auto& arm=p.arm[side];
        const int wrist=side?101:130;
        V q{};
        for(int b=0;b<4;++b)if(node.weight[b])
            q=q+p.bone[node.bone[b]].apply(v)*(node.weight[b]/255.f);
        Frame rot=blended(node,p);
        if(node.leg){
            if(v.z<75)ground[side]=std::min(ground[side],q.z);
        }else if(node.arm){
            float dist=len(v-m.bind[wrist]);
            if(dist<73){
                // Swing the forearm toward the tracked palm through the wrist band.
                const float t=std::min(32.f,(73-dist)*(32.f/58));
                const int k=std::min(31,int(t));
                const auto& lo=band[side][k];const auto& hi=band[side][k+1];
                const V a=unit(lerp(lo.x,hi.x,t-k)),b=lerp(lo.y,hi.y,t-k);
                rot=basis(a,cross(a,b));q=arm.wrist+rot.rotate(v-m.bind[wrist]);
            }
            if(m.mode==2&&x<108){
                const V shoulder=p.bone[15].apply(v);
                q=lerp(shoulder,q,.42f+.58f*ramp((x-52)/52));
            }
            // The shoulder cap is rebuilt from the final rim. Let the seam
            // give a little, keeping the tracked wrist fixed.
            mobility[k]=ramp((dist-16)/21)*(node.rim&&m.mode==1?.35f:1.f);
            if(arm.fold>0){
                // Yield the inner sleeve, pin the palm, keep the two sides of
                // a very tight elbow bend on different sides of the crease.
                const float d=dot(q-arm.wrist,arm.normal);
                const float sideOfBend=x<143?1.f:-1.f;
                float delta=sideOfBend*std::max(0.f,4-sideOfBend*(d-16));
                q=q+arm.normal*(delta*arm.fold*ramp((dist-19)/27)*ramp(std::abs(x-143)/8));
            }
        }else if(m.mode==2){
            // Blend coat panels into the crouching pelvis, preserving the waist.
            if(v.z<348){
                float w=ramp((348-v.z)/92)*p.low;
                auto& leg=p.bone[side?8:3];
                V drape=lerp(p.bone[2].apply(v),leg.apply(v),.45f);
                drape.x+=sign*(9+10*ramp((v.y+25)/65));drape.z-=6;
                q=lerp(q,drape,w);
            }else if(v.z<471){
                float w=ramp((v.z-348)/38)*ramp((471-v.z)/31);
                V torso=lerp(p.bone[2].apply(v),p.bone[15].apply(v),ramp((v.z-358)/108));
                q=lerp(q,torso,w);
            }
            float throat=ramp((v.z-496+46*p.look)/(58+35*p.look))*ramp((62+12*p.look-x)/36);
            q=q+p.bone[15].rotate({0,8+27*p.look,-4-3*p.look})*throat;
            if(v.z>400&&x>35)mobility[k]=.35f*ramp((x-35)/20);
        }
        // Raise the shoulders without lifting the throat and collar into
        // the view. Taper across the clavicles and down the sternum.
        if(m.mode==2&&v.z>413&&x<73)
            q.z-=p.rise*ramp((v.z-413)/120)*(1-ramp((x-28)/45));
        if(!(len(q)<1800))return false;
        s.rotation[k]=rot;pos[k]=q;
    }
    if(m.mode==2)for(unsigned k=0;k<pos.size();++k){
        const auto& v=m.nodes[k];if(!v.leg||v.rest.z>=145)continue;
        int side=v.rest.x>0;
        if(!(std::abs(ground[side])<140))return false;
        // The raised boot keeps its swing height. A planted toe or heel rests on the floor.
        float target=std::max(0.f,p.foot[side].z-38.373f);
        pos[k].z+=(target-ground[side])*ramp((145-v.rest.z)/70);
    }
    // Bounded edge constraints with fixed cuffs. In-place symmetric corrections
    // converge faster than the offline Jacobi solver at headset frame rates.
    const unsigned passes=(p.arm[0].fold>.4f||p.arm[1].fold>.4f)?16u:8u;
    bool strained=false;
    for(unsigned iter=0;iter<passes;iter++){
        for(const auto& edge:m.edges){
            const auto a=edge.a,b=edge.b;float weight=mobility[a]+mobility[b];
            if(weight<.001f)continue;
            V d=pos[b]-pos[a];const float sq=dot(d,d),rest=edge.length;
            if(sq>=.6084f*rest*rest&&sq<=1.7689f*rest*rest)continue;
            float l=std::sqrt(sq);
            if(l<.00001f)continue;
            if(iter+1==passes&&l>1.55f*rest&&l-rest>1)strained=true;
            V fix=d*((1-std::clamp(l,.78f*rest,1.33f*rest)/l)*(l>rest?1.05f:.70f)/weight);
            pos[a]=pos[a]+fix*mobility[a];pos[b]=pos[b]-fix*mobility[b];
        }
    }
    // Relax the remaining tight or pinched seams without moving the cuff.
    // Include neighbouring edges as the stress redistributes.
    std::vector<const Edge*> tight;
    for(unsigned round=0;strained&&round<10;round++){
        strained=false;
        tight.clear();
        for(auto& edge:m.edges){
            V d=pos[edge.b]-pos[edge.a];
            const float sq=dot(d,d),rest=edge.length*edge.length;
            if((sq>1.69f*rest||sq<.49f*rest)&&mobility[edge.a]+mobility[edge.b]>.001f){
                tight.push_back(&edge);
                if((sq>2.25f*rest||sq<.3025f*rest)&&edge.length>2)strained=true;
            }
        }
        if(!strained)break;
        for(unsigned iter=0;iter<10;iter++){
            for(auto edge:tight){
                const auto a=edge->a,b=edge->b;
                V d=pos[b]-pos[a];const float sq=dot(d,d),rest=edge->length;
                if(sq<1e-9f||(sq<=1.8769f*rest*rest&&sq>=.4225f*rest*rest))continue;
                const float target=(sq>rest*rest?1.37f:.65f)*rest;
                V fix=d*((1-target/std::sqrt(sq))/(mobility[a]+mobility[b]));
                pos[a]=pos[a]+fix*mobility[a];pos[b]=pos[b]-fix*mobility[b];
            }
        }
    }
    for(auto& cap:m.caps){
        V center{},axis{};
        for(auto a:cap.rim)center=center+pos[a];
        center=center*(1.f/float(cap.rim.size()));
        for(unsigned i=0;i<cap.rim.size();i++)
            axis=axis+cross(pos[cap.rim[i]]-center,pos[cap.rim[(i+1)%cap.rim.size()]]-center);
        if(!(len(axis)>1))return false;
        axis=unit(axis);pos[cap.center]=center-axis*6;
        s.rotation[cap.center]=basis(axis*(-1),{0,0,1});
    }
    for(unsigned ba=0;ba<m.nb;ba++){
        const auto& b=m.batch[ba];if(b.nodes.empty())continue;
        auto& bytes=s.vertices[ba];bytes=b.source;
        for(unsigned i=0;i<b.nodes.size();i++){
            const unsigned k=b.nodes[i];const auto& rot=s.rotation[k];
            auto dst=bytes.data()+i*b.stride;
            V loc=localChest.undo(pos[k]);
            if(!(len(loc)<2400))return false;
            V src;std::memcpy(&src,dst+16,12);
            V t=unpack(dst+b.stride-8),bit=unpack(dst+b.stride-4);
            V n=m.nodes[k].cap?rot.x:rot.rotate(src);
            n=unit(localChest.local(n));
            V tangent=localChest.local(rot.rotate(t));
            tangent=unit(tangent-n*dot(n,tangent),basis(n,{0,1,0}).y);
            if(!valid(n)||!valid(tangent))return false;
            std::memcpy(dst,&loc,12);std::memcpy(dst+16,&n,12);
            packDirection(dst+12,n);packDirection(dst+b.stride-8,tangent);
            packDirection(dst+b.stride-4,cross(n,tangent)*(dot(cross(src,t),bit)<0?-1.f:1.f));
            std::memset(dst+28,0,8);dst[28]=255;dst[32]=uint8_t(b.chest);
        }
    }
    return true;
}
struct RegionStats {
    unsigned count{},shortened{},lengthened{};
    float low{1},high{},sum{};
    void add(float ratio){
        if(!count||ratio<low)low=ratio;
        high=std::max(high,ratio);
        sum+=(ratio-1)*(ratio-1);
        shortened+=ratio<.50f;
        lengthened+=ratio>1.60f;
        ++count;
    }
    float rms()const{return count?std::sqrt(sum/count):0;}
};
struct Deformation {
    unsigned tested{},stretched{};
    float worst{},nearest{-1},front{};
    RegionStats elbow,wrist,other;
};
inline Deformation measure(const Mesh& m,const Shape& s,V eye){
    Deformation r{};
    // Ignore tiny decorative splits in the ratio. Use the same welded,
    // post-constraint positions sent to the private buffer.
    for(const auto& edge:m.edges)if(edge.length>=3){
        float ratio=len(s.position[edge.a]-s.position[edge.b])/edge.length;
        ++r.tested;
        if(ratio>2)++r.stretched;
        r.worst=std::max(r.worst,ratio);
        // Assign by rest position, independent of the current bend. Use
        // the same 36-unit radius as the offline review of the v2 capture.
        const V mid=(m.nodes[edge.a].rest+m.nodes[edge.b].rest)*.5f;
        int h=mid.x>0?101:130;
        auto& region=len(mid-m.bind[h-2])<=36?r.elbow:len(mid-m.bind[h])<=36?r.wrist:r.other;
        region.add(ratio);
    }
    if(m.mode==2){
        r.front=-10000;
        for(unsigned k=0;k<m.nodes.size();k++)if(!m.nodes[k].arm&&!m.nodes[k].leg){
            V v=s.position[k]-eye;
            if(r.nearest<0||len(v)<r.nearest)r.nearest=len(v);
            if(std::abs(v.x)<40&&v.z>-200)r.front=std::max(r.front,-v.y);
        }
    }
    return r;
}
}
