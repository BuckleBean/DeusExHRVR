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

void enqueue(void* renderer,void* owner,float scale,uint32_t frame){
    // Re-resolve the selected outfit and its live render instance just as
    // 60C9B0 does. Require the back-reference and both renderer identities.
    uint32_t model{},bones{};
    if(!NativeHandWeapon::OwnerModel(uintptr_t(owner),HandMeshDiagnostic::Read,model,bones))return;
    auto actor=link(owner,0x23c);
    const auto index=at<int8_t>(owner,0x220);
    if(index<0||index>31||at<uintptr_t>(actor,0)!=VA(0xaaf48c)||link(actor,8)!=owner)return;
    auto instance=link(link(actor,0x14),4u*index);
    auto nativeSkin=link(actor,0x24);
    const auto device=uintptr_t(renderer)-0x10;
    if(at<uintptr_t>(instance,0)!=VA(0xa97bac)||at<uintptr_t>(instance,0x4c)!=device||
       !link(instance,0x2c)||at<uintptr_t>(nativeSkin,0)!=VA(0xa97524)||
       at<uintptr_t>(nativeSkin,0x18)!=device)return;
    auto plan=HandOnlyGeometry::Prepare(reinterpret_cast<void*>(model));
    if(!plan||at<uintptr_t>(instance,4)!=plan->render)return;
    const auto n=plan->boneCount;
    auto skeleton=link(reinterpret_cast<void*>(model),0x68);
    if(!skeleton||at<unsigned>(skeleton,0)!=n||!link(skeleton,4))return;

    // First-person groups only. Keep the player's visibility, shared skin,
    // and material data intact even if the game has hidden all groups.
    const auto groups=at<uint16_t>(reinterpret_cast<void*>(plan->mesh),0x64);
    if(!groups||groups>25)return;
    auto masks=link(instance,0x24);
    auto source=link(reinterpret_cast<void*>(plan->render),0x3c);
    unsigned local[25][4]{},normal[25][4]{};
    if(!DeviceTrace::read(masks,0,local,groups*16)||!DeviceTrace::read(source,0,normal,groups*16))return;
    for(unsigned i=0;i<groups;++i){
        auto visibility=at<unsigned>(reinterpret_cast<void*>(plan->groups),64*i+32);
        if(visibility!=1&&visibility!=2)return;
        local[i][0]=(local[i][0]&~3u)|(visibility==1?0u:1u);
        local[i][2]=visibility==1?normal[i][2]:0;
    }
    // Same frame allocator, layout and lifetime as 5380D0. 5412D0 queues
    // the palette pointer at skin+10, never the local skin wrapper.
    const auto bytes=16+80*n;
    auto data=static_cast<unsigned char*>(allocate(renderer,bytes+groups*16,7));
    if(!data||(uintptr_t(data)&15))return;
    *reinterpret_cast<unsigned*>(data)=n;
    if(!DeviceTrace::read(reinterpret_cast<void*>(bones),0,data+16,64))return;
    auto vectors=data+16+64*n;
    if(auto extra=link(actor,0x2c)){
        if(!DeviceTrace::read(extra,0,vectors,16*n))return;
    }else memset(vectors,0,16*n);
    alignas(16) uintptr_t skin[]{VA(0xa97524),VA(0xa97564),0,device,uintptr_t(data),frame,device,0};
    PoseScope pose(owner,scale);
    SkeletonHook(reinterpret_cast<void*>(model),reinterpret_cast<void*>(bones),0,n,skin);
    if(HandOnlyGeometry::Match(uintptr_t(data),frameId.load())!=plan)return;
    // Expose the temporary masks only to this synchronous model submission.
    // Deferred work retains renderer-owned data and the real instance.
    memcpy(data+bytes,local,groups*16);
    struct Restore {
        void*& slot;void* saved;
        ~Restore(){slot=saved;}
    } restore{static_cast<void**>(instance)[9],masks};
    restore.slot=data+bytes;
    submit(instance,skin);
}
void complete(void* renderer){
    if(handDrawing||wheelHandDrawing||!originalSkeleton||HandDrawDiagnostic::hookStatus!=1||
       controllerHandsForceFallback||at<uintptr_t>(renderer,0)!=VA(0xa976fc)||
       !at<unsigned char>(renderer,0x42)||!link(renderer,0x84))return;
    void* player{};float scale{};
    const auto frame=at<unsigned>(renderer,0x58);
    {
        std::lock_guard lock(stateMutex);
        if(!deviceRender.hands||!DeviceViewLocked()||!PausedHandsLocked())return;
        const auto& sample=wheelSample;
        if(sample.frame!=((uint64_t(uintptr_t(renderer))<<32)|frame)||sample.frame==deviceRender.handsFrame||
           !sample.camera.active||!sample.grips.valid||!sample.grips.rightGrip.valid)return;
        const auto scene=scenes.Find(link(renderer,0x7c));
        if(!scene.active||scene.deviceTag!=DeviceScreen::session.pointer()||
           scene.playerInstance!=current.playerInstance||scene.tracking.id!=sample.grips.id)return;
        player=scene.playerInstance;scale=scene.scale;
        deviceRender.handsFrame=sample.frame;
    }
    enqueue(renderer,player,scale,frame);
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
