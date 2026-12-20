#pragma once
#include "LogState.h"
#include "NativeHeading.h"
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <mutex>

// No game calls, pointers retained for dereferencing or file writes in input / world getters.
// Tick is the same monotonic millisecond clock as LadderTrace.
namespace RoomscaleTrace {
constexpr float Degrees=57.29577951f;
struct Pose {
    float x{},y{},z{},yaw{};
    void write(FILE* f,const char* name)const{
        fprintf(f," %s=%.3f,%.3f,%.3f,%.2f",name,x,y,z,yaw);
    }
};
inline Pose pose(const CameraMath::Matrix& m){
    return {m.m[12],m.m[13],m.m[14],std::atan2(-m.m[8],m.m[9])*Degrees};
}
inline Pose offset(const Transport::Pose& ref,const Transport::Pose& head){
    return pose(CameraMath::HeadWorld(NativeHeading::Base(0,{}),ref,head,1));
}
struct Row {
    uint64_t tick{},frame{},tracking{};
    int mode{},reset{},ride{};
    bool actor{},aim{},heading{},dialogue{},scope{};
    float scale{};
    Pose player{},native{},render{},view{},relative{};
    unsigned queries[3]{},presses{};
    float lastForwardYaw=999.f;
    Pose adjusted{};
    bool slides{},snapPosition{},slide{},snapStart{},catching{};
    float requestX{},requestY{},movedX{},movedY{},progressCm{};
    bool entry{},shop{},snapAlign{};float arrowDeg=999;
    bool rotate{},walk{},follow{},blocked{},pad{};
    int stickX{},stickY{};
    unsigned calls{},issued{},age{};
    bool stabilize{},continued{};float continuationMs{};
    bool path{},paced{},corner{},retreat{},overBound{};
    float elapsedMs{},gap{};
    float turnDeg{},speed{},travelCm{},bodyYaw=999;
    bool pivotOn{},pivotReady{};
    float pivotDeg{},savedCm{},viewStepCm=-1.f;
    void write(FILE* f)const{
        fprintf(f,"%llu frame=%llu tracking=%llu mode=%d reset=%d ride=%d dialogue=%d scope=%d scale=%.2f headingOverride=%d actor=%d aim=%d",
            tick,frame,tracking,mode,reset,ride,dialogue,scope,scale,heading,actor,aim);
        if(actor)player.write(f,"playerAim");
        native.write(f,"native");render.write(f,"base");view.write(f,"view");relative.write(f,"headM");
        adjusted.write(f,"adjustedM");
        fprintf(f," slides=%d snapPosition=%d slide=%d snapStart=%d catching=%d previousMps=%.4f,%.4f measuredCm=%.4f,%.4f forwardCm=%.4f",
            slides,snapPosition,slide,snapStart,catching,requestX,requestY,movedX,movedY,progressCm);
        fprintf(f," entryAlign=%d shopResume=%d snapAlign=%d arrowDeg=%.2f",entry,shop,snapAlign,arrowDeg);
        fprintf(f," rotate=%d walk=%d ready=%d followDeg=%.4f bodyRawDeg=%.2f requestMps=%.3f velocityReads=%u issued=%u creditCm=%.3f stalled=%d pad=%d stick=%d,%d ageMs=%u",
            rotate,walk,follow,turnDeg,bodyYaw,speed,calls,issued,travelCm,blocked,pad,stickX,stickY,age);
        fprintf(f," path=%d paced=%d corner=%d retreat=%d gapM=%.4f movementMs=%.3f overBound=%d",
            path,paced,corner,retreat,gap,elapsedMs,overBound);
        fprintf(f," stabilize=%d continued=%d continuationMs=%.3f",stabilize,continued,continuationMs);
        fprintf(f," pivotOn=%d pivotReady=%d pivotDeg=%.4f avoidedCm=%.3f viewStepCm=%.3f",
            pivotOn,pivotReady,pivotDeg,savedCm,viewStepCm);
        fprintf(f," ladderNative=%u ladderSense=%u ladderView=%u mappedXDown=%u lastForwardYaw=%.2f\n",queries[0],queries[1],queries[2],presses,lastForwardYaw);
    }
};
struct Recorder {
    static constexpr unsigned Limit=80000,Capacity=32;
    static constexpr const char* Path="DeusExHRVR-roomscale.log";
    std::atomic<bool> active{},down{};
    std::atomic<unsigned> queries[3]{},presses{};
    std::atomic<float> forward{999.f};
    void direction(float x,float y){
        if(std::isfinite(x)&&std::isfinite(y)&&x*x+y*y>1.e-8f)
            forward.store(std::atan2(-x,y)*Degrees);
    }
    std::mutex guard,writer;
    Row rows[Capacity]{},batch[Capacity]{};
    unsigned count{},written{};
    uint64_t next{},flushAt{};
    int lastMode=-999,lastRide=-1;
    bool urgent{};
    static constexpr unsigned Id=20;
    static constexpr const char* Previous="DeusExHRVR-roomscale.previous.log";
    bool opened{},linked{};
    bool segment(bool resume){
        FILE* f{};
        if(fopen_s(&f,Path,resume?"a":"w"))return false;
        const bool ok=fprintf(f,"RoomscaleLog v3 ladderStream=%d cap=%u tick=ms xyz=gameUnits yaw=degLeftFromY playerYaw=nativeAimOnlyIfAim1 headM=right,forward,up,yaw reset=1initial/2mod ladderGetter=countsSincePriorSample lastForwardYaw=matrixBeforeNegation/999_unavailable\n",linked,Limit)>0;
        if(fclose(f)||!ok)return false;
        opened=true;return true;
    }
    bool advance(){
        if(written<Limit)return true;
        if(!LogState::rotate(Path,Previous))return false;
        written=0;opened=false;
        return segment(false);
    }
    void fail(){active=false;LogState::error(Id);}
    void start(bool ladder){
        std::lock_guard serial(writer);
        if(active.load())return;
        linked=ladder;
        if(!segment(opened)){fail();return;}
        std::lock_guard lock(guard);
        presses=0;down=false;forward=999.f;for(auto& q:queries)q=0;
        active=true;
    }
    void button(bool x){
        if(x!=down.exchange(x)&&x)++presses;
    }
    bool due(uint64_t tick,int mode,int ride,int reset)const{
        return reset||mode!=lastMode||ride!=lastRide||tick>=next||presses.load()!=0;
    }
    // due and record run on the serialized camera update path.
    void record(Row r){
        std::lock_guard lock(guard);
        if(count==Capacity||!active.load())return;
        for(int i=0;i<3;++i)r.queries[i]=queries[i].exchange(0);
        r.presses=presses.exchange(0);r.lastForwardYaw=forward.exchange(999.f);
        urgent|=r.reset||r.mode!=lastMode||r.ride!=lastRide||r.presses!=0;
        lastMode=r.mode;lastRide=r.ride;next=r.tick+150;
        rows[count++]=r;
    }
    void stop(){
        std::lock_guard serial(writer);
        if(active.exchange(false))flush(0,true);
    }
    void drain(uint64_t now){
        std::unique_lock serial(writer,std::try_to_lock);
        if(serial&&active.load())flush(now,false);
    }
    void flush(uint64_t now,bool force){
        unsigned n{};
        {
            std::lock_guard lock(guard);
            if(!count||(!force&&!urgent&&now<flushAt&&count<Capacity))return;
            n=count;for(unsigned i=0;i<n;++i)batch[i]=rows[i];
            count=0;urgent=false;flushAt=now+1000;
        }
        FILE* f{};
        if(!advance()||fopen_s(&f,Path,"a")){fail();return;}
        for(unsigned i=0;i<n;++i,++written)batch[i].write(f);
        const bool failed=ferror(f)!=0;
        if(fclose(f)||failed)fail();
        else if(n)LogState::note(Id);
    }
};
inline Recorder log;
}
