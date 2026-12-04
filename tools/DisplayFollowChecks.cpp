#include "DisplayFollow.h"
#include "CompanionEnvironment.h"
#include <cstdio>
using namespace DisplayFollow;
static int bad;
static void check(bool ok,const char* what){printf("%s: %s\n",ok?"PASS":"FAIL",what);if(!ok)++bad;}
int main() {
    int a,b,c,w1,w2;
    check(Replaces(&a,&w1,&b,&w1),"a new display for the same window replaces the old one");
    check(!Replaces(&a,&w1,&b,&w2),"a display for another window replaces nothing");
    check(!Replaces(&a,&w1,&a,&w1),"a display is not its own replacement");
    check(!Replaces(&a,nullptr,&b,nullptr),"an unknown window replaces nothing");
    check(Owner(&a,&a,&b)==&b,"pairs move to the new display");
    check(Owner(&c,&a,&b)==&c,"pairs from an unrelated display stay where they are");
    check(Owner<int>(nullptr,&a,&b)==nullptr,"nothing is claimed before the first pair");
    check(Owner(Owner(&a,&a,&b),&b,&a)==&a,"a display can come back at an earlier address");
    {   // Companion started without the game's Steam app identity.
        const wchar_t block[]=L"=C:=C:/Games\0PATH=C:/x\0SteamAppId=238010\0steamgameid=238010\0SteamPath=Z:/Steam\0SteamOverlayGameId=238010\0SteamAppIdExtra=1\0";
        std::wstring removed;const auto out=CompanionEnvironment::Without(block,&removed);
        const wchar_t kept[]=L"=C:=C:/Games\0PATH=C:/x\0SteamPath=Z:/Steam\0SteamAppIdExtra=1\0";
        check(out==std::wstring(kept,sizeof(kept)/sizeof(wchar_t)),"the Steam app id variables are left out; everything else is kept, in order");
        check(removed==L"SteamAppId=238010; steamgameid=238010; SteamOverlayGameId=238010","what was left out is reported, names matched in any case");
        std::wstring none;const auto same=CompanionEnvironment::Without(kept,&none);
        check(same==std::wstring(kept,sizeof(kept)/sizeof(wchar_t))&&none.empty(),"a block without them is unchanged");
        const wchar_t only[]=L"SteamAppId=1\0";
        check(CompanionEnvironment::Without(only)==std::wstring(2,L'\0'),"removing every entry still gives a valid empty block");
    }
    return bad;
}
