#pragma once
#include "SharedPair.h"
#include "TerminalKeyboardPointerState.h"
#include <algorithm>
#include <atomic>
#include <cmath>

// Coordinates are normalized on the same full-screen quad as the game image.
// No desktop input is sent unless the foreground window belongs to this game.
namespace NativeMenuPointer {
inline bool Position(float x,float y,RECT client,POINT origin,RECT desktop,LONG& dx,LONG& dy) {
    if(!std::isfinite(x)||!std::isfinite(y)||x<0||x>=1||y<0||y>=1||
       client.right<=client.left||client.bottom<=client.top||desktop.right-desktop.left<2||desktop.bottom-desktop.top<2)return false;
    double px=origin.x+x*(client.right-client.left-1),py=origin.y+y*(client.bottom-client.top-1);
    dx=LONG(std::clamp((px-desktop.left)*65535./(desktop.right-desktop.left-1),0.,65535.));
    dy=LONG(std::clamp((py-desktop.top)*65535./(desktop.bottom-desktop.top-1),0.,65535.));return true;
}
struct State {
    bool down{},armed{},positioned{};LONG lastX{},lastY{};
    // Losing focus/eligibility/ray releases our press and requires a new release.
    template<class Send> void Update(bool active,bool pressed,LONG x,LONG y,Send send) {
        if(!active){armed=false;positioned=false;if(down&&send(0,0,MOUSEEVENTF_LEFTUP))down=false;return;}
        if(!pressed)armed=true;
        bool want=pressed&&armed;
        if(positioned&&x==lastX&&y==lastY&&want==down)return;
        DWORD flags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
        if(want!=down)flags|=want?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP;
        if(send(x,y,flags)){down=want;lastX=x;lastY=y;positioned=true;}
    }
};
inline State state;
// December 7. The game reads the mouse only through raw input and adds every report as a relative
// move, absolute or not (DXHRDC.exe 0x4B2E92); State's absolute SendInput moves therefore piled up
// tens of thousands of counts per menu, which the game applied as a turn on the first frame back.
// A raw mouse report also puts the game in mouse mode (0x4B0360 checks the mouse before the
// controller every frame), so a pointer that never stopped sending locked out the buttons.
// CursorState moves the cursor with SetCursorPos, which sends no raw input (tested), and selects
// mouse mode only on purpose: a zero-sum nudge (+6 then -6 counts) once the pointer has moved past
// the dead zone, or the click's own button report. Controller navigation hands the menu back to the
// buttons until the pointer moves deliberately again. [VR] MenuPointerCursor=0: State as before.
struct CursorState {
    bool down{},armed{},positioned{},engaged{},anchored{};LONG lastX{},lastY{};float anchorX{},anchorY{};
    // x,y: 0-1 on the game image; px,py: the cursor position in screen pixels; padInput: controller
    // navigation since the last call; deadZone: how far (0-1 of the image) a still pointer may drift.
    template<class Place,class Nudge,class Button>
    void Update(bool active,bool pressed,float x,float y,LONG px,LONG py,bool padInput,float deadZone,Place place,Nudge nudge,Button button,bool coexist=false,bool holdAB=false,bool finger=false) {
        if(!active){armed=false;positioned=false;engaged=false;anchored=false;if(down&&button(MOUSEEVENTF_LEFTUP))down=false;return;}
        if(!pressed)armed=true;
        const bool want=pressed&&armed;
        if(coexist)engaged=true; // keyboard retains both inputs; no raw mouse nudge needed
        if(!coexist&&padInput&&!down){engaged=false;anchored=false;}
        // A raw mouse wake clears the game's pad values for that update. A held
        // A/B would then look like a second press. Discard drift during the hold,
        // but let an intentional click and any outstanding release through.
        if(holdAB&&!coexist&&!down&&!want){
            engaged=false;anchored=true;anchorX=x;anchorY=y;
            return;
        }
        if(!anchored){anchorX=x;anchorY=y;anchored=true;}
        if(!engaged&&(finger||want||std::hypot(x-anchorX,y-anchorY)>deadZone)) {
            if(!place(px,py))return;
            lastX=px;lastY=py;positioned=true;
            if(!want&&!nudge())return; // a click's own button report selects the mouse
            engaged=true;
        }
        if(!engaged)return;
        if(!positioned||px!=lastX||py!=lastY){
            if(place(px,py)){lastX=px;lastY=py;positioned=true;}
            // A previous ray can still be over Hack. Withdraw the wall
            // hover too if we couldn't move the hidden cursor away.
            else if(finger)engaged=positioned=false;
        }
        // Never start a coexistence click at an old cursor location if placement
        // failed. Releases must still pass through, including after focus loss.
        if((coexist||finger)&&want&&!down&&(!positioned||px!=lastX||py!=lastY))return;
        if(want!=down&&button(want?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP))down=want;
    }
};
inline CursorState cursorState;
inline bool cursorMode=true;inline float deadZone=.02f; // [VR] MenuPointerCursor, MenuPointerDeadZone (percent)
inline std::atomic<uint64_t> padInputTick{}; // last controller navigation (GamepadBridge GetHook)
inline uint64_t padSeen{};
// For MenuFacingLog: mouse moves this pointer has sent, and their path in 1/100 of the screen width.
inline std::atomic<uint32_t> sentMoves{},sentPath{};inline LONG pathX{-1},pathY{-1};
inline void Update(const Transport::MenuState& m,bool eligible,uint64_t now,bool holdAB=false,bool finger=false,unsigned touchTag=0) {
    HWND window=GetForegroundWindow();DWORD pid{};GetWindowThreadProcessId(window,&pid);
    const bool foreground=eligible&&Transport::Fresh(m.hostTick,now)&&pid==GetCurrentProcessId();
    TerminalKeyboard::cursorLease.touch(foreground&&cursorMode?touchTag:0u,now);
    bool active=foreground&&m.pointerActive;
    RECT client{};POINT origin{};LONG x{},y{};
    if(cursorMode) {
        // SetCursorPos and the game share this thread's DPI view: logical client pixels.
        LONG px{},py{};
        if(active){
            active=GetClientRect(window,&client)&&ClientToScreen(window,&origin)&&client.right>1&&client.bottom>1&&
                std::isfinite(m.pointerX)&&std::isfinite(m.pointerY)&&m.pointerX>=0&&m.pointerX<1&&m.pointerY>=0&&m.pointerY<1;
            if(active){px=origin.x+LONG(m.pointerX*(client.right-1)+.5f);py=origin.y+LONG(m.pointerY*(client.bottom-1)+.5f);}
        }
        const uint64_t pad=padInputTick.load();const bool padInput=pad!=padSeen;padSeen=pad;
        auto send=[](LONG dx,LONG dy,DWORD flags){
            INPUT input{};input.type=INPUT_MOUSE;input.mi.dx=dx;input.mi.dy=dy;input.mi.dwFlags=flags;
            return SendInput(1,&input,sizeof(input))==1;
        };
        TerminalKeyboard::cursorLease.ray=active&&!touchTag?now:0;
        cursorState.Update(active,m.pointerDown!=0,m.pointerX,m.pointerY,px,py,padInput,deadZone,
            [](LONG cx,LONG cy){return SetCursorPos(cx,cy)!=0;},
            [&]{const bool ok=send(6,0,MOUSEEVENTF_MOVE)&&send(-6,0,MOUSEEVENTF_MOVE);if(ok)sentMoves+=2;return ok;},
            [&](DWORD flags){return send(0,0,flags);},TerminalKeyboard::cursorLease.active(now),holdAB,finger);
        if(state.down){state.Update(false,false,0,0,[&](LONG,LONG,DWORD f){return send(0,0,f);});}
        return;
    }
    if(cursorState.down)cursorState.Update(false,false,0,0,0,0,false,deadZone,[](LONG,LONG){return true;},[]{return true;},
        [](DWORD f){INPUT i{};i.type=INPUT_MOUSE;i.mi.dwFlags=f;return SendInput(1,&i,sizeof(i))==1;});
    if(active){
        active=GetClientRect(window,&client)&&ClientToScreen(window,&origin);
        // Convert both corners to physical pixels for SendInput on scaled displays.
        POINT end{origin.x+client.right,origin.y+client.bottom};
        if(active){LogicalToPhysicalPointForPerMonitorDPI(window,&origin);LogicalToPhysicalPointForPerMonitorDPI(window,&end);client={0,0,end.x-origin.x,end.y-origin.y};}
        RECT desktop{GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),0,0};
        desktop.right=desktop.left+GetSystemMetrics(SM_CXVIRTUALSCREEN);desktop.bottom=desktop.top+GetSystemMetrics(SM_CYVIRTUALSCREEN);
        active=active&&Position(m.pointerX,m.pointerY,client,origin,desktop,x,y);
    }
    TerminalKeyboard::cursorLease.ray=active?now:0;
    state.Update(active,m.pointerDown!=0,x,y,[](LONG dx,LONG dy,DWORD flags){
        INPUT input{};input.type=INPUT_MOUSE;input.mi.dx=dx;input.mi.dy=dy;input.mi.dwFlags=flags;
        const bool sent=SendInput(1,&input,sizeof(input))==1;
        if(sent){
            if(pathX>=0)sentPath+=uint32_t(std::hypot(double(dx-pathX),double(dy-pathY))*100./65535.+.5);
            pathX=dx;pathY=dy;++sentMoves;
        }
        return sent;
    });
}
}
