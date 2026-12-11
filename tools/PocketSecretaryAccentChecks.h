#pragma once
#include "../src/PocketSecretary/ReaderAccentTheme.h"
#include "../src/PocketSecretary/ReaderMetadataTheme.h"
#include <map>
#include <deque>
namespace AccentChecks {
using T=SecretaryExperiment::ReaderAccentTheme;using V=SecretaryExperiment::MovieValue;
constexpr unsigned targetCount=unsigned(std::size(T::targets));
static_assert(targetCount==10);
struct Object{int target=-1;bool color{};std::array<double,8> values{};double textColor{};};
struct Movie{
    bool live=true,header{},collision{},lie{},badGeometry{},badHelper{},restoreFails{};
    bool trackCollision{},trackMissing{};unsigned trackBadField{};
    unsigned calls{},fail{},lose{},acquired{},released{},draws{};double alpha=100;
    std::array<std::array<double,8>,targetCount> transforms{},originals{};
    double metadataColor=0xeee7d5,bodyColor=0xeee7d5,textLength=36,textHeight=90;
    Movie(){for(unsigned i=0;i<targetCount;++i)transforms[i]=originals[i]={100,100,100,55+double(i),0,0,0,2};}
    std::array<double,3> labels{0x123456,0x234567,0x345678};
    std::deque<Object> objects;std::map<std::string,Object*> aliases;
};
inline Movie* active{};
inline bool valid(void* p,uint64_t s){return p==active&&s==11&&active->live;}
inline void start(Movie& m){check(m.live,"accent never calls lost owner");++m.calls;}
inline bool finish(Movie& m){if(m.calls==m.lose)m.live=false;return m.calls!=m.fail;}
inline void num(V& v,double n){v={};v.type=3;v.number=n;}
inline Object* data(const V& v){Object* p{};std::memcpy(&p,&v.number,4);return p;}
inline void object(Movie& m,V& v,Object* p){v={};v.type=0x48;v.interfacePtr=&m;std::memcpy(&v.number,&p,4);++m.acquired;}
inline void fresh(Movie& m,V& v,int i=-1){m.objects.emplace_back();auto& o=m.objects.back();o.target=i;object(m,v,&o);}
inline std::string path(const char* s){return std::string("_root.IReader_mc.")+s;}
inline bool __fastcall get(void* p,void*,V* out,const char* name){
    auto& m=*static_cast<Movie*>(p);start(m);*out={};const std::string s=name;bool found=false;
    for(unsigned i=0;i<targetCount;++i){const auto t=path(T::targets[i]);
        if(i==9&&!m.aliases.contains(t))continue;
        if(s==t&&!m.aliases.contains(t)){fresh(m,*out,int(i));found=true;}
    }
    for(unsigned i=0;i<3;++i)if(s==path(T::labels[i])+".textColor"){num(*out,m.labels[i]);found=true;}
    if(auto it=m.aliases.find(s);it!=m.aliases.end()){object(m,*out,it->second);found=true;}
    if(s==path("scrollBar_mc.__psTrack")&&m.trackCollision){fresh(m,*out);found=true;}
    const char* fields[]={"._x","._y","._width","._height","._rotation"};
    const double values[]={92,15.55,319.6838,19.950,0};
    for(unsigned i=0;i<std::size(fields);++i)if(s==path("scrollBar_mc.__psTrack")+fields[i]){
        check(m.aliases.contains(path("scrollBar_mc.__psTrack")),"geometry follows track binding");
        num(*out,values[i]+(m.trackBadField==i+1?10:0));found=true;
    }
    for(const auto& [alias,o]:m.aliases){
        for(unsigned j=0;j<8;++j)if(s==alias+"."+T::fields[j]){num(*out,o->values[j]);found=true;}
        if(s==alias+".color"){num(*out,o->textColor);found=true;}
    }
    if(s==path("mainText_mc.text_txt.length")){num(*out,m.textLength);found=true;}
    if(s==path("mainText_mc.text_txt.textHeight")){num(*out,m.textHeight);found=true;}
    if(s=="_root.IReader_mc.__psHeader"&&(m.header||m.collision)){fresh(m,*out);found=true;}
    if(s=="_root.IReader_mc.__psHeader._alpha"&&m.header){num(*out,m.alpha);found=true;}
    if(s=="_root.IReader_mc.__psHeader._width"&&m.header){num(*out,m.badGeometry?100:456.1);found=true;}
    if(s=="_root.IReader_mc.__psHeader._height"&&m.header){num(*out,47.8);found=true;}
    return finish(m)&&found;
}
inline bool __fastcall set(void* p,void*,const char* name,const V* v){
    auto& m=*static_cast<Movie*>(p);start(m);const std::string s=name;bool found=false;
    if(s=="_root.__psControlTransform"||s.starts_with("_root.__psControlColor")||s==path("scrollBar_mc.__psTrack")||s=="_root.__psMetadataFormat"||s=="_root.__psMetadataReadback"){
        check(v->type==0x48,"managed alias type");m.aliases[s]=data(*v);found=true;
    }
    for(const auto& [alias,o]:m.aliases){
        for(unsigned j=0;j<8;++j)if(s==alias+"."+T::fields[j]){o->values[j]=v->number;found=true;}
        if(s==alias+".color"){o->textColor=v->number;found=true;}
    }
    if(s=="_root.IReader_mc.__psHeader._alpha"&&m.header){m.alpha=v->number;found=true;}
    for(unsigned i=0;i<3;++i)if(s==path(T::labels[i])+".textColor"){m.labels[i]=v->number;found=true;}
    check(found,"known accent setter only");return finish(m)&&found;
}
inline bool __fastcall invoke(void* p,void*,const char* name,V* out,const V* args,unsigned count){
    auto& m=*static_cast<Movie*>(p);start(m);*out={};const std::string s=name;bool found=true;
    if(s==path("scrollBar_mc.getInstanceAtDepth")){
        check(count==1&&args[0].type==3&&args[0].number==-16375,"track lookup uses owned scrollbar and authored depth offset");
        if(!m.trackMissing)fresh(m,*out,9);
    }else if(s==path("scrollBar_mc.__psTrack.getDepth"))num(*out,m.trackBadField==6?-16374:-16375);
    else if(s=="_root.IReader_mc.getNextHighestDepth")num(*out,2);
    else if(s=="_root.IReader_mc.createEmptyMovieClip"){
        check(count==2&&args[1].number==2,"header uses queried free depth");m.header=true;fresh(m,*out);
    }else if(s=="_root.IReader_mc.__psHeader.getDepth")num(*out,2);
    else if(s.starts_with("_root.IReader_mc.__psHeader.")){
        check(m.header&&m.alpha==0,"header drawing remains hidden");++m.draws;
        if(s.ends_with("beginFill"))check(count==2&&args[0].number==0xa88132,"header muted gold");
        if(s.ends_with("lineTo")||s.ends_with("moveTo"))check(count==2&&args[0].number>=70.4&&args[0].number<=526.5&&args[1].number>=68.7&&args[1].number<=116.5,"cover confined above title");
    }else if(s.starts_with("_root.__psControlColor")){
        const auto dot=s.find('.',6);const auto alias=s.substr(0,dot);auto* o=m.aliases.at(alias);check(o->color&&o->target>=0,"native Color target");
        if(s.ends_with(".getTransform")){fresh(m,*out);data(*out)->values=m.transforms[o->target];}
        else if(s.ends_with(".setTransform")){check(count==1,"transform takes one object");auto values=data(args[0])->values;
            if(!m.restoreFails||values!=m.originals[o->target])m.transforms[o->target]=values;
            if(m.lie&&values[0]==0)m.transforms[o->target][0]=99;
        }else found=false;
    }else if(s==path("mainText_mc.text_txt.getTextFormat")){
        check(count==2&&args[0].number>=0&&args[1].number<=36,"bounded format read");fresh(m,*out);data(*out)->textColor=args[0].number==0?m.metadataColor:m.bodyColor;
    }else if(s==path("mainText_mc.text_txt.setTextFormat")){
        check(count==3&&args[0].number==0&&args[1].number==14,"only actual metadata range changes");
        if(!m.restoreFails||data(args[2])->textColor!=0xeee7d5)m.metadataColor=data(args[2])->textColor;
        if(m.lie&&m.metadataColor==0xcda04a)m.metadataColor=123;
    }else found=false;
    check(found||m.badHelper,"known existing helper or clip method only");return finish(m)&&found;
}
inline void __fastcall drop(void* p,void*,V*,void*){auto& m=*static_cast<Movie*>(p);check(m.live,"accent no release after owner loss");++m.released;}
inline bool create(void* p,V* out,const char* name,const V* args,unsigned count){
    auto& m=*static_cast<Movie*>(p);start(m);*out={};bool ok=!m.badHelper;
    if(ok){fresh(m,*out);auto& o=*data(*out);const std::string n=name;
        if(n=="Color"){check(count==1&&data(args[0])->target>=0,"Color receives live clip, not a string guessed path");o.color=true;o.target=data(args[0])->target;}
        else check((n=="Object"||n=="TextFormat")&&count==0,"known no-argument constructor");
    }
    return finish(m)&&ok;
}
inline T::Api api(){using namespace SecretaryExperiment;return {{{reinterpret_cast<ColorApi::Get>(get),reinterpret_cast<ColorApi::Set>(set),reinterpret_cast<ColorApi::Drop>(drop)},{reinterpret_cast<TextApi::Invoke>(invoke),reinterpret_cast<ColorApi::Drop>(drop)},valid},create};}
inline bool original(const Movie& m){return m.transforms==m.originals&&m.labels==std::array<double,3>{0x123456,0x234567,0x345678}&&(!m.header||m.alpha==0);}
inline void Run(){
    for(bool headerOnly:{false,true}){
        unsigned calls{};
        {Movie m,ordinary;active=&m;T t;check(t.apply(api(),&ordinary,11,headerOnly)==T::Result::Refused&&m.calls==0,"ordinary reader excluded");check(t.apply(api(),&m,12,headerOnly)==T::Result::Refused,"stale generation excluded");
            check(t.apply(api(),&m,11,headerOnly)==T::Result::Applied,"independent transaction applied");calls=m.calls;
            if(headerOnly)check(m.header&&m.alpha==100&&m.draws==7&&m.transforms==m.originals,"header independent of controls");
            else {check(!m.header,"controls do not create header");for(unsigned i=0;i<targetCount;++i){
                if(std::strcmp(T::targets[i],"close_btn_mc.icon_mc")==0)check(m.transforms[i]==m.originals[i],"button glyph keeps original RGB and alpha contrast");
                else check(m.transforms[i]==std::array<double,8>{0,0,0,m.originals[i][3],233,185,79,m.originals[i][7]},"surrounding gold controls preserve both alpha terms");
            }for(double n:m.labels)check(n==0xeee7d5,"labels ivory");}
            check(m.acquired==m.released,"success releases managed values");check(t.apply(api(),&m,11,headerOnly)==T::Result::Refused,"attempt once");}
        std::printf("Accent %s: %u API positions, each checked for failure and owner loss\n",headerOnly?"header":"controls",calls);
        for(unsigned i=1;i<=calls;++i){Movie m;m.fail=i;active=&m;T t;auto r=t.apply(api(),&m,11,headerOnly);check(r==T::Result::Applied||original(m),"false return after mutation rolls back own transaction");check(m.acquired==m.released,"failure releases live values");}
        for(unsigned i=1;i<=calls;++i){Movie m;m.lose=i;active=&m;T t;check(t.apply(api(),&m,11,headerOnly)==T::Result::LostOwner,"owner loss stops all calls");}
    }
    for(unsigned kind=0;kind<2;++kind){Movie m;active=&m;m.collision=kind==0;m.badGeometry=kind==1;T h,c;
        check(h.apply(api(),&m,11,true)==T::Result::Restored&&original(m),"header failures restore header");
        check(c.apply(api(),&m,11)==T::Result::Applied&&m.transforms[0]!=m.originals[0],"header failure does not block controls");}
    for(unsigned kind=0;kind<2;++kind){Movie m;active=&m;T h,c;check(h.apply(api(),&m,11,true)==T::Result::Applied,"header first");
        m.lie=kind==0;m.badHelper=kind==1;
        check(c.apply(api(),&m,11)==T::Result::Restored&&m.alpha==100,"control failure leaves gold header visible");
        check(m.transforms==m.originals,"original transforms restored");check(m.acquired==m.released,"separate operations release values");}
    {Movie m;active=&m;m.lie=true;m.restoreFails=true;T t;check(t.apply(api(),&m,11)==T::Result::RestoreFailed,"persistent restoration failure explicit");}
    for(unsigned kind=0;kind<8;++kind){Movie m;active=&m;T h,c;
        check(h.apply(api(),&m,11,true)==T::Result::Applied,"header succeeds before track refusal");
        m.trackCollision=kind==0;m.trackMissing=kind==1;m.trackBadField=kind>=2?kind-1:0;
        check(c.apply(api(),&m,11)==T::Result::Restored,"track collision, missing object, wrong geometry/depth refuses controls");
        check(m.alpha==100&&m.transforms==m.originals,"track refusal preserves original controls and independent header");
        check(m.acquired==m.released,"track refusal releases managed values");
    }
    using M=SecretaryExperiment::ReaderMetadataTheme;using MR=M::Result;
    unsigned calls{};
    {Movie m,ordinary;active=&m;M t;check(t.apply(api(),&ordinary,11,14,36)==MR::Refused,"metadata excludes ordinary reader");
     check(t.apply(api(),&m,11,14,36)==MR::Applied&&m.metadataColor==0xcda04a&&m.bodyColor==0xeee7d5,"metadata amber, body ivory");calls=m.calls;
     check(t.apply(api(),&m,11,14,36)==MR::Refused&&m.acquired==m.released,"metadata once, managed refs released");}
    for(unsigned i=1;i<=calls;++i){Movie m;active=&m;m.fail=i;M t;const auto result=t.apply(api(),&m,11,14,36);
        check(result==MR::Applied||m.metadataColor==0xeee7d5,"metadata false-after-side-effect restored");check(m.bodyColor==0xeee7d5&&m.textLength==36&&m.textHeight==90,"message body/layout untouched");check(m.acquired==m.released,"metadata release on failure");}
    for(unsigned i=1;i<=calls;++i){Movie m;active=&m;m.lose=i;M t;check(t.apply(api(),&m,11,14,36)==MR::LostOwner,"metadata stops on owner loss");}
    {Movie m;active=&m;M t;check(t.apply(api(),&m,11,0,36)==MR::Absent&&m.calls==0,"missing metadata does not guess from body");}
    {Movie m;active=&m;M t;check(t.apply(api(),&m,11,14,37)==MR::Refused&&m.metadataColor==0xeee7d5,"native length mismatch refuses range formatting");}
    {Movie m;active=&m;m.lie=true;M t;check(t.apply(api(),&m,11,14,36)==MR::Restored,"lying format readback restored");}
    {Movie m;active=&m;m.lie=m.restoreFails=true;M t;check(t.apply(api(),&m,11,14,36)==MR::RestoreFailed,"metadata restore failure explicit");}
    using SecretaryExperiment::ReaderCharacterCount;
    check(ReaderCharacterCount("From: A\nTo: B\n")==14,"metadata prefix boundary");
    check(ReaderCharacterCount("A\r\nB\rC\n")==6,"reader newline normalization");
    check(ReaderCharacterCount("\xc3\xa9\xe4\xb8\xad")==2,"BMP UTF8 character indexing");
    check(ReaderCharacterCount("\xf0\x9f\x98\x80")==UINT32_MAX,"non-BMP range safely refused");
    check(ReaderCharacterCount("\xe0\x80\x80")==UINT32_MAX&&ReaderCharacterCount("\xc2")==UINT32_MAX,"invalid UTF8 refused");
    std::printf("Metadata: %u API positions, each checked for failure and owner loss\n",calls);
}
}
