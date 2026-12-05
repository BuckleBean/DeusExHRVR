#pragma once
#include "SharedPair.h"
#include "MenuCursorPolicy.h"
#include "NativeCursorSignature.h"
#include <MinHook.h>
#include <mutex>
#include <cstring>

// Runs only in the game DLL. NativeTransport ticks on the game's Present thread.
// Never retain a movie pointer: it can be recreated during menu transitions.
namespace NativeCursorVisibility {
using Set=void(__cdecl*)(bool);using Get=bool(__cdecl*)();
inline Set originalSet{};inline Get originalGet{};
inline uintptr_t base{};inline bool attempted{},ready{};
inline std::recursive_mutex mutex;
inline MenuCursorPolicy::Intent intent;
inline MenuCursorPolicy::Acknowledgment acknowledgment;
inline Transport::MenuReader requests;
inline uintptr_t VA(uintptr_t address){return base+address-0x400000;}
inline void __cdecl SetHook(bool value){std::lock_guard lock(mutex);originalSet(intent.Set(value));}
inline bool __cdecl GetHook(){std::lock_guard lock(mutex);return intent.Get(originalGet());}

inline void Initialize(){
    if(attempted)return;attempted=true;
    wchar_t path[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,path,nullptr);
    if(!GetPrivateProfileIntW(L"VR",L"MenuCursorSuppression",0,path))return;
    base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));if(!NativeCursorSignature::Matches(base,base))return;
    auto init=MH_Initialize();if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return;
    void* setter=(void*)VA(0x81a4b0);void* getter=(void*)VA(0x81a110);
    if(MH_CreateHook(setter,(void*)&SetHook,(void**)&originalSet)!=MH_OK)return;
    if(MH_CreateHook(getter,(void*)&GetHook,(void**)&originalGet)!=MH_OK){MH_RemoveHook(setter);return;}
    if(MH_QueueEnableHook(setter)==MH_OK&&MH_QueueEnableHook(getter)==MH_OK&&MH_ApplyQueued()==MH_OK){ready=true;return;}
    MH_DisableHook(setter);MH_DisableHook(getter);MH_RemoveHook(setter);MH_RemoveHook(getter);
}
inline bool SoftwareMovie(bool& hidden){
    // Validate the known root wrapper and visibility storage. No C++ objects in
    // this SEH boundary; an unavailable/destroyed movie simply disables the feature.
    __try {
        if(!*reinterpret_cast<const uint8_t*>(VA(0x1cad9b8)))return false;
        auto movie=*reinterpret_cast<const uintptr_t*>(VA(0x1cad9c0));
        if(!movie||*reinterpret_cast<const uintptr_t*>(movie)!=VA(0xab022c))return false;
        if(reinterpret_cast<Get>(VA(0x81a040))())return false; // hardware cursor mode
        hidden=!*reinterpret_cast<const uint8_t*>(VA(0x1cad9b9))&&
            !*reinterpret_cast<const uint8_t*>(movie+0x39);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void Release(){
    std::lock_guard lock(mutex);
    if(ready&&intent.held){bool wanted=intent.Release();originalSet(wanted);}
    acknowledgment.Reset();
}
inline void Tick(Transport::Header* header,uint64_t frame){
    Initialize();Transport::MenuState m{};uint64_t now=GetTickCount64();
    bool read=requests.Read(header,m,now);DWORD pid{};GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    bool wanted=ready&&read&&m.cursorRequest&&m.blocked&&m.eligible&&Transport::Fresh(m.hostTick,now)&&pid==GetCurrentProcessId();
    uint32_t ack=0;uint64_t ackFrame=0;
    {
        std::lock_guard lock(mutex);bool hidden=false;
        if(!wanted||!SoftwareMovie(hidden))Release();
        else{
            if(!intent.held){intent.Acquire(originalGet());originalSet(false);}
            bool supported=SoftwareMovie(hidden);
            if(supported&&acknowledgment.Observe(m.cursorRequest,hidden,frame)){ack=m.cursorRequest;ackFrame=frame;}
            if(!supported)Release();
        }
    }
    if(Transport::LockMenu(header)){
        // Do not acknowledge a request that was replaced while calling the game.
        bool same=read&&header->menu.cursorRequest==m.cursorRequest;
        header->menu.cursorAck=same?ack:0;header->menu.cursorFrame=same?ackFrame:0;
        Transport::UnlockMenu(header);
    }
}
}
