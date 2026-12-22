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
static bool windowVisible{},legend{},ready{},mouseMode{},modeQuery=true;
static bool boxVisible=true,boxCoords=true,canSelect{};
static double boxX{},boxY{},boxOpacity=100;
static double requested=0,current=0;
static unsigned layouts{},selectable{};
static bool keypadShown=true,keypadQuery=true;
static bool shopListening{},shopButtons{},shopList{};
static double categoryIndex{},categoryCount{};
static unsigned shopReads{};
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
    if(p.starts_with("_root.mainShop_mc.")){
        ++shopReads;
        if(p=="_root.mainShop_mc.m_isListeningToKeys_bln"){*v=Bool(shopListening);return true;}
        if(!shopList)return false;
        if(p=="_root.mainShop_mc.m_currentFocus_mc.m_buttonsEnabled"){*v=Bool(shopButtons);return true;}
        if(p=="_root.mainShop_mc.m_currentFocus_mc.m_currentCatIndex_num"){*v=Num(categoryIndex);return true;}
        if(p=="_root.mainShop_mc.m_currentFocus_mc.m_categoriesCount_num"){*v=Num(categoryCount);return true;}
        Check(false,"unexpected shop query");
    }
    if(p==std::string(login)+"passwordBox_mc._visible"){*v=Bool(boxVisible);return true;}
    if(p==std::string(login)+"passwordBox_mc._alpha"){*v=Num(boxOpacity);return true;}
    if(p==std::string(login)+"passwordBox_mc._xmouse"){*v=Num(boxX);return boxCoords;}
    if(p==std::string(login)+"passwordBox_mc._ymouse"){*v=Num(boxY);return boxCoords;}
    Check(p.find("password")==std::string::npos,"only box pose and visibility may be queried, never a password or field contents");
    if(p==inputMode){*v=Bool(mouseMode);return modeQuery;}
    if(p.ends_with("m_controllerReady_bln")){*v=Bool(ready);return true;}
    if(p.ends_with("m_authenticationState_num")){*v=Num(requested);return true;}
    if(p.ends_with("m_currentAuthenticationState_num")){*v=Num(current);return true;}
    if(p.ends_with("loginWindow_mc._visible")){*v=Bool(windowVisible);return true;}
    if(p.ends_with("legend_mc._visible")){*v=Bool(legend);return true;}
    if(p.ends_with("pc_disconnect_btn._visible")){*v=Bool(!legend);return true;}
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
    if(path.ends_with(".UpdateLayout")){
        Check(!count&&!mouseMode,"repair uses the game's controller layout");
        ++layouts;legend=true;return true;
    }
    if(path.ends_with(".onControllerStatusChanged")){Check(count==0,"layout refresh has no arguments");++refreshes;return true;}
    if(path.ends_with(".hitTest")){Check(count==2&&args[0].data==543.25&&args[1].data==278.75,"hitTest receives movie's current stage coordinates");*out=Bool(hit&&path==hitPath);return true;}
    Check(count==1,"key action takes one argument");action=p;argument=*args;++enters;return true;
}
static bool __fastcall FakeSet(void* movie,void*,const char* path,const Value* v,unsigned mode){
    if(detachOnSet)*detachOnSet=nullptr;
    if(changeDescriptor)*changeDescriptor=9581;
    if(!strcmp(path,inputMode)&&setResult)mouseMode=bool(*reinterpret_cast<const unsigned char*>(&v->data));
    if(strstr(path,"password")){
        Check(!strcmp(path,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc.password_txt.selectable")&&
            mode==0&&v->type==2&&mouseMode,"only set mouse selection, never field contents");
        canSelect=bool(*reinterpret_cast<const unsigned char*>(&v->data));
        ++selectable;
    }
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
static void LoginChecks(void* movie,unsigned char* wrapper,Value mouse){
    auto& s=DeviceScreen::session;
    s.begin();s.movie(DeviceScreen::Page::Login,true,wrapper);
    loginPrompts=true;cursorLease.enabled=true;cursorForeground=&TestForeground;
    const auto tag=LoginTag();
    state=1;ready=true;windowVisible=false;current=-1;shown=false;
    auto frame=[&]{return SetImpl(movie,wrapper,0x7305de,inputMode,&mouse,0);};
    auto notify=[&]{return SetImpl(movie,wrapper,0x72f906,inputMode,&mouse,1);};
    Check(tag&&frame()&&!mouseMode&&!cursorLease.loginTag,"first login layout uses the controller without a hidden cursor claim");
    current=0;windowVisible=true;
    Check(frame()&&legend&&layouts==1&&mouseMode&&selectable==1,"late camera repairs a PC-only footer with mouse selection retained");
    Check(frame()&&layouts==1&&selectable==1,"no repeated layout or selection writes");
    Check(notify()&&!mouseMode,"pointer wake cannot cancel the password box tween");
    Check(frame()&&mouseMode&&selectable==2&&layouts==1,"native field handling resumes on the next frame");
    auto now=GetTickCount64();
    cursorLease.ray=now;
    Check(cursorLease.visible(now),"login cursor remains usable at a distance");
    cursorLease.touch(tag,now);
    Check(cursorLease.hidden(now)&&!cursorLease.visible(now),"fingertip takes priority over login cursor");
    cursorLease.touch(0,0);
    MouseEvent move{1},down{2},up{3};
    auto click=[&]{
        Check(EventHook(wrapper,nullptr,&move)==0x1234abcd&&EventHook(wrapper,nullptr,&down)==0x1234abcd&&
            EventHook(wrapper,nullptr,&up)==0x1234abcd,"login forwards all native mouse events");
    };
    auto advance=[&]{AdvanceHook(movie,nullptr,.125f,17);};
    for(auto key:{65u,66u}){
        hitPath=std::string(login)+(key==65?"buttonA.hitTest":"buttonB.hitTest");
        unsigned n=enters;
        frame();click();advance();advance();
        Check(enters==n+1&&!mouseMode&&argument.data==key&&action==std::string(login)+"doKeyDown",
            "X and B send one controller action without validating a password");
    }
    loginField=true;hitPath.clear();boxY=37;
    for(bool finger:{false,true}){
        cursorLease.ray=finger?0:GetTickCount64();
        cursorLease.touch(finger?tag:0,GetTickCount64());
        const auto before=enters;
        Check(frame()&&!canSelect,"VR field click avoids duplicate PC focus");
        boxX=140;EventHook(wrapper,nullptr,&move);advance();
        Check(enters==before,"hover never opens the keyboard");
        Check(EventHook(wrapper,nullptr,&down)==0x1234abcd,"pass native down through");
        boxX=-25; // first available box-local coordinates after the movie moves
        advance();
        Check(enters==before+1&&action==std::string(login)+"doKeyDown"&&argument.data==65&&!mouseMode,
              "field uses the same controller action as Access Keyboard");
        state=0;shown=true;
        Check(EventHook(wrapper,nullptr,&up)==0x1234abcd,"release across opening goes to the same movie");
        advance();Check(enters==before+1&&!clicks.movie,"opening click never enters a key");
        state=1;shown=false;
    }
    const auto n=enters;
    cursorLease.touch(0,0);cursorLease.ray=GetTickCount64();
    frame();boxX=135;click();advance();boxX=94.65;click();advance();
    boxX=0;boxVisible=false;click();advance();boxVisible=true;
    boxOpacity=0;click();advance();boxOpacity=100;
    boxCoords=false;click();advance();boxCoords=true;
    click();requested=1;advance();requested=0;
    click();EventHook(wrapper,nullptr,&move);advance();
    click();modeQuery=false;advance();modeQuery=true;
    Check(enters==n,"Enter, hidden or stale field, lockout and controller-mode failure do not open or submit");
    cursorLease.ray=0;frame();click();advance();
    Check(canSelect&&enters==n,"desktop mouse focus remains available away from VR controls");
    cursorLease.ray=GetTickCount64();loginField=false;
    frame();click();advance();
    Check(canSelect&&enters==n,"field opt-out retains native typing and prompts");
    puts("PASS password field: pointer, touch, X action, release across opening, Enter, focus, opt-out and no text access");
    hitPath.clear();frame();click();advance();
    Check(enters==n&&mouseMode,"native input area and unrelated hits untouched");
    hitPath=std::string(login)+"buttonA.hitTest";
    click();modeQuery=false;advance();modeQuery=true;
    click();setResult=false;advance();setResult=true;
    click();cursorForeground=&TestBackground;advance();cursorForeground=&TestForeground;
    click();state=0;advance();state=1;
    click();shown=true;advance();click();shown=false;advance();
    Check(enters==n,"closing keyboard cannot turn a click into a key or prompt");
    click();requested=1;advance();
    Check(enters==n&&notify()&&mouseMode&&!cursorLease.loginTag,"failures, focus changes, keyboard opening and lockout reject a queued prompt");
    requested=0;state=0;
    Check(frame()&&!mouseMode&&cursorLease.keyboard,"active keyboard retains original pointer protection");
    state=1;const auto prior=refreshes;
    Check(frame()&&mouseMode&&refreshes==prior&&cursorLease.loginTag==tag,"back from typing keeps the legend without a mouse notification");
    click();s.movie(DeviceScreen::Page::Hacking,true,movie);advance();
    Check(enters==n&&!LoginTag()&&!cursorLease.active(GetTickCount64())&&notify()&&mouseMode,"page overlap cancels pending button and pointer immediately");
    s.movie(DeviceScreen::Page::Hacking,false,movie);
    loginPrompts=false;
    Check(notify()&&mouseMode&&!LoginTag(),"login switch restores the original mode");
    loginPrompts=true;
    wrapper[0x39]=0;
    Check(notify()&&mouseMode,"hidden wrapper passes native input");
    wrapper[0x39]=1;
    detachOnSet=reinterpret_cast<void**>(wrapper+0x4c);legend=false;
    Check(frame()&&layouts==1&&!cursorLease.loginTag,"a detached movie never receives a layout call");
    *detachOnSet=movie;detachOnSet=nullptr;
    loginPrompts=false;s.reset();cursorLease.enabled=false;cursorForeground=&Foreground;
    puts("PASS login prompts: animation, late entry, field focus, X/B clicks, touch, keyboard, lockout, handoff and opt-out");
}
static void ShopChecks(void* movie,unsigned char* wrapper,unsigned char* descriptor,const Value& mouse){
    auto& s=DeviceScreen::session;
    int owner{};s.reset();s.movie(DeviceScreen::Page::Shop,true,&owner);s.begin(false,true);
    const auto tag=s.pointer();
    const auto id=DeviceTrace::key(wrapper);
    auto& resource=*reinterpret_cast<unsigned*>(descriptor+0x94);
    auto& link=*reinterpret_cast<void**>(wrapper+0x4c);
    auto& registration=*reinterpret_cast<void**>(wrapper+0x10);
    resource=ShopPanel::movie;link=movie;wrapper[0x39]=1;registration=wrapper;
    DeviceSurface::reset(true);DeviceSurface::shopTouch=true;
    const auto head=CameraMath::HorizontalDirection({},{});
    auto post=[&](int step){
        const auto now=GetTickCount64();
        DeviceSurface::Source page{tag,id,ShopPanel::movie,DeviceSurface::Kind::Monitor,now};
        DeviceSurface::observe(page);DeviceSurface::anchorShop(tag,head,316);
        DeviceSurface::shopPresented(tag,page,Transport::LeftTracked,now);
        page=DeviceSurface::current(tag,now);
        DeviceSurface::requestCategory({page,{.5f,.5f,10},now,true},1,step,now);
        Check(DeviceSurface::categoryTarget==id,"shop queues only numeric movie identity");
    };
    cursorForeground=TestForeground;
    const auto first=enters;
    auto frame=[&]{return SetImpl(movie,wrapper,0x7305de,inputMode,&mouse,0);};
    for(int direction:{1,-1}){
        for(int mode=0;mode<=17;++mode){
            const auto before=enters,reads=shopReads;
            post(direction);
            shopListening=mode!=1;shopButtons=mode!=2;shopList=mode!=3;
            categoryCount=mode==4?1:4;
            categoryIndex=mode==4?0:mode==5?(direction>0?3:0):mode==6?1.25:1;
            if(mode==7)wrapper[0x39]=0;
            if(mode==8)registration=nullptr;
            if(mode==9)cursorForeground=TestBackground;
            if(mode==10)detachOnSet=&link;
            if(mode==11)changeDescriptor=&resource;
            if(mode==12)setResult=false;
            if(mode==13)DeviceSurface::pendingCategory.tick=0;
            if(mode==14)DeviceSurface::shopHands=Transport::RightTracked;
            if(mode==15)DeviceSurface::shopReady=false;
            if(mode==16)DeviceSurface::shopShown=0;
            if(mode==17)DeviceSurface::shopTouch=false;
            SetImpl(movie,wrapper,0x72f906,inputMode,&mouse,0);
            Check(enters==before&&DeviceSurface::categoryTarget==id,"notifications cannot consume a shop swipe");
            Check(frame()==setResult&&!DeviceSurface::categoryTarget,"frame consumes once and preserves the setter result");
            Check(enters==before+unsigned(!mode),"only active item list and valid direction can move");
            if(!mode)Check(action=="_root.mainShop_mc.appContainer_mc.shopWindow_mc.doKeyEvents"&&
                argument.type==3&&argument.data==(direction>0?39:37),"category uses the shop arrow action");
            if(mode>=7)Check(shopReads==reads,"no movie query on invalid binding, focus, depth, age or grip");
            wrapper[0x39]=1;registration=wrapper;link=movie;resource=ShopPanel::movie;
            cursorForeground=TestForeground;detachOnSet=nullptr;changeDescriptor=nullptr;setResult=true;
            DeviceSurface::shopTouch=true;frame();
            Check(enters==before+unsigned(!mode),"failed or consumed swipe never retries");
        }
    }
    post(1);DeviceSurface::shopRecenter();frame();
    Check(enters==first+2&&!DeviceSurface::categoryTarget,"recenter cancels a queued category step");
    DeviceSurface::reset(false);s.reset();cursorForeground=Foreground;
    puts("PASS shop movie category keys, focus, popups, list ends, stale transfers, grip, recenter and setter handoff");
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
    LoginChecks(movie,wrapper,mouse);
    ShopChecks(movie,wrapper,descriptor,mouse);
}
#endif
int main(){CheckTerminalKeyboard();
#if defined(_M_IX86)
NativeChecks();
#endif
printf("PASS terminal keyboard %u assertions\n",checks);}
