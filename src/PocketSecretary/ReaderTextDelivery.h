#pragma once
#include "ReaderColorAccess.h"
#include <string>
#include <utility>
#include <limits>

namespace SecretaryExperiment {
using ReadByte=bool(*)(std::uint32_t,char&);
inline bool CopyEngineString(std::uint32_t address,ReadByte read,std::size_t limit,std::string& out){
    if(!address||!read||!limit)return false;
    std::string copy;
    for(std::size_t i=0;i<limit;++i){
        if(i>std::numeric_limits<std::uint32_t>::max()-address)return false;
        char c{};
        if(!read(address+static_cast<std::uint32_t>(i),c))return false;
        if(!c){out=std::move(copy);return true;}
        copy.push_back(c);
    }
    return false; // Never silently truncate a potentially meaningful message.
}
struct OwnedMessage {
    std::string title,body;
    unsigned metadataCharacters{}; // Only the explicitly prepended From/To prefix.
    bool capture(std::uint32_t titleAddress,std::uint32_t bodyAddress,ReadByte read,std::size_t limit){
        std::string t,b;
        if(!CopyEngineString(titleAddress,read,limit,t)||!CopyEngineString(bodyAddress,read,limit,b))return false;
        title=std::move(t);body=std::move(b);return true;
    }
};
struct TextApi {
    using Invoke=bool(__thiscall*)(void*,const char*,MovieValue*,const MovieValue*,unsigned);
    Invoke invoke;
    ColorApi::Drop drop;
};
inline MovieValue BorrowedString(const std::string& s){
    MovieValue v{};v.type=4;
    const char* p=s.c_str();std::memcpy(&v.number,&p,sizeof(p));return v;
}
inline bool DeliverText(const TextApi& api,void* liveOwnedWrapper,const OwnedMessage& message){
    if(!liveOwnedWrapper||!api.invoke||!api.drop)return false;
    // OwnedMessage must remain immutable/alive throughout and conservatively until
    // unregister. A true return is API success, NOT proof of visible pixels.
    const MovieValue args[]{BorrowedString(message.title),BorrowedString(message.body)};
    MovieValue result{};
    const bool invoked=api.invoke(liveOwnedWrapper,"_root.IReader_mc.SetReadableData",&result,args,2);
    if((result.type&0x40)&&result.interfacePtr){
        void* p{};std::memcpy(&p,&result.number,sizeof(p));api.drop(result.interfacePtr,&result,p);
    }
    return invoked;
}
}
