#pragma once
#include "TerminalKeyboardPolicy.h"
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
template<class T>T At(uintptr_t va){return reinterpret_cast<T>(image+va-0x400000);}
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
inline bool Boolean(void* m,const char* p){Value v{};bool ok=Get(m,p,v)&&v.type==2&&*reinterpret_cast<unsigned char*>(&v.data)!=0;Drop(v);return ok;}
inline bool Invoke(void* m,const char* p,const Value* args,unsigned count,Value& out){
    return invokeValue(m,p,&out,args,count);
}
inline bool Call(void* m,const char* p,const Value* args,unsigned count){Value out{};bool ok=Invoke(m,p,args,count,out);Drop(out);return ok;}
inline Value String(const char* p){Value v{};v.type=4;memcpy(&v.data,&p,4);return v;}
inline Value Num(double n){Value v{};v.type=3;v.data=n;return v;}
inline bool Identify(void* wrapper,void* movie){
    __try{auto w=static_cast<unsigned char*>(wrapper);
        auto descriptor=*reinterpret_cast<unsigned char**>(w+8);
        return descriptor&&*reinterpret_cast<unsigned*>(descriptor+0x94)==9580&&
            *reinterpret_cast<void**>(w+0x4c)==movie;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool InKeyboard(void* movie){double state{};
    const bool got=Number(movie,"_root.MainAuthentication.loginWindow_mc.m_iCurrentState",state);
    return Preserve(true,got,state);}
inline bool Foreground(){DWORD pid{};GetWindowThreadProcessId(GetForegroundWindow(),&pid);return pid==GetCurrentProcessId();}
struct MovieApi {
    void* movie;
    bool ready(){return InKeyboard(movie)&&Boolean(movie,"_root.MainAuthentication.loginWindow_mc.m_isKeyboardShown_bln")&&
        Boolean(movie,"_root.MainAuthentication.loginWindow_mc.m_registerStickInput_bln");}
    bool mouse(double& x,double& y){return Number(movie,"_root._xmouse",x)&&Number(movie,"_root._ymouse",y);}
    std::string path(const char* suffix){return std::string(login)+suffix;}
    bool hit(const char* clip,double x,double y){
        const auto p=path(clip);if(!Boolean(movie,(p+"._visible").c_str()))return false;
        Value args[]{Num(x),Num(y)},out{};const bool called=Invoke(movie,(p+".hitTest").c_str(),args,2,out);
        const bool yes=called&&out.type==2&&*reinterpret_cast<unsigned char*>(&out.data)!=0;Drop(out);return yes;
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
    if((va==0x7305de||va==0x72f906||va==0x732066)&&path&&value&&value->type==2&&
        !strcmp(path,"_global.isPCMouseKeyboard")&&Identify(wrapper,movie)){
        if(InKeyboard(movie)){
            const Value controller{nullptr,2,0};
            const bool result=originalSet(movie,path,&controller,mode);
            if(result)preservedMovie=reinterpret_cast<uintptr_t>(movie);
            return result;
        }
        const bool restore=preservedMovie==reinterpret_cast<uintptr_t>(movie);
        if(restore)preservedMovie=0;
        const bool result=originalSet(movie,path,value,mode);
        // The engine may still be in mouse mode when B closes the keyboard,
        // so it would not emit another status-change notification. Refresh the
        // login layout once on that frame write. The status iterator already
        // delivers its own notification; never duplicate that one.
        if(result&&restore&&va==0x7305de&&*reinterpret_cast<const unsigned char*>(&value->data))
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
inline unsigned __fastcall EventHook(void* wrapper,void*,const MouseEvent* e){
    void* movie=*reinterpret_cast<void**>(static_cast<unsigned char*>(wrapper)+0x4c);
    if(e&&e->type>=1&&e->type<=3){
        // Move is emitted once before each frame's buttons. It also cancels an
        // undelivered previous-frame click, without touching any saved pointer.
        if(e->type==1)clicks.move();
        if(e->type==3&&e->button==0&&swallowedPress==reinterpret_cast<uintptr_t>(movie)){
            swallowedPress=0;return 1;
        }
        if(e->type!=1&&e->button==0&&Identify(wrapper,movie)&&InKeyboard(movie)){
            if(e->type==2&&Foreground()){
                clicks.press(reinterpret_cast<uintptr_t>(movie),GetTickCount64());
                swallowedPress=reinterpret_cast<uintptr_t>(movie);
            }
            return 1; // Never feed an unmatched click to the password field behind the keys.
        }
    }
    return originalEvent(wrapper,e);
}
inline float __fastcall AdvanceHook(void* movie,void*,float delta,unsigned flags){
    const bool click=clicks.take(reinterpret_cast<uintptr_t>(movie),GetTickCount64());
    const float result=originalAdvance(movie,delta,flags);
    // Advance consumes the game's mouse movement and applies the movie's own
    // viewport transform. Hit tests now use current stage coordinates, not a
    // guessed 1280x720 mapping or the preceding frame's cursor position.
    if(click&&Foreground()){MovieApi api{movie};Click(api);}
    return result;
}
inline bool Install(uintptr_t base,const wchar_t* config){
    if(!GetPrivateProfileIntW(L"VR",L"TerminalKeyboardPointer",1,config)||
       !GetPrivateProfileIntW(L"VR",L"TerminalPointer",1,config))return false;
    image=base;
    struct Hook {uintptr_t address;void* hook;void** original;const char* bytes;size_t length;};
    const Hook hooks[]{
        {0x8b5d70,(void*)&SetHook,(void**)&originalSet,"\x83\xec\x18\x56\x8b\xf1",6},
        {0x72f930,(void*)&EventHook,(void**)&originalEvent,"\x8b\x49\x4c\x8b\x01\x8b\x80\xb4\x00\x00\x00\xff\xe0",13},
        {0x8b6eb0,(void*)&AdvanceHook,(void**)&originalAdvance,"\x81\xec\x80\x00\x00\x00",6},
    };
    struct Sig {uintptr_t address;const char* bytes;size_t length;};
    const Sig apis[]{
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
    return ok;
}
#endif
}
