#pragma once
#include "ReaderTextDelivery.h"
#include <initializer_list>

namespace SecretaryExperiment {
// Instance-only drawing transaction. No texture/resource/global-class mutations.
// Caller holds the native page operation guard; valid is checked before EVERY call.
class ReaderBackdropTheme {
public:
    enum class Result { Refused, Applied, Restored, RestoreFailed, LostOwner };
    struct Api {ColorApi properties;TextApi calls;bool(*valid)(void*,uint64_t);};
private:
    Api api_{};void* movie_{};uint64_t session_{};bool attempted_{};
    bool created_{},touched_{};double depth_{},dynamic_{};bool visible_{};
    const char* stage_="preflight";
    bool lookupOk_{},aliasOk_{};unsigned lookupType_{};double measuredWidth_{},measuredHeight_{};
    static constexpr const char* root="_root.IReader_mc";
    static constexpr const char* alias="_root.__psBacking";
    static constexpr const char* panel="_root.IReader_mc.__psPanel";
    bool live()const{return api_.valid&&api_.valid(movie_,session_);}
    void drop(MovieValue& v){
        if((v.type&0x40)&&v.interfacePtr&&live()){
            void* p{};std::memcpy(&p,&v.number,sizeof(p));api_.properties.drop(v.interfacePtr,&v,p);
        }
        v={};
    }
    bool get(const std::string& path,MovieValue& v){return live()&&api_.properties.get(movie_,&v,path.c_str());}
    bool set(const std::string& path,const MovieValue& v){return live()&&api_.properties.set(movie_,path.c_str(),&v);}
    bool invoke(const std::string& path,MovieValue& out,std::initializer_list<MovieValue> args){
        return live()&&api_.calls.invoke(movie_,path.c_str(),&out,args.begin(),unsigned(args.size()));
    }
    bool call(const std::string& path,std::initializer_list<MovieValue> args={}){
        MovieValue out{};const bool ok=invoke(path,out,args);drop(out);return ok&&live();
    }
    static MovieValue num(double n){MovieValue v{};v.type=3;v.number=n;return v;}
    bool number(const std::string& path,double& n,bool method=false){
        MovieValue v{};const bool got=method?invoke(path,v,{}):get(path,v);
        const bool ok=got&&v.type==3&&std::isfinite(v.number);if(ok)n=v.number;drop(v);return ok&&live();
    }
    bool flag(const std::string& path,bool& b){
        MovieValue v{};const bool got=get(path,v);bool ok=false;
        if(got&&v.type==2){unsigned char byte{};std::memcpy(&byte,&v.number,1);b=byte!=0;ok=true;}
        else if(got&&v.type==3&&std::isfinite(v.number)){b=v.number!=0;ok=true;}
        drop(v);return ok&&live();
    }
    bool writeFlag(const std::string& path,bool b){
        MovieValue v{};v.type=2;unsigned char byte=b?1:0;std::memcpy(&v.number,&byte,1);
        const bool wrote=set(path,v);bool actual{};const bool read=flag(path,actual);return wrote&&read&&actual==b;
    }
    bool writeNumber(const std::string& path,double n){
        const bool wrote=set(path,num(n));double actual{};const bool read=number(path,actual);return wrote&&read&&std::abs(actual-n)<0.01;
    }
    bool absent(const char* path){
        MovieValue v{};get(path,v);const bool empty=v.type==0;drop(v);return empty&&live();
    }
    bool sameDepth(const char* path,double expected){double d{};return number(std::string(path)+".getDepth",d,true)&&d==expected;}
    bool rollback(){
        bool ok=true;
        if(created_){
            ok=writeFlag(std::string(panel)+"._visible",false)&&ok;
            double d{};
            if(number(std::string(panel)+".getDepth",d,true)){
                if(d==depth_){const bool swapped=call(std::string(panel)+".swapDepths",{num(dynamic_)});ok=swapped&&ok;}
                else if(d!=dynamic_)ok=false;
            }else ok=false;
        }
        if(touched_){
            const bool originalDepth=sameDepth(alias,depth_);
            ok=originalDepth&&ok;
            // Never reveal a backing stranded above text by a failed depth swap.
            ok=writeFlag(std::string(alias)+"._visible",originalDepth&&visible_)&&ok;
        }
        // Hidden scratch clip/alias may remain until this owned movie retires.
        // No removal at guessed depths, no destructor calls through stale owners.
        return ok;
    }
    bool perform(){
        double alpha{};
        if(!number(std::string(root)+"._alpha",alpha)||!absent(alias)||!absent(panel))return false;
        stage_="background lookup";
        MovieValue background{};
        const bool got=invoke(std::string(root)+".getInstanceAtDepth",background,{num(-16383)});
        lookupOk_=got;lookupType_=background.type;
        if(!got||!(background.type&0x40)||!background.interfacePtr){drop(background);return false;}
        const bool bound=set(alias,background);drop(background);
        aliasOk_=bound;
        if(!bound||!sameDepth(alias,-16383))return false;
        depth_=-16383;
        double x{},y{},w{},h{},rotation{};
        if(!number(std::string(alias)+"._x",x)||!number(std::string(alias)+"._y",y)||
           !number(std::string(alias)+"._width",w)||!number(std::string(alias)+"._height",h)||
           !number(std::string(alias)+"._rotation",rotation)||!flag(std::string(alias)+"._visible",visible_))return false;
        // Pinned reader backing only; refuse to cover an unexpected child/layout.
        stage_="background geometry";measuredWidth_=w;measuredHeight_=h;
        if(std::abs(x-42.85)>1||std::abs(y-39.45)>1||w<510||w>519||h<595||h>605||std::abs(rotation)>0.01)return false;
        stage_="new layer";
        if(!number(std::string(root)+".getNextHighestDepth",dynamic_,true)||dynamic_<0||dynamic_>100000||std::floor(dynamic_)!=dynamic_)return false;
        std::string name="__psPanel";
        created_=true;
        if(!call(std::string(root)+".createEmptyMovieClip",{BorrowedString(name),num(dynamic_)})||
           !sameDepth(panel,dynamic_)||!writeFlag(std::string(panel)+"._visible",false)||
           !writeNumber(std::string(panel)+"._x",x)||!writeNumber(std::string(panel)+"._y",y))return false;
        stage_="draw panel";
        const std::string p=panel;
        const double l=1,t=1,r=w-1,b=h-1,c=20;
        if(!call(p+".lineStyle",{num(2),num(0xE9B94F),num(100)})||
           !call(p+".beginFill",{num(0x14120E),num(100)})||
           !call(p+".moveTo",{num(l+c),num(t)})||!call(p+".lineTo",{num(r-c),num(t)})||
           !call(p+".curveTo",{num(r),num(t),num(r),num(t+c)})||!call(p+".lineTo",{num(r),num(b-c)})||
           !call(p+".curveTo",{num(r),num(b),num(r-c),num(b)})||!call(p+".lineTo",{num(l+c),num(b)})||
           !call(p+".curveTo",{num(l),num(b),num(l),num(b-c)})||!call(p+".lineTo",{num(l),num(t+c)})||
           !call(p+".curveTo",{num(l),num(t),num(l+c),num(t)})||!call(p+".endFill"))return false;
        double drawnWidth{},drawnHeight{};
        if(!number(p+"._width",drawnWidth)||!number(p+"._height",drawnHeight)||
           std::abs(drawnWidth-w)>4||std::abs(drawnHeight-h)>4)return false;
        stage_="commit layer";touched_=true;
        if(!writeFlag(std::string(alias)+"._visible",false)||!call(p+".swapDepths",{num(depth_)})||
           !sameDepth(panel,depth_)||!sameDepth(alias,dynamic_)||!writeFlag(p+"._visible",true))return false;
        return true;
    }
public:
    const char* stage()const{return stage_;}
    bool lookupOk()const{return lookupOk_;}unsigned lookupType()const{return lookupType_;}
    bool aliasOk()const{return aliasOk_;}
    double width()const{return measuredWidth_;}double height()const{return measuredHeight_;}
    Result restore(){
        if(!attempted_)return Result::Refused;
        if(!live())return Result::LostOwner;
        const bool ok=rollback();return !live()?Result::LostOwner:ok?Result::Restored:Result::RestoreFailed;
    }
    Result apply(Api api,void* movie,uint64_t session){
        if(attempted_||!movie||!session||!api.properties.get||!api.properties.set||!api.properties.drop||!api.calls.invoke||!api.valid)return Result::Refused;
        api_=api;movie_=movie;session_=session;if(!live())return Result::Refused;attempted_=true;
        if(perform())return Result::Applied;
        if(!live())return Result::LostOwner;
        const bool ok=rollback();return !live()?Result::LostOwner:ok?Result::Restored:Result::RestoreFailed;
    }
};
}
