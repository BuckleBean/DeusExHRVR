// Included inside EngineCamera on Win32. Some device views never submit
// the player. Complete only an already tracked player scene, before the
// renderer closes its draw list. Do not wake the actor or draw its weapon.
namespace DeviceHands {
using DeviceTrace::at;
using DeviceTrace::link;
using Finish=bool(__thiscall*)(void*);
using Allocate=void*(__thiscall*)(void*,unsigned,unsigned);
using Submit=void(__thiscall*)(void*,void*);
Finish original{};
Allocate allocate{};
Submit submit{};

struct PoseScope {
    float scale=handDrawScale;
    unsigned index=handPrimIndex;
    BodyView::Actor actor;
    PoseScope(void* owner,float s):actor(uintptr_t(owner),true){
        handDrawScale=s;handPrimIndex=0;wheelHandDrawing=handDrawing=true;
    }
    ~PoseScope(){
        wheelHandDrawing=handDrawing=false;handDrawScale=scale;handPrimIndex=index;
    }
};

DeviceStatus::Outcome enqueue(void* renderer,PoseKey key,Prepared& pose,bool player,bool selective){
    auto owner=key.owner;
    // Re-resolve the selected outfit and its live render instance just as
    // 60C9B0 does. Require the back-reference and both renderer identities.
    uint32_t model{},bones{};
    if(!NativeHandWeapon::OwnerModel(uintptr_t(owner),HandMeshDiagnostic::Read,model,bones))return DeviceStatus::Owner;
    auto actor=link(owner,0x23c);
    const auto index=at<int8_t>(owner,0x220);
    if(index<0||index>31||at<uintptr_t>(actor,0)!=VA(0xaaf48c)||link(actor,8)!=owner)return DeviceStatus::Owner;
    auto instance=link(link(actor,0x14),4u*index);
    auto nativeSkin=link(actor,0x24);
    const auto device=uintptr_t(renderer)-0x10;
    if(at<uintptr_t>(instance,0)!=VA(0xa97bac)||at<uintptr_t>(instance,0x4c)!=device||
       !link(instance,0x2c)||at<uintptr_t>(nativeSkin,0)!=VA(0xa97524)||
       at<uintptr_t>(nativeSkin,0x18)!=device)return DeviceStatus::Instance;
    auto plan=HandOnlyGeometry::Prepare(reinterpret_cast<void*>(model));
    if(!plan||at<uintptr_t>(instance,4)!=plan->render)return DeviceStatus::Model;
    const auto n=plan->boneCount;
    auto skeleton=link(reinterpret_cast<void*>(model),0x68);
    auto table=link(skeleton,4);
    if(!skeleton||at<unsigned>(skeleton,0)!=n||!table)return DeviceStatus::Skeleton;

    // First-person groups only. Keep the player's visibility, shared skin,
    // and material data intact even if the game has hidden all groups.
    const auto groups=at<uint16_t>(reinterpret_cast<void*>(plan->mesh),0x64);
    if(!groups||groups>25)return DeviceStatus::Masks;
    auto masks=link(instance,0x24);
    auto source=link(reinterpret_cast<void*>(plan->render),0x3c);
    unsigned local[25][4]{},normal[25][4]{};
    if(!DeviceTrace::read(masks,0,local,groups*16)||!DeviceTrace::read(source,0,normal,groups*16))return DeviceStatus::Masks;
    for(unsigned i=0;i<groups;++i){
        auto visibility=at<unsigned>(reinterpret_cast<void*>(plan->groups),64*i+32);
        if(visibility!=1&&visibility!=2)return DeviceStatus::Masks;
        local[i][0]=(local[i][0]&~3u)|(visibility==1?0u:1u);
        local[i][2]=visibility==1?normal[i][2]:0;
        key.materials[i]=normal[i][2];
    }
    key.actor=actor;key.instance=instance;key.nativeSkin=nativeSkin;
    key.extra=link(actor,0x2c);key.table=table;
    key.model=model;key.bones=bones;key.groups=groups;

    // A single builder frame can contain more player views than the entire
    // body queue. Share its pose, never the decision to submit a given view.
    // Present can advance between views. The palette witness and age checks
    // still apply even when the builder frame and tracking sample match.
    PoseScope scope(owner,key.scale);
    const auto now=frameId.load();
    const bool reuse=pose.data&&pose.key==key&&
        HandOnlyGeometry::Match(uintptr_t(pose.data),now)==plan&&
        (!key.mode||plan->human||scope.actor.reuseDevice(pose.body,uintptr_t(pose.data),uintptr_t(instance),now));
    // Only suppress a later automatic copy. Keep every native actor request,
    // including a retry of a failed request. For arms/body require evidence
    // that the mesh also reached material admission. A pose alone isn't enough.
    if(selective&&!player&&reuse&&pose.playerQueued)return DeviceStatus::SkippedCopy;
    // Same frame allocator, layout and lifetime as 5380D0. 5412D0 queues
    // the palette pointer at skin+10, never the local skin wrapper.
    const auto bytes=16+80*n;
    auto data=reuse?pose.data:static_cast<unsigned char*>(allocate(renderer,bytes+groups*16,7));
    if(!data||(uintptr_t(data)&15))return DeviceStatus::Allocation;
    alignas(16) uintptr_t skin[]{VA(0xa97524),VA(0xa97564),0,device,uintptr_t(data),uint32_t(key.frame),device,0};
    auto viewMasks=data+bytes;
    if(!reuse){
        *reinterpret_cast<unsigned*>(data)=n;
        if(!DeviceTrace::read(reinterpret_cast<void*>(bones),0,data+16,64))return DeviceStatus::Bones;
        auto vectors=data+16+64*n;
        if(key.extra){
            if(!DeviceTrace::read(key.extra,0,vectors,16*n))return DeviceStatus::Bones;
        }else memset(vectors,0,16*n);
        SkeletonHook(reinterpret_cast<void*>(model),reinterpret_cast<void*>(bones),0,n,skin);
        if(HandOnlyGeometry::Match(uintptr_t(data),frameId.load())!=plan)return DeviceStatus::Palette;
        memcpy(viewMasks,local,groups*16);
    }else if(memcmp(viewMasks,local,groups*16)){
        // A view may have its own flags. Never overwrite an earlier view's masks.
        viewMasks=static_cast<unsigned char*>(allocate(renderer,groups*16,7));
        if(!viewMasks||(uintptr_t(viewMasks)&15))return DeviceStatus::Allocation;
        memcpy(viewMasks,local,groups*16);
    }
    // Expose the temporary masks only to this synchronous model submission.
    // Deferred work retains renderer-owned data and the real instance.
    struct Restore {
        void*& slot;void* saved;
        ~Restore(){slot=saved;}
    } restore{static_cast<void**>(instance)[9],masks};
    restore.slot=viewMasks;
    submit(instance,skin);
    if(!reuse)pose={key,data,scope.actor.hold};
    if(player&&(!key.mode||plan->human||(scope.actor.hold&&scope.actor.hold->submitted.load())))
        pose.playerQueued=true;
    return DeviceStatus::Queued;
}
// Only the device player uses this route. The game can call the actor for a
// different view, or never call it at all. Both the actor and scene close
// request the same validated first-person submission. A pose is not a draw.
void complete(void* renderer,bool fromActor=false){
    using namespace DeviceStatus;
    const auto frame=at<unsigned>(renderer,0x58);
    const auto id=(uint64_t(uintptr_t(renderer))<<32)|frame;
    auto key=link(renderer,0x7c);
    unsigned source=fromActor?ActorRequest:Automatic;
    bool selective=false;
    const auto report=[&](Outcome result,unsigned ordinal=0,unsigned mode=0){
        event(fromActor?DeviceStatus::Player:DeviceStatus::Submit,frame,ordinal,result,mode,source);
        if(ShopLog::live()){
            static thread_local ShopLog::Change change;
            const auto visit=DeviceScreen::session.shopVisit.load();
            if(visit&&change.take(visit,result,source))
                ShopLog::event("hand-submission",visit,frame,result,source|(ordinal<<8));
        }
    };
    if(handDrawing||wheelHandDrawing||!originalSkeleton||HandDrawDiagnostic::hookStatus!=1||
       controllerHandsForceFallback||at<uintptr_t>(renderer,0)!=VA(0xa976fc)||
       !at<unsigned char>(renderer,0x42)||!link(renderer,0x84)){report(Unsupported);return;}
    PoseKey request{};
    Prepared pose;
    unsigned ordinal{},tag{};
    {
        std::lock_guard lock(stateMutex);
        if(!deviceRender.hands||!DeviceViewLocked()){report(Inactive);return;}
        if(!PausedHandsLocked()){report(handsFarFromBody?Far:Suspended);return;}
        const auto& sample=wheelSample;
        if(sample.frame!=id||!sample.camera.active){report(NoSample);return;}
        if(!ModelHandAlignment::DeviceGrips(sample.grips,controllerHandsLeft.load())){report(NoGrip);return;}
        // Only CreateHook's camera-matched views can admit a submission.
        // A CCTV, shadow or reflection without the player camera has no tag.
        auto scene=scenes.FindMutable(key);
        if(!scene||!scene->active||!scene->deviceTag||!scene->deviceScene){report(OtherView);return;}
        ordinal=scene->deviceScene;tag=scene->deviceTag;
        if(tag!=DeviceScreen::session.pointer()){report(StalePage,ordinal);return;}
        if(scene->playerInstance!=current.playerInstance){report(WrongPlayer,ordinal);return;}
        if(scene->deviceFrame!=id||scene->tracking.id!=sample.grips.id){report(WrongPose,ordinal);return;}
        if(scene->handsQueued||scene->handsBusy){report(scene->handsQueued?Already:InProgress,ordinal);return;}
        if(fromActor)scene->handsRequested=true;
        else if(scene->handsRequested)source=ActorRetry;
        selective=deviceRender.selective;
        request.frame=id;request.tracking=sample.grips.id;request.tag=tag;
        request.owner=scene->playerInstance;request.scale=scene->scale;
        request.mode=BodyView::mode.load();
        pose=deviceRender.pose;
        scene->handsBusy=true;
    }
    const auto result=enqueue(renderer,request,pose,source!=Automatic,selective);
    {
        std::lock_guard lock(stateMutex);
        // The engine can recycle an address. Never write a completion into a
        // replacement view, and release a failed reservation for scene close.
        auto scene=scenes.FindMutable(key);
        if(scene&&scene->deviceFrame==id&&scene->deviceScene==ordinal&&scene->deviceTag==tag){
            scene->handsBusy=false;
            scene->handsQueued=result==Queued;
            if(result==Queued)scene->handSource=source;
            else if(result==SkippedCopy)scene->handSource=Suppressed;
            if(result==Queued&&wheelSample.frame==id&&tag==DeviceScreen::session.pointer())
                deviceRender.pose=pose;
        }
    }
    report(result,ordinal,BodyView::mode.load());
}
bool __fastcall finish(void* self,void*){
    if(DeviceScreen::session.live)complete(self);
    return original(self);
}
bool install(){
    if(original)return true;
    auto target=reinterpret_cast<void*>(VA(0x538f50));
    const unsigned char signature[]={0x56,0x8b,0xf1,0x80,0x7e,0x42,0x00,0x74,0x73,0x8b,0x46,0x7c};
    if(memcmp(target,signature,sizeof signature)||
       *reinterpret_cast<uintptr_t*>(VA(0xa976fc)+0x50)!=uintptr_t(target)||
       *reinterpret_cast<uintptr_t*>(VA(0xa976fc)+0x128)!=VA(0x51efd0)||
       *reinterpret_cast<uintptr_t*>(VA(0xa97bac)+0x84)!=VA(0x5412d0))return false;
    allocate=reinterpret_cast<Allocate>(VA(0x51efd0));
    submit=reinterpret_cast<Submit>(VA(0x5412d0));
    if(MH_CreateHook(target,reinterpret_cast<void*>(&finish),reinterpret_cast<void**>(&original))!=MH_OK)return false;
    if(MH_EnableHook(target)==MH_OK)return true;
    MH_RemoveHook(target);original=nullptr;
    return false;
}
}
