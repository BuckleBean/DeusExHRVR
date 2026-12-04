#pragma once
#include "HandHitSound.h"
#include <cstring>
#include <limits>
struct TestHitAudio {
    bool fault{},available{true},created{true},positioned{true},failPosition{},failCreate{},failClose{},failGain{};
    unsigned lookups{},creates{},positions{},closes{},id{},gains{};
    float at[4]{},gain{1.f};
    void* Lookup(unsigned value){++lookups;id=value;return available?this:nullptr;}
    bool Create(void*){++creates;if(failCreate)fault=true;return created&&!fault;}
    bool Gain(float g){++gains;if(failGain)return false;gain=g;return true;}
    bool Position(const float* p){++positions;memcpy(at,p,sizeof(at));if(failPosition)fault=true;return positioned&&!fault;}
    void Close(){++closes;if(failClose)fault=true;}
};
template<class Check>void HandHitSoundChecks(Check check) {
    using namespace HandHitSound;
    const float contact[3]{-12345.f,6543.f,201.f};
    for(int mode=0;mode<3;mode++) {
        TestHitAudio a;
        auto r=Play(mode!=0,mode!=1,false,mode==2?nullptr:contact,2.f,a);
        check(r==Result::Skipped&&!a.lookups&&!a.creates&&!a.closes,"impact sound: disabled/rejected/missing position makes no audio calls");
    }
    {TestHitAudio a;
        check(Play(true,true,true,contact,2.f,a)==Result::Queued&&a.id==2197&&a.gain==2.f&&a.closes==1,"impact sound: a weapon hit plays the same sound");}
    {TestHitAudio a;float bad[3]{0,std::numeric_limits<float>::infinity(),0};
        check(Play(true,true,false,bad,2.f,a)==Result::Skipped&&!a.lookups,"impact sound: invalid position cannot start playback");}
    {TestHitAudio a;a.available=false;
        check(Play(true,true,false,contact,2.f,a)==Result::Unavailable&&!a.creates&&!a.closes,"impact sound: unloaded definition is skipped without creating a sound");}
    {TestHitAudio a;
        check(Play(true,true,false,contact,1.f,a)==Result::Queued&&a.id==2197&&a.creates==1&&a.positions==1&&a.closes==1&&
            a.at[0]==contact[0]&&a.at[1]==contact[1]&&a.at[2]==contact[2]&&a.at[3]==1,"impact sound: authored definition positioned in world coordinates and reference released once");}
    {TestHitAudio a;a.created=false;
        check(Play(true,true,false,contact,2.f,a)==Result::Unavailable&&!a.gains&&!a.positions&&a.closes==1,"impact sound: empty creation result still releases temporary reference");}
    {TestHitAudio a;a.positioned=false;
        check(Play(true,true,false,contact,2.f,a)==Result::Unavailable&&a.closes==1,"impact sound: expired sound reference is released");}
    {TestHitAudio a;
        check(Play(true,true,false,contact,2.f,a)==Result::Queued&&a.gains==1&&a.gain==2.f&&a.positions==1&&a.closes==1,"impact sound: its own gain is raised once, then it is placed and released");}
    {TestHitAudio a;
        check(Play(true,true,false,contact,1.f,a)==Result::Queued&&!a.gains,"impact sound: at the game's own level the gain is left alone");}
    {TestHitAudio a;a.failGain=true;
        check(Play(true,true,false,contact,2.f,a)==Result::Queued&&a.positions==1&&a.closes==1,"impact sound: a gain that cannot be set still plays at the game's level");}
    check(Gain(DefaultVolumePercent)==10.f&&Gain(10)==.5f&&Gain(1000)==10.f&&Gain(5000)==20.f&&Gain(100)==1.f,"impact sound: volume setting 1000% by default, kept within 50-2000%");
    for(int stage=0;stage<3;stage++) {
        TestHitAudio a;a.failCreate=stage==0;a.failPosition=stage==1;a.failClose=stage==2;
        check(Play(true,true,false,contact,2.f,a)==Result::Fault&&a.closes==1,"impact sound: creation/position/release fault is reported with one cleanup attempt");
    }
}
