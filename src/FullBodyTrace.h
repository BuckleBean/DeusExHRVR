#pragma once
#include "DeveloperSettings.h"
#include "HandOnlyGeometry.h"
#include "NativeHandWeapon.h"

// Optional observations at existing hooks only. No game writes, calls to Prepare,
// or changes to pose tags. Producer locks never span an engine call or file I/O.
namespace FullBodyTrace {
using CameraMath::Matrix;
using ModelHandAlignment::V;
using HandMeshDiagnostic::Read;
constexpr unsigned Index=DeveloperSettings::FullBodyLog, Bit=1u<<Index;
constexpr unsigned Limit=2400, Interval=80, Capacity=24, MaxDraws=192, MaxActors=256;
constexpr uint64_t Idle=UINT64_MAX;
constexpr unsigned joints[]={2,3,4,5,8,9,10,15,96,99,101,125,128,130};
constexpr unsigned JointCount=sizeof(joints)/sizeof(joints[0]);

struct Point {float x,y,z;};
struct Motion {
    unsigned valid{},rigid{};
    Point point[JointCount]{}; // world-space joint origins, including actual bind pivots
    Point rootAxis[3]{}; // undo pelvis rotation when comparing frames
    Point palmAxis[2][3]{};
};
struct Model {
    uintptr_t model{},render{},groups{},batches{},table{};
    unsigned count{},ng{},nb{};
    bool valid{};
    V pivot[JointCount]{};
};
// Only the supported game layouts. A failed read is missing evidence.
inline bool identify(Model& r,uintptr_t model){
    uint32_t render{},mesh{},h[27]{},list{},header[2]{};
    if(model<65536 || model>UINT32_MAX-0x68 || !Read(model+0x64,&render,4) ||
       !render || render>UINT32_MAX-0x18 || !Read(render+0x18,&mesh,4) ||
       !Read(mesh,h,sizeof(h)) || h[0]!=0x6873654d ||
       !((h[26]==162 && h[25]==0x00050013) || (h[26]==223 && (h[25]==0x00090019 || (h[25]==0x0008000f && h[3]==69957)))) ||
       !h[21] || !h[22] || !Read(model+0x68,&list,4) || !Read(list,header,sizeof(header)) ||
       header[0]!=h[26] || !header[1])return false;
    if(r.valid && r.model==model && r.render==render && r.table==header[1] &&
       r.count==h[26] && r.ng==(h[25]&65535) && r.nb==(h[25]>>16) && r.groups==h[21] && r.batches==h[22])return true;
    unsigned char raw[223][64];
    if(!Read(header[1],raw,header[0]*64))return false;
    std::array<ModelHandAlignment::Segment,223> segments{};
    for(unsigned i=0;i<header[0];++i){
        float xyz[3];memcpy(xyz,raw[i]+0x20,12);
        segments[i].pivot={xyz[0],xyz[1],xyz[2]};
        memcpy(&segments[i].parent,raw[i]+0x38,4);
    }
    Matrix frame{};V wrist{};
    if(!NativeHandWeapon::Frame(segments,frame,wrist,h[26]))return false;
    for(unsigned i=1;i<h[26];++i)
        segments[i].pivot=ModelHandAlignment::Add(segments[i].pivot,segments[segments[i].parent].pivot);
    for(unsigned j=0;j<JointCount;++j)r.pivot[j]=segments[joints[j]].pivot;
    r.model=model;r.render=render;r.count=h[26];r.table=header[1];
    r.groups=h[21];r.batches=h[22];r.ng=h[25]&65535;r.nb=h[25]>>16;r.valid=true;
    return true;
}
inline Point row(const Matrix& m,unsigned i){return {m.m[i*4],m.m[i*4+1],m.m[i*4+2]};}
inline bool finite(Point p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
           std::abs(p.x)<1.e7f&&std::abs(p.y)<1.e7f&&std::abs(p.z)<1.e7f;
}
inline __declspec(noinline) void motion(Motion& out,const Model& model,uintptr_t address,bool skin){
    Matrix m[131];
    if(!model.valid || !Read(address,m,sizeof(m)))return;
    for(unsigned i=0;i<JointCount;++i){
        const auto k=joints[i];
        auto a=ModelHandAlignment::Affine(m[k]); // the fourth column is engine metadata
        if(!ModelHandAlignment::Finite(a))continue;
        auto v=row(a,3);
        if(skin){
            auto p=model.pivot[i];
            auto coord=[&](int j){return float(p[0]*a.m[j]+p[1]*a.m[j+4]+p[2]*a.m[j+8]+a.m[j+12]);};
            v={coord(0),coord(1),coord(2)};
        }
        if(!finite(v))continue;
        out.valid|=1u<<i;out.point[i]=v;
        if(NativeHandWeapon::Rigid(a))out.rigid|=1u<<i;
        if(k==2||k==101||k==130){
            auto dest=k==2?out.rootAxis:out.palmAxis[k==130];
            for(unsigned j=0;j<3;++j)dest[j]=row(a,j);
        }
    }
}

struct Camera {
    uint64_t tick{},frame{},tracking{};
    uintptr_t actor{};
    int mode{},ride{},stickX{},stickY{};
    bool sprint{},nativeSprint{},pad{},dialogue{},scope{},nativeHeading{},positionValid{},headValid{};
    float scale{},heading{},bodyYaw{999.f};
    Point player{},eye{},back{};
    Transport::Pose head{};
    Transport::GripPose left{},right{};
};
struct Pose {
    uintptr_t actor{},model{},render{},bones{},palette{};
    uint64_t frame{};
    unsigned count{},flags{},kind{};
    bool complete{};
    Motion before{},after{};
};
struct View {
    uintptr_t scene{},deviceSlot{};
    uint64_t tracking{};
    unsigned pass{};
    int eye{-1},stereo{-1};
    bool world{},lens{};
    float nearZ{};
};
inline thread_local View view;
inline thread_local uintptr_t instance;
struct ActorScope {
    uintptr_t saved=instance;
    ~ActorScope(){instance=saved;}
};
struct SceneScope {
    View saved=view;
    ~SceneScope(){view=saved;}
};
enum class Tag : unsigned {Absent,Stale,WrongRender,Unreadable,Changed,Hidden,Hands,Arms,Busy};
inline Tag tag(uintptr_t pose,uintptr_t render,uint64_t frame){
    std::unique_lock lock(HandOnlyGeometry::tagMutex,std::try_to_lock);
    if(!lock)return Tag::Busy;
    for(const auto& t:HandOnlyGeometry::tags)if(pose && pose==t.pose){
        if(frame<t.frame || frame-t.frame>1)return Tag::Stale;
        if(t.render!=render)return Tag::WrongRender;
        unsigned char wrist[64];
        if(t.witnessBone>130 || pose>UINT32_MAX-16-130*64 ||
           !Read(pose+16+t.witnessBone*64,wrist,sizeof(wrist)))return Tag::Unreadable;
        if(memcmp(wrist,t.wrist.data(),64))return Tag::Changed;
        return t.hidden?Tag::Hidden:t.arms?Tag::Arms:Tag::Hands;
    }
    return Tag::Absent;
}
struct Draw {
    View view{};
    uint64_t frame{};
    uintptr_t render{},palette{},state{};
    Tag witness{};
    bool stream{};
    unsigned calls{},runs{},input{},original{},selected{},suppressed{},twice{},repeat{},batches{};
    uint64_t bodyFrame{};
    unsigned bodyGroups{},bodyTriangles{},bodySkipped{};
    unsigned wristGroups{};
};
// A private vertex buffer bypasses the ordinary skin palette and hand draw
// selector. Correlate it by source frame + palette, including failed attempts.
enum class Stage { Flags,Busy,Model,Solve,Shape,Buffer,Queue,Ready };
struct EdgeStats {
    unsigned count{},shortened{},lengthened{};
    float low{},high{},rms{};
};
struct Generated {
    uintptr_t palette{};
    uint64_t frame{},tick{};
    unsigned mode{},count{};
    Stage stage{};
    Point origin{},axis{},room{},joint[2][6]{},normal[2]{};
    float low{},height{},look{},stretch{},nearTorso{},front{},peakBend[2]{};
    float elbowGuide[2]{},elbowSwivel[2]{},peakElbow[2]{};
    float peakShoulder[2]{};
    float guideStep[2]{},seamSpan[2]{},cuffSetback[2]{};
    float gripBlend{},motionMs{},travelSpeed{},peakKnee[2]{},jointStrain[2]{};
    unsigned sameFrameSteps{};
    float chestTurn{},elbowOut[2]{};
    float prepareUs{};
    unsigned vertexBytes{};
    float tipOffset[2]{},tipSlide[2]{},jointSpan[2]{};
    float wristShare[2]{},knuckleBend[2]{},rimHeight[2]{},ridgeError[2]{},palmRollGap[2]{};
    float across[2]{},flex[2]{},shaftLength[2]{},quietElbow[2]{};
    Point jointCenter[2]{};
    unsigned packets{},groups{},fallbacks{},refusals{};
    float drop[2]{},knee[2]{},give[2]{},relief[2]{},roll[2]{},wrist[2]{},peakRoll[2]{},peakAnkle[2]{};
    EdgeStats elbow,wristBand,other,middle[2];
    float offset[2]{},width[2]{},narrowest[2]{},edgeGaze[2]{},edgeDistance[2]{},elbowArc[2]{};
    struct CuffStats {
        unsigned panels{},pairs{},underHalf{},over60{};
        float minimum{-1},maximum{-1},crease{-1};
    } cuff[2];
    unsigned tested{},stretched{},steps{};
};
struct Sample {
    unsigned serial{},lost{},actorCalls{},actorProbes{},poseCount{},drawCount{},groups{},unknown{};
    Camera camera{};
    uintptr_t ownerModel{},ownerBones{},ownerRender{};
    unsigned ownerCount{},ownerLayout{};
    struct HumanEvent {
        const char* status{};
        unsigned flags{},group{},mask{},active{};
    } humanEvents[12]{};
    unsigned humanCount{};
    Motion actor{};
    Pose poses[4]{};
    Draw draws[24]{};
    unsigned bodyCount{};
    Generated bodies[4]{};
};
inline std::atomic<bool> enabled{};
inline std::atomic<bool> capped{};
inline std::atomic<uint64_t> anchor{Idle};
inline std::atomic<uintptr_t> targets[2]{};
inline std::atomic<unsigned> contention{};
inline std::mutex mutex;
inline Model models[2];
inline Sample queue[Capacity];
inline unsigned first{},size{},issued{};
inline uint64_t nextTick{};
inline bool sampling(uint64_t frame){
    const auto n=anchor.load(std::memory_order_relaxed);
    return n!=Idle && frame>=n && frame-n<=1;
}
inline void configure(bool on){
    std::lock_guard lock(mutex);
    anchor=Idle;enabled=on;nextTick=0;
    if(on&&issued==Limit)LogState::full.fetch_or(Bit);
}
inline Sample& current(){return queue[(first+size-1)%Capacity];}
// Only literal reasons, copied into the active sample without waiting for the writer.
inline void human(uint64_t frame,const char* reason,unsigned flags=0,unsigned group=0,
                  unsigned mask=0,unsigned active=0){
    if(!sampling(frame))return;
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock||!size||!sampling(frame))return;
    auto& s=current();
    if(s.humanCount==std::size(s.humanEvents)){++s.lost;return;}
    s.humanEvents[s.humanCount++]={reason,flags,group,mask,active};
}
inline void generated(const Generated& result){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++contention;return;}
    if(!sampling(result.frame))return;
    auto& s=current();
    if(s.bodyCount==std::size(s.bodies)){++s.lost;return;}
    s.bodies[s.bodyCount++]=result;
}
template<class Fill> __declspec(noinline) bool start(uint64_t now,uint64_t frame,Fill fill){
    if(!enabled.load(std::memory_order_relaxed)||capped.load(std::memory_order_relaxed))return false;
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++contention;return false;}
    if(!enabled||now<nextTick||issued>=Limit)return false;
    nextTick=now+Interval;
    anchor=Idle;
    if(size>=Capacity){++contention;return false;}
    auto& s=queue[(first+size++)%Capacity];
    s={};s.serial=++issued;s.camera.frame=frame;s.camera.tick=now;
    if(issued==Limit)capped=true;
    targets[0]=0;targets[1]=0;
    fill(s.camera);
    auto actor=s.camera.actor;
    s.camera.positionValid=actor && actor<=UINT32_MAX-0x20 &&
        Read(actor+0x20,&s.camera.player,sizeof(Point)) && finite(s.camera.player);
    uint32_t model{},bones{};
    if(actor && actor<=UINT32_MAX-0x220 && NativeHandWeapon::OwnerModel(actor,Read,model,bones)){
        s.ownerModel=model;s.ownerBones=bones;
        if(identify(models[0],model)){
            auto& r=models[0];s.ownerRender=r.render;s.ownerCount=r.count;s.ownerLayout=(r.nb<<16)|r.ng;targets[0]=r.render;
            motion(s.actor,r,bones,false);
        }
    }
    // A known player render is worth watching even when there is no new pose tag.
    if(auto plan=HandOnlyGeometry::cached.load()){
        if(plan->render!=s.ownerRender){
            targets[1]=plan->render;
            const unsigned groups=plan->human?15:plan->boneCount==223?25:19;
            if(models[1].render!=plan->render||models[1].groups!=plan->groups||models[1].ng!=groups){
                models[1]={};models[1].render=plan->render;models[1].groups=plan->groups;
                models[1].ng=groups;
            }
        }
    }
    anchor=frame;
    return true;
}

