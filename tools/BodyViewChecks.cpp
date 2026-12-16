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
void motionChecks(const Mesh& m){
    constexpr V up{0,0,1},axis{1,0,0};
    for(float h:{550.f,260.f}){
        Gait g{};
        Input in{};in.height=h;in.owner=1;in.tick=1000;
        auto step=[&](float head,float physical,float stick){
            in.tick+=11;++in.frame;
            in.world.x=roll(axis,up,(head+stick)*rad);
            in.world.y=cross(up,in.world.x);in.world.p=in.world.y*(-31);
            in.roomX=roll(axis,up,stick*rad);
            for(int j=0;j<2;j++){
                auto w=roll({j?68.f:-68.f,-95,h-130},up,(physical+stick)*rad);
                in.palms[j]=Frame{}.at(m.bind[j?101:130],w);
            }
            Pose p{};
            assert(solve(m.bind.data(),in,g,m.mode,p));
            for(int j=0;j<2;j++)assert(len(p.world.apply(p.arm[j].wrist)-in.palms[j].apply(m.bind[j?101:130]))<.002f);
            return p;
        };
        auto start=step(0,0,0);
        for(int i=1;i<=180;i++){
            auto p=step(65*std::sin(i*2*rad),0,0);
            assert(std::abs(turn(start.world.x,p.world.x))<.001f&&len(start.world.p-p.world.p)<.01f);
            for(int j=0;j<2;j++){
                assert(len(p.arm[j].shoulder-start.arm[j].shoulder)<.01f);
                assert(len(p.arm[j].elbow-start.arm[j].elbow)<.2f);
                if(m.mode==2)assert(len(p.foot[j]-start.foot[j])<.01f);
            }
        }
        auto snap=step(0,0,30);
        assert(std::abs(turn(start.world.x,snap.world.x)-30*rad)<.001f);
        Pose p{};
        for(int i=1;i<=145;i++){
            const float yaw=std::min(90.f,float(i));
            p=step(yaw,yaw,30);
        }
        assert(std::abs(turn(snap.world.x,p.world.x)-90*rad)<8*rad);
        // A lost player or a discontinuous teleport must not inherit elbow history.
        in.owner=2;in.tick+=400;in.roomX={0,0,0};
        assert(!solve(m.bind.data(),in,g,m.mode,p));
        in.roomX=axis;in.palms[0].p.x+=1000;
        assert(!solve(m.bind.data(),in,g,m.mode,p));
    }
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
    motionChecks(m);
    Mesh wrong;wrong.count=m.count;wrong.mode=mode;
    uint32_t offset{};assert(read(96,&offset,4));
    source[offset+2*(outfit?13854:5784)]^=1;
    assert(!prepare(wrong,read));
    Gait gait{};Shape shapeData{};
    unsigned frames=0,rejected=0,failed=0,turnFrames=0,stretchedFrames=0;float maxError=0,lowest=10000;
    V shoulder[2]{},normal[2]{};
    float shoulderShift=0,bendChange=0;
    std::ifstream f("build-current/body-view/poses.bin",std::ios::binary);assert(f);
    std::ifstream room("build-current/body-view/room.bin",std::ios::binary);assert(room);
    std::ofstream metrics("build-current/body-view/measured-"+std::to_string(outfit)+"-"+std::to_string(mode)+".csv");
    assert(metrics);
    auto begin=std::chrono::steady_clock::now();
    double record[41]{};
    while(f.read(reinterpret_cast<char*>(record),sizeof record)){
        auto vec=[&](unsigned i){return V{float(record[i]),float(record[i+1]),float(record[i+2])};};
        const V eye=vec(10);Input pose{};
        pose.frame=++frames;pose.tick=uint64_t(record[0]);pose.owner=1;
        pose.player=vec(13);pose.height=eye.z-pose.player.z;pose.down=float(record[16]);
        pose.world={vec(1),vec(4),vec(7),{eye.x,eye.y,pose.player.z}};
        pose.chest=pose.world;
        float xy[2];assert(room.read(reinterpret_cast<char*>(xy),sizeof xy));
        pose.roomX={xy[0],xy[1],0};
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
        auto output=p.world;
        if(frames+1>=615&&frames+1<=625){
            for(unsigned j=0;j<2;j++){
                const auto& arm=p.arm[j];
                V s=output.apply(arm.shoulder);
                V n=output.rotate(unit(cross(arm.elbow-arm.shoulder,arm.wrist-arm.elbow)));
                if(!turnFrames)shoulder[j]=s;
                else bendChange=std::max(bendChange,std::acos(std::clamp(dot(n,normal[j]),-1.f,1.f))/rad);
                normal[j]=n;shoulderShift=std::max(shoulderShift,len(s-shoulder[j])/3);
            }
            ++turnFrames;
        }
        metrics<<frames+1;
        auto write=[&](V v){metrics<<','<<v.x<<','<<v.y<<','<<v.z;};
        write(output.x);write(output.p-pose.player);
        for(unsigned j=0;j<2;j++){
            auto& a=p.arm[j];
            for(auto v:{a.shoulder,a.elbow,a.wrist,p.hip[j],p.foot[j]})write(output.rotate(v)+output.p-pose.player);
            write(output.rotate(unit(cross(a.elbow-a.shoulder,a.wrist-a.elbow))));
            metrics<<','<<clearance(a.elbow,a.wrist,p.hip[j],p.knee[j]);
        }
        const auto stats=measure(m,shapeData,output.undo(eye));
        if(stats.stretched)++stretchedFrames;
        assert(stats.tested>0&&stats.worst<3.6f);
        metrics<<','<<stats.stretched<<','<<stats.worst<<','<<stats.nearest<<','<<stats.front<<'\n';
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
                maxError=std::max(maxError,len(pose.chest.apply(position)-p.world.apply(shapeData.position[node])));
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
    printf("  recorded turn max shoulder %.2f cm, largest bend step %.2f degrees, frames >2x edge %u\n",shoulderShift,bendChange,stretchedFrames);
    assert(turnFrames==11&&shoulderShift<2&&bendChange<2&&stretchedFrames<15);
    assert(frames==1169&&rejected==0&&failed==0&&maxError<.02f&&lowest>-.01f);
}
}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    for(int model=0;model<2;model++)for(unsigned mode=1;mode<=2;mode++)run(model,mode);
    puts("PASS both body layouts, standing and crouched looks, physical and stick turns, reach guard, floor and skin encoding");
}
