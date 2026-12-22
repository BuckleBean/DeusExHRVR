// Standalone Win32 check. Run with the two archived 16-byte-per-bone skeletons.
#include "FullBodyTrace.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
namespace B=FullBodyTrace;
static_assert(sizeof(void*)==4 && B::Index==29 && DeveloperSettings::FrameTimingLog==30 && DeveloperSettings::FeatureFailureLog==31 && DeveloperSettings::Count==32);
static uint32_t ptr(const void* p){return uint32_t(uintptr_t(p));}
struct Fixture {
    unsigned char raw[223][64]{};
    uint32_t header[2]{},model[28]{},render[8]{},mesh[27]{},object[128]{},owner[160]{},list[1]{};
    uint32_t groups[25][16]{},batches[9][24]{},draw[14]{};
    struct Palette {uint32_t count{},extra[3]{};CameraMath::Matrix m[223]{};} data;
    CameraMath::Matrix animation[223]{};
    Fixture(const char* path,unsigned count){
        std::ifstream in(path,std::ios::binary);
        for(unsigned i=0;i<count;++i){
            in.read(reinterpret_cast<char*>(raw[i]+0x20),12);
            in.read(reinterpret_cast<char*>(raw[i]+0x38),4);
            data.m[i]=animation[i]=CameraMath::Rotation({0,0,0,1});
        }
        assert(in && in.peek()==EOF);
        header[0]=data.count=count;header[1]=ptr(raw);
        model[25]=ptr(render);model[26]=ptr(header);
        render[6]=ptr(mesh);mesh[0]=0x6873654d;mesh[21]=ptr(groups);mesh[22]=ptr(batches);
        mesh[25]=count==223?0x90019:0x50013;mesh[26]=count;
        list[0]=ptr(model);object[0x5c/4]=ptr(list);
        owner[0x21c/4]=ptr(object);owner[0xb0/4]=ptr(animation);
        actor[2]=ptr(owner);draw[3]=ptr(render);draw[5]=ptr(batches);draw[8]=ptr(&data);
    }
    uint32_t actor[3]{};
};
static void checkRig(const char* path,unsigned count,unsigned frame){
    Fixture g(path,count);
    auto camera=[&](B::Camera& c){c.actor=ptr(g.owner);};
    const uint64_t tick=1000ull*frame;
    assert(B::start(tick,frame,camera));
    assert(!B::start(tick+79,frame+1,camera));
    assert(B::sampling(frame)&&B::sampling(frame+1)&&!B::sampling(frame+2));
    assert(B::current().ownerCount==count && B::current().actor.rigid==0x3fff);
    assert(B::current().ownerBones==ptr(g.animation));
    const auto before=g.data;
    {
        B::ActorScope scope;
        B::actor(frame,g.actor);
        B::Skeleton capture;
        capture.begin(frame,ptr(g.model),ptr(g.animation),7,count,ptr(&g.data),true,false);
        assert(B::current().poses[0].before.valid==0x3fff);
        assert(!memcmp(&before,&g.data,sizeof(before)));
        // Stand in for the existing hand correction, between the two observations.
        g.data.m[130].m[12]+=25.f;
    }
    assert(!B::instance);
    const auto& p=B::current().poses[0];
    assert(p.complete && p.kind==3 && p.actor==ptr(g.owner));
    assert(std::abs(p.before.point[13].x+209.549f)<.01f);
    assert(std::abs(p.after.point[13].x-p.before.point[13].x-25)<.001f);
    assert(p.before.point[3].z==p.after.point[3].z);
    auto plan=std::make_shared<HandOnlyGeometry::Plan>();
    plan->render=ptr(g.render);plan->groups=ptr(g.groups);plan->partCount=1;
    plan->partBatches[0]=ptr(g.batches);plan->groupIds[0]=7;plan->triangleCounts[0]=12;
    plan->runs[0]={{2,3},{20,1}};plan->hiddenGroups[0]=4;
    HandOnlyGeometry::cached.store(plan);
    HandOnlyGeometry::Activate(ptr(&g.data),frame,plan,g.data.m[130].m);
    const auto tagged=g.data;
    unsigned calls=0,triangles=0;
    auto original=[&](void* item,void* device,void* state,void* stream,bool two){
        assert(device==g.model && state==g.groups && stream==g.batches && two);
        ++calls;triangles+=static_cast<uint32_t*>(item)[13]>>8;
    };
    auto route=[&](unsigned group){
        g.draw[6]=ptr(g.groups[group]);g.draw[13]=12u<<8;
        return B::select(g.draw,g.model,g.groups,g.batches,true,frame,original);
    };
    unsigned char device[0x154]{},state[0x5eb]{};
    uint32_t dev=ptr(device),st=ptr(state);
    memcpy(device+0x150,&st,4);state[0x5e9]=1;
    {
        B::SceneScope scope;
        state[0x5ea]=1;
        B::scene(frame,555,16,123,true,false,40,ptr(&dev));
        assert(route(7)&&calls==2&&triangles==4);
        assert(route(4)&&calls==2);
        assert(!route(2)&&calls==2);
        const auto& d=B::current().draws[0];
        assert(d.view.eye==0 && d.view.pass==16 && d.view.stereo==1 && d.witness==B::Tag::Hands);
        assert(d.selected==128 && d.suppressed==16 && d.original==4 && d.runs==2 && d.twice==148);
        state[0x5ea]=0;
        B::scene(frame,555,16,123,true,false,40,ptr(&dev));
        assert(route(7)&&calls==4&&triangles==8);
        assert(B::current().draws[1].view.eye==1);
    }
    assert(B::view.eye==-1 && !memcmp(&tagged,&g.data,sizeof(tagged)));
    g.data.m[130].m[12]+=1;
    assert(!route(7)&&B::current().draws[2].witness==B::Tag::Changed);
    HandOnlyGeometry::Invalidate(ptr(&g.data));
    assert(!route(7)&&B::current().draws[3].witness==B::Tag::Absent);
    assert(B::current().draws[3].original==128);
    HandOnlyGeometry::Hide(ptr(&g.data),frame,ptr(g.render),g.data.m[0].m);
    assert(route(7)&&calls==4&&B::current().draws[4].witness==B::Tag::Hidden);
    assert(B::tag(ptr(&g.data),ptr(g.render),frame+2)==B::Tag::Stale);
    HandOnlyGeometry::Invalidate(ptr(&g.data));HandOnlyGeometry::cached.store({});
    g.data.m[5].m[12]=std::numeric_limits<float>::quiet_NaN();
    B::Motion bad{};
    B::motion(bad,B::models[0],ptr(g.data.m),true);
    assert(bad.valid==(0x3fff^8));
    assert(!B::identify(B::models[0],1));
    assert(B::part(3,2,64,25)==0x80000000u);
    for(unsigned i=0;i<250;++i)route(7);
    assert(B::current().groups==B::MaxDraws && B::current().lost);
    B::Sample s{};
    assert(!B::take(s,tick+249)&&B::take(s,tick+250)&&s.camera.frame==frame);
    assert(!B::sampling(frame)&&!B::take(s,tick+251));
    FILE* file{};
    assert(!tmpfile_s(&file)&&file);
    B::write(file,s);
    rewind(file);
    char bytes[16384]{};
    assert(fread(bytes,1,sizeof(bytes)-1,file)>0);
    assert(strstr(bytes,"pre=3fff,3fff")&&strstr(bytes,"post=3fff,3fff"));
    assert(strstr(bytes,"pass=16 eye=0")&&strstr(bytes,"pass=16 eye=1"));
    assert(strstr(bytes,"original=4 selected=80 suppressed=10 twice=94"));
    assert(!fclose(file));
    std::cout<<"PASS "<<count<<" bones, actor and skin origins, preserved hands, draw routes, stereo, invalidation and limits\n";
}
int main(int argc,char** argv){
    assert(argc==3);
    assert(!wcscmp(DeveloperSettings::Diagnostics[B::Index].key,L"FullBodyLog"));
    const auto ini=std::filesystem::absolute(L"full-body-check-"+std::to_wstring(GetCurrentProcessId())+L".ini");
    assert(!std::filesystem::exists(ini));
    auto bits=DeveloperSettings::Read(ini.c_str());
    assert(!(bits&B::Bit));
    assert(DeveloperSettings::Save(ini.wstring(),B::Bit,B::Bit));
    assert(DeveloperSettings::Read(ini.c_str())==(bits|B::Bit));
    assert(DeveloperSettings::Save(ini.wstring(),B::Bit,0));
    assert(DeveloperSettings::Read(ini.c_str())==bits);
    assert(std::filesystem::remove(ini));
    const auto empty=[](B::Camera&){};
    assert(!B::enabled&&!B::start(0,0,empty));
    B::configure(true);
    checkRig(argv[1],223,10);checkRig(argv[2],162,20);
    B::Sample s;
    for(unsigned i=0;i<B::Capacity;++i)assert(B::start(30000+100*i,40+i,empty));
    assert(!B::start(40000,100,empty));
    B::configure(false);
    assert(!B::sampling(40+B::Capacity-1));
    while(B::take(s,0)){}
    B::configure(true);
    for(unsigned i=B::issued;i<B::Limit;++i){
        assert(B::start(50000+100*i,i,empty));
        if(i+1!=B::Limit)assert(B::take(s,50300+100*i));
    }
    assert(!B::start(300000,B::Limit,empty));
    B::configure(false);
    B::flush();
    assert((LogState::recorded&B::Bit)&&(LogState::full&B::Bit)&&!(LogState::errors&B::Bit));
    assert(!B::enabled && !(LogState::recorded&~B::Bit));
    std::cout<<"PASS independent default off, bounded queue, switch off, worker drain, recording and full status\n";
}
