#pragma once
// Isolated x86 adapter prototype. Caller must validate live wrapper+generation
// on the game thread. This header never discovers or patches game addresses.
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>

namespace SecretaryExperiment {
struct MovieValue { void* interfacePtr{};std::uint32_t type{};double number{}; };
static_assert(sizeof(void*)==4 && sizeof(MovieValue)==16);
static_assert(offsetof(MovieValue,type)==4 && offsetof(MovieValue,number)==8);
struct ColorApi {
    using Get=bool(__thiscall*)(void*,MovieValue*,const char*);
    using Set=bool(__thiscall*)(void*,const char*,const MovieValue*);
    using Drop=void(__thiscall*)(void*,MovieValue*,void*);
    Get get;
    Set set;
    Drop drop;
};
inline bool ReadRGB(const ColorApi& api,void* wrapper,const char* path,std::uint32_t& rgb){
    if(!wrapper||!path||!api.get||!api.drop)return false;
    MovieValue value{};
    const bool got=api.get(wrapper,&value,path);
    const double n=value.number;
    const bool valid=got&&value.type==3&&std::isfinite(n)&&n>=0&&n<=16777215&&std::floor(n)==n;
    if(valid)rgb=static_cast<std::uint32_t>(n);
    // Get can return a managed object/string even on an unexpected property or
    // failed query. Match native managed-value ownership, irrespective of validity.
    if((value.type&0x40)&&value.interfacePtr){
        void* data{};std::memcpy(&data,&value.number,sizeof(data));
        api.drop(value.interfacePtr,&value,data);
    }
    return valid;
}
inline bool WriteRGB(const ColorApi& api,void* wrapper,const char* path,std::uint32_t rgb){
    if(!wrapper||!path||!api.set||rgb>0xFFFFFF)return false;
    MovieValue v{};v.type=3;v.number=rgb;
    return api.set(wrapper,path,&v);
}
enum class ColorResult {Applied,Unchanged,NotReadable,RestoredAfterFailure,RestoreFailed};
inline ColorResult SetVerifiedRGB(const ColorApi& api,void* wrapper,const char* path,std::uint32_t rgb){
    std::uint32_t original{},readback{};
    if(rgb>0xFFFFFF||!ReadRGB(api,wrapper,path,original))return ColorResult::NotReadable;
    if(original==rgb)return ColorResult::Unchanged;
    const bool wrote=WriteRGB(api,wrapper,path,rgb);
    if(wrote&&ReadRGB(api,wrapper,path,readback)&&readback==rgb)return ColorResult::Applied;
    // A false setter result does not prove that the property was unchanged.
    const bool restored=WriteRGB(api,wrapper,path,original);
    return restored&&ReadRGB(api,wrapper,path,readback)&&readback==original?
        ColorResult::RestoredAfterFailure:ColorResult::RestoreFailed;
}
}
