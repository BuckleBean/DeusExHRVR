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
    bool arm{},leg{},rim{},cap{},sleeve{};
};
struct Batch {
    unsigned stride{},chest{};
    Bytes source;
    std::vector<unsigned> nodes;
};
struct CutPoint {unsigned lo,hi;float t;};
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
    struct Panel {unsigned a,b,c;float area,t;V height;};
    struct Fold {unsigned a,b,c,d;float angle;};
    std::vector<Panel> panels;
    std::vector<Fold> folds;
};
// A recessed joint and two rigid end rings. The shaft and hand overlap
// the joint independently. No triangle spans the rotating parts.
struct Collar {
    static constexpr unsigned sides=24,rows=8,core=(rows-1)*sides+2;
    static constexpr unsigned band=20,palm=21,vertices=core+2*(band+palm);
    static constexpr unsigned faces=2*(rows-1)*sides+2*(band+palm);
    static constexpr float jointRadius=8.42f;
    static constexpr unsigned start(unsigned half){return core+(half?2*band:0);}
    static constexpr unsigned points(unsigned half){return half?palm:band;}
    std::vector<V> rim[2];
    static constexpr unsigned shaftRows=4,shaftVertices=shaftRows*sides;
    static constexpr unsigned shaftFaces=2*(shaftRows-1)*sides;
    static constexpr float inset[shaftRows]={0,10,21,37};
    static float radiusAt(float depth){return 8.7f+ramp((32-depth)/32);}
    static V local(unsigned i,V v){return i<core?v*jointRadius:v;}
    unsigned first{};
};
struct Mesh {
    Collar collar[2]{};
    Bytes handSource;
    std::vector<unsigned> ridges[2];
    unsigned mode{},count{},nb{},ng{};
    uintptr_t model{},render{},mesh{},groups{},batches{},table{};
    std::array<V,223> bind{};
    std::array<Batch,9> batch;
    Part part[25]{};
    unsigned original[25]{},batchOf[25]{},visibility[25]{};
    std::vector<Vertex> nodes;
    std::vector<Edge> edges,hem,flexible;
    std::vector<float> mobility;
    std::vector<uint16_t> indices;
    std::vector<CutPoint> trim;
    Cuff cuff[2];
    Section section[2][6]{};
    bool human{};
    unsigned handStride()const{return human?48:52;}
    unsigned hands()const{return human?14:count==223?21:7;}
    bool hand(unsigned id)const{return human?id==14:id>=hands()&&id<hands()+(count==223?2:3);}
};
// Select outward-facing triangles of the wrist at rest. Ignore the
// lining and surfaces covered by another layer along the outward radius.
inline void prepareCuffs(Mesh& m){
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
            // Include the human transition behind the cuff in both the
            // panel constraints and the measured crease/area statistics.
            const float distance=m.human?58.f:36.f;
            if(len(A-wrist)+len(B-wrist)+len(C-wrist)>=3*distance)continue;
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
            cuff.panels.push_back({a,b,c,area,t,tip-base*t});
            for(int side=0;side<3;side++){
                auto [at,fresh]=opposite.emplace(std::minmax(a,b),c);
                if(!fresh&&at->second!=c){
                    unsigned d=at->second;
                    V origin=m.nodes[a].rest,e=m.nodes[b].rest-origin;
                    V p=m.nodes[c].rest-origin,q=m.nodes[d].rest-origin;
                    const V left=cross(e,p),right=cross(q,e);
                    const float cosine=std::clamp(dot(unit(left),unit(right)),-1.f,1.f);
                    cuff.folds.push_back({a,b,c,d,std::acos(cosine)/rad});
                }
                std::swap(a,b);std::swap(b,c);
            }
        }
    }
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
// Both views fit the same clothing. Clip the private triangles in bind space
// once, after building the complete sleeve and cloth constraints. Each new
// edge point follows its two posed endpoints, including during crouches.
// The undersides of the sleeves meet the torso at Z 461.65 (coat) and
// 475.21 (shirt). Stay just below that join in each original model.
inline float underarmHeight(const Mesh& m){return m.count==223?460.f:474.f;}
// The underarms rise with the sleeves. A horizontal cut in the unposed
// mesh hangs much lower across the chest after posing. Raise the centre
// more at the front than the back and taper to zero at both armholes.
// Evaluate on the original vertices so the hem never tracks the camera.
inline float chestMargin(const Mesh& m,V rest){
    const bool coat=m.count==223;
    const float centre=ramp(((coat?74.f:68.f)-std::abs(rest.x))/(coat?47.f:40.f));
    const float front=ramp((6-rest.y)/(coat?46.f:38.f));
    const float rise=coat?19+25*front:21+21*front;
    return rest.z-(underarmHeight(m)+centre*rise);
}
inline bool trimChest(Mesh& m){
    // Some chest vertices share upper arm weights. Below the armpit the
    // open gap separates the hanging sleeve from those chest vertices.
    const float gap=m.count==223?75.f:69.f;
    auto visiblePoint=[&](const Vertex& v,float margin){
        return v.cap||margin>=0||(v.arm&&std::abs(v.rest.x)>gap);
    };
    std::vector<uint16_t> visible;
    // Keep texture and tangent splits across materials, even at welded seams.
    std::map<std::array<unsigned,3>,uint16_t> split;
    for(auto& part:m.part){
        if(!part.count)continue;
        auto& batch=m.batch[part.batch];
        const unsigned stride=batch.stride;
        if(stride!=48&&stride!=52)return false;
        const unsigned start=unsigned(visible.size());
        for(unsigned i=0;i<part.count;i++){
            const auto tri=m.indices.data()+part.first+3*i;
            uint16_t polygon[4];unsigned n=0;
            for(int j=0;j<3;j++){
                unsigned a=tri[j],b=tri[(j+1)%3];
                const auto& v=m.nodes[batch.nodes[a]];
                const auto& w=m.nodes[batch.nodes[b]];
                // Hands and sleeves reach below the chest in the bind pose.
                const float va=chestMargin(m,v.rest),vb=chestMargin(m,w.rest);
                const bool keep=visiblePoint(v,va);
                if(keep)polygon[n++]=uint16_t(a);
                if(keep==visiblePoint(w,vb))continue;
                if(v.cap||w.cap||v.leg||w.leg||(va>=0)==(vb>=0))return false;
                // Always interpolate from the lower end for identical rounding.
                if(keep)std::swap(a,b);
                const std::array<unsigned,3> key{part.batch,a,b};
                auto [it,fresh]=split.try_emplace(key,uint16_t(batch.nodes.size()));
                if(fresh){
                    if(batch.nodes.size()>=65535)return false;
                    const unsigned lo=batch.nodes[a],hi=batch.nodes[b];
                    const V p=m.nodes[lo].rest,q=m.nodes[hi].rest;
                    const float below=keep?vb:va,above=keep?va:vb;
                    const float t=-below/(above-below);
                    if(!(t>0&&t<1))return false;
                    Vertex seam{};seam.rim=true;seam.rest=lerp(p,q,t);
                    m.trim.push_back({lo,hi,t});
                    batch.nodes.push_back(unsigned(m.nodes.size()));
                    m.nodes.push_back(seam);
                    unsigned char data[52];
                    const auto l=batch.source.data()+stride*a,r=batch.source.data()+stride*b;
                    std::memcpy(data,l,stride);
                    std::memcpy(data,&seam.rest,12);
                    V nl,nr;std::memcpy(&nl,l+16,12);std::memcpy(&nr,r+16,12);
                    V normal=unit(lerp(nl,nr,t),nl);
                    std::memcpy(data+16,&normal,12);
                    for(unsigned off=36;off<stride-8;off+=2){
                        int16_t x,y;std::memcpy(&x,l+off,2);std::memcpy(&y,r+off,2);
                        int16_t uv=int16_t(std::lround(x+(y-x)*t));
                        std::memcpy(data+off,&uv,2);
                    }
                    for(unsigned off=stride-8;off<stride;off++)
                        data[off]=uint8_t(std::lround(l[off]+(r[off]-l[off])*t));
                    batch.source.insert(batch.source.end(),data,data+stride);
                }
                polygon[n++]=it->second;
            }
            for(unsigned k=2;k<n;k++){
                visible.push_back(polygon[0]);visible.push_back(polygon[k-1]);visible.push_back(polygon[k]);
            }
        }
        part.first=start;part.count=(unsigned(visible.size())-start)/3;
    }
    m.indices.swap(visible);
    return !m.trim.empty()&&!m.indices.empty();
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
inline bool addCollars(Mesh& m){
    auto& part=m.part[m.count==223?8:2];
    auto& batch=m.batch[part.batch];
    const bool coat=m.count==223;
    const unsigned count=Collar::vertices+(coat?Collar::shaftVertices:0);
    if(!part.count||batch.stride!=52||batch.nodes.size()+2*count>=65536)return false;
    std::vector<uint16_t> extra;
    constexpr unsigned n=Collar::sides,last=Collar::core-1;
    for(int side=0;side<2;side++){
        auto& joint=m.collar[side];
        V pivot=m.bind[side?101:130];
        unsigned src[3]{};float best=1.e10f;
        for(unsigned t=0;t<part.count;t++){
            const auto tri=m.indices.data()+part.first+3*t;
            V p[3];
            for(int i=0;i<3;i++)p[i]=m.nodes[batch.nodes[tri[i]]].rest;
            if(len(cross(p[1]-p[0],p[2]-p[0]))<1.f)continue;
            float d=len((p[0]+p[1]+p[2])*(1.f/3)-pivot);
            if(d>=best)continue;
            // Reject slivers in the packed texture coordinates. One nearby
            // shirt triangle has a span of just one unit on its U axis.
            int16_t tex[3][2];
            for(int i=0;i<3;i++)std::memcpy(tex[i],batch.source.data()+tri[i]*52+36,4);
            const int64_t area=int64_t(tex[1][0]-tex[0][0])*(tex[2][1]-tex[0][1])-
                               int64_t(tex[2][0]-tex[0][0])*(tex[1][1]-tex[0][1]);
            if(std::abs(area)<8000)continue;
            best=d;for(int i=0;i<3;i++)src[i]=tri[i];
        }
        if(best>30)return false;
        int16_t uv[3][4];unsigned char material[52];
        for(int i=0;i<3;i++)std::memcpy(uv[i],batch.source.data()+src[i]*52+36,8);
        std::memcpy(material,batch.source.data()+src[0]*52,52);
        joint.first=unsigned(m.nodes.size());
        const unsigned base=unsigned(batch.nodes.size());
        auto vertex=[&](V d,float radius=1.f){
            Vertex v{};v.cap=true;v.rest=d;
            batch.nodes.push_back(unsigned(m.nodes.size()));m.nodes.push_back(v);
            // Fixed circular patches inside the donor triangle. Give each
            // row a different texture radius, even on the cylindrical shaft.
            d=d*radius;
            int16_t value[4];
            for(int k=0;k<4;k++)value[k]=int16_t(std::lround(
                uv[0][k]*(.34f+.22f*d.x)+uv[1][k]*(.33f+.22f*d.y)+uv[2][k]*(.33f-.22f*(d.x+d.y))));
            std::memcpy(material+36,value,8);
            batch.source.insert(batch.source.end(),material,material+52);
        };
        auto face=[&](unsigned a,unsigned b,unsigned c){
            for(unsigned x:{a,b,c})extra.push_back(uint16_t(base+x));
        };
        vertex({0,0,1});
        for(unsigned row=1;row<Collar::rows;row++){
            const float theta=180*rad*row/Collar::rows;
            for(unsigned i=0;i<n;i++){
                const float phi=360*rad*i/n;
                const unsigned a=1+(row-1)*n+i,b=1+(row-1)*n+(i+1)%n;
                vertex({std::sin(theta)*std::cos(phi),std::sin(theta)*std::sin(phi),std::cos(theta)});
                if(row==1)face(0,a,b);
                if(row+1==Collar::rows)face(a,last,b);
                else {face(a,a+n,b);face(b,a+n,b+n);}
            }
        }
        vertex({0,0,-1});
        // Continue the original outlines into the recessed center. Each
        // transition stays rigidly attached to its own side of the joint.
        for(unsigned half=0;half<2;half++){
            const unsigned count=Collar::points(half),start=Collar::start(half);
            for(unsigned row=0;row<2;row++)for(unsigned i=0;i<count;i++){
                const V point=joint.rim[half][i];
                vertex(row?V{point.x*.74f,point.y*.74f,2.22f}:point,.1f);
                if(!row){
                    const unsigned a=start+i,b=start+(i+1)%count;
                    face(a,b,a+count);face(b,b+count,a+count);
                }
            }
        }
        // Only a thin strip of the original mechanism extends below the
        // coat. Continue the metal forearm up inside the shortened sleeve.
        if(coat){
            // At 80% of arm length the hem can pull back past the probe.
            // Follow opposing points of the metal shaft under it instead.
            const int h=side?101:130;
            const float depth=.2f*len(m.bind[h]-m.bind[h-2])-wristDepth;
            const float t=depth/Collar::inset[1];
            if(t<0||t>1)return false;
            auto& section=m.section[side][5];section={};
            const unsigned start=joint.first+Collar::vertices;
            for(unsigned k=0;k<n/2;k++){
                for(unsigned offset:{0u,n/2}){
                    const unsigned a=start+k+offset;
                    section.point[k+(offset?16:0)]={a,a+n,a,1-t,t,0};
                }
                section.diameter[k]=2*((1-t)*Collar::radiusAt(0)+t*Collar::radiusAt(Collar::inset[1]));
            }
        }
        if(coat)for(unsigned row=0;row<Collar::shaftRows;row++){
            for(unsigned i=0;i<n;i++){
                const unsigned a=Collar::vertices+row*n+i,b=Collar::vertices+row*n+(i+1)%n;
                const float phi=360*rad*i/n;
                vertex({std::cos(phi),std::sin(phi),0},1-.19f*row);
                if(row+1<Collar::shaftRows){face(a,a+n,b);face(b,a+n,b+n);}
            }
        }
    }
    const unsigned insert=part.first+3*part.count;
    m.indices.insert(m.indices.begin()+insert,extra.begin(),extra.end());
    for(auto& other:m.part)if(other.count&&other.first>=insert)other.first+=unsigned(extra.size());
    part.count+=unsigned(extra.size()/3);
    return true;
}
// The last ridged band and the palm already have separate triangles
// near the hand bone. Reweight our private copy only. Leave every finger
// influence intact and use the game's hand transform to carry both parts.
template<class Read> bool prepareHands(Mesh& m,const uint32_t g[][16],const uint32_t b[][24],
                                       const std::vector<uint16_t>& indices,Read read){
    const bool coat=m.count==223;
    const unsigned batch=coat?7:1,first=m.hands();
    const auto data=b[batch];
    const unsigned vertices=data[20],n=data[13]&65535;
    const unsigned stride=m.handStride();
    if(vertices!=(m.human?5720u:coat?9158u:9359u)||!n||n>m.count||(m.human&&n!=42)||
       !data[14]||!data[15]||!data[19])return false;
    uint32_t fmt[4]{},attrs[32]{};
    if(!read(data[19],fmt,sizeof fmt)||(fmt[2]&65535)>16||((fmt[2]>>16)&255)!=stride||
       !read(data[19]+16,attrs,(fmt[2]&65535)*8)||!format(attrs,fmt[2]&65535,stride))return false;
    std::vector<unsigned> bones(n);
    m.handSource.resize(vertices*stride);
    if(!read(data[14],bones.data(),n*4)||!read(data[15],m.handSource.data(),m.handSource.size()))return false;
    unsigned palm[2]{};
    for(unsigned j=0;j<2;j++){
        auto it=std::find(bones.begin(),bones.end(),j?101u:130u);
        if(it==bones.end())return false;
        palm[j]=unsigned(it-bones.begin());
    }
    std::vector<int> region(vertices,-1);
    if(m.human){
        // Keep the existing weights. Give the curved skin behind the palm
        // a single coordinate frame by redirecting wrist indices only.
        for(unsigned k=0;k<3*g[first][5];++k){
            const unsigned idx=indices[g[first][4]+k];
            if(idx>=vertices)return false;
            if(region[idx]>=0)continue;
            region[idx]=0;
            auto v=m.handSource.data()+stride*idx;
            V pos;std::memcpy(&pos,v,12);
            const int j=pos.x>0,h=j?101:130;
            const V delta=pos-m.bind[h];
            if(!(len(delta)<120))return false;
            if(dot(delta,m.bind[h]-m.bind[h-2])>=0)continue;
            for(int r=0;r<4;++r)if(v[28+r]){
                const unsigned id=v[32+r];
                if(id>=n||(bones[id]!=unsigned(h-1)&&bones[id]!=unsigned(h)))return false;
                v[32+r]=uint8_t(palm[j]);
            }
            m.ridges[j].push_back(idx);
        }
        return m.ridges[0].size()==87&&m.ridges[1].size()==87;
    }
    unsigned changed=0;
    for(unsigned group=first;group<first+2;group++){
        const auto t=g[group];
        const unsigned hash=coat?(group==first?0xa5a9c92eu:0xb4fb14a3u):(group==first?0x785a4cb9u:0x40ba674cu);
        if(m.batchOf[group]!=batch||fingerprint(indices.data()+t[4],3*t[5])!=hash)return false;
        for(unsigned i=0;i<t[5];i++){
            int face=-1;
            for(unsigned k=0;k<3;k++){
                const unsigned idx=indices[t[4]+3*i+k];
                if(idx>=vertices)return false;
                int& side=region[idx];
                if(side<0){
                    auto v=m.handSource.data()+52*idx;
                    V pos;std::memcpy(&pos,v,12);
                    const int j=pos.x>0,h=j?101:130;
                    const V delta=pos-m.bind[h],axis=unit(m.bind[h]-m.bind[h-2]);
                    side=0;
                    for(int r=0;r<4;r++)if(v[28+r]){
                        const unsigned local=v[32+r];
                        if(local>=n)return false;
                        if(bones[local]!=unsigned(h-1))continue;
                        // The second material has a final lip 0.19 units
                        // ahead of the pivot. Keep it with its own band.
                        if(dot(delta,axis)<(group==first?0.f:.5f))side=j+1;
                        v[32+r]=uint8_t(palm[j]);++changed;
                    }
                    if(side){
                        for(int r=0;r<4;r++)if(v[28+r]&&v[32+r]!=palm[j])return false;
                        m.ridges[j].push_back(idx);
                        pos=pos+axis*wristAdvance;
                        std::memcpy(v,&pos,12);
                    }
                    const float z=dot(delta,axis);
                    if(std::abs(z)<.25f){
                        const auto rest=basis(axis,{0,0,1});
                        const float sign=side?1.f:-1.f;
                        const V point{dot(delta,rest.y),dot(delta,rest.z)*sign,sign*(z+(side?wristAdvance:0))};
                        auto& rim=m.collar[j].rim[side?0:1];
                        if(std::none_of(rim.begin(),rim.end(),[&](V p){return len(p-point)<.001f;}))
                            rim.push_back(point);
                    }
                }
                if(face>=0&&side!=face)return false;
                face=side;
            }
        }
    }
    for(auto& joint:m.collar)for(unsigned half=0;half<2;half++){
        auto& rim=joint.rim[half];
        if(rim.size()!=Collar::points(half))return false;
        std::sort(rim.begin(),rim.end(),[](V a,V b){return std::atan2(a.y,a.x)<std::atan2(b.y,b.x);});
    }
    return changed==2020&&m.ridges[0].size()==712&&m.ridges[1].size()==706;
}
// All addresses here are game pointers on x86 and fixture offsets in the offline test.
template<class Read> bool prepare(Mesh& out,Read read){
    uint32_t h[27]{},g[25][16]{},b[9][24]{};
    if(!read(out.mesh,h,sizeof h)||h[0]!=0x6873654d||h[26]!=out.count||
       (out.count!=223&&out.count!=162)||!out.mode||out.mode>2)return false;
    const bool coat=out.count==223;
    out.human=coat&&h[25]==0x8000fu&&h[3]==69957;
    if(!out.human&&(h[25]!=(coat?0x90019u:0x50013u)||h[3]!=(coat?76857u:98868u)))return false;
    if(!h[21]||!h[22]||!h[24])return false;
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
            bool fp=out.human?gi>=13:coat?gi>=21:(gi==4||(gi>=6&&gi<=9));
            if(g[gi][8]!=(fp?1u:2u))return false;
        }
    }
    if(gi!=out.ng)return false;
    if(out.human){
        // Native sleeve and hand share batch 7. Only group 14 is drawn.
        if(out.batchOf[13]!=7||out.batchOf[14]!=7||g[13][4]!=42327||g[13][5]!=2462||
           g[14][4]!=49713||g[14][5]!=6748||fingerprint(index.data()+49713,6748*3)!=0xa2401f49u)return false;
    }
    if(!prepareHands(out,g,b,index,read))return false;
    const std::span<const Group> groups=out.human?std::span<const Group>(groupsHuman):
        coat?std::span<const Group>(groupsCoat):std::span<const Group>(groupsShirt);
    const std::span<const Run> runs=out.human?std::span<const Run>(runsHuman):
        coat?std::span<const Run>(runsCoat):std::span<const Run>(runsShirt);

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

        if(ba!=prev){
            prev=ba;
            uint32_t fmt[4]{},attrs[32]{};
            if(!read(s[19],fmt,sizeof fmt)||(fmt[2]&65535)>16||((fmt[2]>>16)&255)!=group.stride||
               !read(s[19]+16,attrs,(fmt[2]&65535)*8)||!format(attrs,fmt[2]&65535,group.stride))return false;
            if(out.mode==1){
                // Texture channels interpolated at the chest boundary.
                for(unsigned off=36;off<group.stride-8;off+=4){
                    bool uv=false;
                    for(unsigned j=0;j<(fmt[2]&65535);j++)uv|=attrs[2*j+1]==0x130000+off;
                    if(!uv)return false;
                }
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
        for(auto run:runs)if(run.group==id){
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
                    v.leg=id==(out.human?9u:coat?13u:14u);
                    v.sleeve=coat&&id==(out.human?4u:1u)&&v.arm;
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
            if(coat&&!out.nodes[a].leg&&!out.nodes[d].leg&&
               !out.nodes[a].arm&&!out.nodes[d].arm&&
               std::min(out.nodes[a].rest.z,out.nodes[d].rest.z)<358&&edges.emplace(a,d).second){
                float length=len(out.nodes[a].rest-out.nodes[d].rest);
                if(length>.05f)out.hem.push_back({a,d,length});
            }
            if((out.nodes[a].arm||out.nodes[d].arm)&&edges.emplace(a,d).second){
                float distance=len(out.nodes[a].rest-out.nodes[d].rest);
                if(distance>.05f)out.edges.push_back({a,d,distance});
            }
        }
    }
    if(coat&&!out.human){
        // The projecting right hem is in part 8 with the metal arm. The
        // left hem is in part 1. Follow the connected fabric on the right
        // from the far side of the wrist, including the shared seam.
        const V wrist=out.bind[130],axis=unit(wrist-out.bind[128]);
        auto atTip=[&](unsigned index){
            auto& v=out.nodes[index];
            return v.arm&&len(v.rest-wrist)<55&&dot(v.rest-wrist,axis)>-17;
        };
        for(auto& v:out.nodes)
            if(v.arm&&len(v.rest-wrist)<55&&dot(v.rest-wrist,axis)>2)v.sleeve=true;
        for(bool changed=true;changed;){
            changed=false;
            for(auto edge:out.edges){
                auto& a=out.nodes[edge.a];auto& b=out.nodes[edge.b];
                if(a.sleeve==b.sleeve||!(atTip(edge.a)||atTip(edge.b)))continue;
                a.sleeve=b.sleeve=changed=true;
            }
        }
        // Fit each sleeve to the forearm once. Keep the cloth and its
        // lining together and keep the metal arm at its original length.
        for(auto& v:out.nodes)if(v.sleeve){
            const int h=v.rest.x>0?101:130;
            V along=unit(out.bind[h]-out.bind[h-2]),delta=v.rest-out.bind[h];
            if(len(delta)<118)
                v.rest=v.rest-along*(31.f*std::clamp((dot(delta,along)+90.f)/106.f,0.f,1.f));
        }
        // Keep the original metal strip just below the wrist surface.
        for(auto& v:out.nodes)if(v.arm&&!v.sleeve){
            const int h=v.rest.x>0?101:130;
            const V along=unit(out.bind[h]-out.bind[h-2]);
            const V joint=out.bind[h]-along*wristDepth;
            const V delta=v.rest-joint;
            const float depth=-dot(delta,along);
            const V radial=delta+along*depth;
            if(len(delta)<60){
                const float tuck=1-ramp((depth-23)/23);
                v.rest=v.rest-radial*(.46f*tuck)-along*(10.f*tuck);
            }
        }
    }else if(out.human){
        // Tailor the straight sleeve before measuring its panel lengths.
        // Otherwise relaxation tries to put the excess cloth back into
        // a shorter space, producing a sharp fold behind the cuff.
        for(auto& v:out.nodes)if(v.arm){
            const int h=v.rest.x>0?101:130;
            const V axis=unit(out.bind[h]-out.bind[h-2]),delta=v.rest-out.bind[h];
            if(len(delta)<80)
                v.rest=v.rest-axis*(25.5f*std::clamp((68.f+dot(delta,axis))/76.5f,0.f,1.f));
        }
    }
    if(coat)for(auto& e:out.edges)e.length=len(out.nodes[e.a].rest-out.nodes[e.b].rest);
    const unsigned total=out.human?7223:coat?7507:11247;
    sections(out);
    prepareCuffs(out);
    if(out.indices.size()!=3*total||(!out.human&&!addCollars(out)))return false;
    if(out.mode==1&&!trimChest(out))return false;
    // Mobility depends only on the fitted mesh. Keep fixed edges in
    // the diagnostic surface, but skip them in every relaxation pass.
    out.mobility.resize(out.nodes.size());
    for(unsigned k=0;k<out.nodes.size();++k){
        const auto& node=out.nodes[k];
        if(node.cap||node.leg||node.rim)continue;
        const V v=node.rest;
        if(node.arm){
            const float distance=len(v-out.bind[v.x>0?101:130]);
            out.mobility[k]=out.human?ramp((distance-56)/16):ramp((distance-35)/20);
        }else if(v.z>400)out.mobility[k]=.35f*ramp((std::abs(v.x)-35)/20);
    }
    for(const auto& edge:out.edges)
        if(out.mobility[edge.a]+out.mobility[edge.b]>=.001f)out.flexible.push_back(edge);
    return true;
}

