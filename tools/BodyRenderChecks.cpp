// Win32 standalone, archived local mesh and skeleton fixtures only.
// Exercise admission, buffer creation and both kinds of renderer dispatch on D3D11 WARP.
#include "BodyRender.h"
#include "ModelHandAlignment.h"
#include <fstream>
#include <iterator>
#include <cstdio>
#include <cassert>
#include <filesystem>
using namespace BodyView;
namespace Trace=FullBodyTrace;
static unsigned ptr(const void* p){return unsigned(uintptr_t(p));}
static void checkViewAxes(){
    Transport::Pose reference{{0,0,0,1},{}},head=reference;
    for(float stick:{-150.f,0.f,30.f,120.f}){
        auto x=roll({1,0,0},{0,0,1},stick*rad);
        CameraMath::Matrix base{{-x.x,-x.y,0,0, 0,0,-1,0, x.y,-x.x,0,0, 0,0,0,1}};
        for(float yaw:{-80.f,0.f,45.f,95.f})for(float pitch:{0.f,60.f,89.f,94.f}){
            float y=yaw*.5f*rad,a=-pitch*.5f*rad;
            head.orientation=CameraMath::Multiply(Transport::Quaternion{0,std::sin(y),0,std::cos(y)},{std::sin(a),0,0,std::cos(a)});
            auto eye=CameraMath::HeadWorld(base,reference,head,300);
            Input in{};
            viewAxes(in,base,eye,reference,head);
            assert(in.world.rigid()&&len(in.roomX-x)<.001f);
            assert(std::abs(turn(x,in.world.x)-yaw*rad)<.001f);
        }
    }
    puts("PASS virtual heading preserved through 64 physical look and stick combinations including vertical");
}
static __declspec(naked) void afterGroup(){
    __asm {
        mov eax,edx
        add esp,96
        pop esi
        ret
    }
}
static __declspec(naked) unsigned __cdecl gate(unsigned instance,unsigned index,unsigned group,unsigned pose,unsigned mask){
    __asm {
        push esi
        sub esp,96
        mov esi,[esp+104]
        mov eax,[esp+108]
        mov [esp+16],eax
        mov eax,[esp+112]
        mov [esp+80],eax
        mov eax,[esp+116]
        mov [esp+84],eax
        mov edx,[esp+120]
        jmp groupHook
    }
}
struct Fixture {
    uint8_t raw[223][64]{};
    unsigned list[2]{},model[28]{},render[18]{},instance[24]{},player[160]{};
    unsigned live[25][4]{},source[25][4]{};
    struct Data {unsigned head[4];CameraMath::Matrix m[223];} data{};
    Bytes blob;
    std::shared_ptr<const Plan> plan;
    Fixture(bool shirt,bool human=false){
        std::ifstream mesh(human?"build-current/human-hands/mesh.bin":shirt?"2026-10-18-hand-models/mesh-10233.bin":"2026-10-15-hand-mesh-diagnostic/mesh-fixture.bin",std::ios::binary);
        blob.assign(std::istreambuf_iterator<char>(mesh),{});
        assert(blob.size()>100000);
        auto h=reinterpret_cast<unsigned*>(blob.data());
        for(int i:{21,22,24})h[i]+=ptr(h);
        for(unsigned j=0;j<(h[25]>>16);j++)for(int k:{14,15,19})
            reinterpret_cast<unsigned*>(h[22]+96*j)[k]+=ptr(h);
        std::ifstream sk(human?"build-current/human-hands/joints.bin":shirt?"2026-10-18-hand-models/skeleton-87362.bin":"2026-10-16-model-alignment/skeleton.bin",std::ios::binary);
        for(unsigned i=0;i<h[26];i++){
            sk.read(reinterpret_cast<char*>(raw[i]+0x20),12);
            sk.read(reinterpret_cast<char*>(raw[i]+0x38),4);
            data.m[i]=CameraMath::Rotation({0,0,0,1});
        }
        assert(sk);data.head[0]=list[0]=h[26];list[1]=ptr(raw);
        model[25]=ptr(render);model[26]=ptr(list);render[6]=ptr(h);render[15]=ptr(source);
        instance[1]=ptr(render);instance[9]=ptr(live);
        for(unsigned j=0;j<(h[25]&65535);j++){
            bool fp=reinterpret_cast<unsigned*>(h[21]+64*j)[8]==1;
            source[j][2]=fp?0xfffffdff:0xffffffff;live[j][2]=fp?source[j][2]:0;
        }
        player[0x228/4]=2;
        plan=HandOnlyGeometry::Prepare(model);assert(plan);
        assert(ModelFilter::history.possible(plan->render));
        data.m[101].m[12]=-48;data.m[130].m[12]=48;
    }
};
static void checkSleeveBends(const Mesh& m,Input in){
    // Recreate palms turning out and up as in the two-eye prologue capture.
    // The open wrist can remain covered even as the whole sleeve folds flat.
    for(int j=0;j<2;j++)in.palms[j]=Frame{};
    Gait gait{};Pose p{};
    assert(solve(m.bind.data(),in,gait,m.mode,p));
    for(int direction=0;direction<8;direction++){
        for(int j=0;j<2;j++){
            int h=j?101:130;
            auto& arm=p.arm[j];
            auto shaft=unit(arm.wrist-arm.elbow);
            auto axis=roll(basis(shaft,{0,0,1}).z,shaft,direction*45*rad);
            p.bone[h]=rotateAbout(p.bone[h-1],axis,60*rad).at(m.bind[h],arm.wrist);
        }
        Shape s{};assert(shape(m,in,p,s));
        for(int j=0;j<2;j++){
            auto shaft=unit(p.arm[j].wrist-p.arm[j].elbow);
            for(const auto& ring:m.section[j])for(int k=0;k<16;k++){
                const V d=ring.point[k].sample(s.position)-ring.point[k+16].sample(s.position);
                assert(ring.diameter[k]>0);
                assert(len(cross(d,shaft))>.72f*ring.diameter[k]);
            }
            auto cloth=measureCuff(m.cuff[j],s.position);
            assert(!cloth.over60&&!cloth.underHalf);
        }
    }
}
static void exercise(bool shirt,unsigned style,ID3D11DeviceContext* context,bool human=false){
    Fixture f(shirt,human);
    assert(f.plan->human==human);
    if(human){
        // A recycled model, render and mesh address must not reuse the human
        // selector when the layout changes, even with the same bone count.
        auto header=reinterpret_cast<unsigned*>(f.blob.data());
        header[25]=0x90019;
        assert(!HandOnlyGeometry::Prepare(f.model));
        header[25]=0x8000f;
        HandOnlyGeometry::retryAfter=0;
        assert(HandOnlyGeometry::Prepare(f.model)==f.plan);
    }
    const auto palette=ptr(&f.data);
    Input in{};in.owner=ptr(f.player);in.frame=54;in.tick=17000;in.height=555;
    in.motionSeconds=17;
    ready=true;mode=style;
    BandHud::draws={};
    std::array<ModelHandAlignment::Segment,223> skeleton{};
    for(unsigned i=0;i<f.plan->boneCount;i++){
        float offset[3];memcpy(offset,f.raw[i]+0x20,12);
        for(int k=0;k<3;k++)skeleton[i].pivot[k]=offset[k];
        memcpy(&skeleton[i].parent,f.raw[i]+0x38,4);
    }
    CameraMath::Matrix rightGrip{},leftGrip{};
    assert(ModelHandAlignment::BuildRightFrame(skeleton,rightGrip,f.plan->boneCount));
    assert(ModelHandAlignment::BuildLeftFrame(skeleton,leftGrip,f.plan->boneCount));
    const BandHud::Grips grips{skinFrame(rightGrip),skinFrame(leftGrip)};
    unsigned object[128]{},list[]{ptr(f.model)};
    object[0x5c/4]=ptr(list);f.player[0x21c/4]=ptr(object);
    f.player[0xb0/4]=ptr(f.data.m);
    auto camera=[&](Trace::Camera& c){c.actor=in.owner;c.scale=300;c.nativeSprint=style==2;};
    assert(!Trace::start(5000,54,camera));
    Trace::configure(true);
    // A brief twist outside the two sampled frames must survive until the
    // next observation. No edge traversal or log entry for these two poses.
    for(unsigned frame:{52u,53u}){
        Input earlier=in;earlier.frame=52;earlier.tick-=11;
        earlier.motionSeconds-=.007*(54-frame);
        BodyObservation observation(earlier,palette,style,f.plan->boneCount);
        assert(!observation.active);
        Pose p{};Mesh m{};m.mode=style;
        p.arm[0].elbow={1,0,0};
        p.arm[0].shoulder.x=frame==52?-3.f:0.f;
        p.arm[0].wrist={1,frame==52?1.f:-1.f,0};
        observeShape(observation,earlier,p,m,Shape{});
    }
    assert(Trace::start(GetTickCount64()-1000,54,camera));
    assert(Trace::current().ownerCount==f.plan->boneCount);
    HandOnlyGeometry::Activate(palette,54,f.plan,f.data.m[130].m,true);
    Actor actor(in.owner);
    auto submit=[&]{activate(in,ptr(f.model),*f.plan,palette,f.data.m,grips);};
    if(human){
        assert(Trace::current().ownerLayout==0x8000f);
        humanEnabled=false;submit();assert(!actor.ticket);humanEnabled=true;
    }
    // The whole palette must survive a private wrist draw unchanged.
    for(int h:{100,129})for(int i:{3,7,11,15})f.data.m[h].m[i]=float(10*h+i);
    const auto before=f.data;
    f.player[0x228/4]=1;submit();assert(!actor.ticket);
    assert(!std::memcmp(&before,&f.data,sizeof before));
    f.player[0x228/4]=2;submit();assert(actor.ticket);
    auto& sample=Trace::current();
    assert(sample.bodyCount==2&&sample.bodies[0].stage==Trace::Stage::Flags);
    auto& observation=sample.bodies[1];
    assert(observation.stage==Trace::Stage::Ready&&observation.mode==style&&observation.tested>0);
    assert(observation.steps==2&&observation.sameFrameSteps==1&&observation.peakBend[0]>179);
    assert(observation.peakShoulder[0]>=3&&sample.camera.nativeSprint==(style==2));
    assert(observation.stretch>1&&observation.height==555&&observation.frame==54);
    assert(observation.elbow.count&&observation.wristBand.count);
    assert(observation.elbow.count+observation.wristBand.count+observation.other.count==observation.tested);
    assert(observation.elbow.rms>0&&observation.wristBand.rms>0);
    for(int j=0;j<2;j++){
        assert(observation.middle[j].count&&observation.middle[j].rms>0);
        assert(observation.offset[j]>=0&&observation.width[j]>.5f&&observation.width[j]<1.5f);
        assert(observation.narrowest[j]>.5f&&observation.narrowest[j]<=observation.width[j]);
        if(human){
            const auto& cuff=observation.cuff[j];
            assert(cuff.panels>30&&cuff.pairs>20&&cuff.minimum>0&&cuff.crease>=0);
            assert(observation.narrowest[j]>.8f);
            continue;
        }
        assert(observation.tipOffset[j]>=0&&observation.tipOffset[j]<4);
        assert(std::abs(observation.tipSlide[j])<(shirt?2.f:17.f));
        assert(observation.jointSpan[j]<.01f);
        assert(std::abs(observation.flex[j])<=180&&std::abs(observation.across[j])<=90);
        assert(observation.shaftLength[j]>70&&observation.shaftLength[j]<110);
        assert(observation.quietElbow[j]>=0);
        assert(observation.wristShare[j]>0&&observation.wristShare[j]<=180);
        assert(std::abs(observation.wristShare[j]-observation.wrist[j])<.05f);
        assert(observation.ridgeError[j]<.05f);
        assert(observation.rimHeight[j]>=0&&observation.rimHeight[j]<2);
        assert(observation.guideStep[j]>=0&&observation.guideStep[j]<=180);
        assert(observation.seamSpan[j]>18.9f&&observation.seamSpan[j]<19.8f);
        assert(observation.jointStrain[j]<.001f);
        assert(shirt?observation.cuffSetback[j]==0:observation.cuffSetback[j]>0);
        assert(observation.knuckleBend[j]>0&&observation.knuckleBend[j]<=180);
        assert((observation.edgeDistance[j]>0)==(style==1));
        assert(observation.edgeDistance[j]<500&&observation.edgeGaze[j]<=180);
        assert(std::isfinite(observation.elbowArc[j]));
        auto& cuff=observation.cuff[j];
        assert(cuff.panels==(shirt?117u:74u)&&cuff.pairs==(shirt?135u:92u));
        assert(std::abs(observation.elbowGuide[j])<=59.f&&std::abs(observation.elbowSwivel[j])<=180.f);
        // The preceding synthetic elbows are at the origin and {1,0,0}.
        // Check the actual body-space displacement to the first full pose.
        auto e=observation.joint[j][1],o=observation.origin;
        V elbow{e.x-o.x,e.y-o.y,e.z-o.z};
        assert(std::abs(observation.peakElbow[j]-len(elbow-V{j?0.f:1.f,0,0}))<.01f);
        assert(cuff.minimum>0&&cuff.maximum>=cuff.minimum);
        assert(cuff.crease>=0&&cuff.crease<=180);
        assert((cuff.minimum<.50f)==(cuff.underHalf>0));
        assert((cuff.crease>60)==(cuff.over60>0));
    }
    assert(observation.drop[0]>0&&std::abs(observation.give[0])<=15.01f&&std::abs(observation.relief[0])<=54.01f);
    assert(observation.wrist[0]>0&&std::abs(observation.roll[0])<=180.01f);
    assert((observation.knee[0]>0)==(style==2));
    assert(observation.nearTorso>0);
    auto& packet=*actor.ticket;
    auto& m=packet.resource->mesh;
    assert(!BandHud::draws.seenPose); // admitted but no hand draw yet
    assert(m.human==human);
    if(human){
        assert(!packet.cuffs.mode&&m.handSource.size()==5720*48&&m.hands()==14&&m.ng==15);
        assert(!m.part[12].count&&!m.part[13].count&&!m.part[14].count);
        assert(m.part[4].count&&m.part[11].count);
        assert(m.indices.size()==3*(style==2?7223u:2600u));
        for(auto index:m.batch[m.part[11].batch].nodes)assert(std::abs(m.nodes[index].rest.x)<190);
        assert(m.part[9].count==(style==2?2265u:0u));
        checkSleeveBends(m,in);
        f.live[13][2]=0;
        assert(!masksFor(packet,ptr(f.instance))&&!packet.instance);
        assert(sample.humanCount==4&&std::string(sample.humanEvents[3].status)=="activeMask");
        f.live[13][2]=f.source[13][2];
    }else assert(packet.cuffs.mode==style&&packet.cuffs.bones==m.count);
    assert(!std::memcmp(&before,&f.data,sizeof before));
    if(!human)assert(m.ridges[0].size()==712&&m.ridges[1].size()==706);
    D3D11_BUFFER_DESC readDesc{};packet.vertices->GetDesc(&readDesc);
    assert(observation.prepareUs>0&&observation.vertexBytes==readDesc.ByteWidth);
    readDesc.Usage=D3D11_USAGE_STAGING;readDesc.BindFlags=0;
    readDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    Buffer copy;assert(SUCCEEDED(packet.resource->device->CreateBuffer(&readDesc,nullptr,&copy)));
    context->CopyResource(copy.Get(),packet.vertices.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    assert(SUCCEEDED(context->Map(copy.Get(),0,D3D11_MAP_READ,0,&map)));
    if(human){
        // The original batch also contains native sleeves. Only the skin
        // behind the palm may change. Compare all other bytes with the mesh.
        assert(readDesc.ByteWidth==packet.handBase*48+m.handSource.size());
        const auto data=static_cast<const uint8_t*>(map.pData)+48*packet.handBase;
        const auto batch7=reinterpret_cast<const unsigned*>(m.batches+7*96);
        const auto source=reinterpret_cast<const uint8_t*>(batch7[15]);
        const auto bones=reinterpret_cast<const unsigned*>(batch7[14]);
        std::vector<bool> moved(5720);
        for(int j=0;j<2;j++){
            const int h=j?101:130;
            assert(m.ridges[j].size()==87);
            const V axis=unit(m.bind[h]-m.bind[h-2]);
            const auto palm=skinFrame(f.data.m[h]);
            const auto e=observation.joint[j][1];
            const V line=palm.local(unit(palm.apply(m.bind[h])-V{e.x,e.y,e.z}));
            const HumanWrist arc(axis,line);
            for(unsigned i:m.ridges[j]){
                assert(i<5720&&!moved[i]);moved[i]=true;
                const auto v=data+i*48;auto orig=source+i*48;
                V pos,actual,n;
                std::memcpy(&pos,orig,12);std::memcpy(&actual,v,12);std::memcpy(&n,v+16,12);
                const V delta=pos-m.bind[h];
                const float z=-dot(delta,axis);
                assert(z>0&&z<20&&std::abs(len(n)-1)<.002f);
                const V fitted=arc.inset(delta);
                assert(len(actual-m.bind[h]-arc.section(-dot(fitted,axis)).apply(fitted))<.01f);
                assert(!std::memcmp(orig+28,v+28,4)&&!std::memcmp(orig+36,v+36,4));
                for(unsigned k=0;k<4;k++)if(v[28+k])assert(bones[v[32+k]]==unsigned(h));
            }
        }
        for(unsigned i=0;i<5720;i++)if(!moved[i])assert(!std::memcmp(source+i*48,data+i*48,48));
        // Test the final uploaded sleeve, including cloth relaxation. Its
        // leading edge should sit between the hand opening and palm pivot.
        const unsigned ba=m.part[4].batch;
        const auto& batch=m.batch[ba];
        for(int h:{101,130}){
            const auto palm=skinFrame(f.data.m[h]);
            const auto axis=unit(m.bind[h]-m.bind[h-2]);
            float tip=-1000;
            for(size_t k=0;k<batch.nodes.size();++k){
                if(len(m.nodes[batch.nodes[k]].rest-m.bind[h])>=35)continue;
                V pos;
                size_t offset=(packet.base[ba]+k)*batch.stride;
                assert(offset+sizeof pos<=readDesc.ByteWidth);
                std::memcpy(&pos,static_cast<const uint8_t*>(map.pData)+offset,sizeof pos);
                auto local=palm.undo(skinFrame(f.data.m[15]).apply(pos));
                tip=std::max(tip,dot(local-m.bind[h],axis));
            }
            assert(tip>-15.f&&tip<0.f);
        }
    }else{
        const auto data=static_cast<const uint8_t*>(map.pData)+52*packet.handBase;
        assert(readDesc.ByteWidth==packet.handBase*52+m.handSource.size());
        std::vector<bool> turned(m.handSource.size()/52);
        for(int j=0;j<2;j++){
            const int h=j?101:130;
            const auto palm=skinFrame(f.data.m[h]);
            const V from=unit(m.bind[h]-m.bind[h-2]);
            const auto e=observation.joint[j][1];
            const V at=palm.apply(m.bind[h]),axis=unit(at-V{e.x,e.y,e.z});
            // Every metal vertex must keep the same position relative to the HUD
            // cylinder after the private vertex buffer is skinned by the game.
            const auto c=ModelWristHud::Measured(j!=0);
            auto v=[](CameraMath::Vector a)->V{return {a.x,a.y,a.z};};
            const Frame rest{v(c.back),v(c.across),v(c.up),v(c.center)};
            for(unsigned i:m.ridges[j]){
                V p0,p1;
                std::memcpy(&p0,m.handSource.data()+52*i,12);
                std::memcpy(&p1,data+52*i,12);
                const auto v0=p0-m.bind[h],v1=palm.apply(p1)-at;
                assert(std::abs(len(v0)-len(v1))<.02f);
                assert(std::abs(dot(from,v0)-dot(axis,v1))<.02f);
                assert(!std::memcmp(m.handSource.data()+52*i+28,data+52*i+28,16));
                const auto local=rest.undo(grips[j].undo(p0-from*wristAdvance));
                assert(len(packet.cuffs.band[j].apply(local)-palm.apply(p1))<.002f);
                turned[i]=true;
            }
        }
        for(unsigned i=0;i<turned.size();i++)if(!turned[i])
            assert(!std::memcmp(m.handSource.data()+52*i,data+52*i,52));
    }
    context->Unmap(copy.Get(),0);
    auto right=skinFrame(f.data.m[130]).apply(m.bind[130]);
    auto got=observation.joint[0][2];
    assert(len(right-V{got.x,got.y,got.z})<.01f);
    unsigned first=human?4:shirt?2:1;
    auto attempt=[&](unsigned id,unsigned pose,unsigned mask=0u){return gate(ptr(f.instance),id,m.groups+id*64,pose,mask);};
    assert(!attempt(first,palette+4)&&!packet.submitted);
    assert(attempt(first,palette,7)==7&&!packet.submitted);
    for(unsigned i=0;i<m.ng;i++)assert(attempt(i,palette)==(m.part[i].count?0xfffffdff:0));
    assert(packet.submitted);
    if(human){
        assert(sample.humanCount==5);
        const auto& e=sample.humanEvents;
        assert(std::string(e[0].status)=="disabled"&&e[1].flags==1&&e[2].flags==2);
        assert(e[3].group==13&&std::string(e[4].status)=="admitted"&&e[4].group==14);
    }
    // A terminal may build nine matching views across the prior Present.
    // Each view must reach admission without consuming another queue slot.
    const std::weak_ptr<Packet> prepared=actor.hold;
    const auto used=std::count_if(queued.begin(),queued.end(),[](const auto& q){return bool(q);});
    const auto active=submitting;
    for(unsigned view=1;view<9;++view){
        Actor next(in.owner,true);
        assert(!next.reuseDevice(prepared,palette+4,ptr(f.instance),54));
        assert(!next.reuseDevice(prepared,palette,ptr(f.instance)+4,54));
        assert(!next.reuseDevice(prepared,palette,ptr(f.instance),56));
        assert(next.reuseDevice(prepared,palette,ptr(f.instance),view<3?54:55));
        assert(next.ticket==&packet&&submitting==active+1&&attempt(first,palette)==0xfffffdff);
        assert(!next.reuseDevice(prepared,palette,ptr(f.instance),55));
    }
    assert(currentActor==&actor&&submitting==active);
    assert(used==std::count_if(queued.begin(),queued.end(),[](const auto& q){return bool(q);}));
    {Actor native(in.owner);assert(!native.reuseDevice(prepared,palette,ptr(f.instance),54));}
    unsigned draws=0,triangles=0;
    unsigned cmd[14]{};cmd[3]=m.render;cmd[8]=palette;
    auto emit=[&](void* temp,void*,void*,void*,bool two){
        assert(two);
        auto dc=static_cast<unsigned*>(temp);
        auto idx=reinterpret_cast<Binding*>(reinterpret_cast<unsigned*>(dc[3])[14]);
        auto vb=reinterpret_cast<Binding*>(reinterpret_cast<unsigned*>(dc[5])[16]);
        auto g=reinterpret_cast<unsigned*>(dc[6]);
        assert(idx->handle()==packet.resource->indices.Get()&&idx->indexOffset==0);
        assert(vb->handle()==packet.vertices.Get()&&g[5]==dc[13]>>8);
        assert((g[4]+3*g[5])<=m.indices.size());
        unsigned size=vb->stride(),offset=vb->offset();ID3D11Buffer* handle=vb->handle();
        context->IASetVertexBuffers(0,1,&handle,&size,&offset);
        context->IASetIndexBuffer(idx->handle(),DXGI_FORMAT_R16_UINT,0);
        D3D11_BUFFER_DESC desc{};handle->GetDesc(&desc);
        for(unsigned j=g[4];j<g[4]+3*g[5];j++)assert((vb->baseVertex()+m.indices[j]+1)*size<=desc.ByteWidth);
        triangles+=g[5];++draws;
    };
    auto drawFrame=[&](uint64_t frame){
        assert(!ModelFilter::unrelated(cmd,false));
        return draw(cmd,context,context,context,true,frame,emit);
    };
    Trace::SceneScope scope;
    unsigned char device[0x154]{},state[0x5eb]{};
    unsigned dev=ptr(device),st=ptr(state);
    memcpy(device+0x150,&st,4);state[0x5e9]=1;
    for(unsigned frame:{54u,55u}){
        state[0x5ea]=frame==54;
        Trace::scene(frame,501,16,200,true,false,40,ptr(&dev));
        unsigned mask=0;
        for(unsigned j=0;j<m.ng;j++)if(m.part[j].count){
            cmd[5]=m.batches+96*m.part[j].batch;cmd[6]=m.groups+64*j;cmd[13]=m.original[j]<<8;
            assert(drawFrame(frame));mask|=1u<<j;
            assert(BandHud::draws.seenFrame!=frame); // torso cannot set wrist pose
            assert(f.live[j][2]==0&&f.render[14]==0);
        }
        unsigned handMask=0;
        for(unsigned j=m.hands();j<m.hands()+(human?1:2);j++){
            cmd[5]=m.batches+96*m.batchOf[j];cmd[6]=m.groups+64*j;cmd[13]=m.original[j]<<8;
            unsigned count=0;
            auto handDraw=[&](void* item,void*,void*,void*,bool two){
                const auto words=static_cast<unsigned*>(item);
                assert(two&&words[3]==m.render&&words[8]==palette);
                const auto vb=reinterpret_cast<Binding*>(reinterpret_cast<unsigned*>(words[5])[16]);
                assert(vb->handle()==packet.vertices.Get()&&vb->baseVertex()==packet.handBase&&vb->stride()==(human?48:52));
                const auto group=reinterpret_cast<unsigned*>(words[6]);
                assert(group[5]==words[13]>>8);
                count+=group[5];
            };
            if(human){
                assert(draw(cmd,context,context,context,true,frame,handDraw,200));
                assert(count==6748&&!BandHud::draws.current(frame,200,style));
                handMask|=1u<<j;
                continue;
            }
            assert(draw(cmd,context,context,context,true,frame,handDraw,200));
            const auto* selected=BandHud::draws.current(frame,200,style);
            assert(selected&&selected->bones==m.count&&BandHud::draws.seenFrame==frame);
            assert(count==m.original[j]);handMask|=1u<<j;
        }
        cmd[5]=m.batches+96*m.part[first].batch;cmd[6]=m.groups+64*first;cmd[13]=m.original[first]<<8;
        auto& delivered=sample.draws[frame-54];
        assert(delivered.wristGroups==handMask);
        assert(delivered.view.eye==int(frame-54)&&delivered.bodyFrame==54);
        assert(delivered.bodyGroups==mask&&delivered.bodyTriangles*3==m.indices.size());
        assert(!delivered.bodySkipped&&delivered.palette==palette);
    }
    assert(triangles*3==2*m.indices.size());
    if(!shirt&&!human){
        // The jacket and lining share a batch. Both must survive in + Arms
        // as well as + Body, including a combined command from the engine.
        assert(m.part[1].count&&m.part[2].count);
        cmd[5]=m.batches;cmd[6]=m.groups+64;cmd[13]=(m.original[1]+m.original[2])<<8;
        const auto prior=draws,priorTriangles=triangles;
        const auto rejected=refused.load();
        assert(drawFrame(55)&&draws==prior+2);
        assert(triangles==priorTriangles+m.part[1].count+m.part[2].count);
        assert(refused.load()==rejected);
    }
    if(human){
        HandOnlyGeometry::Activate(palette,54,f.plan,f.data.m[130].m,false);
        const auto beforeMissing=draws;
        assert(drawFrame(55)&&draws==beforeMissing); // lost left hand
        HandOnlyGeometry::Activate(palette,54,f.plan,f.data.m[130].m,true);
    }
    const auto priorRefused=refused.load();
    unsigned prior=draws;
    assert(drawFrame(56)&&draws==prior);
    assert(!BandHud::draws.current(57,200,style)); // rejected draws cannot extend the HUD fit
    f.data.m[130].m[12]++;
    assert(drawFrame(55)&&draws==prior);
    assert(sample.drawCount==3&&sample.draws[sample.drawCount-1].bodySkipped&&
           !sample.draws[sample.drawCount-1].bodyTriangles);
    assert(!sample.lost&&!sample.unknown);
    invalidate(palette);assert(!drawFrame(55));
    {Actor retired(in.owner,true);assert(!retired.reuseDevice(prepared,palette,ptr(f.instance),55));}
    assert(refused.load()==priorRefused+2);
    const auto off=f.data;
    mode=0;submit();assert(!actor.ticket);
    assert(!BandHud::draws.current(55,200,0));
    assert(!std::memcmp(&off,&f.data,sizeof off));
    Trace::configure(false);
    // The game can recycle the same palette through several switches to
    // cover or a conversation. Native views must never inherit a VR ticket.
    mode=style;
    for(unsigned cycle=0;cycle<4;cycle++){
        ++in.frame;in.tick+=10;in.motionSeconds+=.01;
        invalidate(palette);HandOnlyGeometry::Invalidate(palette);
        f.player[0x228/4]=1;
        submit();assert(!actor.ticket&&!drawFrame(in.frame));
        f.player[0x228/4]=2;
        HandOnlyGeometry::Activate(palette,in.frame,f.plan,f.data.m[130].m,true);
        submit();assert(actor.ticket&&actor.ticket->frame==in.frame);
        invalidate(palette);HandOnlyGeometry::Invalidate(palette);
        assert(!actor.ticket&&!drawFrame(in.frame));
        assert(!std::memcmp(&off,&f.data,sizeof off));
    }
    const auto root=std::filesystem::current_path();
    std::filesystem::current_path("build-current/body-view");
    Trace::flush();
    std::filesystem::current_path(root);
    assert(!Trace::size&&!Trace::sampling(54)&&!(LogState::errors&Trace::Bit));
    printf("PASS %s mode %u, %u private WARP buffer draws, both eyes, age, camera and stale palette guards\n",
           human?"human":shirt?"shirt":"coat",style,draws);
}
int main(){
    checkViewAxes();
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx);
    assert(SUCCEEDED(hr));setDevice(device.Get());
    resumeGroup=reinterpret_cast<void*>(&afterGroup);
    for(bool shirt:{false,true})for(unsigned k:{1,2})exercise(shirt,k,ctx.Get());
    for(unsigned k:{1,2})exercise(false,k,ctx.Get(),true);
    exercise(false,2,ctx.Get()); // Same bone count, different outfit after surgery.
    setDevice(nullptr);
    assert(Trace::issued==7&&Trace::contention==0);
}
