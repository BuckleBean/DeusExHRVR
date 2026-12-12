#pragma once
#include "ReaderBackdropTheme.h"
#include <array>

namespace SecretaryExperiment {
// Native Color transforms tint owned control instances; no filter/composite path.
// Alpha and input are preserved. Header is an independent transaction.
class ReaderAccentTheme {
public:
    using Create=bool(*)(void*,MovieValue*,const char*,const MovieValue*,unsigned);
    struct Api:ReaderBackdropTheme::Api {Create create{};};
    enum class Result {Refused,Applied,Restored,RestoreFailed,LostOwner};
    static constexpr const char* targets[]={
        "scrollBar_mc.leftArrow_mc.bg_mc","scrollBar_mc.rightArrow_mc.bg_mc","scrollBar_mc.scroller_mc",
        "scrollBar_mc.leftTrigger_mc","scrollBar_mc.rightTrigger_mc",
        "close_btn_mc.bg_outline_mc","close_btn_mc.icon_mc","pc_close_btn.base_mc","pc_close_btn.rollover_mc",
        "scrollBar_mc.__psTrack"};
    static constexpr const char* labels[]={"scrollBar_mc.currentPageIndex_txt","close_btn_mc.textField","pc_close_btn.textField"};
    static constexpr const char* fields[]={"ra","ga","ba","aa","rb","gb","bb","ab"};
private:
    Api api_{};void* movie_{};uint64_t session_{};bool attempted_{},headerCreated_{},headerOnly_{};
    unsigned touchedControls_{},touchedLabels_{};std::array<double,3> originals_{};
    std::array<std::array<double,8>,std::size(targets)> transforms_{};
    const char* stage_="preflight";unsigned target_{};
    static constexpr const char* root="_root.IReader_mc";
    static constexpr const char* header="_root.IReader_mc.__psHeader";
    static constexpr const char* scratch="_root.__psControlTransform";