// Keep the original vertex splits for UVs and shading, but solve positions once
// per welded node. The tracked hands use their original indices and draws.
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
// Human skin extends about 17 units behind the palm. Bend that part along
// a circular arc, keeping its cross sections round. The cloth meets the
// wrist at the far end of the same arc. Coordinates here are palm-local.
struct HumanWrist {
    static constexpr float depth=17.f;
    V axis,hinge;
    float angle;
    HumanWrist(V palm,V forearm):axis(palm),hinge(unit(cross(palm,forearm),basis(palm,{0,0,1}).z)){
        angle=std::min(76*rad,.65f*std::acos(std::clamp(dot(palm,forearm),-1.f,1.f)));
    }
    // Seat the unconnected end just under the lining, including the
    // shallower points on its uneven edge. Leave exposed skin unchanged.
    V inset(V v)const{
        const float z=-dot(v,axis),w=ramp((z-11)/4);
        return v-(axis*.9f+(v+axis*z)*.06f)*w;
    }
    Frame section(float z)const{
        const float arc=std::clamp(z,0.f,depth),half=.5f*angle*arc/depth;
        // Chord of the arc. Allow some length on the outside of a bend,
        // so the skin on the inside still has room to turn.
        const float chord=arc*(1+.2f*angle)*(half>.0001f?std::sin(half)/half:1.f);
        const V center=roll(axis,hinge,half)*(-chord);
        return rotateAbout(Frame{},hinge,2*half).at(axis*(-arc),center);
    }
};
// Transform only the wrist into palm space. The game's normal hand draw
// supplies the final palm and finger motion. No shared palette writes.
inline bool handVertices(const Mesh& m,const Pose& p,Bytes& bytes){
    bytes=m.handSource;
    for(int j=0;j<2;j++){
        const int h=j?101:130;
        Frame f=p.bone[h].relative(p.bone[h-1]);
        if(!f.rigid())return false;
        const auto stride=m.handStride();
        const V axis=unit(m.bind[h]-m.bind[h-2]);
        const HumanWrist wrist(axis,f.rotate(axis));
        for(unsigned i:m.ridges[j]){
            auto v=bytes.data()+stride*i;
            V pos,n;
            std::memcpy(&pos,v,12);std::memcpy(&n,v+16,12);
            if(m.human){
                const V delta=wrist.inset(pos-m.bind[h]);
                f=wrist.section(-dot(delta,axis));
                pos=m.bind[h]+f.apply(delta);
            }else pos=f.apply(pos);
            n=f.rotate(n);
            if(!valid(pos)||!valid(n))return false;
            std::memcpy(v,&pos,12);std::memcpy(v+16,&n,12);
            packDirection(v+12,n);
            for(unsigned off=stride-8;off<stride;off+=4)packDirection(v+off,f.rotate(unpack(v+off)));
        }
    }
    return true;
}
inline bool shape(const Mesh& m,const Input& in,const Pose& p,Shape& s){
    auto& pos=s.position;pos.resize(m.nodes.size());s.rotation.resize(pos.size());
    const Frame localChest=p.world.relative(in.chest);
    if(!localChest.rigid())return false;
    float ground[2]={1000,1000};
    // Let the wrist turn and the forearm roll around its own long axis.
    Frame band[2][33];
    V restAxis[2],shaft[2],palmAxis[2];float retract[2],extension[2];
    V bendAxis[2],opening[2],tangent[2];float fabricBend[2]{};

    for(int j=0;j<2;j++){
        const auto& arm=p.arm[j];
        const int h=j?101:130;
        restAxis[j]=unit(m.bind[h]-m.bind[h-2]);
        shaft[j]=unit(arm.joint-arm.elbow);
        extension[j]=len(arm.joint-arm.elbow)+wristDepth-len(m.bind[h]-m.bind[h-2]);
        palmAxis[j]=unit(p.bone[h].rotate(restAxis[j]));
        // Only the fabric extends past the hand at rest. Draw it back
        // for a bent wrist while leaving the inner metal cuff in place.
        const float bend=std::acos(std::clamp(dot(shaft[j],palmAxis[j]),-1.f,1.f))/rad;
        retract[j]=std::clamp((bend-35.f)*.16f,0.f,14.f);
        if(m.human){
            const HumanWrist wrist(palmAxis[j],shaft[j]);
            const auto rim=wrist.section(wrist.depth);
            opening[j]=rim.apply(palmAxis[j]*(-wrist.depth));
            bendAxis[j]=unit(cross(shaft[j],palmAxis[j]),p.bone[h-1].z);
            // Give the thumb web extra room at a deep bend.
            fabricBend[j]=bend*rad-.92f*wrist.angle;
            tangent[j]=roll(shaft[j],bendAxis[j],fabricBend[j]);
        }

        for(int k=0;k<=32;k++)band[j][k]=rotateAbout(p.bone[h-2],shaft[j],
            arm.relief*ramp(k/25.f));
    }
    const auto& mobility=m.mobility;
    for(unsigned k=0;k<pos.size();k++){
        const auto& node=m.nodes[k];
        if(node.cap||node.rim)continue;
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
            const V delta=v-m.bind[wrist];
            const float dist=len(delta);
            if(dist<73){
                const float z=-dot(delta,restAxis[side]);
                float t=std::clamp((73-z)*(32.f/57),0.f,32.f);
                int k=std::min(31,int(t));
                const auto& lo=band[side][k];const auto& hi=band[side][k+1];
                V a=unit(lerp(lo.x,hi.x,t-k)),b=lerp(lo.y,hi.y,t-k);
                rot=basis(a,cross(a,b));
                if(m.human){
                    // Keep each ring round. Follow the lining at the opening
                    // and ease the centerline and tilt back to the forearm.
                    constexpr float span=68-HumanWrist::depth;
                    const float distance=z-HumanWrist::depth;
                    const float u=std::clamp(distance/span,0.f,1.f);
                    const V start=opening[side],end=shaft[side]*(-68.f-extension[side]);
                    const V dir=tangent[side];
                    const V center=distance<=0?start-dir*distance:
                        lerp(start,end,u)+(start-end-dir*span)*(.6f*u*(1-u)*(1-u));
                    rot=rotateAbout(rot,bendAxis[side],fabricBend[side]*(1-u)*(1-.4f*u));
                    q=arm.wrist+center+rot.rotate(delta+restAxis[side]*z);
                }else{
                    // Distribute extension from the joint toward the elbow.
                    const float t0=std::clamp((z-wristDepth)/(73-wristDepth),0.f,1.f);
                    const float along=node.sleeve?ramp(t0):t0*(1+.28f*(1-t0));
                    q=arm.joint+rot.rotate(delta+restAxis[side]*wristDepth);
                    q=q-shaft[side]*(extension[side]*along);
                    // The exposed shaft has an uneven edge. Tuck it just inside
                    // the shifted band, tapering the adjustment before the elbow.
                    if(m.count==162)q=q+shaft[side]*((wristAdvance+.55f)*(1-ramp((z-13)/34)));
                    if(node.sleeve)q=q-shaft[side]*(retract[side]*std::clamp((66-z)/54,0.f,1.f));
                }

            }
            if(x<108){
                const V shoulder=p.bone[15].apply(v);
                q=lerp(shoulder,q,.42f+.58f*ramp((x-52)/52));
            }
            if(arm.fold>0){
                // Yield the inner sleeve and keep the two sides of
                // a very tight elbow bend on different sides of the crease.
                const float d=dot(q-arm.wrist,arm.normal);
                const float sideOfBend=x<143?1.f:-1.f;
                float delta=sideOfBend*std::max(0.f,4-sideOfBend*(d-16));
                // Keep elbow clearance local to the elbow. The hand end
                // of the fitted human sleeve needs a round cross section.
                const float give=m.human?ramp((dist-53)/18):ramp((dist-35)/18);
                q=q+arm.normal*(delta*arm.fold*give*ramp(std::abs(x-143)/8));
            }
        }else{
            // Blend coat panels into the crouching pelvis, preserving the waist.
            if(v.z<348){
                float w=ramp((348-v.z)/92)*p.low;
                auto& leg=p.bone[side?8:3];
                V drape=lerp(p.bone[2].apply(v),leg.apply(v),.45f);
                drape.x+=sign*(9+10*ramp((v.y+25)/65));drape.z-=6;
                q=lerp(q,drape,w);
                // Carry the front panels with the corresponding thigh through
                // each stride. Leave the waist attached and the back hanging.
                if(m.count==223){
                    const float front=ramp((19-v.y)/62);
                    // At the bottom of a squat the thighs fold back under
                    // the torso. Return the panel to the pelvis drape there.
                    const float sweep=ramp((360-v.z)/76)*front*(1-ramp((p.low-.65f)/.34f));
                    const V lap=leg.apply(v+V{sign*4,-8,0});
                    q=lerp(q,lap,sweep);
                }
            }else if(v.z<471){
                float w=ramp((v.z-348)/38)*ramp((471-v.z)/31);
                V torso=lerp(p.bone[2].apply(v),p.bone[15].apply(v),ramp((v.z-358)/108));
                q=lerp(q,torso,w);
                // Take in the sides of the waist between raised knees.
                q=q-p.bone[14].x*(v.x*.23f*w*ramp((p.low-.36f)/.54f));
            }
            float throat=ramp((v.z-496+46*p.look)/(58+35*p.look))*ramp((62+12*p.look-x)/36);
            q=q+p.bone[15].rotate({0,8+27*p.look,-4-3*p.look})*throat;
            // Looking down at full crouch still needs collar clearance
            // even though spine pitch has taken over from the neck.
            const float tilt=p.low*ramp((in.down-37)/38);
            const float fold=tilt*ramp((v.z-477)/77)*ramp((74-x)/40);
            q=q+V{0,26,-15}*fold;
        }
        // Compress only the front fabric near a crossing forearm. The
        // two sides of the coat opening are too stiff to bend separately.
        if(v.z>366&&v.z<546&&v.y<8&&x<64){
            float distance=1000;
            for(const auto& a:p.arm)
                distance=std::min(distance,pointSegment(q,a.elbow,a.wrist));
            const float give=ramp((42-distance)/30)*ramp((8-v.y)/35)*ramp((v.z-366)/48)*
                ramp((546-v.z)/32)*ramp((64-x)/26);
            const float lapel=m.count==223?ramp((v.z-447)/46)*ramp((44-x)/24):0;
            q=q+p.bone[15].y*(14*give*(1-lapel));
        }
        // Raise the shoulders without lifting the throat and collar into
        // the view. Taper across the clavicles and down the sternum.
        if(v.z>413&&x<73)
            q.z-=p.rise*ramp((v.z-413)/120)*(1-ramp((x-28)/45));
        if(!(len(q)<1800))return false;
        s.rotation[k]=rot;pos[k]=q;
    }
    // Limit tension between adjacent panels before fitting the sleeves.
    for(unsigned pass=0;pass<8;++pass)for(const auto& edge:m.hem){
        const auto a=edge.a,b=edge.b;
        const V d=pos[b]-pos[a];const float sq=dot(d,d);
        const float limit=edge.length*1.13f;
        if(sq<=limit*limit)continue;
        const V adjust=d*((1-limit/std::sqrt(sq))*.55f);
        pos[a]=pos[a]+adjust;pos[b]=pos[b]-adjust;
    }
    for(unsigned k=0;k<pos.size();++k){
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
        for(int j=0;j<2;j++)for(int i=0;i<(m.count==223?5:6);i++)for(int k=0;k<16;k++){
            const auto& ring=m.section[j][i];
            float size=ring.diameter[k]*.94f;
            if(!size)continue;
            auto& a=ring.point[k];auto& b=ring.point[k+16];
            V d=b.sample(pos)-a.sample(pos);float l=len(d);
            if(l<.001f)continue;
            if(l>1.10f*ring.diameter[k]&&m.count==223)size=1.10f*ring.diameter[k];
            else if(l>=size)continue;
            V correction=d*((size/l-1)*amount);
            a.move(pos,weights,correction*(-1));b.move(pos,weights,correction);
        }
    };
    bool strained=false;
    for(unsigned iter=0;iter<passes;iter++){
        preserveWidth(.55f,mobility);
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
        for(const auto& edge:m.flexible){
            const auto a=edge.a,b=edge.b;float weight=mobility[a]+mobility[b];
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
        for(auto& edge:m.flexible){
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
    // On the shirt, trying to inflate short folds at the back of the
    // armhole can keep pulling adjacent seams apart. Give the remaining
    // long edges priority and leave the anchored cuff and collar alone.
    if(m.count==162&&strained){
        for(int step=0;step<64;step++){
            // Only the few seams still carrying tension need repeated passes.
            if(step%8==0){
                tight.clear();
                for(const auto& edge:m.flexible){
                    if(edge.length<3)continue;
                    const V d=pos[edge.b]-pos[edge.a];
                    if(dot(d,d)>1.44f*edge.length*edge.length)tight.push_back(&edge);
                }
            }
            bool finished=true;
            for(const auto* item:tight){
                const auto& edge=*item;
                auto a=edge.a,b=edge.b;
                V delta=pos[b]-pos[a];
                const float limit=1.40f*edge.length;
                if(dot(delta,delta)<=limit*limit)continue;
                V correction=delta*((1-limit/len(delta))*1.28f/(mobility[a]+mobility[b]));
                pos[a]=pos[a]+correction*mobility[a];
                pos[b]=pos[b]-correction*mobility[b];
                finished=false;
            }
            if(finished&&step%8==0)break;
        }
    }
    if(!m.human)for(int j=0;j<2;j++){
        const int h=j?101:130;
        const unsigned first=m.collar[j].first;
        const V center=p.arm[j].wrist;
        const auto rest=basis(restAxis[j],{0,0,1});
        for(unsigned half=0;half<2;half++){
            const Frame& bone=p.bone[half?h:h-1];
            const float sign=half?-1.f:1.f;
            // Material axes come from the bone, including on a straight
            // wrist where the plane of the bend has no unique direction.
            const Frame ring{bone.rotate(rest.y),bone.rotate(rest.z)*sign,bone.rotate(rest.x)*sign,{}};
            if(!half)for(unsigned i=0;i<Collar::core;i++){
                const unsigned k=first+i;
                const V v=m.nodes[k].rest;
                const V n=ring.rotate(v),t=ring.rotate(unit({-v.y,v.x,0},{1,0,0}));
                pos[k]=center+n*Collar::jointRadius;
                s.rotation[k]={n,t,cross(n,t),{}};
            }
            const unsigned count=Collar::points(half);
            for(unsigned i=0;i<2*count;i++){
                const unsigned k=first+Collar::start(half)+i;
                const V d=m.nodes[k].rest;
                const V v=unit(ring.rotate({d.x,d.y,0}));
                pos[k]=center+ring.rotate(d);
                const V n=unit(v+ring.z*(i<count?.65f:1.5f));
                const V t=cross(ring.z,v);
                s.rotation[k]={n,t,cross(n,t),{}};
            }
        }
        if(m.count==223){
            const auto frame=basis(shaft[j],p.bone[j?99:128].z);
            for(unsigned row=0;row<Collar::shaftRows;row++){
                const float depth=Collar::inset[row];
                for(unsigned i=0;i<Collar::sides;i++){
                    const unsigned k=first+Collar::vertices+row*Collar::sides+i;
                    const V v=m.nodes[k].rest;
                    const V n=frame.y*v.x+frame.z*v.y;
                    pos[k]=p.arm[j].joint-shaft[j]*depth+n*Collar::radiusAt(depth);
                    s.rotation[k]=basis(n,shaft[j]);
                }
            }
        }
    }
    // The upper rig, wrists and HUD follow the eyes. Keep boots planted by
    // distributing the vertical fit through the legs and lower torso only.
    // Use bind height so a lowered arm never gets mistaken for a leg.
    if(in.heightOffset){
        for(size_t k=0;k<pos.size()-m.trim.size();++k){
            const auto& v=m.nodes[k];
            if(v.arm||v.cap||v.rim)continue;
            const float fit=std::clamp((v.rest.z-65.f)/350.f,0.f,1.f);
            pos[k].z-=in.heightOffset*(1.f-fit);
        }
    }
    unsigned seam=unsigned(pos.size()-m.trim.size());
    for(const auto& cut:m.trim){
        pos[seam]=lerp(pos[cut.lo],pos[cut.hi],cut.t);
        const auto& a=s.rotation[cut.lo];const auto& b=s.rotation[cut.hi];
        s.rotation[seam++]=basis(lerp(a.x,b.x,cut.t),lerp(a.z,b.z,cut.t));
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
// The regular mesh statistics omit the private wrist pieces. Compare
// every output edge with the corresponding edge in its own part's frame.
inline float jointStrain(const Mesh& m,const Shape& s,int j){
    if(m.human)return 0;
    const auto& part=m.part[m.count==223?8:2];
    const auto& batch=m.batch[part.batch];
    const unsigned total=Collar::faces+(m.count==223?Collar::shaftFaces:0);
    const unsigned first=part.first+3*(part.count-(2-j)*total);
    float worst=0;
    for(unsigned t=0;t<Collar::faces;t++){
        V before[3],after[3];
        for(unsigned v=0;v<3;v++){
            const unsigned i=batch.nodes[m.indices[first+t*3+v]];
            before[v]=Collar::local(i-m.collar[j].first,m.nodes[i].rest);
            after[v]=s.position[i];
        }
        for(unsigned v=0;v<3;v++){
            const unsigned w=(v+1)%3;
            const float ratio=len(after[w]-after[v])/len(before[w]-before[v]);
            worst=std::max(worst,std::abs(ratio-1));
        }
    }
    return worst;
}
// Compare the generated joint with the widest hand rim, in any direction.
// Use the actual vertices instead of predicting height from the bend angle.
inline float rimHeight(const Mesh& m,const Pose& p,const Shape& s,int j){
    if(m.human)return 0;
    float extra=0;
    for(unsigned k=0;k<Collar::vertices;k++)
        extra=std::max(extra,len(s.position[m.collar[j].first+k]-p.arm[j].wrist)-9.85f);
    return extra;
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
    float offset{-1},width{-1},narrowest{-1},tipOffset{-1},tipSlide{-1};
};
inline ArmProfile profile(const Mesh& m,const Shape& s,const Arm& a,int side){
    ArmProfile out;
    for(int i=0;i<6;i++){
        const auto& ring=m.section[side][i];
        float sum=0;V center{};int count=0;
        for(int k=0;k<16;k++)if(ring.diameter[k]>0){
            V u=ring.point[k].sample(s.position),v=ring.point[k+16].sample(s.position);
            sum+=len(u-v)/ring.diameter[k];center=center+u+v;count++;
            // A tilted or folded sleeve can still have long edges. For the
            // human coat report the narrowest span across the forearm.
            if(m.human){
                const float w=len(cross(u-v,unit(a.joint-a.elbow)))/ring.diameter[k];
                if(out.narrowest<0||w<out.narrowest)out.narrowest=w;
            }
        }
        if(count<12)continue;
        const float width=sum/count;
        if(i==2){
            out.width=width;
            out.offset=len(cross(center*(.5f/count)-a.elbow,unit(a.joint-a.elbow)));
        }
        if(i==5){
            const V v=center*(.5f/count)-a.elbow,axis=unit(a.joint-a.elbow);
            out.tipOffset=len(cross(v,axis));
            out.tipSlide=dot(v,axis)-.8f*(len(a.joint-a.elbow)+wristDepth);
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
    r.front=-10000;
    for(unsigned k=0;k<m.nodes.size();k++){
        const auto& node=m.nodes[k];
        if(node.cap||node.arm||node.leg||(m.mode==1&&!node.rim&&chestMargin(m,node.rest)<0))continue;
        V v=s.position[k]-eye;
        if(r.nearest<0||len(v)<r.nearest)r.nearest=len(v);
        if(std::abs(v.x)<40&&v.z>-200)r.front=std::max(r.front,-v.y);
    }
    return r;
}
}
