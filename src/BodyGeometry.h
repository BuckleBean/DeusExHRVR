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
struct Cap {
    static constexpr unsigned bands=4;
    std::vector<unsigned> rim;
    unsigned first{},center{};
    unsigned node(unsigned row,unsigned k)const{
        return !row?rim[k]:row>bands?center:first+(row-1)*unsigned(rim.size())+k;
    }
};
struct Edge {unsigned a,b;float length;};
// Fixed points on the original triangles, followed through skinning. The
// same cross sections support the sleeve and measure its width in the log.
struct SurfacePoint {
    unsigned a{},b{},c{};
    float x{},y{},z{};
    V sample(const std::vector<V>& p)const{return p[a]*x+p[b]*y+p[c]*z;}
    void move(std::vector<V>& p,const std::vector<float>& w,V d)const{
        p[a]=p[a]+d*(x*w[a]);p[b]=p[b]+d*(y*w[b]);p[c]=p[c]+d*(z*w[c]);
    }
};
struct Section {
    SurfacePoint point[32]{};
    float diameter[16]{};
};
struct Cuff {
    // Cross product lengths are twice the triangle area in model units.
    struct Panel {unsigned a,b,c;float area,t;V height,normal;};
    struct Fold {unsigned a,b,c,d;float angle,x,y,z,t;V rest;float limit;bool broad;};
    std::vector<Panel> panels;
    std::vector<Fold> folds;
    struct Tie {unsigned a,b;V rest;};
    std::vector<Tie> ties;
};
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
    Cuff cuff[2];
    std::vector<float> cuffWeight;
    std::vector<Edge> cuffEdges;
    Section section[2][6]{};
    unsigned hands()const{return count==223?21:7;}
    bool hand(unsigned id)const{return id>=hands()&&id<hands()+(count==223?2:3);}
};
// Select outward-facing triangles of the wrist at rest. Ignore the
// lining and surfaces covered by another layer along the outward radius.
inline void prepareCuffs(Mesh& m){
    // Cache taper weights and every edge with a movable endpoint. Leave
    // the inner hand band and the elbow side of the sleeve fixed here.
    m.cuffWeight.resize(m.nodes.size());
    for(unsigned i=0;i<m.nodes.size();i++){
        V v=m.nodes[i].rest;
        float distance=len(v-m.bind[v.x>0?101:130]);
        m.cuffWeight[i]=ramp((distance-16)/5)*ramp((54-distance)/19);
    }

    for(int j=0;j<2;j++){
        auto& cuff=m.cuff[j];
        const int h=j?101:130;
        const V wrist=m.bind[h],axis=unit(m.bind[h-2]-wrist);
        std::vector<std::array<unsigned,3>> faces;
        for(auto part:m.part)for(unsigned i=0;i<part.count;i++){
            auto ids=m.indices.data()+part.first+3*i;
            const auto& nodes=m.batch[part.batch].nodes;
            unsigned a=nodes[ids[0]],b=nodes[ids[1]],c=nodes[ids[2]];
            if(m.nodes[a].arm&&len(m.nodes[a].rest-wrist)<70)faces.push_back({a,b,c});
        }
        auto blocked=[&](V p,V radial){
            for(auto [a,b,c]:faces){
                V origin=m.nodes[a].rest,u=m.nodes[b].rest-origin,v=m.nodes[c].rest-origin;
                V d=p-origin,r=cross(radial,v),q=cross(d,u);
                float det=dot(u,r);
                if(std::abs(det)<1e-5f)continue;
                float x=dot(d,r)/det,y=dot(radial,q)/det;
                if(x>=0&&y>=0&&x+y<=1&&dot(v,q)/det>.001f)return true;
            }
            return false;
        };
        std::map<std::pair<unsigned,unsigned>,unsigned> opposite;
        for(auto [a,b,c]:faces){
            V A=m.nodes[a].rest,B=m.nodes[b].rest,C=m.nodes[c].rest;
            if(len(A-wrist)+len(B-wrist)+len(C-wrist)>=108)continue;
            V center=(A+B+C)*(1.f/3),d=center-wrist;
            V radial=unit(d-axis*dot(d,axis)),normal=cross(B-A,C-A);
            float area=len(normal);
            // Twice the area, at three units/cm. Include panels down to
            // 0.25 cm^2, especially the narrow strips on the exposed arm.
            if(area<4.5f||dot(normal,radial)<=.5f*area||blocked(center,radial))continue;
            // Use the longest side as the base. Preserve winding.
            if(len(C-B)>len(B-A)&&len(C-B)>=len(A-C)){
                std::swap(a,b);std::swap(b,c);
            }else if(len(A-C)>len(B-A)){
                std::swap(b,c);std::swap(a,b);
            }
            V base=m.nodes[b].rest-m.nodes[a].rest,tip=m.nodes[c].rest-m.nodes[a].rest;
            float t=dot(base,tip)/dot(base,base);
            cuff.panels.push_back({a,b,c,area,t,tip-base*t,cross(base,tip)});
            for(int side=0;side<3;side++){
                auto [at,fresh]=opposite.emplace(std::minmax(a,b),c);
                if(!fresh&&at->second!=c){
                    unsigned d=at->second;
                    V origin=m.nodes[a].rest,e=m.nodes[b].rest-origin;
                    V p=m.nodes[c].rest-origin,q=m.nodes[d].rest-origin;
                    const V left=cross(e,p),right=cross(q,e);
                    const float cosine=std::clamp(dot(unit(left),unit(right)),-1.f,1.f);
                    // Blend the opposite corners in inverse proportion to
                    // their heights. Cache the offset from the shared edge.
                    float x=len(left),y=len(right);
                    const float z=y/(x+y),t=x/(x+y);
                    V mid=p*z+q*t;
                    const float w=dot(mid,e)/dot(e,e);
                    const bool broad=m.count==162&&x>=36&&y>=36;
                    float limit=std::min(1.9f,std::sqrt(2-2*cosine)+(broad?.12f:.30f));
                    cuff.folds.push_back({a,b,c,d,std::acos(cosine)/rad,w-1,-w,z,t,mid-e*w,limit,broad});
                }
                std::swap(a,b);std::swap(b,c);
            }
        }
        // Guide the close-set strips of the exposed forearm together.
        // The coat has deliberately overlapping layers.
        if(m.count!=162)continue;
        std::set<unsigned> skin;
        for(const auto& f:cuff.panels)skin.insert({f.a,f.b,f.c});
        for(unsigned a:skin)for(unsigned b:skin)if(a<b){
            V rest=m.nodes[b].rest-m.nodes[a].rest;
            if(dot(rest,rest)<6.25f)cuff.ties.push_back({a,b,rest});
        }
    }
    // Include two rings of neighbours and their boundary edges. All other
    // vertices stay fixed during the local iterations.
    std::vector<bool> surface(m.nodes.size());
    for(const auto& cuff:m.cuff)for(const auto& p:cuff.panels)surface[p.a]=surface[p.b]=surface[p.c]=true;
    auto ring=surface;
    for(auto e:m.edges)if(surface[e.a]||surface[e.b])ring[e.a]=ring[e.b]=true;
    auto movable=ring;
    for(auto e:m.edges)if(ring[e.a]||ring[e.b])movable[e.a]=movable[e.b]=true;
    for(unsigned i=0;i<m.nodes.size();i++)if(!movable[i])m.cuffWeight[i]=0;
    for(auto e:m.edges)if(m.cuffWeight[e.a]+m.cuffWeight[e.b]>.001f)m.cuffEdges.push_back(e);
}
struct CuffMeasures {
    unsigned panels{},pairs{},underHalf{},over60{};
    float minimum{-1},maximum{-1},crease{-1};
};
// Sample the final surface, independently of the solver's soft targets.
inline CuffMeasures measureCuff(const Cuff& cuff,const std::vector<V>& pos){
    CuffMeasures stats;
    for(const auto& p:cuff.panels){
        float ratio=len(cross(pos[p.b]-pos[p.a],pos[p.c]-pos[p.a]))/p.area;
        if(!stats.panels||ratio<stats.minimum)stats.minimum=ratio;
        ++stats.panels;
        stats.maximum=std::max(stats.maximum,ratio);
        stats.underHalf+=ratio<.5f;
    }
    for(const auto& h:cuff.folds){
        V e=pos[h.b]-pos[h.a];
        V u=cross(e,pos[h.c]-pos[h.a]),v=cross(pos[h.d]-pos[h.a],e);
        float scale=len(u)*len(v);
        if(scale<.0001f)continue;
        float angle=std::acos(std::clamp(dot(u,v)/scale,-1.f,1.f))/rad;
        float added=std::max(0.f,angle-h.angle);
        stats.pairs++;
        stats.over60+=added>60;
        stats.crease=std::max(stats.crease,added);
    }
    return stats;
}
inline void sections(Mesh& m){
    for(int side=0;side<2;side++){
        int h=side?101:130;
        const V start=m.bind[h-2],span=m.bind[h]-start,axis=unit(span);
        V u=unit(cross(axis,{0,0,1})),v=cross(axis,u);
        V rays[32];
        for(int k=0;k<32;k++)rays[k]=u*std::cos(k*11.25f*rad)+v*std::sin(k*11.25f*rad);
        for(int i=0;i<6;i++){
            auto& ring=m.section[side][i];
            V center=start+span*(.3f+.1f*i);
            float depth[32]{};
            for(auto part:m.part)for(unsigned j=0;j<part.count;j++){
                const auto& nodes=m.batch[part.batch].nodes;
                auto ids=m.indices.data()+part.first+j*3;
                unsigned a=nodes[ids[0]],b=nodes[ids[1]],c=nodes[ids[2]];
                if(!m.nodes[a].arm||m.nodes[a].cap||m.nodes[b].cap||m.nodes[c].cap)continue;
                V p=m.nodes[a].rest-center,q=m.nodes[b].rest-center,r=m.nodes[c].rest-center;
                float f=dot(p,axis),g=dot(q,axis),l=dot(r,axis);
                if(std::min({f,g,l})>0||std::max({f,g,l})<0)continue;
                V e=q-p,d=r-p,s=cross(e,p);
                for(int k=0;k<32;k++){
                    const V t=cross(rays[k],d);float det=dot(e,t);
                    if(std::abs(det)<1e-6f)continue;
                    const float y=-dot(p,t)/det,z=dot(s,rays[k])/det;
                    if(y<0||z<0||y+z>1)continue;
                    float radius=dot(s,d)/det;
                    if(radius>depth[k]&&radius<40){
                        ring.point[k]={a,b,c,1-y-z,y,z};depth[k]=radius;
                    }
                }
            }
            for(int k=0;k<16;k++)if(depth[k]&&depth[k+16])ring.diameter[k]=depth[k]+depth[k+16];
        }
    }
}
inline uint32_t fingerprint(const uint16_t* p,unsigned n){
    auto b=reinterpret_cast<const unsigned char*>(p);
    uint32_t h=2166136261u;
    for(unsigned i=0;i<n*2;i++)h=(h^b[i])*16777619u;
    return h;
}
// Keep the original armhole sewn to the new surface. All new UVs lie in
// one triangle from the same shoulder, away from the texture atlas seams.
inline bool closeShoulder(Mesh& m,Batch& batch,Part& part,Cap& cap,const unsigned* seam){
    const unsigned n=unsigned(cap.rim.size()),stride=batch.stride;
    if(n<3||stride!=52||batch.nodes.size()+(Cap::bands+1)*n+1>=65536)return false;
    V mid{};
    for(auto k:cap.rim)mid=mid+m.nodes[k].rest;
    mid=mid*(1.f/n);
    const V outside{mid.x<0?-1.f:1.f,0,0};
    const V patch=mid+outside*13+V{0,0,21};
    float best=1e10f;
    unsigned source[3]{};
    for(unsigned j=0;j<part.count;j++){
        const auto ids=m.indices.data()+part.first+3*j;
        if(m.nodes[batch.nodes[ids[0]]].cap||m.nodes[batch.nodes[ids[1]]].cap||
           m.nodes[batch.nodes[ids[2]]].cap)continue;
        V p[3];
        for(int i=0;i<3;i++)p[i]=m.nodes[batch.nodes[ids[i]]].rest;
        float area=len(cross(p[1]-p[0],p[2]-p[0]));
        if(area<1)continue;
        float score=len((p[0]+p[1]+p[2])*(1.f/3)-patch)+80/area;
        if(score<best){best=score;for(int i=0;i<3;i++)source[i]=ids[i];}
    }
    if(best>=1e10f)return false;
    int16_t uv[3][4];
    for(int i=0;i<3;i++)std::memcpy(uv[i],batch.source.data()+source[i]*stride+36,8);
    const unsigned base=unsigned(batch.nodes.size());
    cap.first=unsigned(m.nodes.size());cap.center=cap.first+Cap::bands*n;
    for(unsigned row=0;row<=Cap::bands+1;row++)for(unsigned i=0;i<(row>Cap::bands?1u:n);i++){
        if(row){Vertex v{};v.cap=true;m.nodes.push_back(v);}
        batch.nodes.push_back(cap.node(row,i));
        auto offset=batch.source.size();batch.source.resize(offset+stride);
        auto dst=batch.source.data()+offset;
        // Duplicate the edge for the UV split only. Match the original
        // normal and tangent there so lighting does not expose the join.
        std::memcpy(dst,batch.source.data()+(row?source[0]:seam[i])*stride,stride);
        const V rel=m.nodes[cap.rim[i]].rest-mid;
        const float scale=row>Cap::bands?0:std::cos(row*90*rad/(Cap::bands+1))/47;
        const float u=rel.y*scale,v=rel.z*scale;
        const float w[]={(1+u)/3,(1-.5f*u+.8660254f*v)/3,(1-.5f*u-.8660254f*v)/3};
        int16_t coord[4];
        for(int j=0;j<4;j++)coord[j]=int16_t(std::lround(uv[0][j]*w[0]+uv[1][j]*w[1]+uv[2][j]*w[2]));
        std::memcpy(dst+36,coord,8);
    }
    auto face=[&](unsigned a,unsigned b,unsigned c){
        for(unsigned x:{a,b,c})m.indices.push_back(uint16_t(base+x));
        ++part.count;
    };
    for(unsigned row=0;row<=Cap::bands;row++)for(unsigned i=0;i<n;i++){
        const unsigned a=row*n+i,b=row*n+(i+1)%n;
        if(row==Cap::bands)face(b,a,(row+1)*n);
        else {face(b,a,a+n);face(b,a+n,b+n);}
    }
    return true;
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
            if(out.mode==1){
                bool uv=false,uv2=false;
                for(unsigned j=0;j<(fmt[2]&65535);j++){
                    uv|=attrs[2*j]==0x8317902a&&attrs[2*j+1]==0x130024;
                    uv2|=attrs[2*j]==0x8e54b6f3&&attrs[2*j+1]==0x130028;
                }
                if(!uv||!uv2)return false;
            }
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
            auto& ring=rings[k];Cap cap{};unsigned seam[31]{};
            for(unsigned n=0;n<ring.count;n++){
                if(ring.ids[n]>=compact.size()||compact[ring.ids[n]]<0)return false;
                seam[n]=unsigned(compact[ring.ids[n]]);
                auto slot=batch.nodes[seam[n]];out.nodes[slot].rim=true;
                cap.rim.push_back(slot);
            }
            if(out.mode==1){
                if(!closeShoulder(out,batch,part,cap,seam))return false;
                out.caps.push_back(std::move(cap));
            }
        }
    }
    unsigned total=out.mode==1?(coat?1624:6152):(coat?7507:11247);
    sections(out);
    prepareCuffs(out);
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
    // Recover palm roll along the shaft. As the palm bends farther away,
    // ease the bend across the last 33 units before the fixed hand band.
    Frame band[2][33];
    V restAxis[2],shaft[2],palmAxis[2];float strain[2],extension[2];
    for(int j=0;j<2;j++){
        const auto& arm=p.arm[j];
        const int h=j?101:130;
        restAxis[j]=unit(m.bind[h]-m.bind[h-2]);
        const V axis=shaft[j]=unit(arm.wrist-arm.elbow);
        const V goal=palmAxis[j]=unit(p.bone[h].rotate(restAxis[j]));
        const V hinge=unit(cross(axis,goal),basis(axis,{0,0,1}).z);
        const float angle=std::acos(std::clamp(dot(axis,goal),-1.f,1.f));
        strain[j]=ramp((angle/rad-38)/58);
        extension[j]=ramp((angle/rad-100)/25);
        for(int k=0;k<32;k++){
            float t=k/32.f;
            auto lower=rotateAbout(p.bone[h-2],axis,arm.relief*ramp(1.1f*t));
            const float flex=std::log(73/(73-57*t))*.65876f;
            const float tip=ramp((57*t-24)/33);
            band[j][k]=rotateAbout(lower,hinge,angle*(flex+(tip-flex)*strain[j]));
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
        }else if(node.arm||m.mode==1){
            const V delta=v-m.bind[wrist];
            const float dist=len(delta);
            if(dist<73){
                const float z=-dot(delta,restAxis[side]);
                // The wide coat cuff reaches past the wrist pivot. Its leading
                // edge belongs to the hand even though it is far off axis.
                const float along=16+(dist-16)*ramp((z-7)/20);
                const float t=std::min(32.f,(73-along)*(32.f/57));
                const int k=std::min(31,int(t));
                const auto& lo=band[side][k];const auto& hi=band[side][k+1];
                const V a=unit(lerp(lo.x,hi.x,t-k)),b=lerp(lo.y,hi.y,t-k);
                rot=basis(a,cross(a,b));
                // Both rigs use an 85.7 unit forearm and a cuff about 11.5
                // units behind the wrist. Guide the centre toward that cuff
                // and turn each cross section about its own centre.
                const float reach=11.5f*((85.f-z)/73.5f)*ramp((73-dist)/10);
                const float shift=reach+(z-reach)*ramp((19-along)/3);
                const V anchored=(shaft[side]-palmAxis[side])*shift-shaft[side]*z;
                const float hinge=(1-strain[side])*ramp((69-dist)/45);
                q=arm.wrist+lerp(anchored,rot.rotate(restAxis[side])*(-z),hinge)+
                  rot.rotate(delta+restAxis[side]*z);
            }
            if(m.mode==2&&x<108){
                const V shoulder=p.bone[15].apply(v);
                q=lerp(shoulder,q,.42f+.58f*ramp((x-52)/52));
            }else if(m.mode==1&&x<116){
                const Frame& clavicle=p.bone[wrist-6];
                const float w=node.rim?0.f:ramp((x-65)/51);
                q=lerp(clavicle.apply(v),q,w);
                V n=lerp(clavicle.x,rot.x,w);
                rot=basis(n,cross(n,lerp(clavicle.y,rot.y,w)));
            }
            // Pin the contact with the tracked hand and the clavicle rim.
            mobility[k]=ramp((dist-16)/5)*(node.rim&&m.mode==1?0.f:1.f);
            if(arm.fold>0&&!(node.rim&&m.mode==1)){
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
    // Push opposing points apart without locking the entire cross section.
    // Ease off in the last seam passes so long edges can still relax.
    auto preserveWidth=[&](float amount,const std::vector<float>& weights){
        for(int j=0;j<2;j++)for(auto& ring:m.section[j])for(int k=0;k<16;k++){
            // A hand bent past a right angle can compress the coat
            // section upstream. Support its width while easing the cuff.
            float size=ring.diameter[k]*(.94f+.085f*extension[j]);
            if(!size)continue;
            auto& a=ring.point[k];auto& b=ring.point[k+16];
            V d=b.sample(pos)-a.sample(pos);float l=len(d);
            if(l<.001f)continue;
            if(l>1.10f*ring.diameter[k]&&m.count==223)size=1.10f*ring.diameter[k];
            else if(l>=size)continue;
            V correction=d*((size/l-1)*amount*(m.count==223?1.f:strain[j]));
            a.move(pos,weights,correction*(-1));b.move(pos,weights,correction);
        }
    };
    bool unsettled=false;
    // Cache the rotated rest normal of each panel once per pose. Even
    // small changes in edge lengths can flatten a long triangle.
    std::vector<V> normals;
    normals.reserve(m.cuff[0].panels.size()+m.cuff[1].panels.size());
    for(const auto& cuff:m.cuff)for(const auto& panel:cuff.panels){
        V n=panel.normal;
        normals.push_back(unit(s.rotation[panel.a].rotate(n)+s.rotation[panel.b].rotate(n)+s.rotation[panel.c].rotate(n)));
    }
    auto supportCuffs=[&](const std::vector<float>& weights,bool orient,bool finish=false){
        size_t index=0;
        for(const auto& cuff:m.cuff)for(const auto& panel:cuff.panels){
            const auto a=panel.a,b=panel.b,c=panel.c;
            const float area=panel.area;
            V ref=normals[index++];
            V u=pos[b]-pos[a],v=pos[c]-pos[a],n=cross(u,v);
            float size=len(n);
            float signedArea=dot(n,ref);
            // Blend the orientation correction continuously into the area
            // constraint. A switch near a half-fold can snap between solutions.
            const float flex=m.count==162?extension[m.nodes[a].rest.x>0]:0.f;
            const float guide=orient?ramp((.75f*area-signedArea)/(.34f*area))*(1-flex):0.f;
            const float scale=finish?std::max(0.f,.65f*area-size):std::clamp(size,.76f*area,1.34f*area)-size;
            const float gap=scale*(1-guide)+(.75f*area-signedArea)*guide;
            if(gap==0)continue;
            V target=unit(lerp(unit(n,ref),ref,guide),ref);
            if(std::abs(gap)>.002f*area)unsettled=true;
            V db=cross(v,target),dc=cross(target,u),da=(db+dc)*(-1);
            float w=dot(da,da)*weights[a]+dot(db,db)*weights[b]+dot(dc,dc)*weights[c];
            if(w<.01f)continue;
            // At extreme bends the narrow strips run out of space. Lower
            // their correction rate to avoid snapping as the palm turns.
            const float rate=finish?.70f:.90f-flex*.80f;
            float step=std::clamp(rate*gap/w,-2.f/std::sqrt(w),2.f/std::sqrt(w));
            pos[a]=pos[a]+da*(step*weights[a]);
            pos[b]=pos[b]+db*(step*weights[b]);
            pos[c]=pos[c]+dc*(step*weights[c]);
        }
    };
    // Preserve the opposite heights about a shared edge. Project the
    // weighted sum of both offsets to resist both triangles folding
    // onto the same side of a thin strip.
    auto supportStrip=[&](const std::vector<float>& weights,float strength){
        for(const auto& cuff:m.cuff)for(const auto& h:cuff.folds){
            const auto& [a,b,c,d,angle,x,y,z,t,rest,limit,broad]=h;
            float sum=x*x*weights[a]+y*y*weights[b]+z*z*weights[c]+t*t*weights[d];
            if(sum<.001f)continue;
            V target=(s.rotation[a].rotate(rest)+s.rotation[b].rotate(rest))*.5f;
            V diff=(pos[b]-pos[a])*y+(pos[c]-pos[a])*z+(pos[d]-pos[a])*t-target;
            V delta=diff*(strength/sum);
            pos[a]=pos[a]-delta*(x*weights[a]);pos[b]=pos[b]-delta*(y*weights[b]);
            pos[c]=pos[c]-delta*(z*weights[c]);pos[d]=pos[d]-delta*(t*weights[d]);
        }
    };
    // Reduce extra bend about a shared edge. Include movement of both
    // endpoints of the edge as well as both opposite corners.
    auto soften=[&](const std::vector<float>& weights,bool broadOnly){
        for(const auto& cuff:m.cuff)for(const auto& h:cuff.folds){
            if(broadOnly&&!h.broad)continue;
            const auto a=h.a,b=h.b,c=h.c,d=h.d;const float limit=h.limit;
            const float fade=m.count==162&&!broadOnly?extension[m.nodes[a].rest.x>0]:0;
            if(fade>=1.f)continue;
            V e=pos[b]-pos[a],u=pos[c]-pos[a],v=pos[d]-pos[a];
            float sq=dot(e,e);
            if(sq<.01f)continue;
            V l=cross(e,u),r=cross(v,e);
            float x=dot(l,l),y=dot(r,r);
            if(x<.001f||y<.001f||dot(l,r)>=(1-.5f*limit*limit)*std::sqrt(x*y))continue;
            float err=std::sqrt(std::max(0.f,2-2*dot(l,r)/std::sqrt(x*y)))-limit;
            if(err>.002f)unsettled=true;
            V dc=l*(1/x),dd=r*(1/y),db=(dc*dot(e,u)+dd*dot(e,v))*(-1/sq),da=(db+dc+dd)*(-1);
            float w=weights[a]*dot(da,da)+weights[b]*dot(db,db)+weights[c]*dot(dc,dc)+weights[d]*dot(dd,dd);
            if(w<1e-10f)continue;
            // Fade the torque through zero at a half-turn. A hard sign
            // change here lets the surface jump during slow wrist turns.
            float side=std::clamp(dot(cross(l,r),e)/(.92f*std::sqrt(x*y*sq)),-1.f,1.f);
            const float strength=broadOnly?.48f:.51f*(1-fade);
            float step=std::min(strength*err/std::sqrt(sq)/w,2.f/std::sqrt(w))*side;
            pos[a]=pos[a]+da*(step*weights[a]);pos[b]=pos[b]+db*(step*weights[b]);
            pos[c]=pos[c]+dc*(step*weights[c]);pos[d]=pos[d]+dd*(step*weights[d]);
        }
    };
    // Limit bowing as the wrist takes up a large difference in heading.
    auto guideShaft=[&](const std::vector<float>& weights){
        for(int j=0;j<2;j++){
            for(int i=2;i<=3;i++){
                const auto& ring=m.section[j][i];
                V center{};int n=0;
                for(int k=0;k<16;k++)if(ring.diameter[k]>0){
                    center=center+ring.point[k].sample(pos)+ring.point[k+16].sample(pos);n+=2;
                }
                if(n<24)continue;
                V offset=center*(1.f/n)-p.arm[j].elbow;
                offset=offset-shaft[j]*dot(offset,shaft[j]);
                const float extra=m.count==162?extension[j]:0;
                float r=len(offset),limit=i==2?6.5f-extra*4.2f:9.5f-extra*2.f;
                if(r<=limit)continue;
                unsettled=true;
                V fix=offset*((limit/r-1)*.19f*(m.count==223?.55f+.45f*strain[j]:strain[j]));
                for(int k=0;k<16;k++)if(ring.diameter[k]>0){
                    ring.point[k].move(pos,weights,fix);ring.point[k+16].move(pos,weights,fix);
                }
            }
        }
    };
    auto holdSeams=[&](const std::vector<float>& weights){
        for(const auto& cuff:m.cuff)for(const auto& edge:cuff.ties){
            const auto [a,b,rest]=edge;
            V delta=pos[b]-pos[a]-(s.rotation[a].rotate(rest)+s.rotation[b].rotate(rest))*.5f;
            V fix=delta*((.72f-.70f*strain[m.nodes[a].rest.x>0])/std::max(.5f,weights[a]+weights[b]));
            pos[a]=pos[a]+fix*weights[a];pos[b]=pos[b]-fix*weights[b];
        }
    };
    bool strained=false;
    for(unsigned iter=0;iter<passes;iter++){
        preserveWidth(.55f,mobility);
        guideShaft(mobility);
        supportStrip(mobility,m.count==223?.47f:.68f);
        holdSeams(mobility);
        supportCuffs(mobility,true);
        // Guide the height of each panel in the local sleeve frame before
        // relaxing edge lengths. This biases a nearly flat fold towards its
        // original side instead of letting it snap between two solutions.
        for(const auto& cuff:m.cuff)for(const auto& panel:cuff.panels){
            const auto a=panel.a,b=panel.b,c=panel.c;
            const float t=panel.t;
            const V h=panel.height;
            V ref=(s.rotation[a].rotate(h)+s.rotation[b].rotate(h)+s.rotation[c].rotate(h))*(1.f/3);
            float w=(1-t)*(1-t)*mobility[a]+t*t*mobility[b]+mobility[c];
            if(w<.01f)continue;
            V delta=(pos[c]-lerp(pos[a],pos[b],t)-ref)*(1.f/w);
            pos[a]=pos[a]+delta*((1-t)*mobility[a]);pos[b]=pos[b]+delta*(t*mobility[b]);
            pos[c]=pos[c]-delta*mobility[c];
        }
        for(const auto& edge:m.edges){
            const auto a=edge.a,b=edge.b;float weight=mobility[a]+mobility[b];
            if(weight<.001f)continue;
            V d=pos[b]-pos[a];const float sq=dot(d,d),rest=edge.length;
            if(sq>=.8464f*rest*rest&&sq<=1.5129f*rest*rest)continue;
            float l=std::sqrt(sq);
            if(l<.00001f)continue;
            if(iter+1==passes&&l>1.55f*rest&&l-rest>1)strained=true;
            V fix=d*((1-std::clamp(l,.92f*rest,1.23f*rest)/l)*(l>rest?1.05f:.80f)/weight);
            pos[a]=pos[a]+fix*mobility[a];pos[b]=pos[b]-fix*mobility[b];
        }
    }
    // Relax the remaining tight or pinched seams without moving the cuff.
    // Include neighbouring edges as the stress redistributes.
    std::vector<const Edge*> tight;
    for(unsigned round=0;strained&&round<15;round++){
        if(round<9)preserveWidth(.5f*(1-round*.11f),mobility);
        strained=false;
        tight.clear();
        for(auto& edge:m.edges){
            V d=pos[edge.b]-pos[edge.a];
            const float sq=dot(d,d),rest=edge.length*edge.length;
            if((sq>1.69f*rest||sq<.7056f*rest)&&mobility[edge.a]+mobility[edge.b]>.001f){
                tight.push_back(&edge);
                if((sq>2.25f*rest||sq<.3025f*rest)&&edge.length>2)strained=true;
            }
        }
        if(!strained)break;
        for(unsigned iter=0;iter<10;iter++){
            for(auto edge:tight){
                const auto a=edge->a,b=edge->b;
                V d=pos[b]-pos[a];const float sq=dot(d,d),rest=edge->length;
                if(sq<1e-9f||(sq<=1.8769f*rest*rest&&sq>=.64f*rest*rest))continue;
                const float target=(sq>rest*rest?1.37f:.80f)*rest;
                V fix=d*((1-target/std::sqrt(sq))/(mobility[a]+mobility[b]));
                pos[a]=pos[a]+fix*mobility[a];pos[b]=pos[b]-fix*mobility[b];
            }
        }
    }
    // Finish locally. First reduce creases, then let area settle, then
    // release any remaining edge tension. Never feed these shifts back
    // into the tracked hand, elbow or next frame.
    const auto& weights=m.cuffWeight;
    for(int pass=0;pass<45;pass++){
        unsettled=false;
        if(pass<6)supportStrip(weights,m.count==223?.53f:.32f);
        if(pass<22)holdSeams(weights);
        if(pass<23)soften(weights,false);
        // Stiffen the broad plates of the exposed arm while letting the
        // smaller panels between them redistribute the remaining bend.
        if(m.count==162&&pass<32)soften(weights,true);
        if(pass<10)preserveWidth(.28f,weights);
        if(pass<13)guideShaft(weights);
        // Ease the edge limits slightly in the last iterations so the
        // thin cuff strips can regain area without a new hard fold.
        supportCuffs(weights,pass<14,pass>=30);
        for(const auto& edge:m.cuffEdges){
            const auto [a,b,length]=edge;
            V d=pos[b]-pos[a];float sq=dot(d,d),rr=length*length;
            const float low=pass<29?.82f:.79f,high=pass<29?1.35f:1.39f;
            if(sq<1.e-8f||(sq>=low*low*rr&&sq<=high*high*rr))continue;
            if(sq<(low*low-.005f)*rr||sq>(high*high+.005f)*rr)unsettled=true;
            const float target=(sq>rr?high:low)*length;
            V correct=d*((1-target/std::sqrt(sq))/(weights[a]+weights[b]));
            pos[a]=pos[a]+correct*weights[a];pos[b]=pos[b]-correct*weights[b];
        }
        if(!unsettled)break;
        // Only pay for extra relaxation if a thin strip is still close
        // to collapse. Always finish with the neighboring edge limits.
        if(pass==34){
            bool narrow=false;
            for(const auto& cuff:m.cuff)for(const auto& h:cuff.panels){
                V n=cross(pos[h.b]-pos[h.a],pos[h.c]-pos[h.a]);
                if(len(n)<.58f*h.area)narrow=true;
            }
            if(!narrow)break;
        }
    }
    for(auto& cap:m.caps){
        V center{},axis{};
        for(auto a:cap.rim)center=center+pos[a];
        center=center*(1.f/float(cap.rim.size()));
        for(unsigned i=0;i<cap.rim.size();i++)
            axis=axis+cross(pos[cap.rim[i]]-center,pos[cap.rim[(i+1)%cap.rim.size()]]-center);
        if(!(len(axis)>1))return false;
        // Round the sleeve inward toward the clavicle. Reduce the original
        // seam's depth variation as the contour approaches the tip.
        axis=unit(axis)*(-1);
        const float depth=m.count==223?29.f:21.f;
        pos[cap.center]=center+axis*depth;
        s.rotation[cap.center]=basis(axis,{0,0,1});
        for(unsigned j=1;j<=Cap::bands;j++){
            float angle=j*90*rad/(Cap::bands+1),t=std::sin(angle),r=std::cos(angle);
            for(unsigned i=0;i<cap.rim.size();i++){
                V d=pos[cap.rim[i]]-center;
                float z=dot(d,axis);V circle=d-axis*z;
                unsigned k=cap.node(j,i);
                pos[k]=center+circle*r+axis*(z*r*r+depth*t);
                s.rotation[k]=basis(unit(circle)*r+axis*(len(circle)*t/depth),{0,0,1});
            }
        }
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
            const bool cap=m.nodes[k].cap;
            V n=cap?rot.x:rot.rotate(src);
            n=unit(localChest.local(n));
            V tangent=localChest.local(cap?rot.y:rot.rotate(t));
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
    RegionStats elbow,wrist,other,middle[2];
};
struct ArmProfile {
    float offset{-1},width{-1},narrowest{-1};
};
inline ArmProfile profile(const Mesh& m,const Shape& s,const Arm& a,int side){
    ArmProfile out;
    for(int i=0;i<6;i++){
        const auto& ring=m.section[side][i];
        float sum=0;V center{};int count=0;
        for(int k=0;k<16;k++)if(ring.diameter[k]>0){
            V u=ring.point[k].sample(s.position),v=ring.point[k+16].sample(s.position);
            sum+=len(u-v)/ring.diameter[k];center=center+u+v;count++;
        }
        if(count<12)continue;
        const float width=sum/count;
        if(i==2){
            out.width=width;
            out.offset=len(cross(center*(.5f/count)-a.elbow,unit(a.wrist-a.elbow)));
        }
        if(out.narrowest<0||width<out.narrowest)out.narrowest=width;
    }
    return out;
}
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
        const V axis=m.bind[h]-m.bind[h-2];
        float along=dot(mid-m.bind[h-2],axis),third=dot(axis,axis)/3;
        if(along>third&&along<2*third)r.middle[mid.x>0].add(ratio);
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
