#pragma once
#include "../src/PocketSecretary/ReaderAccentTheme.h"
#include <map>
#include <deque>
namespace AccentChecks {
using T=SecretaryExperiment::ReaderAccentTheme;using V=SecretaryExperiment::MovieValue;
constexpr unsigned targetCount=unsigned(std::size(T::targets));
static_assert(targetCount==10);
struct Object{int target=-1;bool matrix{},filter{},filters{};std::array<double,20> values{};};
struct Movie{
    bool live=true,header{},collision{},lie{},badGeometry{},badHelper{},restoreFails{};
    bool trackCollision{},trackMissing{};unsigned trackBadField{};
    unsigned calls{},fail{},lose{},acquired{},released{},draws{};double alpha=100;
    std::array<bool,targetCount> filtered{};std::array<std::array<double,20>,targetCount> matrices{};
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
inline void fresh(Movie& m,V& v,int i=-1,bool matrix=false){m.objects.emplace_back();auto& o=m.objects.back();o.target=i;o.matrix=matrix;object(m,v,&o);}
inline std::string path(const char* s){return std::string("_root.IReader_mc.")+s;}
inline bool __fastcall get(void* p,void*,V* out,const char* name){
    auto& m=*static_cast<Movie*>(p);start(m);*out={};const std::string s=name;bool found=false;
    for(unsigned i=0;i<targetCount;++i){const auto t=path(T::targets[i]);
        if(i==9&&!m.aliases.contains(t))continue;
        if(s==t){fresh(m,*out,int(i));found=true;}
        if(s==t+".filters"){fresh(m,*out);found=true;}
        if(s==t+".filters.length"){num(*out,m.filtered[i]?1:0);found=true;}
        const auto prefix=t+".filters.0.matrix.";
        if(s.starts_with(prefix)){num(*out,m.matrices[i][std::stoul(s.substr(prefix.size()))]);found=true;}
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
    if(s.starts_with("_root.__psAccentMatrix.")){
        if(auto it=m.aliases.find("_root.__psAccentMatrix");it!=m.aliases.end()){
            auto k=s.substr(std::strlen("_root.__psAccentMatrix."));num(*out,k=="length"?20:it->second->values[std::stoul(k)]);found=true;
        }
    }
    if(s=="_root.IReader_mc.__psHeader"&&(m.header||m.collision)){fresh(m,*out);found=true;}
    if(s=="_root.IReader_mc.__psHeader._alpha"&&m.header){num(*out,m.alpha);found=true;}
    if(s=="_root.IReader_mc.__psHeader._width"&&m.header){num(*out,m.badGeometry?100:456.1);found=true;}
    if(s=="_root.IReader_mc.__psHeader._height"&&m.header){num(*out,47.8);found=true;}
    return finish(m)&&found;
}
inline bool __fastcall set(void* p,void*,const char* name,const V* v){
    auto& m=*static_cast<Movie*>(p);start(m);const std::string s=name;bool found=false;
    if(s=="_root.__psAccentMatrix"||s.starts_with("_root.__psAccentSaved")||s==path("scrollBar_mc.__psTrack")){check(v->type==0x48,"accent managed alias type");m.aliases[s]=data(*v);found=true;}
    else if(s.starts_with("_root.__psAccentMatrix.")){m.aliases.at("_root.__psAccentMatrix")->values[std::stoul(s.substr(std::strlen("_root.__psAccentMatrix.")))]=v->number;found=true;}
    if(s=="_root.IReader_mc.__psHeader._alpha"&&m.header){m.alpha=v->number;found=true;}
    for(unsigned i=0;i<targetCount;++i)if(s==path(T::targets[i])+".filters"){if(data(*v)->filters){m.filtered[i]=true;m.matrices[i]=data(*v)->values;if(m.lie)m.matrices[i][0]=99;}
        else {check(data(*v)->target==-1&&!data(*v)->matrix,"restore original empty filters only");if(!m.restoreFails)m.filtered[i]=false;}found=true;}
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
    }else found=false;
    check(found||m.badHelper,"known existing helper or clip method only");return finish(m)&&found;
}
inline void __fastcall drop(void* p,void*,V*,void*){auto& m=*static_cast<Movie*>(p);check(m.live,"accent no release after owner loss");++m.released;}
inline bool create(void* p,V* out,const char* name,const V* args,unsigned count){
    auto& m=*static_cast<Movie*>(p);start(m);*out={};bool ok=!m.badHelper;
    if(ok){fresh(m,*out);auto& o=*data(*out);const std::string n=name;
        if(n=="Array"&&count==20){o.matrix=true;for(unsigned i=0;i<20;++i){check(args[i].type==3,"matrix constructor numeric arguments");o.values[i]=args[i].number;}}
        else if(n=="flash.filters.ColorMatrixFilter"&&count==1){check(data(args[0])->matrix,"filter constructor matrix");o.filter=true;o.values=data(args[0])->values;}
        else if(n=="Array"&&count==1){check(data(args[0])->filter,"filter list constructor object argument");o.filters=true;o.values=data(args[0])->values;}
        else check(false,"known constructor only");
    }
    return finish(m)&&ok;
}
inline bool __fastcall readArray(void* p,void*,const char* name,unsigned startIndex,V* out,unsigned count){
    auto& m=*static_cast<Movie*>(p);start(m);check(startIndex==0,"array read begins at zero");const std::string s=name;bool found=false;
    for(unsigned i=0;i<targetCount;++i)if(s==path(T::targets[i])+".filters"){
        check(count==1&&m.filtered[i],"read applied filter");fresh(m,out[0]);data(out[0])->filter=true;data(out[0])->values=m.matrices[i];found=true;
    }
    if(s=="_root.__psAccentMatrix.matrix"){
        check(count==20,"read full matrix");const auto* f=m.aliases.at("_root.__psAccentMatrix");check(f->filter,"matrix alias is a filter");
        for(unsigned i=0;i<20;++i)num(out[i],f->values[i]);found=true;
    }
    check(found,"native array path known");return finish(m)&&found;
}
inline T::Api api(){using namespace SecretaryExperiment;return {{{reinterpret_cast<ColorApi::Get>(get),reinterpret_cast<ColorApi::Set>(set),reinterpret_cast<ColorApi::Drop>(drop)},{reinterpret_cast<TextApi::Invoke>(invoke),reinterpret_cast<ColorApi::Drop>(drop)},valid},create,reinterpret_cast<T::ReadArray>(readArray)};}
inline bool original(const Movie& m){for(bool b:m.filtered)if(b)return false;return m.labels==std::array<double,3>{0x123456,0x234567,0x345678}&&(!m.header||m.alpha==0);}
inline void Run(){
    for(bool headerOnly:{false,true}){
        unsigned calls{};
        {Movie m,ordinary;active=&m;T t;check(t.apply(api(),&ordinary,11,headerOnly)==T::Result::Refused&&m.calls==0,"ordinary reader excluded");check(t.apply(api(),&m,12,headerOnly)==T::Result::Refused,"stale generation excluded");
            check(t.apply(api(),&m,11,headerOnly)==T::Result::Applied,"independent transaction applied");calls=m.calls;
            if(headerOnly)check(m.header&&m.alpha==100&&m.draws==7&&!m.filtered[0],"header independent of controls");
            else {check(!m.header,"controls do not create header");for(bool b:m.filtered)check(b,"all controls filtered");for(double n:m.labels)check(n==0xeee7d5,"labels ivory");}
            check(m.acquired==m.released,"success releases managed values");check(t.apply(api(),&m,11,headerOnly)==T::Result::Refused,"attempt once");}
        std::printf("Accent %s: %u API positions, each checked for failure and owner loss\n",headerOnly?"header":"controls",calls);
        for(unsigned i=1;i<=calls;++i){Movie m;m.fail=i;active=&m;T t;auto r=t.apply(api(),&m,11,headerOnly);check(r==T::Result::Applied||original(m),"false return after mutation rolls back own transaction");check(m.acquired==m.released,"failure releases live values");}
        for(unsigned i=1;i<=calls;++i){Movie m;m.lose=i;active=&m;T t;check(t.apply(api(),&m,11,headerOnly)==T::Result::LostOwner,"owner loss stops all calls");}
    }
    for(unsigned kind=0;kind<2;++kind){Movie m;active=&m;m.collision=kind==0;m.badGeometry=kind==1;T h,c;
        check(h.apply(api(),&m,11,true)==T::Result::Restored&&original(m),"header failures restore header");
        check(c.apply(api(),&m,11)==T::Result::Applied&&m.filtered[0],"header failure does not block controls");}
    for(unsigned kind=0;kind<3;++kind){Movie m;active=&m;T h,c;check(h.apply(api(),&m,11,true)==T::Result::Applied,"header first");
        m.lie=kind==0;m.badHelper=kind==1;m.filtered[4]=kind==2;
        check(c.apply(api(),&m,11)==T::Result::Restored&&m.alpha==100,"control failure leaves gold header visible");
        check(!m.filtered[0]&&m.filtered[4]==(kind==2),"control rollback preserves preexisting filters");check(m.acquired==m.released,"separate operations release values");}
    {Movie m;active=&m;m.lie=true;m.restoreFails=true;T t;check(t.apply(api(),&m,11)==T::Result::RestoreFailed&&m.filtered[0],"persistent restoration failure explicit");}
    for(unsigned kind=0;kind<9;++kind){Movie m;active=&m;T h,c;
        check(h.apply(api(),&m,11,true)==T::Result::Applied,"header succeeds before track refusal");
        m.trackCollision=kind==0;m.trackMissing=kind==1;m.trackBadField=kind>=2&&kind<8?kind-1:0;m.filtered[9]=kind==8;
        check(c.apply(api(),&m,11)==T::Result::Restored,"track collision, missing object, wrong geometry/depth or existing filter refuses controls");
        check(m.alpha==100,"track refusal preserves independent header");
        for(unsigned i=0;i<targetCount;++i)check(m.filtered[i]==(i==9&&kind==8),"track refusal preserves original control filters");
        check(m.acquired==m.released,"track refusal releases managed values");
    }
    // Parent filter maps any child tween RGB to the same hue; alpha and black survive.
    for(const auto rgb: {std::array<double,3>{0,0,0},{65,142,146},{192,224,226},{255,255,255}}){double out[3]{};for(unsigned row=0;row<3;++row)for(unsigned c=0;c<3;++c)out[row]+=T::matrix[row*5+c]*rgb[c];
        check(std::abs(out[0]*185-out[1]*233)<.01&&std::abs(out[0]*79-out[2]*233)<.01,"rest and highlight both gold hue");}
    check(T::matrix[15]==0&&T::matrix[16]==0&&T::matrix[17]==0&&T::matrix[18]==1&&T::matrix[19]==0,"filter preserves alpha");
}
}
