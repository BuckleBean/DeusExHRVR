// x86-only, isolated. The only patched instructions are synthetic sites in this test.
#include "LoopTimingHooks.h"
#include "PocketSecretaryNativeHooks.h"
#include "RenderPrep.h"
#include <cassert>
#include <thread>
#include <cstdio>
using namespace SlowFrame;
namespace L=SlowFrame::Loop;
namespace N=L::Native;
namespace S=SlowFrame::Scene::Native;
namespace H=PocketSecretaryNativeHooks;
static HANDLE h1{},h2{},go{};
static unsigned calls{},submitted{},actors{},physics{},queued{},busy{},built{},tickCount{},updates{};
static std::atomic<bool> pending{};
static unsigned obj{},sequence{};
static DWORD WINAPI originalWait(HANDLE h,DWORD timeout){
    assert((h==h1&&timeout==INFINITE)||(h==h2&&timeout==500));
    ++calls;const auto r=WaitForSingleObject(h,0);
    SetLastError(911);return r;
}
static __declspec(naked) DWORD __cdecl fixturePath(HANDLE,HANDLE,S::WaitFn){
    __asm push esi
    __asm mov esi,[esp+16]
    __asm mov eax,[esp+8]
    __asm push -1
    __asm push eax
    __asm call esi
    __asm mov ecx,[esp+12]
    __asm push 500
    __asm push ecx
    __asm call esi
    __asm cmp eax,102h
    __asm pop esi
    __asm ret
}
static void detours(){
    assert(MH_Initialize()==MH_OK);
    auto a=reinterpret_cast<unsigned char*>(&fixturePath)+9;
    auto b=a+9;
    assert(!memcmp(a,"\x6a\xff\x50\xff\xd6",5));
    assert(!memcmp(b,"\x68\xf4\x01\x00\x00\x51\xff\xd6",8));
    N::afterFirst=a+5;N::afterSecond=b+8;
    assert(S::attach(a,(void*)&N::firstSite,nullptr));
    assert(S::attach(b,(void*)&N::secondSite,nullptr));
    static unsigned char code[64]{};
    N::Sites test{{uintptr_t(code)+0x400000u-0x53c2ceu}};
    memcpy(code,"\x8b\x35",2);auto slot=test.at(0xa81284);memcpy(code+2,&slot,4);
    memcpy(code+6,"\x6a\xff\x50\xff\xd6\x8b\x8d\x7c\x15\x11\x00\x68\xf4\x01\x00\x00\x51\xff\xd6\x3d\x02\x01\x00\x00",24);
    assert(test.validFences());
    for(unsigned j=0;j<30;++j){code[j]^=1;assert(!test.validFences());code[j]^=1;}
    N::imageBase=0x600000;
    assert(N::source(0x74f8bf)==L::Pixel&&N::source(0x74f9ef)==L::Vertex&&N::source(0x54f8bf)==L::Other);
}
static unsigned __fastcall submit(void* p,void*){
    assert(p==&obj);++submitted;
    assert(SetEvent(h1));
    if(sequence%2)assert(SetEvent(h2));
    auto result=fixturePath(h1,h2,&originalWait);
    assert(GetLastError()==911);
    assert(result==(sequence%2?WAIT_OBJECT_0:WAIT_TIMEOUT));
    assert(WaitForSingleObject(h1,0)==WAIT_TIMEOUT&&WaitForSingleObject(h2,0)==WAIT_TIMEOUT);
    SetLastError(912);return 13;
}
static unsigned __fastcall fixtureCreate(void* p,void*,unsigned arg){
    assert(p==&obj&&arg==73&&!L::drawing&&!L::window.active());
    ++built;
    const U until=now()+frequency()/300;
    while(now()<until){}
    SetLastError(313);return 16;
}
static unsigned __fastcall enqueue(void* p,void*,void* item,unsigned arg){
    assert(p==&obj&&item==p&&arg==77);++queued;
    pending=true;assert(SetEvent(go));SetLastError(314);return 17;
}
static unsigned __fastcall waitResource(void* p,void*){
    assert(p==&obj);++busy;
    while(pending.load())Sleep(0);
    SetLastError(315);return 18;
}
static unsigned __cdecl simulate(void* p){assert(p==&obj);++updates;return 99;}
static unsigned __cdecl visit(){++actors;return 67;}
static unsigned __fastcall step(void* p,void*,unsigned v){assert(p==&obj&&v==0x3c888889);++physics;return 46;}
static DWORD WINAPI job(HANDLE h,DWORD ms){assert(h==h1&&ms==0);SetLastError(913);return WAIT_TIMEOUT;}
static unsigned __cdecl tick(void* p){
    assert(p==&obj);++tickCount;
    assert(N::updateHook(p)==99);
    assert(N::actorsHook()==67&&N::physicsHook(p,nullptr,0x3c888889)==46);
    assert(S::timedWait(h1,0)==WAIT_TIMEOUT&&GetLastError()==913);
    L::nextCamera();
    U seq=++sequence;
    Span camera(Camera,seq+21,seq);camera.end(1);
    L::arm(live(),seq,seq+21,1);
    for(int j=0;j<2;++j){
        Span createSpan(SceneCreate,seq+21,seq);createSpan.end();
        L::created(live(),seq);
        if(!j)L::point(L::TickEntry); // superseded by the last creation
    }
    if(seq%2)assert(H::Submit(p,nullptr)==13);
    else assert(N::submitHook(p,nullptr)==13);
    assert(GetLastError()==912);
    for(unsigned i=1;i<=2;++i)for(unsigned j=0;j<2;++j){
        Span lock(SceneLock,seq+23,seq);lock.end();
        Span draw(SceneDraw,seq+23,seq);L::Eye eye(draw);
        if(!j&&i==(seq%2?1u:2u)){
            assert(N::requestHook(p,nullptr,p,77)==17&&GetLastError()==314);
            assert(N::busyHook(p,nullptr)==18&&GetLastError()==315);
            assert(N::busyHook(p,nullptr)==18&&GetLastError()==315);
        }
        draw.end(i);eye.finish(i);assert(!L::drawing);
    }
    Span offer(Offer,seq+23,seq);offer.end(259);
    SetLastError(914);return 89;
}
int main(){
    static_assert(sizeof(void*)==4);
    h1=CreateEventW(nullptr,FALSE,FALSE,nullptr);h2=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    go=CreateEventW(nullptr,FALSE,FALSE,nullptr);assert(h1&&h2&&go);
    detours();
    S::WaitFn slot=&job;S::waitImport=&slot;
    N::tick=tick;N::update=simulate;N::actors=visit;
    N::physics=reinterpret_cast<N::One>(&step);
    N::vs=N::ps=reinterpret_cast<N::One>(&fixtureCreate);
    N::busy=reinterpret_cast<N::Method>(&waitResource);
    N::request=reinterpret_cast<N::Request>(&enqueue);
    N::submit=reinterpret_cast<N::Method>(&submit);
    H::originals[12]=(void*)&submit;
    static File data{};file=&data;
    data.header={0x31465253,1,GetCurrentProcessId(),sizeof(Row),frequency(),Capacity,Good,0,0,now(),0,0,0};
    wchar_t ini[MAX_PATH]{};assert(GetFullPathNameW(L"loop-test.ini",MAX_PATH,ini,nullptr));
    auto mode=[&](const wchar_t* v){assert(WritePrivateProfileStringW(L"VR",L"RenderPrepLog",v,ini));};
    mode(L"0");init(ini);assert(!live());
    assert(fixturePath(h1,h2,&originalWait)==WAIT_TIMEOUT&&calls==2&&!serial);
    mode(L"2");assert(settings()&&sceneMode(live()));const unsigned stale=live();
    mode(L"3");reload();assert(loopMode(live())&&!sceneMode(live())&&targeted(live()));
    Prep::begin(1,live(),false);assert(!Prep::current.token);
    for(unsigned flag:{0u,2u,3u,257u}){L::arm(live(),1,1,flag);L::created(live(),1);assert(!L::window.active());}
    L::arm(live(),1,1,1);L::created(stale,1);L::created(live(),2);assert(!L::window.active());
    L::coverage=0x1fff;
    auto ptr=reinterpret_cast<void*>(uintptr_t(&obj)+65536u);
    auto id=L::issue(&obj);assert(id&&L::lookup(&obj)==id&&L::issue(ptr)!=id&&!L::lookup(&obj));
    std::thread worker([]{
        for(unsigned i=0;i<65;++i){
            assert(WaitForSingleObject(go,5000)==WAIT_OBJECT_0);
            auto r=i%2?N::psHook(&obj,nullptr,73):N::vsHook(&obj,nullptr,73);
            assert(r==16&&GetLastError()==313);pending=false;
        }
    });
    for(unsigned i=0;i<65;++i)assert(N::tickHook(&obj)==89&&GetLastError()==914);
    worker.join();
    assert(actors==65&&physics==65&&updates==65&&tickCount==65&&submitted==65);
    assert(queued==65&&busy==130&&built==65&&calls==132);
    mode(L"0");assert(settings()&&!live());L::nextCamera();assert(!L::window.active());
    auto end=serial;assert(fixturePath(h1,h2,&originalWait)==WAIT_TIMEOUT&&calls==134&&end==serial);
    assert(MH_Uninitialize()==MH_OK);
    assert(fixturePath(h1,h2,&originalWait)==WAIT_TIMEOUT&&calls==136);
    assert(CloseHandle(h1)&&CloseHandle(h2)&&CloseHandle(go));
    FILE* out{};assert(!fopen_s(&out,"loop-test.bin","wb")&&out);
    assert(fwrite(file,sizeof(File),1,out)==1&&!fclose(out));
    Detector d;assert(!d.sample(100,1000,true,true,true));
    assert(d.sample(121,1000,true,true,true)&&d.single&&d.peak==504);
    Detector prior;assert(!prior.sample(100,1000,true,true)&&!prior.sample(121,1000,true,true));
    puts("PASS 65 ticks, 136 original waits, timeouts, auto-reset, signatures, stack, results, last error, worker isolation, resource tickets, live modes and hitch selection");
}