    bool live()const{return api_.valid&&api_.valid(movie_,session_);}
    static MovieValue num(double n){MovieValue v{};v.type=3;v.number=n;return v;}
    void drop(MovieValue& v){if((v.type&0x40)&&v.interfacePtr&&live()){void* data{};std::memcpy(&data,&v.number,sizeof(data));api_.properties.drop(v.interfacePtr,&v,data);}v={};}
    bool get(const std::string& p,MovieValue& v){return live()&&api_.properties.get(movie_,&v,p.c_str());}
    bool set(const std::string& p,const MovieValue& v){return live()&&api_.properties.set(movie_,p.c_str(),&v);}
    bool invoke(const std::string& p,MovieValue& v,std::initializer_list<MovieValue> args={}){return live()&&api_.calls.invoke(movie_,p.c_str(),&v,args.begin(),unsigned(args.size()));}
    bool call(const std::string& p,std::initializer_list<MovieValue> args={}){MovieValue v{};const bool ok=invoke(p,v,args);drop(v);return ok&&live();}
    bool number(const std::string& p,double& n,bool method=false){MovieValue v{};const bool got=method?invoke(p,v):get(p,v);const bool ok=got&&v.type==3&&std::isfinite(v.number);if(ok)n=v.number;drop(v);return ok&&live();}
    bool write(const std::string& p,double n){const bool ok=set(p,num(n));double actual{};return number(p,actual)&&ok&&std::abs(actual-n)<.001;}
    bool absent(const std::string& p){MovieValue v{};get(p,v);const bool empty=v.type==0;drop(v);return empty&&live();}
    bool object(const std::string& p,MovieValue& v){return get(p,v)&&(v.type&0x40)&&v.interfacePtr;}
    static std::string path(const char* name){return std::string(root)+"."+name;}
    static std::string saved(unsigned i){return "_root.__psControlColor"+std::to_string(i);}
    bool create(MovieValue& v,const char* name,const MovieValue* args,unsigned count){
        return live()&&api_.create(movie_,&v,name,args,count)&&(v.type&0x40)&&v.interfacePtr&&live();
    }
    bool readTransform(unsigned i,std::array<double,8>& values){
        MovieValue v{};const bool got=invoke(saved(i)+".getTransform",v);
        const bool bound=got&&(v.type&0x40)&&v.interfacePtr&&set(scratch,v);drop(v);
        if(!bound)return false;
        for(unsigned j=0;j<8;++j)if(!number(std::string(scratch)+"."+fields[j],values[j]))return false;
        return true;
    }
    bool putTransform(unsigned i,const std::array<double,8>& values){
        MovieValue v{};bool ok=create(v,"Object",nullptr,0)&&set(scratch,v);drop(v);
        for(unsigned j=0;ok&&j<8;++j)ok=write(std::string(scratch)+"."+fields[j],values[j]);
        if(!ok)return false;
        const bool got=object(scratch,v);
        ok=got&&call(saved(i)+".setTransform",{v});drop(v);
        std::array<double,8> actual{};const bool read=readTransform(i,actual);
        for(unsigned j=0;j<8;++j)ok=ok&&std::abs(actual[j]-values[j])<.01;
        return ok&&read;
    }
    bool restore(){bool ok=true;
        if(headerCreated_)ok=write(std::string(header)+"._alpha",0)&&ok;
        for(unsigned i=0;i<touchedControls_&&live();++i)ok=putTransform(i,transforms_[i])&&ok;
        for(unsigned i=0;i<touchedLabels_&&live();++i)ok=write(path(labels[i])+".textColor",originals_[i])&&ok;
        return ok&&live();
    }
    bool bindTrack(){
        // Sprite 66 is unnamed, at authored depth 9 inside the scrollbar.
        // Bind this owned instance only; never change shared shape 60 (also used by arrows).
        stage_="track lookup";const auto track=path("scrollBar_mc.__psTrack");
        if(!absent(track))return false;
        MovieValue v{};const bool got=invoke(path("scrollBar_mc.getInstanceAtDepth"),v,{num(-16375)});
        const bool bound=got&&(v.type&0x40)&&v.interfacePtr&&set(track,v);drop(v);
        if(!bound)return false;
        stage_="track geometry";double depth{},x{},y{},w{},h{},rotation{};
        if(!number(track+".getDepth",depth,true)||depth!=-16375||
           !number(track+"._x",x)||!number(track+"._y",y)||
           !number(track+"._width",w)||!number(track+"._height",h)||
           !number(track+"._rotation",rotation)||std::abs(x-92)>1||std::abs(y-15.55)>1||
           std::abs(w-319.6838)>1||std::abs(h-19.950)>1||std::abs(rotation)>.01)return false;
        return true;
    }
    bool perform(){
        if(!absent(scratch)||!bindTrack())return false;
        stage_="capture control transforms";
        for(unsigned i=0;i<std::size(targets);++i){target_=i;
            if(!absent(saved(i)))return false;
            MovieValue clip{},color{};const bool got=object(path(targets[i]),clip);
            const bool made=got&&create(color,"Color",&clip,1);drop(clip);
            const bool bound=made&&set(saved(i),color);drop(color);
            if(!bound||!readTransform(i,transforms_[i]))return false;
        }
        stage_="capture labels";
        for(unsigned i=0;i<std::size(labels);++i)if(!number(path(labels[i])+".textColor",originals_[i])||originals_[i]<0||originals_[i]>0xffffff||std::floor(originals_[i])!=originals_[i])return false;
        for(unsigned i=0;i<std::size(targets);++i){target_=i;
            // B and LT/RT contain lettering inside the same artwork: preserve
            // their original contrast. Arrow tint targets only the named bg_mc,
            // leaving the separate arrow glyph untouched. Alpha is preserved.
            const bool icon=std::strcmp(targets[i],"close_btn_mc.icon_mc")==0||
                std::strcmp(targets[i],"scrollBar_mc.leftTrigger_mc")==0||
                std::strcmp(targets[i],"scrollBar_mc.rightTrigger_mc")==0;
            const auto gold=icon?transforms_[i]:
                std::array<double,8>{0,0,0,transforms_[i][3],233,185,79,transforms_[i][7]};
            stage_="apply and verify control transform";touchedControls_=i+1;
            if(!putTransform(i,gold))return false;
        }
        stage_="ivory labels";
        for(unsigned i=0;i<std::size(labels);++i){touchedLabels_=i+1;if(!write(path(labels[i])+".textColor",0xeee7d5))return false;}
        return true;
    }
    bool performHeader(){
        stage_="header preflight";if(!absent(header))return false;
        stage_="header cover";
        // Shape57 occupies only x70.9..526,y69.2..116. Title begins y120.55.
        // A half-pixel overhang covers its antialiased edge without covering text.
        double depth{};if(!number(std::string(root)+".getNextHighestDepth",depth,true)||depth<0||depth>100000||std::floor(depth)!=depth)return false;
        std::string name="__psHeader";headerCreated_=true;
        if(!call(std::string(root)+".createEmptyMovieClip",{BorrowedString(name),num(depth)})||!write(std::string(header)+"._alpha",0))return false;
        double actual{};if(!number(std::string(header)+".getDepth",actual,true)||actual!=depth)return false;
        const std::string h=header;
        if(!call(h+".beginFill",{num(0xa88132),num(100)})||!call(h+".moveTo",{num(70.4),num(68.7)})||
           !call(h+".lineTo",{num(526.5),num(68.7)})||!call(h+".lineTo",{num(526.5),num(116.5)})||
           !call(h+".lineTo",{num(70.4),num(116.5)})||!call(h+".lineTo",{num(70.4),num(68.7)})||!call(h+".endFill"))return false;
        double w{},height{};if(!number(h+"._width",w)||!number(h+"._height",height)||std::abs(w-456.1)>1||std::abs(height-47.8)>1)return false;
        stage_="reveal header";return write(h+"._alpha",100);
    }
public:
    const char* stage()const{return stage_;}unsigned target()const{return target_;}
    Result apply(Api api,void* movie,uint64_t session,bool headerOnly=false){
        if(attempted_||!movie||!session||!api.properties.get||!api.properties.set||!api.properties.drop||!api.calls.invoke||!api.valid)return Result::Refused;
        if(!headerOnly&&!api.create)return Result::Refused;
        headerOnly_=headerOnly;api_=api;movie_=movie;session_=session;if(!live())return Result::Refused;attempted_=true;
        if(headerOnly_?performHeader():perform())return Result::Applied;
        if(!live())return Result::LostOwner;
        const bool ok=restore();return !live()?Result::LostOwner:ok?Result::Restored:Result::RestoreFailed;
    }
};
}
