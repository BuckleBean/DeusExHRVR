#include "DisplayFollow.h"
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
    return bad;
}
