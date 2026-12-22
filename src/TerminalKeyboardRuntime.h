#pragma once
#include "TerminalKeyboardPolicy.h"
#include "DeviceTrace.h"
#include "TerminalKeyboardPointerState.h"
#include "DeviceSurface.h"
#include <windows.h>
#include <cstring>
#include <cstdio>
#include <string>
#include <MinHook.h>

namespace TerminalKeyboard::Runtime {
#if defined(_M_IX86)
// Pinned DXHRDC.exe evidence and SWF offsets: build-current/terminal-keyboard-pointer.
struct Value {void* owner{};unsigned type{};double data{};};
static_assert(sizeof(Value)==16);
inline uintptr_t image{};
inline bool keyboardEnabled=true,keypadEnabled=true;
inline bool keypadPointerGuard=true;
inline uintptr_t Address(uintptr_t va){return image+va-0x400000;}
template<class T>T At(uintptr_t va){return reinterpret_cast<T>(Address(va));}
using Set=bool(__thiscall*)(void*,const char*,const Value*,unsigned);
using Event=unsigned(__thiscall*)(void*,const void*);
using Advance=float(__thiscall*)(void*,float,unsigned);
inline Set originalSet{};inline Event originalEvent{};inline Advance originalAdvance{};
using GetFn=bool(__thiscall*)(void*,Value*,const char*);
using InvokeFn=bool(__thiscall*)(void*,const char*,Value*,const Value*,unsigned);
using DropFn=void(__thiscall*)(void*,Value*,void*);
inline GetFn getValue{};inline InvokeFn invokeValue{};inline DropFn dropValue{};
inline thread_local ClickQueue clicks;
inline thread_local uintptr_t swallowedPress{};
inline thread_local uintptr_t preservedMovie{}; // comparison only; never dereferenced
// Only the thread running the regular movie frame setter may request a
// cursor refresh. Construction and controller notifications don't qualify.
inline thread_local bool movieThread{};
inline const char* login="_root.MainAuthentication.loginWindow_mc.";
inline void Drop(Value& v){
    if((v.type&0x40)&&v.owner){void* p{};memcpy(&p,&v.data,4);
        dropValue(v.owner,&v,p);}
    v={};
}
inline bool Get(void* movie,const char* path,Value& v){
    return getValue(movie,&v,path);
}
inline bool Number(void* m,const char* p,double& n){Value v{};bool ok=Get(m,p,v)&&v.type==3&&std::isfinite(v.data);if(ok)n=v.data;Drop(v);return ok;}
inline bool Boolean(void* m,const char* p,bool expected=true){
    Value v{};
    const bool ok=Get(m,p,v)&&v.type==2&&bool(*reinterpret_cast<unsigned char*>(&v.data))==expected;
    Drop(v);return ok;
}
inline bool Invoke(void* m,const char* p,const Value* args,unsigned count,Value& out){
    return invokeValue(m,p,&out,args,count);
}
inline bool Call(void* m,const char* p,const Value* args,unsigned count){Value out{};bool ok=Invoke(m,p,args,count,out);Drop(out);return ok;}
inline Value String(const char* p){Value v{};v.type=4;memcpy(&v.data,&p,4);return v;}
inline Value Num(double n){Value v{};v.type=3;v.data=n;return v;}
inline bool Identify(void* wrapper,void* movie,unsigned id=9580){
    __try{auto w=static_cast<unsigned char*>(wrapper);
        auto descriptor=*reinterpret_cast<unsigned char**>(w+8);
        return descriptor&&*reinterpret_cast<unsigned*>(descriptor+0x94)==id&&
            *reinterpret_cast<void**>(w+0x4c)==movie;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Shown(void* wrapper){
    // Native input registration is allocated/cleared by 0x728BF0 at +0x10;
    // 0x7306F8 refuses movie input without it. A visible inactive backdrop
    // must not keep the keypad cursor lease during a UI handoff.
    __try{auto w=static_cast<unsigned char*>(wrapper);
        return w[0x39]!=0&&*reinterpret_cast<void**>(w+0x10)!=nullptr;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool InKeyboard(void* movie){double state{};
    const bool got=Number(movie,"_root.MainAuthentication.loginWindow_mc.m_iCurrentState",state);
    return Preserve(true,got,state);}
// Movie 9580 uses separate authentication and keyboard states. Only the
// ordinary sign-in panel may borrow the controller footer. Never show a
// window, change authentication state or read the contents of any field.
inline bool LoginRequested(void* movie){
    double requested{};
    return Number(movie,"_root.MainAuthentication.m_authenticationState_num",requested)&&requested==0&&
        Boolean(movie,"_root.MainAuthentication.m_controllerReady_bln");
}
inline bool LoginVisible(void* movie){
    double current{};
    return Number(movie,"_root.MainAuthentication.m_currentAuthenticationState_num",current)&&current==0&&
        Boolean(movie,"_root.MainAuthentication.loginWindow_mc._visible");
}
inline constexpr char inputMode[]="_global.isPCMouseKeyboard";
inline constexpr Value controllerMode{nullptr,2,0};
inline thread_local unsigned selectableTag{};
inline thread_local uintptr_t selectableMovie{};
inline thread_local bool selectableField{};
inline bool LoginMode(void* movie,void* wrapper,unsigned tag,bool notification,const Value* value,unsigned mode){
    const bool mouse=*reinterpret_cast<const unsigned char*>(&value->data)!=0;
    const bool visible=LoginVisible(movie);
    // The mouse notification calls hideKeyboard even before typing. It
    // cancels the scale and opacity tween on the box and restores only X.
    // Give the notification and first layout controller mode locally.
    if(notification||!visible){
        selectableTag=0;
        const bool applied=originalSet(movie,inputMode,&controllerMode,mode);
        if(!visible||!applied||!Identify(wrapper,movie))cursorLease.loginTag=0;
        return applied;
    }
    // The movie can open before the camera. Repair a PC-only footer
    // using the game's layout code, leaving the box and its tween alone.
    if(Boolean(movie,"_root.MainAuthentication.footerNav_mc.pc_disconnect_btn._visible")){
        cursorLease.loginTag=0;
        if(!originalSet(movie,inputMode,&controllerMode,mode))return false;
        if(!Identify(wrapper,movie)||!Shown(wrapper)||tag!=LoginTag())return true;
        Call(movie,"_root.MainAuthentication.loginWindow_mc.UpdateLayout",nullptr,0);
        if(!Identify(wrapper,movie)||!Shown(wrapper)||tag!=LoginTag())return true;
    }
    // Keep native mouse handling for submit and other controls. When VR
    // owns the field, avoid also starting PC text input on the same click.
    // With the ray and fingertips away restore ordinary text selection.
    const bool result=originalSet(movie,inputMode,value,mode);
    if(!result||!Identify(wrapper,movie)||!Shown(wrapper)||tag!=LoginTag()){
        cursorLease.loginTag=0;
        return result;
    }
    const bool allowSelection=!FieldPointer(GetTickCount64());
    if(!mouse)selectableTag=0;
    else if(selectableTag!=tag||selectableMovie!=uintptr_t(movie)||selectableField!=allowSelection){
        if(originalSet(movie,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc.password_txt.selectable",
                       allowSelection?value:&controllerMode,0)){
            selectableTag=tag;selectableMovie=uintptr_t(movie);selectableField=allowSelection;
        }
        if(!Identify(wrapper,movie)||!Shown(wrapper)||tag!=LoginTag()){cursorLease.loginTag=0;return result;}
    }
    cursorLease.loginTick=GetTickCount64();
    cursorLease.loginTag=tag;
    return result;
}
inline bool Foreground(){DWORD pid{};GetWindowThreadProcessId(GetForegroundWindow(),&pid);return pid==GetCurrentProcessId();}
inline bool (*cursorForeground)()=&Foreground;
// Movie 41780. The arrows at 0x37f18 and 0x37fed call ShopWindow.doKeyEvents.
// Never send global keys. Buy/Sell and the cart also interpret Left and Right.
inline void ChangeCategory(void* movie,void* wrapper,const DeviceSurface::CategoryRequest& request){
    if(!request.tag||!cursorForeground()||!Identify(wrapper,movie,ShopPanel::movie)||!Shown(wrapper))return;
    double index{},count{};
    // Only the list has both category fields. Focus changes for the cart and
    // More Info. Popups disable key listening even if focus stays on the list.
    if(!Boolean(movie,"_root.mainShop_mc.m_isListeningToKeys_bln")||
       !Boolean(movie,"_root.mainShop_mc.m_currentFocus_mc.m_buttonsEnabled")||
       !Number(movie,"_root.mainShop_mc.m_currentFocus_mc.m_currentCatIndex_num",index)||
       !Number(movie,"_root.mainShop_mc.m_currentFocus_mc.m_categoriesCount_num",count)||
       index<0||index>=count||floor(index)!=index||floor(count)!=count||
       index+request.direction<0||index+request.direction>=count)return;
    {
        std::lock_guard lock(DeviceSurface::guard);
        if(!DeviceSurface::categoryLive(request,GetTickCount64()))return;
    }
    if(!Identify(wrapper,movie,ShopPanel::movie)||!Shown(wrapper)||!cursorForeground())return;
    const auto key=Num(request.direction>0?39:37);
    Call(movie,"_root.mainShop_mc.appContainer_mc.shopWindow_mc.doKeyEvents",&key,1);
}
struct MovieApi {
    void* movie;
    bool ready(){return InKeyboard(movie)&&Boolean(movie,"_root.MainAuthentication.loginWindow_mc.m_isKeyboardShown_bln")&&
        Boolean(movie,"_root.MainAuthentication.loginWindow_mc.m_registerStickInput_bln");}
    bool mouse(double& x,double& y){return Number(movie,"_root._xmouse",x)&&Number(movie,"_root._ymouse",y);}
    bool fieldHit(){
        double x{},y{},opacity{};
        return Boolean(movie,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc._visible")&&
            Number(movie,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc._alpha",opacity)&&opacity>0&&
            Number(movie,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc._xmouse",x)&&
            Number(movie,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc._ymouse",y)&&LoginFieldFace(x,y);
    }
    std::string path(const char* suffix){return std::string(login)+suffix;}
    bool hit(const char* clip,double x,double y){
        const auto p=path(clip);if(!Boolean(movie,(p+"._visible").c_str()))return false;
        Value args[]{Num(x),Num(y)},out{};const bool called=Invoke(movie,(p+".hitTest").c_str(),args,2,out);
        const bool yes=called&&out.type==2&&*reinterpret_cast<unsigned char*>(&out.data)!=0;Drop(out);return yes;
    }
    bool enterHit(){
        const auto p=path("m_keyboard_mc.keyValidate_mc");double x{},y{};
        return Boolean(movie,(p+"._visible").c_str())&&Number(movie,(p+"._xmouse").c_str(),x)&&
            Number(movie,(p+"._ymouse").c_str(),y)&&EnterFace(x,y);
    }
    static std::string key(unsigned r,unsigned c){return "m_keyboard_mc.key_"+std::to_string(r)+"_"+std::to_string(c)+"_mc";}
    bool keyHit(unsigned r,unsigned c,double x,double y){return hit(key(r,c).c_str(),x,y);}
    bool keyCharacter(unsigned r,unsigned c){
        Value label{};bool ok=Get(movie,path((key(r,c)+".letter_txt.text").c_str()).c_str(),label)&&(label.type&0x3f)==4;
        if(ok)ok=Call(movie,path("OnKeyboardPressed").c_str(),&label,1);
        Drop(label);return ok; // Keep the managed key-label string alive through Invoke.
    }
    bool character(const char* s){const Value v=String(s);return Call(movie,path("OnKeyboardPressed").c_str(),&v,1);}
    bool button(unsigned n){const Value v=Num(n);return Call(movie,path("doKeyDown").c_str(),&v,1);}
};
// ESI is the wrapper at these native calls. Capture it before a C++ prologue
// can repurpose it. Other callers, paths, movies and values pass through.
inline bool __stdcall SetImpl(void* movie,void* wrapper,uintptr_t caller,const char* path,const Value* value,unsigned mode){
    const auto va=caller-image+0x400000;
    if(va==0x7305de&&path&&value&&value->type==2&&!strcmp(path,inputMode)){
        movieThread=true;
        // Dispatch once on the live movie thread, after the ordinary setter.
        // Consume before calling into Scaleform so re-entry cannot repeat it.
        const auto target=DeviceSurface::categoryTarget.load();
        if(target&&target==DeviceTrace::key(wrapper)){
            const auto request=DeviceSurface::takeCategory(target,GetTickCount64());
            const bool result=originalSet(movie,path,value,mode);
            if(result)ChangeCategory(movie,wrapper,request);
            return result;
        }
    }
    // Keypads already handle native clicks and Xbox actions. Observe only their
    // visibility, forwarding the original mode/value and every event unchanged.
    if(keypadEnabled&&(va==0x7305de||va==0x72f906||va==0x732066)&&path&&value&&value->type==2&&
        !strcmp(path,"_global.isPCMouseKeyboard")&&Identify(wrapper,movie,9622)){
        const bool result=originalSet(movie,path,value,mode);
        // The game's setter can hand the wrapper to another movie. Reject a
        // changed binding before querying the previous movie. Never retry input.
        cursorLease.keypad=result&&(!keypadPointerGuard||Identify(wrapper,movie,9622))&&
            Shown(wrapper)&&Boolean(movie,"_root.MainKeypad_mc._visible")?GetTickCount64():0;
        return result;
    }
    if(keyboardEnabled&&(va==0x7305de||va==0x72f906||va==0x732066)&&path&&value&&value->type==2&&
        !strcmp(path,"_global.isPCMouseKeyboard")&&Identify(wrapper,movie)){
        double state{};
        const bool known=Number(movie,"_root.MainAuthentication.loginWindow_mc.m_iCurrentState",state);
        if(Preserve(true,known,state)){
            cursorLease.loginTag=0;
            selectableTag=0;
            const bool result=originalSet(movie,path,&controllerMode,mode);
            if(result){preservedMovie=reinterpret_cast<uintptr_t>(movie);cursorLease.keyboard=GetTickCount64();}
            return result;
        }
        cursorLease.keyboard=0;
        const bool restore=preservedMovie==reinterpret_cast<uintptr_t>(movie);
        if(restore)preservedMovie=0;
        if(known&&state==1&&va!=0x732066){
            const auto tag=LoginTag();
            if(tag&&Shown(wrapper)&&LoginRequested(movie))return LoginMode(movie,wrapper,tag,va==0x72f906,value,mode);
        }
        cursorLease.loginTag=0;
        const bool result=originalSet(movie,path,value,mode);
        // The engine may still be in mouse mode when B closes the keyboard,
        // so it would not emit another status-change notification. Refresh the
        // login layout once on that frame write. The status iterator already
        // delivers its own notification; never duplicate that one.
        if(result&&restore&&va==0x7305de&&*reinterpret_cast<const unsigned char*>(&value->data)&&Identify(wrapper,movie))
            Call(movie,"_root.MainAuthentication.loginWindow_mc.onControllerStatusChanged",nullptr,0);
        return result;
    }
    return originalSet(movie,path,value,mode);
}
__declspec(naked) inline void SetHook(){
    __asm mov eax,esp
    __asm push dword ptr [eax+12]
    __asm push dword ptr [eax+8]
    __asm push dword ptr [eax+4]
    __asm push dword ptr [eax]
    __asm push esi
    __asm push ecx
    __asm call SetImpl
    __asm ret 12
}
struct MouseEvent {unsigned type;float x,y,scroll;unsigned button,index;};
// The field and controller legend share one click. Capture the input source
// on down, then hit-test only after Advance updates the local coordinates.
struct LoginPress {
    ClickQueue clicks;
    unsigned tag{};
    bool field{},legend{};
};
inline thread_local LoginPress loginPress;
inline thread_local uintptr_t forwardedPress{};
inline bool IdleLogin(void* movie,unsigned tag){
    double state{};
    return tag&&tag==LoginTag()&&LoginRequested(movie)&&LoginVisible(movie)&&
        Number(movie,"_root.MainAuthentication.loginWindow_mc.m_iCurrentState",state)&&state==1&&
        Boolean(movie,"_root.MainAuthentication.loginWindow_mc.m_isKeyboardShown_bln",false);
}
inline bool PressLogin(void* movie,const LoginPress& press){
    const auto tag=press.tag;
    if(!IdleLogin(movie,tag))return false;
    MovieApi api{movie};
    bool access=press.field&&loginField&&api.fieldHit(),disconnect=false;
    if(press.legend&&Boolean(movie,"_root.MainAuthentication.footerNav_mc.legend_mc._visible")){
        double x{},y{};
        if(!api.mouse(x,y))return false;
        access=access||api.hit("buttonA",x,y);
        disconnect=api.hit("buttonB",x,y);
    }
    if(access==disconnect||tag!=LoginTag())return false;
    // The authored X prompt calls the movie's logical A (65). In mouse
    // mode that same action would submit. Refuse unless controller mode
    // was actually applied. Next frame supplies the new screen's mode.
    if(!originalSet(movie,inputMode,&controllerMode,0))return false;
    return Boolean(movie,inputMode,false)&&tag==LoginTag()&&api.button(access?65:66);
}
inline unsigned __fastcall EventHook(void* wrapper,void*,const MouseEvent* e){
    void* movie=*reinterpret_cast<void**>(static_cast<unsigned char*>(wrapper)+0x4c);
    if(e&&e->type>=1&&e->type<=3){
        if(DeviceTrace::live()&&!Identify(wrapper,movie))DeviceTrace::mouse(wrapper,e->type,e->x,e->y);
        // Move is emitted once before each frame's buttons. It also cancels an
        // undelivered previous-frame click, without touching any saved pointer.
        if(e->type==1){clicks.move();loginPress.clicks.move();}
        // Opening the keyboard can happen between a forwarded down and
        // up. Deliver its release to the same movie even in keyboard mode.
        if(e->type==3&&e->button==0&&forwardedPress&&forwardedPress==uintptr_t(movie)){
            forwardedPress=0;return originalEvent(wrapper,e);
        }
        if(e->type==3&&e->button==0&&swallowedPress==reinterpret_cast<uintptr_t>(movie)){
            swallowedPress=0;return 1;
        }
        if(keyboardEnabled&&e->type!=1&&e->button==0&&Identify(wrapper,movie)){
            if(e->type==2){forwardedPress=0;swallowedPress=0;}
            if(InKeyboard(movie)){
                if(e->type==2&&cursorForeground()){
                    clicks.press(reinterpret_cast<uintptr_t>(movie),GetTickCount64());
                    swallowedPress=reinterpret_cast<uintptr_t>(movie);
                }
                return 1; // Never click the password field behind the keys.
            }
            if(e->type==2){
                const auto tag=LoginTag();
                if(tag&&Shown(wrapper)&&cursorForeground()&&IdleLogin(movie,tag)){
                    const auto now=GetTickCount64();
                    loginPress.tag=tag;
                    loginPress.field=FieldPointer(now);
                    loginPress.legend=Boolean(movie,"_root.MainAuthentication.footerNav_mc.legend_mc._visible");
                    if(loginPress.field||loginPress.legend){
                        loginPress.clicks.press(uintptr_t(movie),now);
                        forwardedPress=uintptr_t(movie);
                    }
                }
            }
        }
    }
    return originalEvent(wrapper,e);
}
inline float __fastcall AdvanceHook(void* movie,void*,float delta,unsigned flags){
    const auto now=GetTickCount64();
    const bool click=clicks.take(uintptr_t(movie),now);
    const auto press=loginPress.clicks.take(uintptr_t(movie),now)?loginPress:LoginPress{};
    const float result=originalAdvance(movie,delta,flags);
    // Advance consumes the game's mouse movement and applies the movie's own
    // viewport transform. Hit tests now use current stage coordinates, not a
    // guessed 1280x720 mapping or the preceding frame's cursor position.
    if(click&&cursorForeground()){MovieApi api{movie};Click(api);}
    else if(press.tag&&cursorForeground())PressLogin(movie,press);
    return result;
}
// Override only the refresh function's local visibility decision. Never write
// engine mouse/controller mode or requested-cursor flag. The original function
// still checks cursor resources and handles software/hardware visibility itself.
inline void* originalVisibility{};inline void* visibleContinuation{};
// Native decision, force visible for pointing, or hide only the cursor
// during device touch. Native hit testing and button rollover keep running.
inline unsigned __cdecl CursorDecision(){
    const auto now=GetTickCount64();
    const auto mode=cursorLease.hidden(now)?2u:cursorLease.visible(now)?1u:0u;
    return mode&&cursorForeground()?mode:0u;
}
// A native mode switch can refresh between camera updates. Remember what
// the visibility hook actually applied, even for a short-lived touch.
inline thread_local unsigned appliedDecision{};
inline unsigned __cdecl ApplyCursorDecision(){
    return appliedDecision=CursorDecision();
}
__declspec(naked) inline void VisibilityHook(){
    __asm pushfd
    __asm pushad
    __asm call ApplyCursorDecision
    __asm test al,al
    __asm jz native
    __asm cmp al,2
    __asm je hidden
    __asm popad
    __asm popfd
    __asm mov byte ptr [esp+0ah],1
    __asm jmp dword ptr [visibleContinuation]
    __asm hidden:
    __asm popad
    __asm popfd
    __asm mov byte ptr [esp+0ah],0
    __asm jmp dword ptr [visibleContinuation]
    __asm native:
    __asm popad
    __asm popfd
    __asm jmp dword ptr [originalVisibility]
}
// The software cursor calls into Scaleform (Cursor_setCursorType). Present
// may only publish the atomic lease. Never invoke the movie from rendering.
inline thread_local bool refreshing{};
template<class Refresh> inline void UpdateCursor(Refresh refresh){
    if(!movieThread||!cursorLease.enabled||refreshing||CursorDecision()==appliedDecision)return;
    refreshing=true;
    refresh();
    refreshing=false;
}
inline bool Install(uintptr_t base,const wchar_t* config){
    keyboardEnabled=GetPrivateProfileIntW(L"VR",L"TerminalKeyboardPointer",1,config)!=0;
    keypadEnabled=GetPrivateProfileIntW(L"VR",L"KeypadPointerCoexist",1,config)!=0;
    keypadPointerGuard=GetPrivateProfileIntW(L"VR",L"KeypadPointerGuard",1,config)!=0;
    if((!keyboardEnabled&&!keypadEnabled)||!GetPrivateProfileIntW(L"VR",L"TerminalPointer",1,config))return false;
    image=base;
    unsigned char decision[]{0x80,0x3d,0xb9,0xd9,0xca,0x01,0x00,0x74,0x0e,0x80,0x3d,0x54,0x3e,0xb2,0x00,0x00,0xc6,0x44,0x24,0x0a,0x01,0x75,0x05,0xc6,0x44,0x24,0x0a,0x00};
    const auto requested=Address(0x1cad9b9),mode=Address(0xb23e54);
    memcpy(decision+2,&requested,4);memcpy(decision+11,&mode,4);
    if(memcmp(At<void*>(0x81a15c),decision,sizeof(decision)))return false;
    visibleContinuation=At<void*>(0x81a178);
    struct Hook {uintptr_t address;void* hook;void** original;const char* bytes;size_t length;};
    const Hook hooks[]{
        {0x81a15c,(void*)&VisibilityHook,&originalVisibility,"\x80\x3d",2},
        {0x8b5d70,(void*)&SetHook,(void**)&originalSet,"\x83\xec\x18\x56\x8b\xf1",6},
        {0x72f930,(void*)&EventHook,(void**)&originalEvent,"\x8b\x49\x4c\x8b\x01\x8b\x80\xb4\x00\x00\x00\xff\xe0",13},
        {0x8b6eb0,(void*)&AdvanceHook,(void**)&originalAdvance,"\x81\xec\x80\x00\x00\x00",6},
    };
    struct Sig {uintptr_t address;const char* bytes;size_t length;};
    const Sig apis[]{
        {0x81a130,"\x83\xec\x14\x80\x3d",5},
        {0x8a77a0,"\x83\xec\x18\x53\x57\x8b\xf9",7},
        {0x8b4c20,"\x8b\x44\x24\x10\x8b\x54\x24\x0c",8},
        {0x858ab0,"\x8b\x44\x24\x04\x8b\x40\x04",7},
    };
    for(auto& s:apis)if(memcmp(At<void*>(s.address),s.bytes,s.length))return false;
    for(auto& h:hooks)if(memcmp(At<void*>(h.address),h.bytes,h.length))return false;
    getValue=At<GetFn>(0x8a77a0);invokeValue=At<InvokeFn>(0x8b4c20);dropValue=At<DropFn>(0x858ab0);
    unsigned created=0;bool ok=true;
    for(auto& h:hooks){if(MH_CreateHook(At<void*>(h.address),h.hook,h.original)!=MH_OK){ok=false;break;}++created;}
    if(ok)for(auto& h:hooks)if(MH_QueueEnableHook(At<void*>(h.address))!=MH_OK)ok=false;
    if(ok)ok=MH_ApplyQueued()==MH_OK;
    if(!ok)for(unsigned i=0;i<created;++i){MH_DisableHook(At<void*>(hooks[i].address));MH_RemoveHook(At<void*>(hooks[i].address));}
    cursorLease.enabled=ok;
    return ok;
}
#endif
}
