#pragma once
#include "BodyGeometry.h"
#include "BodyWristHud.h"
#include "HandOnlyGeometry.h"
#include "FullBodyTrace.h"
#include "SlowFrame.h"
#include "CameraMath.h"
#include <atomic>
#include <chrono>

#include <memory>
#include <mutex>
#include <d3d11.h>
#include <wrl/client.h>
#include <MinHook.h>

// DXHRDC 2.0.66.0. Keep the game's palette intact. The private hand
// stream repositions just the wrist band relative to the tracked palm.
// Admission happens while the player actor is being submitted. Draws can arrive
// on a different thread and in the following frame, so keep the actual resources
// with the palette ticket, never in a global "current eye" buffer.
namespace BodyView {
inline std::atomic<unsigned> mode{};
inline bool humanEnabled=true; // BodyViewHuman, independent of tracked human hands
#if defined(_M_IX86)
using Microsoft::WRL::ComPtr;
using Buffer=ComPtr<ID3D11Buffer>;
using Plan=HandOnlyGeometry::Plan;
struct Resource {
    Mesh mesh;
    ComPtr<ID3D11Device> device;
    Buffer indices;
};
struct Packet {
    BandHud::Pair cuffs;
    std::shared_ptr<Resource> resource;
    Buffer vertices;
    unsigned handBase{},actorFlags{};
    unsigned base[9]{},masks[25]{};
    uint64_t frame{};
    uintptr_t palette{},instance{};
    std::atomic<bool> submitted{};
};
inline std::atomic<bool> ready{};
inline std::mutex poseGuard,queueGuard;
inline std::shared_ptr<Resource> cachedResource;
inline ComPtr<ID3D11Device> gameDevice;
inline std::array<std::shared_ptr<Packet>,8> queued{};
inline Gait gait;
inline uint64_t nextAttempt{};
inline std::atomic<unsigned> submitted{},drawn{},fallback{},refused{};
inline void setDevice(ID3D11Device* device){
    std::lock_guard lock(poseGuard);
    if(device!=gameDevice.Get()){cachedResource.reset();gameDevice=device;}
}
inline bool immutable(ID3D11Device* device,Buffer& buffer,UINT type,const void* data,size_t size){
    if(!device||!data||!size||size>1600000)return false;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=UINT(size);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=type;
    D3D11_SUBRESOURCE_DATA initial{};initial.pSysMem=data;
    return SUCCEEDED(device->CreateBuffer(&desc,&initial,&buffer))&&buffer;
}
inline std::shared_ptr<Resource> resource(uintptr_t model,const Plan& plan,unsigned selection){
    uint32_t list{},header[2]{};
    if(!HandMeshDiagnostic::Read(model+0x68,&list,4)||!HandMeshDiagnostic::Read(list,header,sizeof header)||
       header[0]!=plan.boneCount||!header[1]||!gameDevice)return {};
    if(cachedResource){
        auto& m=cachedResource->mesh;
        if(m.human==plan.human&&m.mode==selection&&m.model==model&&m.render==plan.render&&m.mesh==plan.mesh&&
           m.groups==plan.groups&&m.table==header[1]&&m.count==plan.boneCount)return cachedResource;
    }
    if(GetTickCount64()<nextAttempt)return {};
    nextAttempt=GetTickCount64()+1000;
    auto r=std::make_shared<Resource>();auto& m=r->mesh;
    r->device=gameDevice;m.model=model;m.mesh=plan.mesh;m.render=plan.render;m.count=plan.boneCount;
    m.table=header[1];m.mode=selection;
    if(m.count!=162&&m.count!=223)return {};
    uint8_t raw[223][64];
    if(!HandOnlyGeometry::ReadBlock(m.table,raw,m.count*64))return {};
    for(unsigned i=0;i<m.count;i++){
        unsigned parent{};
        std::memcpy(&parent,raw[i]+0x38,4);std::memcpy(&m.bind[i],raw[i]+0x20,12);
        if(i){
            if(parent>=i)return {};
            m.bind[i]=m.bind[i]+m.bind[parent];
        }
        if(!(len(m.bind[i])<2000))return {};
    }
    if(!prepare(m,HandOnlyGeometry::ReadBlock)||m.groups!=plan.groups||m.human!=plan.human)return {};
    if(!immutable(r->device.Get(),r->indices,D3D11_BIND_INDEX_BUFFER,m.indices.data(),2*m.indices.size()))return {};
    cachedResource=r;nextAttempt=0;return r;
}
inline Frame skinFrame(const CameraMath::Matrix& m){
    return {{m.m[0],m.m[1],m.m[2]},{m.m[4],m.m[5],m.m[6]},
            {m.m[8],m.m[9],m.m[10]},{m.m[12],m.m[13],m.m[14]}};
}
inline void viewAxes(Input& in,const CameraMath::Matrix& base,const CameraMath::Matrix& eye,
                     const Transport::Pose& reference,const Transport::Pose& head){
    // Remove physical head rotation while retaining stick turns and recentering.
    auto neutral=head;
    neutral.orientation={0,0,0,1};
    auto level=CameraMath::HorizontalDirection(CameraMath::HeadWorld(base,reference,neutral,1),base);
    in.roomX={-level.m[9],level.m[8],0};
    auto gaze=CameraMath::HorizontalDirection(eye,base);
    V horizontal{-gaze.m[9],gaze.m[8],0};
    // The projected forward vector reverses if the player looks past vertical.
    V lateral=unit({-eye.m[0],-eye.m[1],0},horizontal);
    in.world.x=unit(lerp(horizontal,lateral,ramp((std::abs(eye.m[10])-.93f)/.06f)),lateral);
    in.world.y={-in.world.x.y,in.world.x.x,0};
}
struct BodyObservation {
    FullBodyTrace::Generated value;
    bool active;
    BodyObservation(const Input& in,uintptr_t palette,unsigned mode,unsigned bones):
        active(FullBodyTrace::sampling(in.frame)){
        value.frame=in.frame;value.tick=in.tick;value.palette=palette;value.mode=mode;value.count=bones;
    }
    ~BodyObservation(){
        if(!active)return;
        // Cumulative counts cover the intervals between detailed samples.
        value.packets=submitted.load(std::memory_order_relaxed);
        value.groups=drawn.load(std::memory_order_relaxed);
        value.fallbacks=fallback.load(std::memory_order_relaxed);
        value.refusals=refused.load(std::memory_order_relaxed);
        FullBodyTrace::generated(value);
    }
};
// Under poseGuard. Track the largest single-step bend between full samples,
// in body space so that snap turns do not count as an elbow jump.
inline void observeShape(BodyObservation& trace,const Input& in,const Pose& p,const Mesh& m,const Shape& s){
    static V previous[2]{};
    static V previousShoulder[2]{},previousAxis[2]{};
    static float elbowArc[2]{};
    static float peakShoulder[2]{};
    static V ankle[2]{},lastKnee[2]{},previousElbow[2]{},previousTarget[2]{};
    static Frame previousPalm[2]{};
    static float quietTravel[2]{};
    static float lastGuide[2]{},guideStep[2]{};
    static float peakElbow[2]{};
    static float peak[2]{},lastRoll[2]{},peakRoll[2]{},peakKnee[2]{},peakAnkle[2]{};
    static unsigned steps{},sameFrameSteps{},mode{};
    static uint64_t tick{},frame{};
    static double seconds{};
    static uintptr_t owner{};
    bool fresh=owner!=in.owner||mode!=m.mode||in.tick<tick||in.tick-tick>200||in.frame<frame;
    if(fresh){
        steps=sameFrameSteps=0;
        for(int j=0;j<2;j++)peak[j]=peakShoulder[j]=peakRoll[j]=peakKnee[j]=peakAnkle[j]=peakElbow[j]=0;
    }
    const bool next=!fresh&&!in.repeated(seconds,frame,tick);
    auto point=[](V v){return FullBodyTrace::Point{v.x,v.y,v.z};};
    auto& b=trace.value;
    const V eye=p.world.undo(in.world.p+V{0,0,in.height});
    auto angle=[](V a,V b){return std::acos(std::clamp(dot(unit(a),unit(b)),-1.f,1.f))/rad;};
    for(unsigned j=0;j<2;j++){
        auto& a=p.arm[j];
        const V normal=unit(cross(a.elbow-a.shoulder,a.wrist-a.elbow));
        const V axis=unit(a.wrist-a.shoulder,{0,-1,0});
        // Follow the bend plane as the reach changes. Summing signed small
        // turns preserves a full spin even when its start and end coincide.
        if(fresh)elbowArc[j]=0;
        if(next&&dot(previousAxis[j],axis)>-.99f){
            const V carried=swing(previousAxis[j],axis).rotate(previous[j]);
            elbowArc[j]+=std::atan2(dot(axis,cross(carried,normal)),dot(carried,normal))/rad;
        }
        previousAxis[j]=axis;
        const int upper=j?96:125,h=upper+5;
        const V fore=m.bind[h]-m.bind[h-2];
        const V ref=unit(cross(m.bind[h-2]-m.bind[upper],fore));
        const V from=unit(p.bone[upper].rotate(ref)),to=unit(p.bone[h-2].rotate(ref));
        const float relative=std::atan2(dot(unit(a.wrist-a.elbow),cross(from,to)),dot(from,to));
        if(next){
            peak[j]=std::max(peak[j],angle(previous[j],normal));
            const float travel=len(a.elbow-previousElbow[j]);
            peakElbow[j]=std::max(peakElbow[j],travel);
            peakShoulder[j]=std::max(peakShoulder[j],len(a.shoulder-eye-previousShoulder[j]));
            // Use the full palm orientation so a roll is not a hold.
            const auto& hand=p.bone[h];const auto& old=previousPalm[j];
            const float dt=std::min(.04f,in.elapsed(seconds,tick));
            const float change=std::max({len(hand.x-old.x),len(hand.y-old.y),len(hand.z-old.z)});
            if(dt>0&&len(a.wrist-previousTarget[j])<=15*dt&&change<=.70f*dt)
                quietTravel[j]+=travel;
            peakRoll[j]=std::max(peakRoll[j],std::abs(angleDelta(relative-lastRoll[j]))/rad);
            guideStep[j]=std::max(guideStep[j],std::abs(angleDelta(a.guide-lastGuide[j]))/rad);
            V step=p.foot[j]-ankle[j];step.z=0;
            peakAnkle[j]=std::max(peakAnkle[j],len(step));
            peakKnee[j]=std::max(peakKnee[j],len(p.knee[j]-lastKnee[j]));
        }
        previous[j]=normal;
        previousElbow[j]=a.elbow;
        previousShoulder[j]=a.shoulder-eye;
        previousTarget[j]=a.wrist;previousPalm[j]=p.bone[h];
        if(fresh)quietTravel[j]=guideStep[j]=0;
        lastGuide[j]=a.guide;
        ankle[j]=p.foot[j];lastKnee[j]=p.knee[j];lastRoll[j]=relative;
        if(!trace.active)continue;
        b.drop[j]=eye.z-a.shoulder.z;
        b.elbowArc[j]=elbowArc[j];elbowArc[j]=0;
        const V down=pole(axis,unit({j?.5f:-.5f,.25f,-1}));
        const V actual=pole(axis,a.elbow-a.shoulder);
        b.elbowGuide[j]=a.guide/rad;
        const V outside=unit({-axis.y,axis.x,0},{1,0,0})*(j?1.f:-1.f);
        b.elbowOut[j]=dot(a.elbow-a.shoulder,outside);
        b.elbowSwivel[j]=std::atan2(dot(axis,cross(down,actual)),dot(down,actual))/rad;
        b.peakElbow[j]=peakElbow[j];peakElbow[j]=0;
        b.peakShoulder[j]=peakShoulder[j];peakShoulder[j]=0;
        b.quietElbow[j]=quietTravel[j];quietTravel[j]=0;
        b.guideStep[j]=guideStep[j];guideStep[j]=0;
        b.give[j]=a.give/rad;b.relief[j]=a.relief/rad;
        b.roll[j]=relative/rad;b.wrist[j]=angle(p.bone[h].rotate(fore),a.wrist-a.elbow);
        if(m.mode==2)b.knee[j]=angle(p.knee[j]-p.hip[j],p.foot[j]-p.knee[j]);
        b.peakRoll[j]=peakRoll[j];b.peakAnkle[j]=peakAnkle[j];
        b.peakKnee[j]=peakKnee[j];
        peakRoll[j]=peakAnkle[j]=peakKnee[j]=0;
        unsigned k=0;
        for(auto v:{a.shoulder,a.elbow,a.wrist,p.hip[j],p.knee[j],p.foot[j]})
            b.joint[j][k++]=point(p.world.apply(v));
        b.normal[j]=point(p.world.rotate(normal));
        b.peakBend[j]=peak[j];peak[j]=0;
    }
    if(next&&frame==in.frame&&tick==in.tick)++sameFrameSteps;
    owner=in.owner;mode=m.mode;frame=in.frame;tick=in.tick;seconds=in.motionSeconds;
    if(next)++steps;
    if(!trace.active)return;
    b.steps=steps;steps=0;
    b.sameFrameSteps=sameFrameSteps;sameFrameSteps=0;
    b.axis=point(p.world.x);b.room=point(in.roomX);b.origin=point(p.world.p);
    b.height=in.height;b.low=p.low;b.look=p.look;
    const auto stats=measure(m,s,eye);
    auto copy=[](const RegionStats& r){
        return FullBodyTrace::EdgeStats{r.count,r.shortened,r.lengthened,r.low,r.high,r.rms()};
    };
    b.elbow=copy(stats.elbow);b.wristBand=copy(stats.wrist);b.other=copy(stats.other);
    // Human sleeves have no metal shaft, collar or wrist ridges.
    for(int j=0;!m.human&&j<2;j++){
        const auto arm=profile(m,s,p.arm[j],j);
        b.middle[j]=copy(stats.middle[j]);b.offset[j]=arm.offset;
        b.width[j]=arm.width;b.narrowest[j]=arm.narrowest;
        b.tipOffset[j]=arm.tipOffset;b.tipSlide[j]=arm.tipSlide;
        const int h=j?101:130;
        V along=unit(p.arm[j].wrist-p.arm[j].elbow);
        const V fore=m.bind[h]-m.bind[h-2];
        const V goal=unit(p.bone[h].rotate(fore));
        const V helper=unit(p.bone[h-1].rotate(fore));
        const V knuckles=(m.bind[h+1]+m.bind[h+4]+m.bind[h+7]+m.bind[h+10])*.25f;
        b.knuckleBend[j]=angle(along,p.bone[h].rotate(knuckles-m.bind[h]));
        b.wristShare[j]=angle(goal,helper);
        const unsigned first=m.collar[j].first;
        const V center=(s.position[first]+s.position[first+Collar::core-1])*.5f;
        b.jointSpan[j]=len(center-p.bone[h-1].apply(m.bind[h]));
        b.ridgeError[j]=angle(along,helper);
        const V palmRef=unit(cross(m.bind[h-2]-m.bind[h-5],fore));
        b.palmRollGap[j]=angle(swing(goal,helper).rotate(p.bone[h].rotate(palmRef)),
                               p.bone[h-1].rotate(palmRef));
        const V shaft=unit(center-p.arm[j].elbow);
        const V line=unit(p.bone[h].rotate(knuckles-m.bind[h]));
        const V edge=p.bone[h].rotate(m.bind[h+1]-m.bind[h+10]);
        const V across=unit(edge-line*dot(edge,line));
        b.across[j]=std::asin(std::clamp(dot(shaft,across),-1.f,1.f))/rad;
        b.flex[j]=std::atan2(dot(shaft,cross(line,across)),dot(shaft,line))/rad;
        b.shaftLength[j]=len(center-p.arm[j].elbow);
        b.jointCenter[j]=point(p.world.apply(center));
        b.rimHeight[j]=rimHeight(m,p,s,j);
        const unsigned rim=first+Collar::core;
        b.seamSpan[j]=len(s.position[rim]-s.position[rim+Collar::band/2]);
        b.jointStrain[j]=jointStrain(m,s,j);
        if(m.count==223){
            float setback=1000;
            for(unsigned i=0;i<m.nodes.size();i++){
                const auto& v=m.nodes[i];
                if(v.sleeve&&(v.rest.x>0)==j&&len(v.rest-m.bind[h])<60)
                    setback=std::min(setback,dot(center-s.position[i],shaft));
            }
            b.cuffSetback[j]=setback;
        }
        auto cuff=measureCuff(m.cuff[j],s.position);
        b.cuff[j]={cuff.panels,cuff.pairs,cuff.underHalf,cuff.over60,
                   cuff.minimum,cuff.maximum,cuff.crease};
    }
    if(m.mode==1){
        const V gaze=p.world.local(in.world.y*(-std::cos(in.down*rad))+V{0,0,-std::sin(in.down*rad)});
        float best[2]={-1,-1};
        b.edgeDistance[0]=b.edgeDistance[1]=1.e6f;
        for(unsigned k=unsigned(m.nodes.size()-m.trim.size());k<m.nodes.size();k++){
            int j=m.nodes[k].rest.x>0;
            V to=s.position[k]-eye;
            b.edgeDistance[j]=std::min(b.edgeDistance[j],len(to));
            best[j]=std::max(best[j],dot(unit(to),gaze));
        }
        for(int j=0;j<2;j++)b.edgeGaze[j]=std::acos(std::clamp(best[j],-1.f,1.f))/rad;
    }
    b.tested=stats.tested;b.stretched=stats.stretched;b.stretch=stats.worst;
    b.nearTorso=stats.nearest;b.front=stats.front;
}
inline std::shared_ptr<Packet> makePacket(Input input,uintptr_t model,const Plan& plan,uintptr_t palette,
                                         const CameraMath::Matrix* skin,unsigned selection,BodyObservation& trace,const BandHud::Grips& grips){
    using Stage=FullBodyTrace::Stage;
    trace.value.stage=Stage::Busy;
    std::unique_lock lock(poseGuard,std::try_to_lock);
    if(!lock.owns_lock())return {};
    using Clock=std::chrono::steady_clock;
    const auto start=trace.active?Clock::now():Clock::time_point{};
    trace.value.stage=Stage::Model;
    auto r=resource(model,plan,selection);if(!r)return {};
    const auto& m=r->mesh;
    input.palms[0]=skinFrame(skin[130]);input.palms[1]=skinFrame(skin[101]);input.chest=skinFrame(skin[15]);

    Gait next=gait;Pose p{};
    trace.value.height=input.height;
    trace.value.gripBlend=input.gripBlend;
    trace.value.stage=Stage::Solve;
    if(!solve(m.bind.data(),input,next,selection,p))return {};
    trace.value.motionMs=next.posture.dt*1000;
    trace.value.chestTurn=next.posture.chestTurn/rad;
    trace.value.travelSpeed=next.speed;
    Shape result;
    trace.value.stage=Stage::Shape;
    if(!shape(m,input,p,result))return {};
    // Time only sampled poses. Exclude the extra diagnostic surface scan.
    const auto shaped=trace.active?Clock::now():Clock::time_point{};
    if(trace.active||(FullBodyTrace::enabled.load(std::memory_order_relaxed)&&!FullBodyTrace::capped))
        observeShape(trace,input,p,m,result);
    const auto packing=trace.active?Clock::now():Clock::time_point{};
    trace.value.stage=Stage::Buffer;
    auto q=std::make_shared<Packet>();q->resource=r;q->frame=input.frame;q->palette=palette;
    if(!m.human)q->cuffs=BandHud::place(m.bind.data(),p,grips,m.count,selection);
    Bytes packed;packed.reserve(1100000);
    for(unsigned b=0;b<m.nb;b++)if(!result.vertices[b].empty()){
        auto stride=m.batch[b].stride;
        q->base[b]=unsigned((packed.size()+stride-1)/stride);
        packed.resize(q->base[b]*stride);
        auto& v=result.vertices[b];packed.insert(packed.end(),v.begin(),v.end());
    }
    if(!m.human){
        q->handBase=unsigned((packed.size()+51)/52);
        packed.resize(q->handBase*52);
        Bytes hands;
        if(!handVertices(m,p,hands))return {};
        packed.insert(packed.end(),hands.begin(),hands.end());
    }
    SlowFrame::Span bufferTime(SlowFrame::BodyBuffer,input.frame);
    const bool created=immutable(r->device.Get(),q->vertices,D3D11_BIND_VERTEX_BUFFER,packed.data(),packed.size());
    bufferTime.end(unsigned(created),packed.size());
    if(!created)return {};
    if(trace.active){
        const auto elapsed=(shaped-start)+(Clock::now()-packing);
        trace.value.prepareUs=std::chrono::duration<float,std::micro>(elapsed).count();
        trace.value.vertexBytes=unsigned(packed.size());
    }
    gait=next;return q;
}
static volatile LONG submitting{};
struct Actor;
inline thread_local Actor* currentActor{};
struct Actor {
    Actor* outer{};
    uintptr_t owner{};
    Packet* ticket{};
    std::shared_ptr<Packet> hold;
    bool deviceMasks{};
    explicit Actor(uintptr_t player,bool device=false):outer(currentActor),owner(player),deviceMasks(device){currentActor=this;}
    ~Actor(){if(hold)InterlockedDecrement(&submitting);currentActor=outer;}
    void attach(const std::shared_ptr<Packet>& q){
        if(!hold)InterlockedIncrement(&submitting);
        hold=q;ticket=q.get();
    }
    // Re-enter material admission for a second view of the same device pose.
    // Never resurrect a retired packet or extend the draw's age limit.
    bool reuseDevice(const std::weak_ptr<Packet>& previous,uintptr_t palette,uintptr_t instance,uint64_t frame){
        if(!deviceMasks||hold||!ready)return false;
        auto q=previous.lock();
        if(!q||q->palette!=palette||frame<q->frame||frame-q->frame>1||
           (q->instance&&q->instance!=instance)||q->resource->mesh.mode!=mode.load())return false;
        std::lock_guard lock(queueGuard);
        for(const auto& slot:queued)if(slot==q){attach(q);return true;}
        return false;
    }
};
inline void invalidate(uintptr_t palette){
    if(!ready.load(std::memory_order_relaxed))return;
    if(currentActor&&currentActor->ticket&&currentActor->ticket->palette==palette)currentActor->ticket=nullptr;
    std::lock_guard lock(queueGuard);
    for(auto& q:queued)if(q&&q->palette==palette)q.reset();
}
inline void activate(Input input,uintptr_t model,const Plan& plan,uintptr_t palette,
                     CameraMath::Matrix* skin,const BandHud::Grips& grips)noexcept{
    const auto sel=mode.load();
    if(!sel||!ready||!currentActor||!input.owner||currentActor->owner!=input.owner){
        if(plan.human)FullBodyTrace::human(input.frame,!sel?"handsOnly":!ready?"notReady":"ownerMismatch");
        return;
    }
    currentActor->ticket=nullptr;
    if(plan.human&&!humanEnabled){FullBodyTrace::human(input.frame,"disabled");return;}
    BodyObservation trace(input,palette,sel,plan.boneCount);
    uint32_t flags[2]{};
    // Device-only submission supplies its own first-person material masks.
    // masksFor still verifies every group before consuming the packet.
    if(!currentActor->deviceMasks&&
       (!HandMeshDiagnostic::Read(input.owner+0x228,flags,sizeof flags)||(flags[0]|flags[1])!=2)){
        if(plan.human)FullBodyTrace::human(input.frame,"actorFlags",flags[0]|flags[1]);
        return;
    }
    if(plan.human)FullBodyTrace::human(input.frame,currentActor->deviceMasks?"device":"player",flags[0]|flags[1]);
    try{
        auto q=makePacket(input,model,plan,palette,skin,sel,trace,grips);
        if(!q){++fallback;return;}
        q->actorFlags=flags[0]|flags[1];
        trace.value.stage=FullBodyTrace::Stage::Queue;
        std::lock_guard lock(queueGuard);
        for(auto& old:queued)if(old&&old->frame+2<input.frame)old.reset();
        for(auto& old:queued)if(!old){
            old=q;currentActor->attach(q);
            trace.value.stage=FullBodyTrace::Stage::Ready;
            return;
        }
    }catch(...){/* A failed optional allocation leaves tracked hands in charge. */}
    ++fallback;
}
inline bool masksFor(Packet& q,uintptr_t instance)noexcept{
    const auto& m=q.resource->mesh;
    uint32_t obj[10]{},source{},active[25][4]{},original[25][4]{};
    auto report=[&](const char* why,unsigned id){
        if(m.human)FullBodyTrace::human(q.frame,why,q.actorFlags,id,original[id][2],active[id][2]);
        return false;
    };
    auto read=HandMeshDiagnostic::Read;
    if(!read(instance,obj,sizeof obj)||obj[1]!=m.render||!obj[9]||
       !read(m.render+0x3c,&source,4)||!source||
       !read(source,original,m.ng*16)||!read(obj[9],active,m.ng*16))return report("maskRead",0);
    const unsigned hands=original[m.hands()][2];
    if(!hands)return report("noHandMask",m.hands());
    for(unsigned i=0;i<m.ng;i++){
        if(active[i][2]!=(m.visibility[i]==1?original[i][2]:0u))return report("activeMask",i);
        if(m.hand(i)&&original[i][2]!=hands)return report("handMask",i);
        if(m.part[i].count){
            q.masks[i]=hands&original[i][2];
            if(!q.masks[i])return report("noSharedPass",i);
        }
    }
    if(m.human)report("admitted",m.hands());
    q.instance=instance;return true;
}
// This point follows the native per-material pass query. The mask is still
// intersected with both the instance and material masks by the game itself.
static unsigned __cdecl admission(uintptr_t instance,const uint32_t* stack,unsigned native)noexcept{
    auto actor=currentActor;
    if(!actor||!actor->ticket)return native;
    auto& q=*actor->ticket;
    const auto& m=q.resource->mesh;
    unsigned id=stack[0x10/4];
    if(stack[0x54/4]!=q.palette||id>=m.ng||stack[0x50/4]!=m.groups+64*id||!m.part[id].count)return native;
    if(!q.instance&&!masksFor(q,instance)){actor->ticket=nullptr;return native;}
    if(q.instance!=instance)return native;
    if(!q.submitted.exchange(true))++submitted;
    return q.masks[id];
}
static void* resumeGroup{};
static __declspec(naked) void groupHook(){
    // Original instructions start with AND EDX,[ESP+5C], so flags are dead.
    // Never replace nonzero masks. Preserve the engine's live FP/SIMD state.
    __asm {
        cmp dword ptr [submitting],0
        je unchanged
        test edx,edx
        jnz unchanged
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        lea eax,[ebp+32]
        push edx
        push eax
        push esi
        call admission
        add esp,12
        mov [ebp+20],eax
        fxrstor [esp]
        mov esp,ebp
        popad
    unchanged:
        jmp dword ptr [resumeGroup]
    }
}
inline void configure(unsigned setting,uintptr_t base){
    mode=0;
    if(!setting||setting>2)return;
    if(!ready){
        auto site=reinterpret_cast<void*>(base+0x541656-0x400000);
        constexpr uint8_t signature[]={0x23,0x54,0x24,0x5c,0x03,0xc8,0x23,0xda,0x80,0x7e,0x54,0x00,0x75,0x40};
        if(std::memcmp(site,signature,sizeof signature)||
           MH_CreateHook(site,reinterpret_cast<void*>(&groupHook),&resumeGroup)!=MH_OK)return;
        if(MH_EnableHook(site)!=MH_OK){MH_RemoveHook(site);return;}
        ready=true;
    }
    mode=setting;
}

// Only the synchronous indexed draw reads these wrappers. The game's binding
// cache stores the D3D handles, not the addresses of our stack-local wrappers.
struct Binding {
    virtual unsigned unused(){return 0;}
    virtual unsigned baseVertex(){return base;}
    virtual ID3D11Buffer* handle(){return buffer;}
    virtual unsigned unused3(){return 0;}
    virtual unsigned stride(){return bytes;}
    virtual unsigned offset(){return 0;}
    unsigned base{},bytes{};
    ID3D11Buffer* buffer{};
    unsigned pad[2]{},indexOffset{};
};
static_assert(sizeof(Binding)==28);
template<class Draw> bool draw(void* drawable,void* device,void* state,void* stream,bool twice,uint64_t frame,Draw original,uint64_t tracking=0){
    if(!ready.load(std::memory_order_relaxed)||!stream)return false;
    const uint32_t* cmd=static_cast<const uint32_t*>(drawable);
    if(!cmd||!cmd[8]||!cmd[3])return false;
    auto plan=HandOnlyGeometry::cached.load();
    if(!plan||cmd[3]!=plan->render||cmd[6]<plan->groups||(cmd[6]-plan->groups)%64)return false;
    unsigned id=(cmd[6]-plan->groups)/64;
    if(id>=25||id==plan->hiddenGroups[0]||id==plan->hiddenGroups[1])return false;
    // The human hand uses its native 48-byte stream and normal hand selector.
    if(plan->human&&id==plan->groupIds[0])return false;
    const bool hand=id==plan->groupIds[0]||(plan->partCount>1&&id==plan->groupIds[1]);
    if(!hand&&plan->partCount==3&&id==plan->groupIds[2])return false;
    std::shared_ptr<Packet> q;
    {
        std::lock_guard lock(queueGuard);
        for(auto& t:queued)if(t&&t->palette==cmd[8]&&t->resource->mesh.render==cmd[3]&&t->submitted){
            q=t;break;
        }
    }
    if(!q)return false;
    const auto& m=q->resource->mesh;
    if(id>=m.ng)return false;
    if(hand){
        // Keep the stock hand selector, index buffer, draw ranges and
        // materials. Substitute a vertex stream only on matched hand draws.
        bool both=false,ride=false;
        if(!device||!state||frame<q->frame||frame-q->frame>1||
           HandOnlyGeometry::Match(cmd[8],frame,&both,&ride)!=plan||!both||ride||
           cmd[5]!=m.batches+96*m.batchOf[id]||(cmd[13]>>8)!=m.original[id])return false;
        Binding vb;vb.base=q->handBase;vb.bytes=52;vb.buffer=q->vertices.Get();
        alignas(16) uint32_t batch[24];
        std::memcpy(batch,reinterpret_cast<void*>(cmd[5]),sizeof batch);
        batch[16]=uintptr_t(&vb);
        auto emit=[&](void* item,void* dev,void* st,void* data,bool two){
            alignas(16) uint32_t copy[14];
            std::memcpy(copy,item,sizeof copy);copy[5]=uintptr_t(batch);
            original(copy,dev,st,data,two);
            BandHud::draws.record(q->cuffs,frame,tracking);
        };
        return FullBodyTrace::select(drawable,device,state,stream,twice,frame,emit,true);
    }
    if(!m.part[id].count)return false;
    struct Delivery {
        FullBodyTrace::Ticket ticket;
        uint64_t source;
        unsigned calls{},groups{},triangles{};
        ~Delivery(){if(ticket.serial)FullBodyTrace::outcome(ticket,true,calls,source,groups,triangles);}
    } delivery{FullBodyTrace::incoming(frame,cmd,uintptr_t(state),true,twice),q->frame};
    bool both=false,ride=false;
    // An admitted extra draw must never fall back to the original full mesh.
    auto reject=[](){refused.fetch_add(1,std::memory_order_relaxed);return true;};
    if(frame<q->frame||frame-q->frame>1||HandOnlyGeometry::Match(cmd[8],frame,&both,&ride)!=plan||!both||ride)return reject();
    const unsigned batch=m.part[id].batch;
    if(cmd[5]!=m.batches+batch*96||!state||!device)return reject();
    unsigned remaining=cmd[13]>>8,end=id;
    while(remaining){
        if(end>=m.ng||m.batchOf[end]!=batch||!m.part[end].count||remaining<m.original[end])return reject();
        remaining-=m.original[end++];
    }
    alignas(16) uint32_t render[18],localBatch[24],localGroup[16],copy[14];
    std::memcpy(render,reinterpret_cast<void*>(cmd[3]),sizeof render);
    std::memcpy(localBatch,reinterpret_cast<void*>(cmd[5]),sizeof localBatch);
    std::memcpy(copy,cmd,sizeof copy);
    Binding vb,ib;
    vb.base=q->base[batch];vb.bytes=m.batch[batch].stride;vb.buffer=q->vertices.Get();
    ib.bytes=2;ib.buffer=q->resource->indices.Get();
    render[0x38/4]=uintptr_t(&ib);localBatch[0x40/4]=uintptr_t(&vb);
    copy[3]=uintptr_t(render);copy[5]=uintptr_t(localBatch);copy[6]=uintptr_t(localGroup);
    for(unsigned j=id;j<end;j++){
        const auto& part=m.part[j];
        std::memcpy(localGroup,reinterpret_cast<void*>(m.groups+j*64),sizeof localGroup);
        localGroup[4]=part.first;localGroup[5]=part.count;
        copy[13]=(cmd[13]&255)|(part.count<<8);
        original(copy,device,state,stream,twice);
        if(delivery.ticket.serial){
            ++delivery.calls;delivery.groups|=1u<<j;delivery.triangles+=part.count;
        }
        ++drawn;
    }
    return true;
}
#else
inline void setDevice(ID3D11Device*){}
inline void configure(unsigned,uintptr_t){}
#endif
}
