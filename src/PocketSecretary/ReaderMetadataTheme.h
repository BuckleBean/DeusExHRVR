#pragma once
#include "ReaderAccentTheme.h"

namespace SecretaryExperiment {
// Count BMP text in the reader's character coordinates, normalizing CRLF.
// Refuse ambiguous/non-BMP or malformed input; never guess a formatting range.
inline unsigned ReaderCharacterCount(const std::string& text){
    unsigned count{};
    for(size_t i=0;i<text.size();){
        const auto c=static_cast<unsigned char>(text[i++]);unsigned cp=c,more{};
        if(c>=0xc2&&c<=0xdf){cp=c&31;more=1;}
        else if(c>=0xe0&&c<=0xef){cp=c&15;more=2;}
        else if(c>=0x80||c==0)return UINT32_MAX;
        const unsigned extra=more;
        while(more--){if(i==text.size())return UINT32_MAX;const auto d=static_cast<unsigned char>(text[i++]);if((d&0xc0)!=0x80)return UINT32_MAX;cp=(cp<<6)|(d&63);}
        if((extra==2&&cp<0x800)||(cp>=0xd800&&cp<=0xdfff))return UINT32_MAX;
        if(cp=='\r'&&i<text.size()&&text[i]=='\n')++i;
        ++count;
    }
    return count;
}
class ReaderMetadataTheme {
public:
    using Api=ReaderAccentTheme::Api;
    enum class Result {Refused,Absent,Applied,Restored,RestoreFailed,LostOwner};
private:
    Api api_{};void* movie_{};uint64_t session_{};bool attempted_{};
    unsigned end_{};double length_{},height_{};const char* stage_="preflight";
    static constexpr const char* field="_root.IReader_mc.mainText_mc.text_txt";
    static constexpr const char* format="_root.__psMetadataFormat";
    static constexpr const char* readback="_root.__psMetadataReadback";
    bool live()const{return api_.valid(movie_,session_);}
    static MovieValue num(double n){MovieValue v{};v.type=3;v.number=n;return v;}
    void drop(MovieValue& v){if((v.type&0x40)&&v.interfacePtr&&live()){void* p{};std::memcpy(&p,&v.number,sizeof(p));api_.properties.drop(v.interfacePtr,&v,p);}v={};}
    bool get(const std::string& p,MovieValue& v){return live()&&api_.properties.get(movie_,&v,p.c_str());}
    bool set(const std::string& p,const MovieValue& v){return live()&&api_.properties.set(movie_,p.c_str(),&v);}
    bool number(const std::string& p,double& n){MovieValue v{};const bool got=get(p,v);const bool ok=got&&v.type==3&&std::isfinite(v.number);if(ok)n=v.number;drop(v);return ok&&live();}
    bool absent(const char* p){MovieValue v{};get(p,v);const bool ok=v.type==0;drop(v);return ok&&live();}
    bool invoke(const char* method,MovieValue& v,const MovieValue* args,unsigned count){return live()&&api_.calls.invoke(movie_,(std::string(field)+method).c_str(),&v,args,count);}
    bool color(unsigned begin,unsigned end,double expected){
        MovieValue v{};const MovieValue args[]{num(begin),num(end)};
        const bool got=invoke(".getTextFormat",v,args,2);
        const bool bound=got&&(v.type&0x40)&&v.interfacePtr&&set(readback,v);drop(v);
        double n{};return bound&&number(std::string(readback)+".color",n)&&n==expected;
    }
    bool applyColor(unsigned rgb){
        if(!set(std::string(format)+".color",num(rgb)))return false;
        MovieValue v{},out{};const bool got=get(format,v);
        const MovieValue args[]{num(0),num(end_),v};
        const bool ok=got&&(v.type&0x40)&&v.interfacePtr&&invoke(".setTextFormat",out,args,3);drop(out);drop(v);
        return ok&&color(0,end_,rgb);
    }
    bool unchangedLayout(){double n{},h{};return number(std::string(field)+".length",n)&&number(std::string(field)+".textHeight",h)&&n==length_&&std::abs(h-height_)<.01;}
public:
    const char* stage()const{return stage_;}
    Result apply(Api supplied,void* movie,uint64_t generation,unsigned end,unsigned expectedLength){
        if(attempted_||!movie||!generation||!supplied.valid||!supplied.properties.get||!supplied.properties.set||!supplied.properties.drop||!supplied.calls.invoke||!supplied.create)return Result::Refused;
        api_=supplied;movie_=movie;session_=generation;if(!live())return Result::Refused;attempted_=true;
        if(!end)return Result::Absent;
        if(end==UINT32_MAX||expectedLength==UINT32_MAX||end>=expectedLength)return Result::Refused;
        end_=end;stage_="capture metadata range";
        if(!absent(format)||!absent(readback)||!number(std::string(field)+".length",length_)||length_!=expectedLength||
           !number(std::string(field)+".textHeight",height_)||!color(0,end_,0xeee7d5))return live()?Result::Refused:Result::LostOwner;
        stage_="create metadata format";MovieValue v{};
        const bool made=live()&&api_.create(movie_,&v,"TextFormat",nullptr,0);
        const bool bound=made&&(v.type&0x40)&&v.interfacePtr&&set(format,v);drop(v);
        if(!bound)return live()?Result::Refused:Result::LostOwner;
        stage_="apply amber metadata";
        if(applyColor(0xcda04a)&&unchangedLayout()&&color(end_,expectedLength,0xeee7d5))return Result::Applied;
        if(!live())return Result::LostOwner;
        const bool restored=applyColor(0xeee7d5)&&unchangedLayout();
        return !live()?Result::LostOwner:restored?Result::Restored:Result::RestoreFailed;
    }
};
}
