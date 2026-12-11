#pragma once
#include "../src/PocketSecretary/ReaderBackdropTheme.h"
#include <string>
namespace BackdropChecks {
using T=SecretaryExperiment::ReaderBackdropTheme;
using V=SecretaryExperiment::MovieValue;
struct Movie {
    bool live=true,alias{},created{},oldVisible=true,newVisible=true,failSwap{};
    double oldDepth=-16383,newDepth=0,x{},y{},width=514.3;
    unsigned calls{},fail{},lose{},acquired{},released{},draws{};
};
inline Movie* active{};
inline bool valid(void* p,uint64_t session){return p==active&&session==11&&active->live;}
inline bool finish(Movie& m){if(m.calls==m.lose)m.live=false;return m.calls!=m.fail;}
inline void object(Movie& m,V& v){v={};v.type=0x48;v.interfacePtr=&m;void* p=&m;std::memcpy(&v.number,&p,4);++m.acquired;}
inline void number(V& v,double n){v={};v.type=3;v.number=n;}
inline bool __fastcall get(void* p,void*,V* v,const char* name){
    auto& m=*static_cast<Movie*>(p);check(m.live,"no property read after owner loss");++m.calls;*v={};
    const std::string s=name;bool found=true;
    if(s=="_root.IReader_mc._alpha")number(*v,100);
    else if(s=="_root.__psBacking"){if(m.alias)object(m,*v);else found=false;}
    else if(s=="_root.IReader_mc.__psPanel"){if(m.created)object(m,*v);else found=false;}
    else if(s.find("_root.__psBacking.")==0&&m.alias){
        const auto k=s.substr(18);
        if(k=="_x")number(*v,42.85);else if(k=="_y")number(*v,39.45);
        else if(k=="_width")number(*v,m.width);else if(k=="_height")number(*v,600.064);
        else if(k=="_rotation")number(*v,0);else if(k=="_visible")number(*v,m.oldVisible?1:0);else found=false;
    }else if(s.find("_root.IReader_mc.__psPanel.")==0&&m.created){
        const auto k=s.substr(27);
        if(k=="_x")number(*v,m.x);else if(k=="_y")number(*v,m.y);
        else if(k=="_visible")number(*v,m.newVisible?1:0);
        else if(k=="_width")number(*v,m.draws==12?514.3:0);
        else if(k=="_height")number(*v,m.draws==12?600.064:0);else found=false;
    }else found=false;
    return finish(m)&&found;
}
inline bool __fastcall set(void* p,void*,const char* name,const V* v){
    auto& m=*static_cast<Movie*>(p);check(m.live,"no property write after owner loss");++m.calls;
    const std::string s=name;unsigned char bit{};std::memcpy(&bit,&v->number,1);
    if(s=="_root.__psBacking"){check(v->type==0x48&&v->interfacePtr==&m,"object alias uses returned managed value on same movie");m.alias=true;}
    else if(s=="_root.__psBacking._visible")m.oldVisible=bit!=0;
    else if(s=="_root.IReader_mc.__psPanel._visible"){if(!m.created)return finish(m)&&false;m.newVisible=bit!=0;}
    else if(s=="_root.IReader_mc.__psPanel._x")m.x=v->number;
    else if(s=="_root.IReader_mc.__psPanel._y")m.y=v->number;
    else check(false,"known instance-only setter path");
    return finish(m);
}
inline bool __fastcall invoke(void* p,void*,const char* name,V* out,const V* args,unsigned count){
    auto& m=*static_cast<Movie*>(p);check(m.live,"no method call after owner loss");++m.calls;*out={};
    const std::string s=name;bool found=true;
    if(s=="_root.IReader_mc.getInstanceAtDepth"){
        check(count==1&&args[0].number==-16383,"background queried at actual script depth");object(m,*out);
    }else if(s=="_root.__psBacking.getDepth"){if(m.alias)number(*out,m.oldDepth);else found=false;}
    else if(s=="_root.IReader_mc.getNextHighestDepth")number(*out,0);
    else if(s=="_root.IReader_mc.createEmptyMovieClip"){
        check(count==2&&args[0].type==4&&args[1].number==0,"new layer uses vacant dynamic depth");m.created=true;object(m,*out);
    }else if(s=="_root.IReader_mc.__psPanel.getDepth"){if(m.created)number(*out,m.newDepth);else found=false;}
    else if(s=="_root.IReader_mc.__psPanel.swapDepths"){
        check(count==1&&args[0].number==m.oldDepth,"swap targets known original backing depth");
        if(m.failSwap)return false;
        std::swap(m.oldDepth,m.newDepth);
    }else if(s.find("_root.IReader_mc.__psPanel.")==0){
        check(m.created&&!m.newVisible,"draw only hidden owned layer");++m.draws;
        if(s.ends_with("lineStyle"))check(count==3&&args[0].number==2&&args[1].number==0xE9B94F,"thin gold outline arguments");
        if(s.ends_with("beginFill"))check(count==2&&args[0].number==0x14120E&&args[1].number==100,"opaque warm-dark fill arguments");
    }else found=false;
    return finish(m)&&found;
}
inline void __fastcall drop(void* p,void*,V*,void*){auto& m=*static_cast<Movie*>(p);check(m.live,"no managed release after owner loss");++m.released;}
inline T::Api api(){
    using namespace SecretaryExperiment;
    return {{reinterpret_cast<ColorApi::Get>(get),reinterpret_cast<ColorApi::Set>(set),reinterpret_cast<ColorApi::Drop>(drop)},
        {reinterpret_cast<TextApi::Invoke>(invoke),reinterpret_cast<ColorApi::Drop>(drop)},valid};
}
inline void Run(){
    unsigned calls{};
    {Movie m,ordinary;active=&m;T t;
        check(t.apply(api(),&ordinary,11)==T::Result::Refused&&m.calls==0,"ordinary movie cannot be styled");
        check(t.apply(api(),&m,12)==T::Result::Refused,"wrong generation cannot be styled");
        const auto r=t.apply(api(),&m,11);
        if(r!=T::Result::Applied)std::printf("backdrop stage %s result %u\n",t.stage(),unsigned(r));
        check(r==T::Result::Applied&&!m.oldVisible&&m.newVisible&&m.newDepth==-16383&&m.draws==12,"dark outlined layer replaces only owned backing");
        calls=m.calls;check(m.acquired==m.released,"all successful managed results released");
        check(t.apply(api(),&m,11)==T::Result::Refused,"one styling attempt per owner");
        check(t.restore()==T::Result::Restored&&m.oldVisible&&!m.newVisible&&m.oldDepth==-16383,"explicit restore reverses swap and visibility");
        check(ordinary.calls==0&&ordinary.oldVisible,"ordinary e-book untouched");}
    for(unsigned i=1;i<=calls;++i){Movie m;m.fail=i;active=&m;T t;const auto r=t.apply(api(),&m,11);
        check(r==T::Result::Applied||(m.oldVisible&&m.oldDepth==-16383&&(!m.created||!m.newVisible)),"single failed call restores original backing even after mutation");
        check(m.acquired==m.released,"failure paths release managed results");}
    for(unsigned i=1;i<=calls;++i){Movie m;m.lose=i;active=&m;T t;
        check(t.apply(api(),&m,11)==T::Result::LostOwner,"owner loss stops transaction and restoration calls");}
    {Movie m;m.width=100;active=&m;T t;
        check(t.apply(api(),&m,11)==T::Result::Restored&&!m.created&&m.oldVisible,"unexpected background geometry refuses without drawing");}
    {Movie m;m.alias=true;active=&m;T t;
        check(t.apply(api(),&m,11)==T::Result::Restored&&!m.created,"existing private alias prevents collision");}
    {Movie m;active=&m;T t;check(t.apply(api(),&m,11)==T::Result::Applied,"persistent restore-failure setup");m.failSwap=true;
        check(t.restore()==T::Result::RestoreFailed&&!m.oldVisible&&!m.newVisible,"failed reverse swap never reveals backing above text");}
}
}
