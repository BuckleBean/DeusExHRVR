#pragma once
#include <cstdint>

namespace QuickCleanup {
// Numeric identity only. Never dereference addresses retained from a prior callback.
struct Key {
    uint32_t pool{},slot{},serial{},controller{},descriptor{};
    bool operator==(const Key&)const=default;
};
struct Cursor {
    uint32_t stream{},used{},size{},data{};
    bool copied(const Cursor& end)const{
        return stream>=65536 && stream==end.stream && size==end.size &&
            used<=size && size-used>=140 && end.used==used+140 &&
            data>=65536 && data<=UINT32_MAX-140 && end.data==data+140;
    }
};
struct Sample {
    Key id{};
    unsigned type{},flags{},pending{},active{},bound{},family{},key{},mode{},paused{},global{},phase{};
    int refs{};
    float timer{},duration{},step{};
    bool emp()const{return type==562 && bound==7 && family==52 && key==52 && mode==0 && duration==3.f;}
    bool stable()const{return emp() && !pending && flags==0x401 && timer==3.f;}
};
enum class Decision { Ignore, Cancel, Wait, Check };
struct Watch {
    Key id{};
    unsigned manager{},next{};
    bool restored{};
    double elapsed{};
    unsigned idle{};
    bool arm(const Sample& a,const Sample& b,bool copied){
        if(restored||!copied||id!=a.id||id!=b.id||!a.stable()||!b.stable()||
           a.active!=1||b.active!=0){*this={};return false;}
        restored=true;
        return true;
    }
    Decision advance(const Sample& s){
        if(!restored)return Decision::Ignore;
        if(id!=s.id||!s.stable()||s.active||s.refs<0){*this={};return Decision::Cancel;}
        if(s.paused||!(s.step>0 && s.step<=0.25f)){idle=0;return Decision::Wait;}
        elapsed+=s.step;
        idle=s.refs?0:idle+1;
        return elapsed>=s.duration&&idle>=2?Decision::Check:Decision::Wait;
    }
};
}
