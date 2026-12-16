#include "BodyGeometry.h"
#include "PlayerPages.h"
#include <cstdio>
#include <cassert>
#include <fstream>
#include <chrono>
#include <iterator>
using namespace BodyView;
namespace {
Bytes load(const char* label){
    std::ifstream file(label,std::ios::binary);
    assert(file);return Bytes(std::istreambuf_iterator<char>(file),{});
}
void run(int outfit,unsigned mode){
    auto source=load(outfit?"2026-10-18-hand-models/mesh-10233.bin":"2026-10-15-hand-mesh-diagnostic/mesh-fixture.bin");
    auto bind=load(outfit?"build-current/body-view/bind1.bin":"build-current/body-view/bind0.bin");
    auto read=[&](uintptr_t off,void* dst,size_t n){
        if(off>source.size()||n>source.size()-off)return false;
        std::memcpy(dst,source.data()+off,n);return true;
    };
    Mesh m;m.mode=mode;m.count=outfit?162:223;
    assert(bind.size()==sizeof(V)*m.count);
    std::memcpy(m.bind.data(),bind.data(),bind.size());
    assert(prepare(m,read));
    Mesh wrong;wrong.count=m.count;wrong.mode=mode;
    uint32_t offset{};assert(read(96,&offset,4));
    source[offset+2*(outfit?13854:5784)]^=1;
    assert(!prepare(wrong,read));
    Gait gait{};Shape shapeData{};
    unsigned frames=0,rejected=0,failed=0;float maxError=0,lowest=10000;
    std::ifstream f("build-current/body-view/poses.bin",std::ios::binary);assert(f);
    auto begin=std::chrono::steady_clock::now();
    double record[41]{};
    while(f.read(reinterpret_cast<char*>(record),sizeof record)){
        auto vec=[&](unsigned i){return V{float(record[i]),float(record[i+1]),float(record[i+2])};};
        const V eye=vec(10);Input pose{};
        pose.frame=++frames;pose.tick=uint64_t(record[0]);pose.owner=1;
        pose.player=vec(13);pose.height=eye.z-pose.player.z;pose.down=float(record[16]);
        pose.world={vec(1),vec(4),vec(7),{eye.x,eye.y,pose.player.z}};
        pose.chest=pose.world;
        for(int side=0;side<2;side++){
            unsigned i=side?17:26;Frame r{vec(i),vec(i+3),vec(i+6),{}};
            pose.palms[side]=r.at(m.bind[side?101:130],vec(side?35:38));
        }
        Pose p{};
        if(!solve(m.bind.data(),pose,gait,mode,p)){
            if(rejected++<3)std::printf("  fallback %u height %.1f\n",frames+1,pose.height);
            continue;
        }
        if(!shape(m,pose,p,shapeData)){++failed;continue;}
        if(mode==2){
            for(int j=0;j<2;j++){
                int i=j?8:3;
                assert(std::abs(len(p.hip[j]-p.knee[j])-len(m.bind[i]-m.bind[i+1]))<.01f);
                assert(std::abs(len(p.foot[j]-p.knee[j])-len(m.bind[i+2]-m.bind[i+1]))<.01f);
            }
            assert(p.knee[0].x<p.knee[1].x);
        }
        for(unsigned j=0;j<m.nb;j++){
            auto& b=m.batch[j];auto& bytes=shapeData.vertices[j];
            assert(b.source.size()==bytes.size());
            for(unsigned i=0;i<b.nodes.size();++i){
                auto d=bytes.data()+b.stride*i;V position,normal;
                std::memcpy(&position,d,12);std::memcpy(&normal,d+16,12);
                assert(d[28]==255&&d[32]==b.chest&&std::abs(len(normal)-1)<.002f);
                assert(!std::memcmp(d+36,b.source.data()+i*b.stride+36,b.stride-44));
                auto node=b.nodes[i];
                maxError=std::max(maxError,len(pose.chest.apply(position)-pose.world.apply(shapeData.position[node])));
                if(m.nodes[node].leg){
                    const float z=shapeData.position[node].z;
                    if(z<lowest&&z<-.01f)std::printf("floor %u restZ %.2f posed %.2f\n",frames+1,m.nodes[node].rest.z,z);
                    lowest=std::min(lowest,z);
                }
            }
        }
        for(auto& group:m.part)for(unsigned k=0;k<group.count*3;k++){
            assert(m.indices[group.first+k]<m.batch[group.batch].nodes.size());
        }
        Input stale=pose;stale.palms[1].x={};
        assert(!solve(m.bind.data(),stale,gait,mode,p));
    }
    std::printf("outfit %d mode %u frames %u fallbacks %u invalid %u minZ %.3f maxError %.4f elapsed %.3f sec\n",
        outfit,mode,frames,rejected,failed,lowest,maxError,std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count());
    assert(frames==1169&&failed==0&&maxError<.02f&&lowest>-.01f);
}
}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    for(int model=0;model<2;model++)for(unsigned mode=1;mode<=2;mode++)run(model,mode);
    puts("PASS both body layouts, source guards, foot floor, skin encoding and tracked wrists");
}
