#include "HandOnlyGeometry.h"
#include "InteractionCurl.h"
#include <fstream>
#include <stdexcept>

// Offline x86 check. Supply the original 33105 Mesh and 87378 segment table.
static void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
int main(int argc,char** argv)try{
    static_assert(sizeof(void*)==4);
    check(argc==3,"mesh and skeleton required");
    std::vector<unsigned char> mesh(949792);
    std::ifstream file(argv[1],std::ios::binary),bones(argv[2],std::ios::binary);
    check(bool(file.read(reinterpret_cast<char*>(mesh.data()),mesh.size())),"mesh size");
    std::array<ModelHandAlignment::Segment,223> segments{};
    for(auto& segment:segments){
        char row[64];check(bool(bones.read(row,64)),"segment size");
        float pos[3];memcpy(pos,row+32,12);memcpy(&segment.parent,row+56,4);
        for(int j=0;j<3;++j)segment.pivot[j]=pos[j];
    }
    CameraMath::Matrix frame{},lf{};ModelHandAlignment::V pivot{};
    check(NativeHandWeapon::Frame(segments,frame,pivot)&&ModelHandAlignment::BuildLeftFrame(segments,lf),"palm frames");
    for(bool left:{false,true})for(bool pinch:{false,true})
        check(InteractionCurl::Build(segments,223,left,true,pinch).valid,"grip and pinch");
    auto addr=[](void* p){return uint32_t(uintptr_t(p));};
    auto patch=[&](uint32_t& o){check(o<mesh.size(),"mesh offset");o+=addr(mesh.data());};
    auto h=reinterpret_cast<uint32_t*>(mesh.data());
    patch(h[21]);patch(h[22]);patch(h[24]);
    auto b=reinterpret_cast<uint32_t*>(h[22])+7*24;
    patch(b[14]);patch(b[15]);patch(b[19]);
    uint32_t model[32]{},render[16]{};
    model[25]=addr(render);render[6]=addr(h);
    using namespace HandOnlyGeometry;
    humanEnabled=false;
    check(!Prepare(model),"off switch");
    humanEnabled=true;retryAfter=0;
    auto group=reinterpret_cast<uint32_t*>(h[21])+14*16;
    ++group[4];check(!Prepare(model),"wrong draw range");--group[4];retryAfter=0;
    auto gather=reinterpret_cast<uint32_t*>(b[14]);
    auto bone=gather[5];gather[5]=0;
    check(!Prepare(model),"foreign bone");gather[5]=bone;retryAfter=0;
    auto original=mesh;
    auto plan=Prepare(model);
    check(plan&&plan->human&&plan->partCount==1&&!plan->armsReady,"human plan");
    for(unsigned i=0;i<223;++i)
        check(plan->bones[i]==(i>=129&&i<=145)&&plan->leftBones[i]==(i>=100&&i<=116),"finger selection");
    std::array<CameraMath::Matrix,223> skin;
    skin.fill(CameraMath::Rotation({0,0,0,1}));
    auto rt=skin[0],lt=skin[0];rt.m[12]=90;lt.m[12]=-90;
    check(ModelHandAlignment::Move(skin.data(),223,plan->bones,frame,rt)&&
          ModelHandAlignment::RestLeft(skin.data(),223,plan->leftBones,lf,lt),"controller alignment");
    auto rp=CameraMath::Multiply(frame,skin[130]),lp=CameraMath::Multiply(lf,skin[101]);
    for(int j=0;j<16;++j)
        check(std::abs(rp.m[j]-rt.m[j])<.001f&&std::abs(lp.m[j]-lt.m[j])<.001f,"palm missed target");
    std::array<unsigned char,16+223*64> pose{};
    uint32_t cmd[14]{};cmd[3]=addr(render);cmd[5]=addr(b);cmd[8]=addr(pose.data());
    for(bool left:{false,true}){
        Activate(addr(pose.data()),10,plan,pose.data()+16+130*64,left);
        unsigned sides[2]{};
        auto draw=[&](void* copy,void*,void*,void*,bool){
            auto g=reinterpret_cast<uint32_t*>(static_cast<uint32_t*>(copy)[6]);
            check(g[4]>=49713&&g[4]+3*g[5]<=69957,"non-hand draw");
            auto ix=reinterpret_cast<uint16_t*>(h[24]);
            for(unsigned i=g[4];i<g[4]+3*g[5];++i){
                float x;memcpy(&x,reinterpret_cast<void*>(b[15]+ix[i]*48),4);
                ++sides[x>0];
            }
        };
        for(unsigned i=0;i<15;++i){
            cmd[6]=h[21]+i*64;cmd[13]=reinterpret_cast<uint32_t*>(cmd[6])[5]<<8;
            check(DrawSelected(cmd,nullptr,nullptr,render,false,10,draw),"tagged draw escaped");
        }
        check(sides[0]==3374*3&&sides[1]==(left?3374*3:0),"wrong hand selection");
        Invalidate(addr(pose.data()));
        check(!DrawSelected(cmd,nullptr,nullptr,render,false,10,draw),"native draw intercepted");
    }
    check(mesh==original,"modified shared mesh");
    puts("PASS human hands, 3374 triangles per hand, both palms, grips, pinch, native isolation, guards and off switch");
    return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}
