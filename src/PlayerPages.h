#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cwchar>
#include "StandingEye.h"

// Keep existing page and gesture indices when adding new switches.
// Widths distinguish a real all-off selection from an absent request.
namespace PlayerPages {
enum Option : unsigned { InHand, Secretary, Loot, Gold, HideGun, HideCrosshair,
    Walking, Rotation, Pivot, Realign, ThirdPerson, Ladder,
    AugRight, AugLeft, AugSilent, AugTyphoon, AugVibration, Device, News, Avatar, Crouch, PathFollow, Independent, Stabilize, EyeHeight, Count };
// Widths use separate storage. Bit 18 is available for walk stabilization.
// Bits 19..28 encode gesture assignments and the body selection.
constexpr unsigned bit(unsigned i){return 1u<<(i==Crouch?29:i==PathFollow?30:i==Independent?31:i==Stabilize?18:i);}
constexpr unsigned reading=bit(Walking)-1, room=bit(AugRight)-1-reading;
constexpr unsigned temples=bit(AugRight)|bit(AugLeft), shoulders=bit(AugSilent)|bit(AugTyphoon);
constexpr unsigned augs=temples|shoulders, gestures=augs|bit(AugVibration);
// Keep the existing enable bits. Two spare bits per location encode a change
// from its original action, so old enabled flags still mean the same thing.
enum class Action : unsigned { Off, Vision, Cloak, Silent, Typhoon };
constexpr bool location(unsigned i){return i>=AugRight&&i<AugVibration;}
// Preserve the transport 50 gesture layout when adding a page row.
constexpr unsigned shift(unsigned i){return 19+2*(i-AugRight);}
constexpr unsigned assignments=0xffu<<19, avatarMask=3u<<27;
constexpr unsigned gestureMask=gestures|assignments;
constexpr Action assigned(unsigned flags,unsigned i){
    if(!location(i)||!(flags&bit(i)))return Action::Off;
    return Action(1+((i-AugRight)^((flags>>shift(i))&3u)));
}
inline constexpr const wchar_t* keys[]={
    L"ReaderInHand",L"PocketSecretaryInHand",L"PocketSecretaryLootInHand",L"PocketSecretaryYellow",
    L"ReaderHidesGun",L"ReaderHidesCrosshair",L"PhysicalWalking",L"PhysicalRotation",L"HeadCenteredTurning",
    L"SnapRealign",L"AlignThirdPerson",L"LeftGripLadder",L"AugGestureRight",L"AugGestureLeft",
    L"AugGestureSilent",L"AugGestureTyphoon",L"AugGestureVibration",
    L"ReaderDeviceWidthCm",L"ReaderNewsWidthCm",L"BodyView",L"PhysicalCrouch",L"WalkPathFollow",L"IndependentTracking",L"WalkStabilize",L"PlayerHeightOffsetCm"};
static_assert(sizeof(keys)/sizeof(*keys)==Count);
struct Values {
    uint32_t flags{};
    uint16_t device{};uint8_t news{},eyeCm{};
    bool operator==(const Values&)const=default;
    bool on(unsigned i)const{return (flags&bit(i))!=0;}
    bool present()const{return flags||device||news||eyeCm;}
    bool valid()const{
        if(flags&~((bit(Device)-1)|assignments|avatarMask|bit(Crouch)|bit(PathFollow)|bit(Independent)|bit(Stabilize)) || (flags&avatarMask)==avatarMask)return false;
        for(unsigned i=AugRight;i<AugVibration;++i)
            if(!on(i)&&(flags&(3u<<shift(i))))return false;
        return StandingEye::valid(eyeCm)&&device>=20&&device<=150&&news>=20&&news<=150;
    }
    void assign(unsigned i,Action action){
        if(!location(i)||action>Action::Typhoon)return;
        flags&=~(bit(i)|(3u<<shift(i)));
        if(action!=Action::Off)flags|=bit(i)|(((unsigned(action)-1)^(i-AugRight))<<shift(i));
    }
    unsigned value(unsigned i)const{
        if(i==EyeHeight)return eyeCm;
        if(i==Avatar)return (flags&avatarMask)>>27;
        // INI 0 and 1 retain their original meaning. Explicit actions use 2..5.
        if(location(i)&&on(i))return (flags&(3u<<shift(i)))?1+unsigned(assigned(flags,i)):1;
        return i==Device?device:i==News?news:unsigned(on(i));
    }
    bool enabled(unsigned i)const{
        if(!valid())return false;
        if(i==PathFollow||i==Stabilize)return on(Walking);
        if(i==Independent||i==Avatar||i==Crouch||i==InHand||(i>=Walking&&i<Device))return true;
        if(!on(InHand))return false;
        if(i==Loot||i==Gold)return on(Secretary);
        return i!=HideCrosshair||on(HideGun);
    }
};
static_assert(sizeof(Values)==8);
inline bool ReadPathFollow(const wchar_t* path){
    return GetPrivateProfileIntW(L"VR",keys[PathFollow],1,path)==1;
}
inline Values Read(const wchar_t* path){
    Values v{};
    for(unsigned i=0;i<Device;++i){
        const unsigned setting=GetPrivateProfileIntW(L"VR",keys[i],1,path);
        if(location(i)&&setting>=2&&setting<=5)v.assign(i,Action(setting-1));
        else if(i<AugRight?setting!=0:setting==1)v.flags|=bit(i);
    }
    auto width=[&](unsigned i,unsigned fallback){
        unsigned n=GetPrivateProfileIntW(L"VR",keys[i],fallback,path);
        return uint8_t(n>=20&&n<=150?n:fallback);
    };
    wchar_t heightText[32]{};
    if(GetPrivateProfileStringW(L"VR",keys[EyeHeight],L"",heightText,32,path)){
        wchar_t* end{};
        const long cm=std::wcstol(heightText,&end,10);
        if(end!=heightText&&!*end&&cm>=-50&&cm<=35)v.eyeCm=uint8_t(StandingEye::encode(int(cm)));
    }else{
        const auto old=GetPrivateProfileIntW(L"VR",L"StandingEyeCm",0,path);
        if(StandingEye::legacy(old))v.eyeCm=uint8_t(old);
    }
    v.device=width(Device,30);v.news=width(News,42);
    const unsigned body=GetPrivateProfileIntW(L"VR",keys[Avatar],0,path);
    if(body<=2)v.flags|=body<<27;
    if(GetPrivateProfileIntW(L"VR",keys[Crouch],0,path)==1)v.flags|=bit(Crouch);
    if(ReadPathFollow(path))v.flags|=bit(PathFollow);
    if(GetPrivateProfileIntW(L"VR",keys[Stabilize],1,path)==1)v.flags|=bit(Stabilize);
    if(GetPrivateProfileIntW(L"VR",keys[Independent],0,path)==1)v.flags|=bit(Independent);
    return v;
}
struct Edit {
    Values before{},after{};
    // Local to the disk writer. A previous attempt may have written a subset
    // even though live pages are published only after complete success.
    uint32_t retryMask{};
    void includePrior(const Edit& prior){
        if(!after.present()||!prior.after.present()||before!=prior.before)return;
        retryMask=prior.retryMask;
        for(unsigned i=0;i<Count;++i)
            if(prior.before.value(i)!=prior.after.value(i))retryMask|=1u<<i;
    }
    bool valid()const{return !after.present()||(before.valid()&&after.valid()&&
        (before.eyeCm==after.eyeCm||!StandingEye::legacy(after.eyeCm)));}
    bool save(const wchar_t* path)const{
        if(!valid())return false;
        if(!after.present())return true;
        for(unsigned i=0;i<Count;++i){
            if(before.value(i)==after.value(i)&&!(retryMask&(1u<<i)))continue;
            wchar_t text[12]{};
            if(i==EyeHeight){
                if(StandingEye::legacy(after.eyeCm))return false;
                swprintf_s(text,L"%d",StandingEye::decode(after.eyeCm));
                if(!WritePrivateProfileStringW(L"VR",keys[i],text,path)||Read(path).eyeCm!=after.eyeCm)return false;
                continue;
            }
            swprintf_s(text,L"%u",after.value(i));
            if(!WritePrivateProfileStringW(L"VR",keys[i],text,path)||
               GetPrivateProfileIntW(L"VR",keys[i],999,path)!=after.value(i))return false;
        }
        return true;
    }
};
// Present publishes a complete verified selection. Consume it on the game thread.
inline std::atomic<Values> pending{};
inline std::atomic<unsigned> cold{};
}
