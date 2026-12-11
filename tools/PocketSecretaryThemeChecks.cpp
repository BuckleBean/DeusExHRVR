#include "../src/PocketSecretary/ReaderTextTheme.h"
#include "../src/PocketSecretary/ReaderBackdropTheme.h"
#include "../src/PocketSecretary/ReaderAccentTheme.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
using namespace SecretaryExperiment;
using R=ReaderTextTheme::Result;
unsigned checks{};
void check(bool b,const char* label){++checks;if(!b){std::printf("FAIL %s\n",label);std::exit(1);}}
struct Movie {std::uint32_t colors[2]{0x123456,0x654321};unsigned reads{},writes{},failRead{},failWrite{},lieWrite{};ReaderTextTheme* reenter{};};
ColorApi api{};
unsigned index(const char* path){
    for(unsigned i=0;i<2;++i)if(std::strcmp(path,ReaderTextTheme::paths[i])==0)return i;
    check(false,"known title/body path");return 0;
}
bool __fastcall get(void* p,void*,MovieValue* out,const char* path){
    auto& m=*static_cast<Movie*>(p);++m.reads;*out={nullptr,3,static_cast<double>(m.colors[index(path)])};
    return m.reads!=m.failRead;
}
bool __fastcall set(void* p,void*,const char* path,const MovieValue* in){
    auto& m=*static_cast<Movie*>(p);++m.writes;
    check(in->type==3&&!in->interfacePtr,"numeric color argument");
    if(m.reenter){
        check(m.reenter->apply(api,p,11,0xE9B94F,true)==R::Refused,"nested recolor refused");
        check(m.reenter->restore(api,p,11,true)==R::Refused,"nested restore refused");
    }
    if(m.writes!=m.lieWrite)m.colors[index(path)]=static_cast<std::uint32_t>(in->number);
    return m.writes!=m.failWrite;
}
void __fastcall drop(void*,void*,MovieValue*,void*){check(false,"unmanaged fixture should not drop");}
bool original(const Movie& m){return m.colors[0]==0x123456&&m.colors[1]==0x654321;}
#include "PocketSecretaryBackdropChecks.h"
#include "PocketSecretaryAccentChecks.h"
int main(){
    BackdropChecks::Run();
    AccentChecks::Run();
    api={reinterpret_cast<ColorApi::Get>(get),reinterpret_cast<ColorApi::Set>(set),reinterpret_cast<ColorApi::Drop>(drop)};
    {Movie m;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,0xEEE7D5,true)==R::Applied&&m.colors[0]==0xE9B94F&&m.colors[1]==0xEEE7D5,"gold title and ivory body applied independently");
     check(t.restore(api,&m,11,true)==R::Restored&&original(m),"two-color theme restores original pair");}
    {Movie m;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,false)==R::Refused&&m.reads==0,"unsafe theme inert");
     check(t.apply(api,&m,0,0xE9B94F,true)==R::Refused,"zero session rejected");
     check(t.apply(api,&m,11,0x1000000,true)==R::Refused,"invalid RGB rejected");
     m.reenter=&t;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::Applied&&m.colors[0]==0xE9B94F&&m.colors[1]==0xE9B94F,"both fields yellow");
     check(t.apply(api,&m,11,0x111111,true)==R::Refused,"second application cannot overwrite original snapshot");
     Movie other;const auto before=m.writes;
     check(t.restore(api,&other,11,true)==R::Refused&&t.restore(api,&m,12,true)==R::Refused&&t.restore(api,&m,11,false)==R::Refused&&m.writes==before,"wrong owner/session/unsafe restore inert");
     check(t.restore(api,&m,11,true)==R::Restored&&original(m)&&!t.pendingRestoration(),"style-off restores distinct originals");
     check(t.restore(api,&m,11,true)==R::Refused,"no repeated restoration after success");}
    for(unsigned fail:{1u,2u}){Movie m;m.failRead=fail;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::NotReadable&&m.writes==0&&original(m),"unreadable original prevents either write");}
    for(unsigned fail:{1u,2u}){Movie m;m.failWrite=fail;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::Restored&&original(m),"mutating failed setter restores pair");}
    for(unsigned lie:{1u,2u}){Movie m;m.lieWrite=lie;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::Restored&&original(m),"lying setter caught by pair readback");}
    for(unsigned fail:{3u,4u}){Movie m;m.failRead=fail;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::Restored&&original(m),"failed pair verification restores originals");}
    {Movie m;ReaderTextTheme t;m.failRead=3;m.failWrite=3;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::RestoreFailed&&m.writes==4&&t.pendingRestoration(),"first restore failure still attempts second and reports uncertainty");
     check(original(m),"setter failure can still have restored bytes");}
    {Movie m;ReaderTextTheme t;check(t.apply(api,&m,11,0xE9B94F,true)==R::Applied,"restore-failure scenario applied");
     m.lieWrite=3;
     check(t.restore(api,&m,11,true)==R::RestoreFailed&&m.colors[0]==0xE9B94F&&m.colors[1]==0x654321,"partial style-off restoration reported explicitly");}
    {Movie m;m.colors[0]=m.colors[1]=0xE9B94F;ReaderTextTheme t;
     check(t.apply(api,&m,11,0xE9B94F,true)==R::Unchanged&&m.writes==0&&!t.pendingRestoration(),"already-yellow fields untouched");}
    std::printf("PASS %u x86 paired-theme assertions; fake engine only\n",checks);
}
