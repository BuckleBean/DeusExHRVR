#pragma once
// Read scenery from the local Director's Cut archives. No engine objects are
// instantiated. The archive and its section offsets are untrusted input.
#include "MenuCursorExtract.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <array>
#include <atomic>
#include <future>
#include <utility>

namespace Apartment {
using Bytes=std::vector<uint8_t>;
inline void require(bool ok,const char* why){if(!ok)throw why;}
struct Span {
    const uint8_t* data{};
    size_t size{};
    Span sub(size_t at,size_t count=SIZE_MAX)const{
        require(at<=size,"offset");
        if(count==SIZE_MAX)count=size-at;
        require(count<=size-at,"length");
        return {data+at,count};
    }
    template<class T> T get(size_t at)const{
        T value;std::memcpy(&value,sub(at,sizeof(T)).data,sizeof(T));return value;
    }
    uint32_t u(size_t at)const{return get<uint32_t>(at);}
    uint16_t h(size_t at)const{return get<uint16_t>(at);}
    uint8_t b(size_t at)const{return get<uint8_t>(at);}
    float f(size_t at)const{
        float v=get<float>(at);
        require(std::isfinite(v)&&std::abs(v)<1.e8f,"coordinate");return v;
    }
    std::string path(size_t at)const{
        auto s=sub(at);size_t n=0;
        while(n<s.size&&n<256&&s.data[n])++n;
        require(n>0&&n<256&&n<s.size,"prop name");
        return "pc-w\\"+std::string(reinterpret_cast<const char*>(s.data),n);
    }
};
struct Section {
    uint32_t id,type;
    Span p,fix;
    size_t local(uint32_t field)const{
        const size_t n=fix.u(0);
        require(n<=65536,"fixups");fix.sub(20,n*8);
        for(size_t i=0;i<n;++i)if(fix.u(20+8*i)==field)return fix.u(24+8*i);
        return SIZE_MAX;
    }
};
struct Archive {
    std::wstring game;
    std::map<uint32_t,std::pair<unsigned,unsigned>> index;
    size_t bytes{},sectionCount{};
    std::map<std::string,Bytes> storage;
    explicit Archive(const std::wstring& folder):game(folder){
        using namespace MenuCursorExtract;
        Bytes b;
        require(ReadAt(game+L"BIGFILE.000",68,4,b),"game archive");
        const size_t n=U32(b,0);
        require(n&&n<=500000&&ReadAt(game+L"BIGFILE.000",72,n*20,b),"archive index");
        for(size_t i=0;i<n;++i){
            const size_t e=4*n+16*i;
            if((U32(b,e+8)&0xbfff0001u)==0xbfff0001u)
                index.try_emplace(U32(b,4*i),U32(b,e),U32(b,e+4));
        }
    }
    std::vector<Section> read(const std::string& path){
        using namespace MenuCursorExtract;
        auto it=index.find(NameKey(path.c_str()));
        require(it!=index.end() && storage.size()<384,"missing package");
        const auto [len,block]=it->second;
        const uint64_t at=uint64_t(block)*2048,seg=0x7ff00000ull;
        wchar_t file[32];swprintf_s(file,L"BIGFILE.%03u",unsigned(at/seg));
        Bytes raw;
        require(len>=16 && len<=48u<<20 && ReadAt(game+file,at%seg,len,raw),"package read");
        auto& bytesOut=storage[path];require(bytesOut.empty(),"duplicate package");
        Span in{raw.data(),raw.size()};
        require(in.u(0)==0x4d524443u,"CDRM");
        const size_t count=in.u(8);require(count&&count<=8192,"blocks");
        size_t pos=Align(16+count*8);
        // Validate the entire package and reserve disjoint output ranges
        // before starting work. Only large packages share decompression.
        struct Block {Span input;size_t offset,size;bool compressed;};
        std::vector<Block> blocks;
        size_t total=0;
        for(size_t i=0;i<count;++i){
            unsigned tag=in.u(16+8*i);
            size_t expected=tag>>8;
            auto part=in.sub(pos,in.u(20+8*i));pos+=Align(part.size);
            bytes+=Align(expected);require(bytes<192u<<20,"scene capacity");
            require(expected&&((tag&255)==2||((tag&255)==1&&part.size==expected)),"block size or type");
            blocks.push_back({part,total,expected,(tag&255)==2});
            total+=Align(expected);
        }
        bytesOut.resize(total);
        std::atomic<size_t> next{};
        auto unpack=[&](){
            Bytes tmp;
            for(;;){
                size_t i=next.fetch_add(1,std::memory_order_relaxed);
                if(i>=blocks.size())return;
                auto [part,dst,expected,compressed]=blocks[i];
                if(compressed){
                    tmp.clear();
                    require(Inflater(part.data,part.size).Run(tmp,expected)&&tmp.size()==expected,"compressed data");
                    part={tmp.data(),tmp.size()};
                }
                std::memcpy(bytesOut.data()+dst,part.data,expected);
            }
        };
        // Async futures join before their input storage can leave scope,
        // including on malformed input. The loader itself is the third worker.
        std::future<void> helpers[2];
        if(total>262144)for(size_t i=1;i<count&&i<=2;i++){
            try{helpers[i-1]=std::async(std::launch::async,unpack);}
            catch(const std::system_error&){break;}
        }
        unpack();
        for(auto& helper:helpers)if(helper.valid())helper.get();
        Span doc{bytesOut.data(),bytesOut.size()};
        size_t n=doc.u(24);sectionCount+=n;
        require(n>0 && sectionCount<65536,"sections");
        pos=Align(32+20*n+size_t(doc.u(4))+doc.u(8));
        std::vector<Section> out;
        for(size_t i=0;i<n;++i){
            size_t k=32+i*20;
            Span fix=doc.sub(pos,doc.u(k+8)>>8);pos+=Align(fix.size);
            Span data=doc.sub(pos,doc.u(k));pos+=Align(data.size);
            out.push_back({doc.u(k+12),doc.b(k+4),data,fix});
        }
        return out;
    }
};
struct V3 {float x,y,z;};
inline V3 operator+(V3 a,V3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V3 operator-(V3 a,V3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V3 operator*(V3 a,float b){return {a.x*b,a.y*b,a.z*b};}
inline float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V3 cross(V3 a,V3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V3 xyz(Span p,size_t at){return {p.f(at),p.f(at+4),p.f(at+8)};}
struct Matrix {
    V3 x{1,0,0},y{0,1,0},z{0,0,1},offset{};
    V3 rotate(V3 v)const{return x*v.x+y*v.y+z*v.z;}
};
struct Vertex {V3 p,n;float u,v;};
struct Light {V3 p;float radius;V3 color;float intensity;};
struct Format {
    Span data;
    size_t n,stride,uv{},uv2{},normal{};
    Format(Span p,size_t at,size_t count,size_t fmt,bool model):n(count),stride(p.h(fmt+10)){
        size_t fields=p.h(fmt+8);
        require(stride>=12&&stride<=128&&n<=1000000&&fields<=32,"vertex format");
        data=p.sub(at,n*stride);bool position=false;
        for(size_t k=0;k<fields;++k){
            const size_t f=fmt+16+8*k,off=p.h(f+4);
            switch(p.u(f)){
            case 0xd2f7d823:position=off==0;break;
            case 0x8317902a:uv=off;break;
            case 0x8e54b6f3:uv2=off;break;
            case 0x3e7f6149:if(model)normal=off;break;
            }
        }
        require(position&&uv+4<=stride&&uv2+4<=stride&&normal+12<=stride,"layout");
    }
    Vertex read(uint16_t i,const Matrix& pose,unsigned mat)const{
        require(i<n,"vertex index");const size_t k=size_t(i)*stride;
        auto t=(mat==9482&&uv2)?uv2:uv;
        Vertex a{pose.rotate(xyz(data,k))+pose.offset,{},0,0};
        if(normal)a.n=pose.rotate(xyz(data,k+normal));
        if(t){a.u=data.get<int16_t>(k+t)/2048.f;a.v=data.get<int16_t>(k+t+2)/2048.f;}
        return a;
    }
};
struct Material {
    unsigned color{},bump{};
    V3 tint{1,1,1};
};
struct Scene {
    Archive archive;
    std::map<unsigned,Section> materials;
    std::map<unsigned,Span> textures;
    std::map<unsigned,std::vector<Vertex>> geometry;
    std::vector<Light> lights;
    size_t vertices{},visited{};
    static constexpr V3 center{4668.9816f,8054.9312f,5036.2071f};
    static constexpr float glassWidth=1211.26f,glassHeight=604.4454f;

    std::vector<Section> load(const std::string& name){
        auto list=archive.read(name);
        for(auto& s:list){
            if(s.type==5)textures[s.id]=s.p;
            if(s.type==10)materials[s.id]=s;
        }
        return list;
    }
    Material surface(unsigned id)const{
        if(!id)return {};
        auto& s=materials.at(id);auto fix=s.fix;const size_t n=fix.u(16);
        require(n<=256&&n*4<=fix.size,"material links");
        Material m{};std::vector<unsigned> seen;
        for(size_t i=fix.size-4*n;i<fix.size;i+=4){
            auto ref=fix.u(i);if((ref>>25)!=5)continue;
            unsigned key=s.p.u(4*(ref&0x1ffffff));
            if(std::find(seen.begin(),seen.end(),key)!=seen.end())continue;
            seen.push_back(key);
            auto kind=textures.at(key).b(26);
            if(kind==4&&!m.bump)m.bump=key;
            if(kind!=1)continue;
            switch(key){case 97:case 92:case 80:case 22:case 83:case 81:case 90:case 91:break;
            default:m.color=key;}
        }
        // The last binding can be an environment map or a mask. Select the
        // diffuse slot for the inspected materials used in the preview.
        static const std::map<unsigned,unsigned> diffuse{
            {1875,257},{9046,1149},{9049,1154},{9050,1154},{9051,1154},{9081,1184},
            {9085,1187},{9206,1259},{9258,1287},{9270,1299},{9351,1327},{9354,1331},
            {9356,1333},{9385,1348},{9409,1412},{9411,1359},{9412,1381},{9420,1365},
            {9423,72},{9427,1374},{9428,1376},{9429,1377},{9436,1387},{9442,1393},
            {9444,1408},{9460,315},{9470,1440},{9471,1442},{9472,1445},{9473,1448},
            {9474,1451},{9482,1459},{10520,1670}};
        if(auto pick=diffuse.find(id);pick!=diffuse.end())m.color=pick->second;
        switch(id){
        case 9411:m.tint={.50f,.364f,.302f};break;
        case 9428:m.tint={.545f,.537f,.537f};break;
        case 9409:m.tint={1,.98f,.863f};break;
        case 9420:m.tint={1,.882f,.678f};break;
        case 9422:m.tint={.502f,.49f,.49f};break;
        case 10520:m.tint={.65f,.65f,.65f};break;
        }
        return m;
    }
    void emit(const Format& fmt,Span idx,const Matrix& pose,unsigned mat,bool prop){
        require(idx.size%6==0&&idx.size<=12000000,"triangles");
        visited+=idx.size/2;require(visited<4000000,"mesh capacity");
        if(mat==159 || (mat!=9433&&mat!=9087&&materials.at(mat).p.b(12)!=16))return;
        if(prop&&!fmt.uv)return;
        auto& dst=geometry[mat];const size_t before=dst.size();
        bool anyUV=false;
        for(size_t k=0;k<idx.size;k+=6){
            Vertex tri[3];
            for(int j=0;j<3;++j){
                auto& a=tri[j];a=fmt.read(idx.h(k+2*j),pose,mat);
                anyUV|=a.u!=0||a.v!=0;
            }
            const auto n=cross(tri[1].p-tri[0].p,tri[2].p-tri[0].p);
            float norm=dot(n,n);if(!std::isfinite(norm)||norm<1.e-10f)continue;
            auto fallback=n*(1/std::sqrt(norm));
            for(auto& v:tri){
                if(dot(v.n,v.n)<.16f)v.n=fallback;
                dst.push_back(v);
            }
        }
        if(prop&&!anyUV)dst.resize(before);
        vertices+=dst.size()-before;
    }
    void terrain(Span raw){
        Span p=raw.sub(raw.u(0));require(p.u(0)==7&&p.u(36)<128&&p.u(8)<131072,"terrain");
        size_t f=p.u(20);
        std::vector<Format> buffers;
        for(size_t j=0;j<p.u(36);++j){
            size_t a=p.u(32)+j*16;
            require(p.u(a+12)==j,"buffer order");
            buffers.emplace_back(p,p.u(a),p.u(a+8),f,false);
            f+=16+8*p.h(f+8);
        }
        for(size_t i=0;i<p.u(8);++i){
            size_t t=p.u(p.u(40)+4*i);if(!t)continue;
            require(p.u(t)<=65536,"terrain ranges");
            for(size_t j=0;j<p.u(t);++j){
                size_t a=t+4+16*j;
                unsigned g=p.h(a);require(g<p.u(16),"group");
                size_t b=size_t(p.u(12))+32*g;
                unsigned mi=p.u(b);require(mi<raw.u(20),"material");
                emit(buffers.at(p.u(b+4)),p.sub(p.u(52)+2ull*p.u(a+4),2*p.h(a+2)),{},raw.u(24+4ull*mi),false);
            }
        }
    }
    void model(Span raw,const Matrix& pose,bool prop){
        const char key[]="Mesh";
        auto m=std::search(raw.data,raw.data+raw.size,key,key+4);
        if(m==raw.data+raw.size)return;
        Span p=raw.sub(m-raw.data);
        require(p.h(102)<256&&p.h(100)<4096,"mesh groups");
        for(size_t j=0;j<p.h(102);++j){
            size_t a=p.u(88)+j*96;
            if(p.f(a)>0)continue; // first level of detail
            Format fmt(p,p.u(a+60),p.u(a+80),p.u(a+76),true);
            uint64_t begin=p.u(a+84),end=begin+3ull*p.u(a+88);
            for(size_t k=0;k<p.h(100);++k){
                size_t b=p.u(84)+64*k;
                uint64_t first=p.u(b+16),n=p.u(b+20);
                if(first<begin||first>=end||!n)continue;
                auto mi=p.u(b+40);
                require(mi<raw.u(20)&&first+3*n<=end,"mesh material");
                require(first*2+p.u(96)<=p.size && n*6<=p.size,"mesh range");
                emit(fmt,p.sub(p.u(96)+size_t(first*2),size_t(n*6)),pose,raw.u(24+4ull*mi),prop);
            }
        }
    }
    explicit Scene(const std::wstring& folder):archive(folder){
        auto base=load("pc-w\\det_adam_apt_c.drm");
        auto stream=load("pc-w\\streamgroups\\det_adam_apt_c_all.drm");
        auto tv=load("pc-w\\television_extralarge.drm");
        auto sky=load("pc-w\\det_city_sky_a.drm");
        auto& level=base.at(0);
        auto p=level.p;
        const size_t intro=level.local(24),props=level.local(168);
        require(props<p.size&&intro<p.size&&p.u(164)<=2048&&p.u(20)<=4096,"level");
        bool television=false;
        for(size_t k=0;k<p.u(20);++k){
            size_t at=intro+112*k;
            if(p.u(at+56)==1119&&p.h(at+48)==146){
                Matrix pose;pose.offset=xyz(p,at+16);
                auto delta=pose.offset-V3{4062.561f,8054.931f,4733.194f};
                require(dot(delta,delta)<1,"TV placement");
                for(auto& s:tv)if(s.type==12&&s.id==10519){
                    model(s.p,pose,false);television=true;
                }
            }
            if(p.h(at+48)!=41)continue;
            auto lamp=p.sub(level.local(uint32_t(at+68)),124);
            Light l{xyz(p,at+16),lamp.f(120),
                {lamp.b(4)/255.f,lamp.b(5)/255.f,lamp.b(6)/255.f},lamp.f(8)};
            V3 d=l.p-V3{4650,5950,5100};
            if(l.radius>0&&std::sqrt(dot(d,d))<=l.radius+3800&&lights.size()<12)lights.push_back(l);
        }
        require(television,"TV");
        // Make the glass opaque behind the live 16:9 quads. Its slightly
        // wider aspect leaves two slim, unclickable strips inside the frame.
        for(int i:{0,1,2,2,1,3}){
            V3 pos=center+V3{(i&1?.5f:-.5f)*glassWidth,0,(i&2?.5f:-.5f)*glassHeight};
            geometry[0].push_back({pos,{0,-1,0},0,0});
        }
        vertices+=6;
        for(auto& s:sky)if(s.type==12&&s.id==9679)
            model(s.p,{{3600,0,0},{0,3600,0},{0,0,3600},{4680,6500,4300}},false);
        std::map<std::string,std::vector<Section>> meshes;
        std::vector<std::pair<std::string,Matrix>> placements;
        for(size_t k=0;k<p.u(164);++k){
            size_t a=props+k*144;
            auto off=level.local(uint32_t(a+76));if(off==SIZE_MAX)continue;
            auto path=p.path(off);
            placements.emplace_back(path,Matrix{xyz(p,a),xyz(p,a+16),xyz(p,a+32),xyz(p,a+48)});
            meshes.try_emplace(path);
        }
        for(auto& [name,list]:meshes)list=load(name);
        for(auto& s:stream)if(s.type==12&&s.id>=9401&&s.id<=9406)terrain(s.p);
        for(auto& s:base)if(s.type==12&&(s.id==7977||s.id==7978))terrain(s.p);
        for(auto& [name,pose]:placements)
            for(auto& s:meshes.at(name))if(s.type==12)model(s.p,pose,true);
        require(vertices>100000&&geometry.count(10520)&&geometry.count(9429)&&geometry.count(9482),"incomplete room");
    }
};
}
