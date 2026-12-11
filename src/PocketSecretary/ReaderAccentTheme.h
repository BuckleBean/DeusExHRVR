#pragma once
#include "ReaderBackdropTheme.h"
#include <array>

namespace SecretaryExperiment {
// Constructs per-instance filters through the native movie API; no script helpers.
// Parent filters keep child arrow color animations warm without changing input.
class ReaderAccentTheme {
public:
    using Create=bool(*)(void*,MovieValue*,const char*,const MovieValue*,unsigned);
    using ReadArray=bool(__thiscall*)(void*,const char*,unsigned,MovieValue*,unsigned);
    struct Api:ReaderBackdropTheme::Api {Create create{};ReadArray readArray{};};
    enum class Result {Refused,Applied,Restored,RestoreFailed,LostOwner};
    static constexpr const char* targets[]={
        "scrollBar_mc.leftArrow_mc","scrollBar_mc.rightArrow_mc","scrollBar_mc.scroller_mc",
        "scrollBar_mc.leftTrigger_mc","scrollBar_mc.rightTrigger_mc",
        "close_btn_mc.bg_outline_mc","close_btn_mc.icon_mc","pc_close_btn.base_mc","pc_close_btn.rollover_mc",
        "scrollBar_mc.__psTrack"};
    static constexpr const char* labels[]={"scrollBar_mc.currentPageIndex_txt","close_btn_mc.textField","pc_close_btn.textField"};
    static constexpr double matrix[20]={
        .299*233/255,.587*233/255,.114*233/255,0,0,
        .299*185/255,.587*185/255,.114*185/255,0,0,
        .299*79/255,.587*79/255,.114*79/255,0,0,
        0,0,0,1,0};
private:
    Api api_{};void* movie_{};uint64_t session_{};bool attempted_{},headerCreated_{},headerOnly_{};
    unsigned touchedFilters_{},touchedLabels_{};std::array<double,3> originals_{};
    const char* stage_="preflight";unsigned target_{};
    static constexpr const char* root="_root.IReader_mc";
    static constexpr const char* header="_root.IReader_mc.__psHeader";
    static constexpr const char* scratch="_root.__psAccentMatrix";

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
    static std::string saved(unsigned i){return "_root.__psAccentSaved"+std::to_string(i);}
    bool create(MovieValue& v,const char* name,const MovieValue* args,unsigned count){
        return live()&&api_.create(movie_,&v,name,args,count)&&(v.type&0x40)&&v.interfacePtr&&live();
    }
    bool verifyMatrix(unsigned i){
        stage_="read filter count";double n{};const auto p=path(targets[i])+".filters";
        if(!number(p+".length",n)||n!=1)return false;
        MovieValue filter{};stage_="read filter array";
        bool ok=live()&&api_.readArray(movie_,p.c_str(),0,&filter,1);
        if(!ok){drop(filter);return false;}
        stage_="bind filter readback";
        ok=ok&&(filter.type&0x40)&&filter.interfacePtr&&set(scratch,filter);drop(filter);
        if(!ok)return false;
        stage_="read matrix array";MovieValue values[20]{};
        ok=live()&&api_.readArray(movie_,(std::string(scratch)+".matrix").c_str(),0,values,20);
        for(unsigned j=0;j<20;++j){ok=ok&&values[j].type==3&&std::isfinite(values[j].number)&&std::abs(values[j].number-matrix[j])<.001;drop(values[j]);}
        return ok&&live();
    }
    bool restore(){bool ok=true;
        if(headerCreated_)ok=write(std::string(header)+"._alpha",0)&&ok;
        for(unsigned i=0;i<touchedFilters_;++i){MovieValue v{};const bool got=object(saved(i),v);
            const bool wrote=got&&set(path(targets[i])+".filters",v);drop(v);double n{};
            const bool read=number(path(targets[i])+".filters.length",n);ok=wrote&&read&&n==0&&ok;
        }
        for(unsigned i=0;i<touchedLabels_;++i)ok=write(path(labels[i])+".textColor",originals_[i])&&ok;
        return ok;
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
        // Reject existing filters rather than replacing unknown effects.
        stage_="capture control filters";
        for(unsigned i=0;i<std::size(targets);++i){target_=i;double count{};
            if(!absent(saved(i))||!number(path(targets[i])+".filters.length",count)||count!=0)return false;
            MovieValue v{};const bool got=object(path(targets[i])+".filters",v);
            const bool bound=got&&set(saved(i),v);drop(v);if(!bound)return false;
        }
        stage_="capture labels";
        for(unsigned i=0;i<std::size(labels);++i)if(!number(path(labels[i])+".textColor",originals_[i])||originals_[i]<0||originals_[i]>0xffffff||std::floor(originals_[i])!=originals_[i])return false;
        for(unsigned i=0;i<std::size(targets);++i){target_=i;
            MovieValue values[20]{},m{},filter{},filters{};
            for(unsigned j=0;j<20;++j)values[j]=num(matrix[j]);
            stage_="construct matrix Array";bool ok=create(m,"Array",values,20);
            if(ok){stage_="construct ColorMatrixFilter";ok=create(filter,"flash.filters.ColorMatrixFilter",&m,1);}drop(m);
            if(ok){stage_="construct filters Array";ok=create(filters,"Array",&filter,1);}drop(filter);
            if(ok){stage_="assign control filters";touchedFilters_=i+1;ok=set(path(targets[i])+".filters",filters);}drop(filters);
            if(!ok||!verifyMatrix(i))return false;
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
        if(!headerOnly&&(!api.create||!api.readArray))return Result::Refused;
        headerOnly_=headerOnly;api_=api;movie_=movie;session_=session;if(!live())return Result::Refused;attempted_=true;
        if(headerOnly_?performHeader():perform())return Result::Applied;
        if(!live())return Result::LostOwner;
        const bool ok=restore();return !live()?Result::LostOwner:ok?Result::Restored:Result::RestoreFailed;
    }
};
}
