#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cwchar>

// Six Reading switches, six Roomscale switches, then the optional Aug gestures.
// Widths distinguish a real all-off selection from an absent request.
namespace PlayerPages {
enum Option : unsigned { InHand, Secretary, Loot, Gold, HideGun, HideCrosshair,
    Walking, Rotation, Pivot, Realign, ThirdPerson, Ladder,
    AugRight, AugLeft, AugSilent, AugTyphoon, AugPractice, AugVibration, Device, News, Count };
constexpr unsigned bit(unsigned i){return 1u<<i;}
constexpr unsigned reading=bit(Walking)-1, room=bit(AugRight)-1-reading;
constexpr unsigned temples=bit(AugRight)|bit(AugLeft), shoulders=bit(AugSilent)|bit(AugTyphoon);
constexpr unsigned augs=temples|shoulders, gestures=augs|bit(AugPractice)|bit(AugVibration);
inline constexpr const wchar_t* keys[]={
    L"ReaderInHand",L"PocketSecretaryInHand",L"PocketSecretaryLootInHand",L"PocketSecretaryYellow",
    L"ReaderHidesGun",L"ReaderHidesCrosshair",L"PhysicalWalking",L"PhysicalRotation",L"HeadCenteredTurning",
    L"SnapRealign",L"AlignThirdPerson",L"LeftGripLadder",L"AugGestureRight",L"AugGestureLeft",
    L"AugGestureSilent",L"AugGestureTyphoon",L"AugGesturePractice",L"AugGestureVibration",
    L"ReaderDeviceWidthCm",L"ReaderNewsWidthCm"};
static_assert(sizeof(keys)/sizeof(*keys)==Count);
struct Values {
    uint32_t flags{};
    uint16_t device{},news{};
    bool operator==(const Values&)const=default;
    bool on(unsigned i)const{return (flags&bit(i))!=0;}
    bool present()const{return flags||device||news;}
    bool valid()const{return flags<bit(Device)&&device>=20&&device<=150&&news>=20&&news<=150;}
    unsigned value(unsigned i)const{return i==Device?device:i==News?news:unsigned(on(i));}
    bool enabled(unsigned i)const{
        if(!valid())return false;
        if(i==InHand||(i>=Walking&&i<Device))return true;
        if(!on(InHand))return false;
        if(i==Loot||i==Gold)return on(Secretary);
        return i!=HideCrosshair||on(HideGun);
    }
};
static_assert(sizeof(Values)==8);
inline Values Read(const wchar_t* path){
    Values v{};
    for(unsigned i=0;i<Device;++i){
        const unsigned setting=GetPrivateProfileIntW(L"VR",keys[i],i<AugRight?1:0,path);
        if(i<AugRight?setting!=0:setting==1)v.flags|=bit(i);
    }
    auto width=[&](unsigned i,unsigned fallback){
        unsigned n=GetPrivateProfileIntW(L"VR",keys[i],fallback,path);
        return uint8_t(n>=20&&n<=150?n:fallback);
    };
    v.device=width(Device,30);v.news=width(News,42);
    return v;
}
struct Edit {
    Values before{},after{};
    bool valid()const{return !after.present()||(before.valid()&&after.valid());}
    bool save(const wchar_t* path)const{
        if(!valid())return false;
        if(!after.present())return true;
        for(unsigned i=0;i<Count;++i){
            if(before.value(i)==after.value(i))continue;
            wchar_t text[12]{};swprintf_s(text,L"%u",after.value(i));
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
