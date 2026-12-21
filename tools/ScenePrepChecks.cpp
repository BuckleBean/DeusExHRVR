// Standalone x86 test. All detours below target this test's own synthetic calls.
#include "ScenePrepHooks.h"
#include "RenderPrep.h"
#include "PocketSecretaryNativeHooks.h"
#include <cassert>
#include <thread>
#include <cstdio>
namespace S=SlowFrame::Scene;
namespace N=S::Native;
namespace H=PocketSecretaryNativeHooks;
using namespace SlowFrame;
static unsigned runs{},waits{},arg{},uiCalls{},frameCalls{};
static HANDLE eventHandle{};
static DWORD WINAPI fixtureWait(HANDLE h,DWORD ms){
    ++waits;assert(h==eventHandle&&ms==0);
    DWORD r=WaitForSingleObject(h,ms);
    SetLastError(1357);return r;
}
static N::WaitFn importSlot=fixtureWait;
__declspec(naked) DWORD __cdecl waitPath(HANDLE,DWORD){
    __asm push [esp+8]
    __asm push [esp+8]
    __asm call dword ptr [importSlot]
    __asm ret
}
__declspec(naked) void task(){
    __asm inc dword ptr [runs]
    __asm mov eax,[eax]
    __asm ret
}
__declspec(naked) unsigned __fastcall workPath(unsigned*){
    __asm mov eax,ecx
    __asm call task
    __asm ret
}
static unsigned __cdecl hud(){++uiCalls;return 79;}
static unsigned __cdecl frame(unsigned a,unsigned b){++frameCalls;return a+b;}
static void __cdecl effects(unsigned a){arg=a;}
static unsigned __cdecl world(){return 71;}
static unsigned __fastcall joined(void* p,void*){
    assert(p==&arg);
    unsigned x=0x12345678;
    assert(workPath(&x)==x);
    assert(waitPath(eventHandle,0)==WAIT_TIMEOUT&&GetLastError()==1357);
    assert(SetEvent(eventHandle));
    assert(waitPath(eventHandle,0)==WAIT_OBJECT_0&&GetLastError()==1357);
    return 42;
}
static void attachSites(){
    assert(MH_Initialize()==MH_OK);
    auto w=reinterpret_cast<unsigned char*>(&waitPath)+8;
    auto r=reinterpret_cast<unsigned char*>(&workPath)+2;
    assert(w[0]==0xff&&w[1]==0x15&&r[0]==0xe8);
    N::waitImport=&importSlot;N::afterWait=w+6;N::runTarget=(void*)&task;N::afterRun=r+5;
    assert(N::attach(w,(void*)&N::waitSite,nullptr));
    assert(N::attach(r,(void*)&N::runSite,nullptr));
    N::join=reinterpret_cast<N::Method>(&joined);
    N::fx=effects;N::world=world;
    H::originals[unsigned(H::Kind::OuterUpdate)]=(void*)&hud;
    H::originals[unsigned(H::Kind::FrameBegin)]=(void*)&frame;
}
static void verifySites(){
    // Read bytes only, never execute the test image. Verify relocation and rejection.
    static unsigned char data[0x2000];
    const auto base=reinterpret_cast<uintptr_t>(data)+0x400000u-0x4d3000u;
    N::Image i{base};
    memcpy(i.at(0x4d3be7),"\x8b\x8e\x34\x40\x00\x00\x6a\xff\x51\xff\x15",11);
    void* slot=i.at(0xa81284);memcpy(i.at(0x4d3bf2),&slot,sizeof(slot));
    memcpy(i.at(0x4d3bf6),"\x85\xc0\x74\xc7\x5f\x5e\x5d\x5b\xc3",9);
    memcpy(i.at(0x4d3676),"\x8d\x44\x24\x08\xe8\x01\xfe\xff\xff\x5f\xb0\x01\x5e\x8b\xe5\x5d\xc3",17);
    memcpy(i.at(0x4d3480),"\x56\x8b\xf0\x83\x3e\x01\x57\x0f\x85\xb3\x00\x00\x00",13);
    assert(i.validRun()&&i.validWait());
    data[0xbf2]^=1;data[0x680]^=1;assert(!i.validWait()&&!i.validRun());
    data[0xbf2]^=1;data[0x680]^=1;
    data[0xbf8]^=1;data[0x480]^=1;assert(!i.validWait()&&!i.validRun());
}
static void emit(U seq){
    Span camera(Camera,seq+30,seq);camera.end(1);
    S::arm(live(),seq+30,seq,1);
    N::fxHook(303);assert(arg==303);
    assert(H::OuterUpdate()==79);
    {S::Phase cloth(S::ClothJoin);
        assert(N::joinHook(&arg,nullptr)==42&&GetLastError()==1357);}
    {S::Phase cloth(S::ClothApply);}
    {S::Phase cleanup(S::Cleanup);}
    assert(N::worldHook()==71);
    assert(H::FrameBegin(43,41)==84);
    S::Clock at{};
    assert(!S::matched(false,seq,at)&&S::gap.missed==1);
    assert(S::matched(true,seq,at));
    Span create(SceneCreate,seq+31,seq);create.end();
    S::publish(seq,at);
    for(unsigned eye:{1u,2u}){
        Span lock(SceneLock,seq+32,seq);lock.end();
        Span draw(SceneDraw,seq+32,seq);draw.end(eye);
    }
    Span offer(Offer,seq+32,seq);offer.end(259);
    const unsigned end=serial;
    assert(!S::matched(true,seq,at));S::publish(seq,at);assert(serial==end);
    assert(S::gap.samples[S::ClothJoin][S::Join].count==1);
    assert(S::gap.samples[S::ClothJoin][S::Work].count==1);
    assert(S::gap.samples[S::ClothJoin][S::Wait].count==2);
    assert(S::gap.samples[S::UI][S::Total].count==1);
}
int main(){
    static_assert(sizeof(void*)==4);
    verifySites();
    eventHandle=CreateEventW(nullptr,FALSE,FALSE,nullptr);assert(eventHandle);
    attachSites();
    static File data{};
    file=&data;data.header={0x31465253,1,GetCurrentProcessId(),sizeof(Row),frequency(),Capacity,Good,0,0,now(),0,0,0};
    wchar_t ini[MAX_PATH]{};assert(GetFullPathNameW(L"scene-test.ini",MAX_PATH,ini,nullptr));
    auto mode=[&](const wchar_t* value){assert(WritePrivateProfileStringW(L"VR",L"RenderPrepLog",value,ini));};
    mode(L"0");init(ini);assert(!live());
    assert(N::joinHook(&arg,nullptr)==42&&!serial);
    mode(L"1");assert(settings()&&targeted(live())&&!sceneMode(live()));
    unsigned old=live();
    mode(L"2");reload();assert(sceneMode(live())&&targeted(live())&&live()!=old);
    Prep::begin(1,live(),false);assert(!Prep::current.token);
    S::coverage=0x7fe;
    for(unsigned flags:{0u,2u,3u,257u}){S::arm(live(),0,1,flags);assert(!S::active());}
    S::arm(old,1,2,1);assert(!S::active());
    S::arm(live(),1,2,1);assert(S::active());
    std::thread worker([]{assert(!S::active());assert(N::joinHook(&arg,nullptr)==42);});
    worker.join();assert(S::gap.samples[S::Other][S::Join].count==0);
    S::Clock at{};assert(!S::matched(true,3,at)&&!S::active());
    S::arm(live(),1,4,1);
    {S::Phase p(S::Effects);S::Phase q(S::UI);assert(S::gap.stage==S::Effects);
     S::Nested join1(S::Join),work(S::Work),join2(S::Join),wait(S::Wait);}
    assert(S::gap.samples[S::Effects][S::Join].count==1&&(S::gap.mask&0x800));
    S::reset();
    for(unsigned j=1;j<=64;++j)emit(j);
    assert(uiCalls==64&&frameCalls==64&&runs==66&&waits==132);
    S::arm(live(),101,71,1);mode(L"0");assert(settings()&&!live()&&!S::active());
    assert(N::joinHook(&arg,nullptr)==42&&runs==67&&waits==134);
    assert(MH_Uninitialize()==MH_OK);
    assert(N::joinHook(&arg,nullptr)==42&&runs==68&&waits==136);
    CloseHandle(eventHandle);
    FILE* out{};assert(!fopen_s(&out,"scene-test.bin","wb")&&out);
    assert(fwrite(file,sizeof(File),1,out)==1&&!fclose(out));
    puts("PASS 64 gaps, 68 original jobs and 136 original waits, return values, auto-reset, error, worker isolation, shared UI, live 0/1/2/0, inactive, scope, mismatches, nesting and signature rejection");
}