inline void actor(uint64_t frame,const void* self){
    instance=0;
    if(!sampling(frame)||!self)return;
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++contention;return;}
    if(!sampling(frame))return;
    if(current().actorProbes>=MaxActors){++current().lost;return;}
    ++current().actorProbes;
    uint32_t value{};
    if(!Read(uintptr_t(self)+8,&value,4)||!value)return;
    instance=value;
    if(value==current().camera.actor)++current().actorCalls;
}
inline void scene(uint64_t frame,uintptr_t object,unsigned pass,uint64_t tracking,bool active,
                  bool lens,float nearZ,uintptr_t deviceSlot){
    view={};
    if(!sampling(frame))return;
    view.scene=object;view.pass=pass;view.tracking=tracking;view.world=active;view.lens=lens;
    if(std::isfinite(nearZ))view.nearZ=nearZ;
    view.deviceSlot=deviceSlot;
}
// Sample the stereo state on the first relevant model submission in this pass.
inline void eyeState(){
    const auto deviceSlot=view.deviceSlot;
    if(!deviceSlot)return;
    view.deviceSlot=0;
    uint32_t device{},state{};unsigned char flags[3]{};
    if(Read(deviceSlot,&device,4)&&device&&device<=UINT32_MAX-0x150&&Read(device+0x150,&state,4)&&
       state&&state<=UINT32_MAX-0x5ea&&Read(state+0x5e8,flags,sizeof(flags))){
        view.stereo=flags[1];view.eye=flags[2]?0:1;
    }
}
struct Skeleton {
    unsigned serial{},index{},slot{};
    void begin(uint64_t frame,uintptr_t model,uintptr_t bones,unsigned flags,unsigned count,
               uintptr_t palette,bool hands,bool ride){
        if(!sampling(frame)||!model)return;
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock){++contention;return;}
        if(!sampling(frame))return;
        auto& s=current();
        const bool player=instance && instance==s.camera.actor;
        if(!player&&!hands&&!ride&&model!=s.ownerModel&&model!=models[1].model)return;
        if(s.poseCount>=std::size(s.poses)){++s.lost;return;}
        index=s.poseCount++;
        auto& p=s.poses[index];
        p.actor=instance;p.model=model;p.bones=bones;p.palette=palette;p.frame=frame;
        p.flags=flags;p.count=count;p.kind=(player?1u:0u)|(hands?2u:0u)|(ride?4u:0u);
        slot=model==s.ownerModel?0:1;
        auto& r=models[slot];
        if((count!=162&&count!=223)||!identify(r,model)||r.count!=count){++s.unknown;return;}
        p.render=r.render;targets[slot]=r.render;
        uint32_t n{};
        if(!palette||palette>UINT32_MAX-16||!Read(palette,&n,4)||n!=count){++s.unknown;return;}
        motion(p.before,r,palette+16,true);
        serial=s.serial;
    }
    ~Skeleton(){
        if(!serial)return;
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock){++contention;return;}
        if(!size||anchor==Idle||current().serial!=serial)return;
        auto& p=current().poses[index];
        if(models[slot].model!=p.model)return;
        motion(p.after,models[slot],p.palette+16,true);
        p.complete=true;
    }
};
inline unsigned part(uintptr_t value,uintptr_t base,unsigned stride,unsigned count){
    if(!base||value<base||(value-base)%stride||(value-base)/stride>=count)return 1u<<31;
    return 1u<<((value-base)/stride);
}
inline bool same(const Draw& a,const Draw& b){
    return a.frame==b.frame&&a.render==b.render&&a.palette==b.palette&&a.state==b.state&&
        a.witness==b.witness&&a.stream==b.stream&&a.view.scene==b.view.scene&&
        a.view.pass==b.view.pass&&a.view.eye==b.view.eye&&a.view.tracking==b.view.tracking&&
        a.view.lens==b.view.lens&&a.view.world==b.view.world&&a.view.stereo==b.view.stereo;
}
struct Ticket {unsigned serial{},index{},mask{};};
inline Ticket incoming(uint64_t frame,const uint32_t* words,uintptr_t state,bool stream,bool twice){
    if(!sampling(frame)||!words)return {};
    auto render=words[3];
    if(!render||(render!=targets[0].load(std::memory_order_relaxed)&&render!=targets[1].load(std::memory_order_relaxed)))return {};
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++contention;return {};}
    if(!sampling(frame))return {};
    auto& s=current();
    if(s.groups>=MaxDraws){++s.lost;return {};}
    ++s.groups;
    const auto& r=models[render==targets[0]?0:1];
    if(render!=r.render){++s.unknown;return {};}
    eyeState();
    Draw key{};key.frame=frame;key.view=view;key.render=render;key.palette=words[8];key.state=state;
    key.witness=tag(key.palette,render,frame);key.stream=stream;
    unsigned i=0;
    while(i<s.drawCount&&!same(s.draws[i],key))++i;
    if(i==std::size(s.draws)){++s.lost;return {};}
    if(i==s.drawCount)s.draws[s.drawCount++]=key;
    auto& d=s.draws[i];
    const unsigned mask=part(words[6],r.groups,64,r.ng);
    ++d.calls;d.repeat|=d.input&mask;d.input|=mask;
    d.batches|=part(words[5],r.batches,96,r.nb);
    if(twice)d.twice|=mask;
    return {s.serial,i,mask};
}
inline void outcome(Ticket t,bool handled,unsigned runs,uint64_t source=0,unsigned groups=0,unsigned triangles=0,bool wrist=false){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++contention;return;}
    if(!size||anchor==Idle||current().serial!=t.serial)return;
    auto& d=current().draws[t.index];
    if(!handled)d.original|=t.mask;
    else if(runs)d.selected|=t.mask;
    else d.suppressed|=t.mask;
    d.runs+=runs;
    if(wrist&&runs)d.wristGroups|=t.mask;
    if(source){
        d.bodyFrame=source;d.bodyGroups|=groups;d.bodyTriangles+=triangles;
        if(!runs)d.bodySkipped|=t.mask;
    }
}

