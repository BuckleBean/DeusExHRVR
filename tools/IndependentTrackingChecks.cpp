// Offline. The fake runtime never talks to OpenXR or creates a graphics device.
#include "IndependentTrackingXR.h"
#include <cstdio>
#include <cassert>
#include <atomic>

namespace T=IndependentTracking;
namespace Fake {
std::atomic<unsigned> waits{},views{},locations{};
std::atomic<bool> block{},ignoreRender{},dropHand{},invalidViews{},fail{};
HANDLE started{},release{};
std::atomic<bool>* cancelOnViews{};
XrTime target=200;
template<class U> U handle(uintptr_t n){return (U)n;}
}
extern "C" {
XRAPI_ATTR XrResult XRAPI_CALL xrWaitFrame(XrSession,const XrFrameWaitInfo* info,XrFrameState* fs){
    using namespace Fake;
    assert(info->type==XR_TYPE_FRAME_WAIT_INFO&&fs->type==XR_TYPE_FRAME_STATE);
    ++waits;SetEvent(started);
    if(block)assert(WaitForSingleObject(release,3000)==WAIT_OBJECT_0);
    fs->predictedDisplayTime=target;fs->shouldRender=!ignoreRender;
    return fail?XR_ERROR_SESSION_LOST:XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrLocateViews(XrSession,const XrViewLocateInfo* info,XrViewState* st,
        uint32_t n,uint32_t* count,XrView* v){
    using namespace Fake;
    assert(n==2&&info->displayTime==target&&info->space==handle<XrSpace>(1));
    if(cancelOnViews)*cancelOnViews=true;
    ++views;st->viewStateFlags=invalidViews?3:15;*count=2;
    v[0].pose.position.x=10;v[1].pose.position.x=20;v[0].fov.angleLeft=-1;v[1].fov.angleRight=1;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrLocateSpace(XrSpace s,XrSpace relative,XrTime time,XrSpaceLocation* l){
    using namespace Fake;
    assert(relative==handle<XrSpace>(1)&&time==target);
    ++locations;l->locationFlags=dropHand&&s==handle<XrSpace>(4)?3:15;
    l->pose.position.x=float(uintptr_t(s));return XR_SUCCESS;
}
}

static bool ready(Transport::Preview& slot,uint64_t id){
    for(unsigned i=0;i<1500;++i){
        if(!InterlockedCompareExchange(&slot.lock,1,0)){
            bool ok=slot.pose.id==id;
            InterlockedExchange(&slot.lock,0);
            if(ok)return true;
        }
        Sleep(1);
    }
    return false;
}
int main(){
    using namespace Fake;
    static_assert(sizeof(Transport::Preview)==312&&alignof(Transport::Preview)>=8);
    started=CreateEventW(nullptr,FALSE,FALSE,nullptr);release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    assert(started&&release);
    Transport::Header h{};h.generation=1;
    Transport::Tracking normal{};
    normal.id=10;normal.displayTime=100;normal.tick=GetTickCount64();
    normal.valid=1;normal.reserved=14;
    normal.leftGrip.valid=normal.rightGrip.valid=normal.leftController.valid=normal.rightController.valid=1;
    h.tracking=normal;
    T::Spaces s{handle<XrSpace>(1),handle<XrSpace>(2),handle<XrSpace>(3),handle<XrSpace>(4),handle<XrSpace>(5),handle<XrSpace>(6)};
    const auto session=handle<XrSession>(1);
    T::Camera c;T::Overlap worker;
    auto launch=[&](){return worker.begin(session,s,&h,normal,true);};
    auto choose=[&](Transport::Tracking& t){return c.choose(h.preview,h.generation,t,GetTickCount64());};
    assert(!launch()&&!worker.finish().called);
    auto t=normal;
    assert(choose(t)==T::Pick::Normal);
    c.used(h.preview,h.generation,t);
    assert(launch()&&!launch());
    assert(WaitForSingleObject(started,3000)==WAIT_OBJECT_0);
    assert(ready(h.preview,11));
    auto job=worker.finish();
    assert(waits==1&&views==1&&locations==5&&job.called&&job.frame.predictedDisplayTime==200);
    assert(job.start&&job.done>=job.start&&job.published>=job.done&&!worker.finish().called);
    assert(c.choose(h.preview,1,t,GetTickCount64(),false)==T::Pick::Normal&&t.id==10);
    t.gamepad.buttons=47;t.controllerButtons=2;t.reserved|=0x4200;
    assert(choose(t)==T::Pick::Previewed&&t.id==11&&t.displayTime==200);
    assert(t.head.position.x==2&&t.eyes[0].pose.position.x==10&&t.eyes[1].pose.position.x==20);
    assert(t.eyes[0].left==-1&&t.eyes[1].right==1);
    assert(t.leftGrip.pose.position.x==6&&t.rightGrip.pose.position.x==5);
    assert(t.leftController.aim.position.x==4&&t.rightController.aim.position.x==3);
    assert(t.gamepad.buttons==47&&t.controllerButtons==2&&t.reserved==(14|0x4200));
    assert(h.tracking.id==10&&h.tracking.head.position.x==0&&h.rendered.tracking.id==0);
    puts("PASS one predicted time for both eyes, head, aim and grips without changing input or the primary channel");
    c.used(h.preview,1,t);
    Transport::TrackingReader reader{};
    Transport::Tracking cached{};
    assert(reader.Read(&h,cached,GetTickCount64()));
    h.trackingLock=1;
    assert(reader.Read(&h,cached,GetTickCount64())&&reader.reused==1&&cached.id==10);
    assert(c.choose(h.preview,1,cached,GetTickCount64(),false)==T::Pick::Held&&cached.id==11);
    assert(reader.latest.id==10&&T::receipt(h.preview)==11);
    h.trackingLock=0;
    puts("PASS a busy primary mailbox cannot advance a cached sample or rewind the selected pose");
    t=normal;assert(choose(t)==T::Pick::Held&&t.id==11);
    t.head.position.x=999;t.gamepad.buttons=5;
    assert(choose(t)==T::Pick::Held&&t.head.position.x==2&&t.gamepad.buttons==5);
    c.clear(&h.preview);assert(!launch()&&T::receipt(h.preview)==0);
    t=normal;assert(choose(t)==T::Pick::Normal);
    c.used(h.preview,1,t);
    auto candidate=h.preview.pose;
    auto reject=[&](Transport::Tracking test){
        assert(T::publish(h.preview,1,test));auto original=normal;
        assert(choose(original)==T::Pick::Normal&&original.id==10);
    };
    auto bad=candidate;bad.id=12;reject(bad);
    bad=candidate;bad.displayTime=100;reject(bad);
    bad=candidate;bad.leftGrip.valid=0;reject(bad);
    bad=candidate;bad.reserved&=~Transport::HeadTracked;reject(bad);
    bad=candidate;bad.tick=normal.tick+10000;reject(bad);
    bad=candidate;bad.tick=normal.tick-500;reject(bad);
    assert(T::publish(h.preview,2,candidate)&&choose(t)==T::Pick::Normal);
    h.preview.lock=1;assert(!T::publish(h.preview,1,candidate)&&choose(t)==T::Pick::Normal);
    h.preview.lock=0;h.generation=2;
    assert(choose(t)==T::Pick::Normal&&!T::receipt(h.preview));
    h.generation=1;c.used(h.preview,1,normal);
    puts("PASS held pose, live disable, busy slot, stale, invalid, discontinuous and regenerated poses");
    for(int i=0;i<5;++i){
        fail=i==0;invalidViews=i==1;dropHand=i==2;ignoreRender=i==3;target=i==4?100:200;
        h.preview.pose={};assert(launch());
        assert(WaitForSingleObject(started,3000)==WAIT_OBJECT_0);
        Sleep(5);job=worker.finish();
        assert(job.called&&job.published==0&&h.preview.pose.id==0);
        assert((i==0)==XR_FAILED(job.result));
    }
    assert(waits==6);
    fail=invalidViews=dropHand=ignoreRender=false;target=200;
    block=true;
    assert(launch()&&WaitForSingleObject(started,3000)==WAIT_OBJECT_0);
    assert(choose(t)==T::Pick::Normal);
    c.clear(&h.preview);SetEvent(release);worker.reset();
    assert(waits==7&&h.preview.pose.id==0&&!worker.finish().called);
    puts("PASS wait errors, invalid tracking, skipped render, cancellation and shutdown during an outstanding wait");
    block=false;c.used(h.preview,1,normal);
    std::atomic<bool> cancelled{};cancelOnViews=&cancelled;
    const auto oldLocations=locations.load();
    assert(!T::refresh(session,s,target,t,cancelled)&&locations.load()==oldLocations);
    cancelOnViews=nullptr;
    puts("PASS cancellation during view location skips all remaining pose calls");
    for(int i=0;i<500;++i){
        unsigned before=waits.load();assert(launch());
        job=worker.finish();assert(waits==before+unsigned(job.called));
        assert(!worker.finish().called);
    }
    worker.reset();CloseHandle(started);CloseHandle(release);
    printf("PASS %zu-bit single-consumption and cancellation stress\n",sizeof(void*)*8);
}
