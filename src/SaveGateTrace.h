#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>

namespace SaveGateTrace {
struct State {
    uint32_t device{},manager{},state{},counter{},general{},listState{},serial{},pool{};
    unsigned ready{},enabled{},key{},previous{},pending{},kind{},job{},listReady{},overrideWait{},cancel{};
    float delay{},clock{},last{};
    bool edge()const{return key&&!previous;}
    const char* input()const{
        if(!device||!manager)return "missing";
        if(!ready||!enabled)return "inactive";
        if(!key)return "up";
        if(previous)return "held";
        return state==2?"busy":"edge";
    }
    const char* queue()const{
        if(!pending)return "idle";
        if(state)return "busy";
        if(cancel)return "cancel-flag";
        if(!listReady||listState!=3)return "list";
        if(delay>0)return "timer";
        if(counter&&!overrideWait)return "counter";
        return "eligibility";
    }
};
struct History {
    State prior{};
    uint32_t generation{},since{},longest{},lastReport{},request{};
    bool valid{};
    bool sample(const State& s,uint32_t now,uint32_t tap){
        bool reset=!valid||prior.manager!=s.manager||prior.pool!=s.pool||prior.serial>s.serial;
        if(reset){++generation;longest=0;since=now;}
        if(reset||!prior.counter)since=now;
        if(now-since>longest)longest=now-since;
        if(!s.counter)since=now;
        bool report=reset||tap!=request||s.key!=prior.key||s.previous!=prior.previous||
            s.pending!=prior.pending||s.counter!=prior.counter||s.state!=prior.state||
            (s.pending&&(std::strcmp(s.queue(),prior.queue())!=0||now-lastReport>=1000))||now-lastReport>=10000;
        if(report)lastReport=now;
        request=tap;prior=s;valid=true;
        return report;
    }
};
}