// DrawSelected may consume a group without emitting a draw. Count its actual
// forwards, without duplicating selection rules or calling the selector twice.
template<class DrawFn> inline bool select(void* self,void* device,void* state,void* stream,
                                          bool twice,uint64_t frame,DrawFn original,bool wrist=false,bool* missed=nullptr){
    if(sampling(frame)){
        const auto t=incoming(frame,static_cast<const uint32_t*>(self),uintptr_t(state),stream!=nullptr,twice);
        if(t.serial){
            unsigned runs=0;
            auto emit=[&](void* item,void* dev,void* st,void* data,bool two){
                ++runs;original(item,dev,st,data,two);
            };
            bool handled=HandOnlyGeometry::DrawSelected(self,device,state,stream,twice,frame,emit,missed);
            outcome(t,handled,runs,0,0,0,wrist);
            return handled;
        }
    }
    return HandOnlyGeometry::DrawSelected(self,device,state,stream,twice,frame,original,missed);
}

// Names are valid within a sample only. Never put game addresses in the log.
struct Names {
    uintptr_t keys[128]{};unsigned used{};
    unsigned id(uintptr_t key){
        if(!key)return 0;
        for(unsigned i=0;i<used;++i)if(keys[i]==key)return i+1;
        if(used==std::size(keys))return 999;
        keys[used++]=key;return used;
    }
};
inline void point(FILE* f,Point p){fprintf(f," %.4f,%.4f,%.4f",p.x,p.y,p.z);}
inline void tracking(FILE* f,const char* label,const Transport::Pose& p,unsigned valid){
    const auto& q=p.orientation;const auto& v=p.position;
    fprintf(f," %s=%u,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f",label,valid,v.x,v.y,v.z,q.x,q.y,q.z,q.w);
}
inline void printMotion(FILE* f,const char* label,const Motion& m){
    fprintf(f," %s=%x,%x",label,m.valid,m.rigid);
    if(!m.valid)return;
    for(auto p:m.point)point(f,p);
    for(auto p:m.rootAxis)point(f,p);
    for(auto& axes:m.palmAxis)for(auto p:axes)point(f,p);
}
inline void write(FILE* f,const Sample& s){
    Names n{};
    const auto& c=s.camera;
    fprintf(f,"sample=%u tick=%llu frame=%llu tracking=%llu actor=%u mode=%d ride=%d sprintInput=%d nativeSprint=%d pad=%d,%d,%d dialogue=%d scope=%d headingOverride=%d scale=%.3f heading=%.2f bodyYaw=%.2f posValid=%d player",
        s.serial,c.tick,c.frame,c.tracking,n.id(c.actor),c.mode,c.ride,c.sprint,c.nativeSprint,c.pad,c.stickX,c.stickY,
        c.dialogue,c.scope,c.nativeHeading,c.scale,c.heading,c.bodyYaw,c.positionValid);
    point(f,c.player);fprintf(f," eye");point(f,c.eye);fprintf(f," back");point(f,c.back);
    tracking(f,"head",c.head,c.headValid);tracking(f,"left",c.left.pose,c.left.valid);tracking(f,"right",c.right.pose,c.right.valid);
    fprintf(f," actorCalls=%u poses=%u groups=%u buckets=%u lost=%u unknown=%u\n",
        s.actorCalls,s.poseCount,s.groups,s.drawCount,s.lost,s.unknown);
    fprintf(f,"owner model=%u render=%u bones=%u count=%u",n.id(s.ownerModel),n.id(s.ownerRender),n.id(s.ownerBones),s.ownerCount);
    printMotion(f,"actor",s.actor);
    fprintf(f," layout=%08x\n",s.ownerLayout);
    for(unsigned i=0;i<s.humanCount;i++){
        const auto& h=s.humanEvents[i];
        fprintf(f,"human result=%s flags=%x group=%u mask=%x active=%x\n",
            h.status,h.flags,h.group,h.mask,h.active);
    }
    for(unsigned i=0;i<s.poseCount;++i){
        const auto& p=s.poses[i];
        fprintf(f,"pose frame=%llu actor=%u model=%u render=%u bones=%u palette=%u count=%u flags=%x kind=%u complete=%d",
            p.frame,n.id(p.actor),n.id(p.model),n.id(p.render),n.id(p.bones),n.id(p.palette),p.count,p.flags,p.kind,p.complete);
        printMotion(f,"pre",p.before);printMotion(f,"post",p.after);fputc('\n',f);
    }
    for(unsigned i=0;i<s.bodyCount;++i){
        const auto& b=s.bodies[i];
        constexpr const char* stages[]={"flags","busy","model","solve","shape","buffer","queue","ready"};
        fprintf(f,"body frame=%llu tick=%llu palette=%u mode=%u bones=%u result=%s",
                b.frame,b.tick,n.id(b.palette),b.mode,b.count,stages[unsigned(b.stage)]);
        fprintf(f," totals=%u,%u,%u,%u",b.packets,b.groups,b.fallbacks,b.refusals);
        if(b.stage>=Stage::Solve)fprintf(f," gripBlend=%.4f",b.gripBlend);
        if(b.stage>=Stage::Shape)fprintf(f," motionMs=%.3f travelSpeed=%.2f chestTurn=%.2f",
                                        b.motionMs,b.travelSpeed,b.chestTurn);
        if(b.stage==Stage::Solve||b.stage==Stage::Shape)fprintf(f," height=%.2f",b.height);
        if(b.stage>=Stage::Queue)fprintf(f," prepareUs=%.1f vertexBytes=%u",b.prepareUs,b.vertexBytes);
        if(b.stage>=Stage::Buffer){
            fprintf(f," height=%.2f low=%.4f look=%.4f origin",b.height,b.low,b.look);
            point(f,b.origin);fprintf(f," axis");point(f,b.axis);fprintf(f," room");point(f,b.room);
            for(unsigned side=0;side<2;++side){
                fprintf(f," %s",side?"left":"right");
                for(unsigned j=0;j<(b.mode==2?6u:3u);j++)point(f,b.joint[side][j]);
                point(f,b.normal[side]);
            }
            fprintf(f," edges=%u over2=%u maxStretch=%.4f nearTorso=%.2f front=%.2f steps=%u peakBend=%.2f,%.2f",
                b.tested,b.stretched,b.stretch,b.nearTorso,b.front,b.steps,b.peakBend[0],b.peakBend[1]);
            auto pair=[&](const char* key,const float* values){
                fprintf(f," %s=%.2f,%.2f",key,values[0],values[1]);
            };
            pair("drop",b.drop);pair("give",b.give);pair("relief",b.relief);
            pair("elbowGuide",b.elbowGuide);pair("elbowSwivel",b.elbowSwivel);pair("peakElbow",b.peakElbow);
            pair("peakShoulder",b.peakShoulder);
            fprintf(f," sameFrameSteps=%u",b.sameFrameSteps);
            pair("elbowOut",b.elbowOut);
            pair("roll",b.roll);pair("wristBend",b.wrist);pair("peakRoll",b.peakRoll);
            if(b.mode==2){pair("knee",b.knee);pair("peakAnkle",b.peakAnkle);pair("peakKnee",b.peakKnee);}
            auto edges=[&](const char* key,const EdgeStats& e){
                fprintf(f," %s=%u,%u,%u,%.4f,%.4f,%.4f",key,e.count,e.shortened,e.lengthened,e.low,e.high,e.rms);
            };
            edges("elbowEdges",b.elbow);edges("wristEdges",b.wristBand);edges("otherEdges",b.other);
            edges("midRight",b.middle[0]);edges("midLeft",b.middle[1]);
            pair("midOffset",b.offset);pair("midWidth",b.width);pair("minWidth",b.narrowest);
            pair("tipOffset",b.tipOffset);pair("tipSlide",b.tipSlide);pair("jointSpan",b.jointSpan);
            pair("wristShare",b.wristShare);pair("knuckleBend",b.knuckleBend);pair("rimHeight",b.rimHeight);
            pair("ridgeError",b.ridgeError);pair("palmRollGap",b.palmRollGap);
            pair("across",b.across);pair("flex",b.flex);pair("shaftLength",b.shaftLength);
            pair("quietElbow",b.quietElbow);
            pair("guideStep",b.guideStep);pair("seamSpan",b.seamSpan);pair("cuffSetback",b.cuffSetback);
            fprintf(f," jointStrain=%.6f,%.6f",b.jointStrain[0],b.jointStrain[1]);
            fprintf(f," jointCenter");point(f,b.jointCenter[0]);point(f,b.jointCenter[1]);
            for(unsigned j=0;j<2;j++){
                const auto& c=b.cuff[j];
                fprintf(f," cuff%s=%u,%u,%u,%u,%.4f,%.4f,%.2f",j?"Left":"Right",
                        c.panels,c.pairs,c.underHalf,c.over60,c.minimum,c.maximum,c.crease);
            }
            pair("elbowArc",b.elbowArc);
            if(b.mode==1){
                // Retain the v14 fields for older log readers. There are no shoulder caps.
                fprintf(f," capGaze=-1,-1 capDistance=-1,-1");
                pair("chestEdgeGaze",b.edgeGaze);pair("chestEdgeDistance",b.edgeDistance);
            }
        }
        fputc('\n',f);
    }
    for(unsigned i=0;i<s.drawCount;++i){
        const auto& d=s.draws[i];const auto& v=d.view;
        fprintf(f,"draw frame=%llu render=%u palette=%u state=%u scene=%u tracking=%llu pass=%u eye=%d stereo=%d world=%d lens=%d near=%.4f tag=%u stream=%d calls=%u runs=%u batches=%x in=%x original=%x selected=%x suppressed=%x twice=%x repeat=%x bodyFrame=%llu bodyGroups=%x bodyTriangles=%u bodySkipped=%x wristGroups=%x\n",
            d.frame,n.id(d.render),n.id(d.palette),n.id(d.state),n.id(v.scene),v.tracking,v.pass,v.eye,v.stereo,
            v.world,v.lens,v.nearZ,unsigned(d.witness),d.stream,d.calls,d.runs,d.batches,d.input,d.original,
            d.selected,d.suppressed,d.twice,d.repeat,d.bodyFrame,d.bodyGroups,d.bodyTriangles,d.bodySkipped,d.wristGroups);
    }
}
// Only the existing diagnostics worker calls this. Copy one sample under the
// lock, then format and write with the producer lock released.
inline bool take(Sample& out,uint64_t now){
    std::lock_guard lock(mutex);
    if(!size)return false;
    if(size==1&&anchor!=Idle){
        if(now<current().camera.tick+250)return false;
        anchor=Idle;
    }
    out=queue[first];first=(first+1)%Capacity;--size;
    return true;
}
inline void flush(){
    static char path[128]{};
    Sample s;
    if(!take(s,GetTickCount64()))return;
    if(!*path)sprintf_s(path,"DeusExHRVR-full-body-%lu-%llu.log",GetCurrentProcessId(),GetTickCount64());
    FILE* file{};
    if(LogState::open(Index,&file,path,"a")){
        configure(false);return;
    }
    fprintf(file,"# FullBodyLog v15 pid=%lu contention=%u joints=2,3,4,5,8,9,10,15,96,99,101,125,128,130 axes=2,101,130 body=shoulder,elbow,wrist,[hip,knee,ankle],bendNormal pairs=right,left edges=count,under0.5,over1.6,min,max,rmsDeviation elbowGuideAndSwivel=degreesFromRestPole elbowArc=signedDegreesSinceLastSample chestEdgeGaze=minDegrees chestEdgeDistance=minUnits peakElbow=bodyLocalStepUnits cuffMinRestArea=0.25cm2 tipOffsetAndSlide=80pctSectionUnits jointSpan=coreToPalmPivotUnits jointStrain=maxFractionalEdgeChange prepareUs=cpuModelSolveShapeAndPrivateBuffer vertexBytes=privateVertexBufferSize gripBlend=supportWeight chestTurn=degrees elbowOut=signedOutsideReachUnits sameFrameSteps=newCameraSameFrameAndTick travelSpeed=unitsPerSec peakShoulder=eyeRelativeStepUnits peakKnee=bodyLocalStepUnits peakAnkle=bodyLocalXYStepUnits sprintInputSource=rawButton ridgeError=bandOffShaftDegrees palmRollGap=handBeyondBandDegrees wristGroups=privateHandMask wristShareAndKnuckleBend=degrees rimHeight=radialExcessUnits acrossAndFlex=handLocalDegrees shaftLength=elbowToPalmPivotUnits quietElbow=pathUnitsDuringHandSpeedBelow15UnitsAnd0.70RadPerSec guideStep=peakDegrees seamSpan=bandChordUnits cuffSetback=hemBehindPivotUnitsShirtZero totals=packets,groups,fallbacks,refusals widths=ratioToRest cuff=panels,pairs,underHalfArea,over60deg,minAreaRatio,maxAreaRatio,maxAddedFoldDeg missing=-1\n",
            GetCurrentProcessId(),contention.load());
    unsigned count=0;
    do {write(file,s);++count;}while(count<Capacity&&take(s,GetTickCount64()));
    if(LogState::close(Index,file,s.serial==Limit))configure(false);
}
} // namespace FullBodyTrace
