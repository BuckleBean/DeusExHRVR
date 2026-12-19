#pragma once
#include "IndependentTracking.h"
#include <openxr/openxr.h>
#include <atomic>
#include <cstring>

// Only the x64 companion can own this job. One optional overlap of the NEXT
// ordinary xrWaitFrame with Host.cpp's existing texture acquisition. No second
// wait or frame, no D3D work on the worker, no input actions or menu callbacks.
namespace IndependentTracking {
struct Spaces {
    XrSpace world{},head{},rightAim{},leftAim{},rightGrip{},leftGrip{};
};
inline bool locate(XrSpace source,XrSpace world,XrTime time,Transport::Pose& pose){
    if(!source)return false;
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    constexpr auto all=XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT|
                       XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if(xrLocateSpace(source,world,time,&location)!=XR_SUCCESS||(location.locationFlags&all)!=all)return false;
    static_assert(sizeof(location.pose)==sizeof(pose));
    memcpy(&pose,&location.pose,sizeof(pose));return true;
}
inline bool refresh(XrSession session,const Spaces& s,XrTime time,Tracking& t,const std::atomic<bool>& arrived){
    XrViewLocateInfo info{XR_TYPE_VIEW_LOCATE_INFO};
    info.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    info.displayTime=time;info.space=s.world;
    XrViewState state{XR_TYPE_VIEW_STATE};
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};uint32_t count{};
    constexpr auto all=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT|
                       XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
    auto update=[&](XrSpace source,Transport::Pose& pose){
        return !arrived.load()&&locate(source,s.world,time,pose);
    };
    if(xrLocateViews(session,&info,&state,2,&count,views)!=XR_SUCCESS||count!=2||
       (state.viewStateFlags&all)!=all||!update(s.head,t.head))return false;
    for(unsigned eye=0;eye<2;++eye){
        auto& e=t.eyes[eye];const auto& v=views[eye];
        memcpy(&e.pose,&v.pose,sizeof(e.pose));
        e.left=v.fov.angleLeft;e.right=v.fov.angleRight;e.up=v.fov.angleUp;e.down=v.fov.angleDown;
    }
    return (!t.leftController.valid||update(s.leftAim,t.leftController.aim))&&
           (!t.rightController.valid||update(s.rightAim,t.rightController.aim))&&
           (!t.leftGrip.valid||update(s.leftGrip,t.leftGrip.pose))&&
           (!t.rightGrip.valid||update(s.rightGrip,t.rightGrip.pose));
}
struct Wait {
    XrFrameState frame{XR_TYPE_FRAME_STATE};
    XrResult result{XR_SUCCESS};
    uint64_t start{},done{},published{};
    bool called{};
};
class Overlap {
    PTP_WORK work{};
    bool pending{},unavailable{},trace{};
    std::atomic<bool> arrived{};
    XrSession session{};
    Spaces spaces{};
    Transport::Header* channel{};
    LONG generation{};
    Tracking previous{};
    Wait output{};
    static uint64_t clockTick(){LARGE_INTEGER q;QueryPerformanceCounter(&q);return uint64_t(q.QuadPart);}
    static void CALLBACK run(PTP_CALLBACK_INSTANCE,void* data,PTP_WORK){
        auto& job=*static_cast<Overlap*>(data);
        auto& out=job.output;
        if(job.arrived.load())return;
        XrFrameWaitInfo info{XR_TYPE_FRAME_WAIT_INFO};
        out.called=true;
        if(job.trace)out.start=clockTick();
        out.result=xrWaitFrame(job.session,&info,&out.frame);
        if(job.trace)out.done=clockTick();
        // Even a cancelled preview must transfer the original wait result.
        if(out.result!=XR_SUCCESS||job.arrived.load()||!out.frame.shouldRender||
           out.frame.predictedDisplayTime<=XrTime(job.previous.displayTime))return;
        auto t=job.previous;
        t.tick=GetTickCount64();++t.id;t.displayTime=uint64_t(out.frame.predictedDisplayTime);
        if(!refresh(job.session,job.spaces,out.frame.predictedDisplayTime,t,job.arrived)||job.arrived.load())return;
        auto& slot=job.channel->preview;
        if(job.generation!=job.channel->generation||receipt(slot)!=job.previous.id)return;
        if(publish(slot,job.generation,t)&&job.trace)out.published=clockTick();
    }
public:
    Overlap()=default;
    Overlap(const Overlap&)=delete;
    Overlap& operator=(const Overlap&)=delete;
    ~Overlap(){reset();}
    bool begin(XrSession xr,const Spaces& s,Transport::Header* ch,const Tracking& t,bool timing){
        if(!ch||!xr||pending||unavailable||!ch->generation||!t.id||!t.displayTime||
           !tracked(t)||receipt(ch->preview)!=t.id)return false;
        if(!work)work=CreateThreadpoolWork(run,this,nullptr);
        if(!work){unavailable=true;return false;}
        session=xr;spaces=s;channel=ch;generation=ch->generation;previous=t;trace=timing;
        output={};arrived=false;pending=true;
        SubmitThreadpoolWork(work);return true;
    }
    Wait finish(){
        if(!pending)return {};
        // Cancel an unstarted job. Otherwise collect the single wait which
        // this frame requires anyway. Always join before changing XR objects.
        arrived=true;WaitForThreadpoolWorkCallbacks(work,TRUE);pending=false;
        return output;
    }
    void reset(){
        finish();
        if(work)CloseThreadpoolWork(work);
        work=nullptr;unavailable=false;channel=nullptr;
    }
};
}
