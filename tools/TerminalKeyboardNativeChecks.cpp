#include "TerminalKeyboardRuntime.h"
#include <cstdlib>
#include <thread>
#include <vector>
static unsigned checks{};
void Check(bool b,const char* s){++checks;if(!b){fprintf(stderr,"FAIL %s\n",s);exit(1);}}
#include "TerminalKeyboardChecks.h"
#if defined(_M_IX86)
using namespace TerminalKeyboard;
using namespace TerminalKeyboard::Runtime;
static bool validState=true,shown=true,stick=true,hit=true,setResult=true;
static bool keypadShown=true,keypadQuery=true;
static unsigned keypadReads{};
static void** detachOnSet{};
static unsigned* changeDescriptor{};
static double state=0;static unsigned drops{},enters{},events{},sets{},passedMode{},refreshes{};
static Value passed{};static void* passedMovie{};static const char* passedPath{};
static double enterX=160,enterY=32;
static std::string hitPath,action;static Value argument{};
static Value Bool(bool b){Value v{};v.type=2;*reinterpret_cast<unsigned char*>(&v.data)=b;return v;}
static bool __fastcall FakeGet(void*,void*,Value* v,const char* path){
    const std::string p=path;*v={};
    Check(p.find("password")==std::string::npos,"adapter never queries password");
    if(p=="_root.MainKeypad_mc._visible"){++keypadReads;*v=Bool(keypadShown);return keypadQuery;}
    if(p.ends_with("m_iCurrentState")){*v=Num(state);return validState;}
    if(p.ends_with("m_isKeyboardShown_bln")){*v=Bool(shown);return true;}
    if(p.ends_with("m_registerStickInput_bln")){*v=Bool(stick);return true;}
    if(p.ends_with("keyValidate_mc._xmouse")){*v=Num(enterX);return true;}
    if(p.ends_with("keyValidate_mc._ymouse")){*v=Num(enterY);return true;}
    if(p=="_root._xmouse"){*v=Num(543.25);return true;}
    if(p=="_root._ymouse"){*v=Num(278.75);return true;}
    if(p.ends_with("._visible")){*v=Bool(p.substr(0,p.size()-9)+".hitTest"==hitPath);return true;}
    if(p.ends_with(".letter_txt.text")){*v=String("Q");v->type|=0x40;v->owner=reinterpret_cast<void*>(7);return true;}
    return false;
}
static void __fastcall FakeDrop(void*,void*,Value*,void*){++drops;}
static bool __fastcall FakeInvoke(void*,void*,const char* p,Value* out,const Value* args,unsigned count){
    *out={};const std::string path=p;
    if(path.ends_with(".onControllerStatusChanged")){Check(count==0,"layout refresh has no arguments");++refreshes;return true;}
    if(path.ends_with(".hitTest")){Check(count==2&&args[0].data==543.25&&args[1].data==278.75,"hitTest receives movie's current stage coordinates");*out=Bool(hit&&path==hitPath);return true;}
    Check(count==1,"key action takes one argument");action=p;argument=*args;++enters;return true;
}
static bool __fastcall FakeSet(void* movie,void*,const char* path,const Value* v,unsigned mode){
    if(detachOnSet)*detachOnSet=nullptr;
    if(changeDescriptor)*changeDescriptor=9581;
    passedMovie=movie;passedPath=path;passed=*v;passedMode=mode;++sets;return setResult;
}
static unsigned __fastcall FakeEvent(void*,void*,const void*){++events;return 0x1234abcd;}
static float __fastcall FakeAdvance(void*,void*,float dt,unsigned flags){Check(dt==.125f&&flags==17,"advance ABI preserves arguments");return .75f;}
static bool TestForeground(){return true;}
static bool TestBackground(){return false;}
static unsigned initialVisibility{};
static unsigned regA{},regB{},regC{},regD{},regS{},regI{},flagsAfter{};
__declspec(naked) void VisibilityEnd(){
    __asm mov regA,eax
    __asm mov regB,ebx
    __asm mov regC,ecx
    __asm mov regD,edx
    __asm mov regS,esi
    __asm mov regI,edi
    __asm pushfd
    __asm pop flagsAfter
    __asm movzx eax,byte ptr [esp+0ah]
    __asm ret
}
__declspec(naked) unsigned RunVisibility(){
    __asm push ebx
    __asm push esi
    __asm push edi
    __asm sub esp,16
    __asm mov eax,initialVisibility
    __asm mov dword ptr [esp+4],eax
    __asm mov eax,11
    __asm mov ebx,22
    __asm mov ecx,33
    __asm mov edx,44
    __asm mov esi,55
    __asm mov edi,66
    __asm stc
    __asm call VisibilityHook
    __asm add esp,16
    __asm pop edi
    __asm pop esi
    __asm pop ebx
    __asm ret
}
static void CursorThreadChecks(void* movie,void* wrapper,Value& mouse,const char* mode){
    cursorForeground=&TestForeground;
    cursorLease.enabled=true;
    cursorLease.keyboard=cursorLease.keypad=cursorLease.ray=0;
    DeviceScreen::session.begin();
    const auto tag=DeviceScreen::session.pointer();
    unsigned calls{};
    auto update=[&]{
        UpdateCursor([&]{
            ++calls;
            UpdateCursor([]{Check(false,"no recursive cursor refresh");});
            RunVisibility();
        });
    };
    for(auto caller:{0x732066u,0x72f906u})SetImpl(movie,wrapper,caller,mode,&mouse,2);
    SetImpl(movie,wrapper,0x7305de,"other",&mouse,2);
    cursorLease.touch(tag,GetTickCount64());update();
    Check(!movieThread&&!calls,"construction, notifications and unrelated writes cannot authorize a cursor refresh");
    SetImpl(movie,wrapper,0x7305de,mode,&mouse,2);
    std::thread render([&]{
        cursorLease.touch(tag,GetTickCount64());
        update();
    });
    render.join();
    Check(!calls&&movieThread,"rendering only publishes the pending touch");
    update();update();
    Check(calls==1&&appliedDecision==2,"one game update hides for a board touch");
    cursorLease.touch(0,0);cursorLease.touch(tag,GetTickCount64());update();
    Check(calls==1,"no replay of transient pointer changes");
    DeviceScreen::session.advance();update();
    Check(calls==2&&!appliedDecision,"page change restores native cursor");
    cursorLease.touch(DeviceScreen::session.pointer(),GetTickCount64());RunVisibility();
    cursorLease.touch(0,0);update();
    Check(calls==3&&!appliedDecision,"native refresh during a brief touch still gets restored");
    cursorLease.keypad=cursorLease.ray=GetTickCount64();update();
    Check(calls==4&&appliedDecision==1,"pointer visible on return to keypad");
    cursorForeground=&TestBackground;update();update();
    Check(calls==5&&!appliedDecision,"focus loss restores native cursor exactly once");
    cursorForeground=&TestForeground;cursorLease.enabled=false;update();
    Check(calls==5,"disabled cursor lease stays inert");
    cursorLease.keypad=cursorLease.ray=0;DeviceScreen::session.reset();cursorForeground=&Foreground;
}
static void NativeChecks(){
    originalVisibility=(void*)&VisibilityEnd;visibleContinuation=(void*)&VisibilityEnd;
    cursorForeground=&TestForeground;
    for(bool enabled:{false,true}){
        cursorLease.enabled=enabled;cursorLease.keyboard=GetTickCount64();cursorLease.ray=GetTickCount64();
        Check(RunVisibility()==unsigned(enabled),"visibility hook selects native or visible continuation with correct stack offset");
        Check(regA==11&&regB==22&&regC==33&&regD==44&&regS==55&&regI==66&&(flagsAfter&1),"visibility hook preserves registers and incoming carry flag");
    }
    // Initialize the game's local visibility byte to one. A native fallback
    // would leave it visible, so this exercises the actual hide branch.
    initialVisibility=1u<<16;
    DeviceScreen::session.begin();
    cursorLease.touch(DeviceScreen::session.pointer(),GetTickCount64());
    Check(CursorDecision()==2&&RunVisibility()==0,"touch hides the cursor even if the game had it visible");
    Check(regA==11&&regB==22&&regC==33&&regD==44&&regS==55&&regI==66&&(flagsAfter&1),"hide branch preserves registers and carry");
    cursorForeground=&TestBackground;
    Check(CursorDecision()==0&&RunVisibility()==1,"other windows retain native visibility");
    cursorForeground=&TestForeground;
    DeviceScreen::session.advance();
    Check(!cursorLease.hidden(GetTickCount64())&&RunVisibility()==1,"page change releases fingertip cursor suppression");
    cursorLease.touch(0,0);DeviceScreen::session.reset();
    initialVisibility=0;
    cursorLease.enabled=false;cursorForeground=&Foreground;

    image=0x400000;getValue=reinterpret_cast<GetFn>(FakeGet);invokeValue=reinterpret_cast<InvokeFn>(FakeInvoke);dropValue=reinterpret_cast<DropFn>(FakeDrop);
    originalSet=reinterpret_cast<Set>(FakeSet);originalEvent=reinterpret_cast<Event>(FakeEvent);originalAdvance=reinterpret_cast<Advance>(FakeAdvance);
    alignas(4) unsigned char wrapper[0x50]{},descriptor[0x98]{};void* movie=reinterpret_cast<void*>(0x12345000);
    *reinterpret_cast<void**>(wrapper+8)=descriptor;*reinterpret_cast<unsigned*>(descriptor+0x94)=9581;*reinterpret_cast<void**>(wrapper+0x4c)=movie;
    Value mouse=Bool(true);const char* mode="_global.isPCMouseKeyboard";
    CursorThreadChecks(movie,wrapper,mouse,mode);
    *reinterpret_cast<unsigned*>(descriptor+0x94)=9580;
    for(uintptr_t caller:{0x7305deu,0x72f906u,0x732066u}){
        Check(SetImpl(movie,wrapper,caller,mode,&mouse,2),"mode setter returns original result");
        Check(passed.type==2&&passed.data==0&&passedMode==2&&passedMovie==movie&&passedPath==mode,"authenticated active keyboard receives controller mode only");
        Check(*reinterpret_cast<unsigned char*>(&mouse.data)==1,"source value not mutated");
    }
    state=1;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(passed.data==mouse.data&&refreshes==1,"closed keyboard restores mouse mode and layout");
    SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(refreshes==1,"restoration refresh happens only once");state=0;
    validState=false;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(passed.data==mouse.data,"failed state query passes native mode");validState=true;
    *reinterpret_cast<unsigned*>(descriptor+0x94)=9729;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(passed.data==mouse.data,"ordinary e-book untouched");*reinterpret_cast<unsigned*>(descriptor+0x94)=9580;
    SetImpl(movie,wrapper,0x7305de,"other",&mouse,1);Check(passed.data==mouse.data,"unrelated property untouched");
    SetImpl(movie,wrapper,0x123,mode,&mouse,1);Check(passed.data==mouse.data,"unknown caller untouched");
    SetImpl(movie,nullptr,0x7305de,mode,&mouse,1);Check(passed.data==mouse.data,"invalid wrapper safely rejected");
    setResult=false;Check(!SetImpl(movie,wrapper,0x7305de,mode,&mouse,1),"native failure preserved");setResult=true;
    *reinterpret_cast<unsigned*>(descriptor+0x94)=9622;wrapper[0x39]=1;
    *reinterpret_cast<void**>(wrapper+0x10)=reinterpret_cast<void*>(1);
    cursorLease.keyboard=123;
    const auto actionsBeforeKeypad=enters;
    for(uintptr_t caller:{0x7305deu,0x72f906u,0x732066u}){
        cursorLease.keypad=0;
        Check(SetImpl(movie,wrapper,caller,mode,&mouse,2)&&cursorLease.keypad.load()!=0,"shown identified keypad renews its cursor lease");
        Check(passed.data==mouse.data&&cursorLease.keyboard==123&&enters==actionsBeforeKeypad,"keypad preserves native mode, keyboard lease and native validation ownership");
    }
    for(unsigned type:{1u,2u,3u,5u}){MouseEvent native{type};const auto count=events;
        Check(EventHook(wrapper,nullptr,&native)==0x1234abcd&&events==count+1&&clicks.movie==0,"keypad mouse/controller events forwarded exactly once without queued synthetic key");}
    for(int k=0;k<3;k++){
        const auto beforeReads=keypadReads,beforeSets=sets;
        keypadPointerGuard=k!=2;
        if(k==0)detachOnSet=reinterpret_cast<void**>(wrapper+0x4c);
        else changeDescriptor=reinterpret_cast<unsigned*>(descriptor+0x94);
        cursorLease.keypad=123;
        Check(SetImpl(movie,wrapper,0x7305de,mode,&mouse,1)&&sets==beforeSets+1,"keypad native setter runs once across handoff");
        Check(k==2?(keypadReads==beforeReads+1&&cursorLease.keypad!=0):
              (keypadReads==beforeReads&&cursorLease.keypad==0),"replacement skips old movie access unless guard disabled");
        detachOnSet=nullptr;changeDescriptor=nullptr;
        *reinterpret_cast<void**>(wrapper+0x4c)=movie;
        *reinterpret_cast<unsigned*>(descriptor+0x94)=9622;
        keypadPointerGuard=true;
    }
    wrapper[0x39]=0;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad==0,"hidden native keypad wrapper releases lease");wrapper[0x39]=1;
    *reinterpret_cast<void**>(wrapper+0x10)=nullptr;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);
    Check(cursorLease.keypad==0,"visible keypad without native input registration releases lease during handoff");
    *reinterpret_cast<void**>(wrapper+0x10)=reinterpret_cast<void*>(1);
    keypadShown=false;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad==0,"hidden keypad root releases lease");keypadShown=true;
    keypadQuery=false;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad==0,"failed root query cannot retain lease");keypadQuery=true;
    setResult=false;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad==0,"failed native update cannot renew lease");setResult=true;
    keypadEnabled=false;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad==0&&passed.data==mouse.data,"keypad off switch leaves native mode untouched");keypadEnabled=true;
    *reinterpret_cast<unsigned*>(descriptor+0x94)=9581;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad==0,"shared hacking movie cannot acquire keypad lease");
    *reinterpret_cast<unsigned*>(descriptor+0x94)=9622;
    Check(!Identify(wrapper,reinterpret_cast<void*>(0x12345001),9622)&&!Shown(nullptr),"mismatched movie and invalid wrapper fail closed");
    SetImpl(movie,wrapper,0x123,mode,&mouse,1);Check(cursorLease.keypad==0,"unknown keypad caller cannot acquire lease");
    keyboardEnabled=false;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(cursorLease.keypad!=0,"keypad works with terminal keyboard adaptation off");
    const auto keypadTick=cursorLease.keypad.load();
    *reinterpret_cast<unsigned*>(descriptor+0x94)=9580;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);Check(passed.data==mouse.data,"keyboard off switch preserves native authentication mode");
    keyboardEnabled=true;state=1;SetImpl(movie,wrapper,0x7305de,mode,&mouse,1);
    Check(cursorLease.keypad==keypadTick&&cursorLease.keyboard==0,"inactive authentication update cannot clear keypad lease");
    state=0;cursorLease.keypad=0;
    unsigned before{},after{},savedEsi{};bool result{};
    auto hook=&SetHook;const Value* arg=&mouse;
    __asm mov before,esp
    __asm push esi
    __asm mov esi,13579bdfh
    __asm push 2
    __asm push arg
    __asm push mode
    __asm mov ecx,movie
    __asm call hook
    __asm mov result,al
    __asm mov savedEsi,esi
    __asm pop esi
    __asm mov after,esp
    Check(before==after&&savedEsi==0x13579bdf&&result,"naked setter preserves ESI, stack and bool return");
    Check(passedMovie==movie&&passed.data==mouse.data&&passedMode==2,"naked setter preserves this and all three stack arguments");
    MovieApi api{movie};hitPath=std::string(login)+"m_keyboard_mc.key_1_4_mc.hitTest";
    Check(Click(api)&&enters==1&&action==std::string(login)+"OnKeyboardPressed"&&(argument.type&0x3f)==4&&drops==1,"managed key label passed to native action and released once");
    shown=false;Check(!Click(api)&&enters==1,"incomplete opening rejects key");shown=true;
    stick=false;Check(!Click(api)&&enters==1,"closing keyboard rejects key");stick=true;
    hitPath=std::string(login)+"buttonB.hitTest";
    Check(Click(api)&&argument.type==3&&argument.data==66&&action==std::string(login)+"doKeyDown","cancel invokes existing keyboard cancel");
    hitPath=std::string(login)+"m_keyboard_mc.keyValidate_mc.hitTest";
    Check(Click(api)&&action==std::string(login)+"OnKeyboardPressed","Enter visible face invokes native validation");
    enterX=32;enterY=32;const auto entered=enters;
    Check(!Click(api)&&enters==entered,"Enter transparent cutout never validates");
    MouseEvent e{1};clicks.press(reinterpret_cast<uintptr_t>(movie),GetTickCount64());
    Check(EventHook(wrapper,nullptr,&e)==0x1234abcd&&clicks.movie==0,"movement forwarded and stale queue cleared");
    e.type=5;Check(EventHook(wrapper,nullptr,&e)==0x1234abcd,"controller/key events forwarded unmodified");
    Check(AdvanceHook(movie,nullptr,.125f,17)==.75f,"advance ABI forwards float return");
}
#endif
int main(){CheckTerminalKeyboard();
#if defined(_M_IX86)
NativeChecks();
#endif
printf("PASS terminal keyboard %u assertions\n",checks);}
