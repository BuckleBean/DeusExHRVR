#include "NativeBridge.h"
#include "DiagnosticOptions.h"
#include "PairHistory.h"
#include "PairCapture.h"
#include "FrameCapture.h"
#include "FrameTiming.h"
#include "IndependentTrackingXR.h"
#include "WheelFrameStats.h"
#include "ControllerInput.h"
#include "DirectionConfig.h"
#include "SettingsMenuDraw.h"
#include "GameMenuPointer.h"
#include "DeviceScreen.h"
#include "ShopPanel.h"
#include "MenuCursorPolicy.h"
#include "MenuCursorExtract.h"
#include "ThrowMarker.h"
#include "CoverCrosshair.h"
#include "RoomOrientation.h"
#include "HandPointer.h"
#include "ImagePass.h"
#include "InterfaceStereo.h"
#include "RenderScale.h"
#include "ApartmentXR.h"
#include <windows.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <wrl/client.h>
#include <vector>
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <mutex>

using Microsoft::WRL::ComPtr;
namespace NativeBridge {
namespace {
std::recursive_mutex mutex;
Transport::Header* trackingChannel{};
HANDLE frameReadyEvent{};
Transport::RenderInfo renderInfo{};
uint64_t trackingId{};
void Log(const char* fmt, ...) {
    char line[1024]; va_list args; va_start(args,fmt);
    vsnprintf_s(line,sizeof(line),_TRUNCATE,fmt,args); va_end(args);
    FILE* f{}; if (!fopen_s(&f,"DeusExHRVR.log","a")) {
        fprintf(f,"[%llu] %s\n",GetTickCount64(),line); fclose(f);
    }
}
void ReportWheelFrames(const WheelFrameStats::Counts& before,const WheelFrameStats::Counts& held){
    auto write=[](const char* phase,const WheelFrameStats::Counts& c){
        Log("Wheel frames %s source=%llu-%llu frames=%u reused=%u sourceGaps=%llu incomplete=%u screen=%u headUntracked=%u runtimeSkipped=%u empty=%u endErrors=%u maxIntervalMs=%.2f",
            phase,c.first,c.last,c.frames,c.reused,c.gaps,c.incomplete,c.screen,c.lostHead,
            c.skipped,c.empty,c.errors,double(c.maxGapUs)/1000.);
    };
    if(before.frames)write("before",before);
    write("held",held);
}
// The companion can still receive XR ticks when the game stops presenting.
// Never send a synchronous message to a potentially hung game window.
struct StallDialog {
    DWORD pid;
    bool seen{},memory{},graphics{},save{};
    static BOOL CALLBACK label(HWND w,LPARAM data){
        auto& d=*reinterpret_cast<StallDialog*>(data);
        wchar_t cls[32]{},text[512]{};
        GetClassNameW(w,cls,32);
        if(_wcsicmp(cls,L"Static")||!GetWindowTextW(w,text,512))return TRUE;
        CharLowerBuffW(text,DWORD(wcslen(text)));
        d.memory|=wcsstr(text,L"memory")!=nullptr;
        d.graphics|=wcsstr(text,L"direct3d")||wcsstr(text,L"dxgi")||wcsstr(text,L"display driver");
        d.save|=wcsstr(text,L"save")!=nullptr;
        return TRUE;
    }
    static BOOL CALLBACK window(HWND w,LPARAM data){
        auto& d=*reinterpret_cast<StallDialog*>(data);
        DWORD owner{};GetWindowThreadProcessId(w,&owner);
        wchar_t cls[32]{};
        if(owner==d.pid&&IsWindowVisible(w)&&GetClassNameW(w,cls,32)&&!wcscmp(cls,L"#32770")){
            d.seen=true;
            EnumChildWindows(w,label,data);
        }
        return TRUE;
    }
};
void ObserveStall(const Transport::MenuState& menu,uint64_t now,uint64_t frame){
    static uint64_t next{},since{};
    if(!trackingChannel||!(menu.devActive&(1u<<23))||!menu.gameTick||now<menu.gameTick){
        since=next=0;return;
    }
    if(now-menu.gameTick<500){
        if(since)Log("CrashTrace game ticks resumed after %llu ms frame=%llu",now-since,frame);
        since=next=0;return;
    }
    if(now<next)return;
    since=menu.gameTick;
    next=now+(now-since<10000?500:5000);
    StallDialog dialog{trackingChannel->pid};
    EnumWindows(StallDialog::window,reinterpret_cast<LPARAM>(&dialog));
    Log("CrashTrace gameTickAge=%llu frame=%llu dialog=%d memory=%d graphics=%d save=%d",
        now-since,frame,dialog.seen,dialog.memory,dialog.graphics,dialog.save);
}
bool Good(XrResult r,const char* op) {
    if (XR_FAILED(r)) { Log("%s failed: %d",op,r); return false; }
    return true;
}
struct Bridge {
    XrInstance instance{}; XrSystemId system{}; XrSession session{};
    XrSpace space{}, headSpace{}; XrSwapchain swapchain{};
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    bool running=false, anchorValid=false, failed=false;
    bool levelScreen=true; // Local patch: [VR] LevelScreen, place the virtual screen level
    UINT width{}, height{}; DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> context;
    std::vector<XrSwapchainImageD3D11KHR> images;
    XrPosef anchor{{0,0,0,1},{0,0,-2}};
    Apartment::Room apartment;
    ShopPanel::Panel storePanel;
    ApartmentTiming::Recorder titleTiming;
    bool idleShortcut{};
    Transport::Pose screenPose()const{
        if(storePanel.active())return storePanel.pose;
        if(apartment.active)return apartment.visit.tv;
        Transport::Pose p{};
        memcpy(&p,&anchor,sizeof(p));return p;
    }
    XrExtent2Df screenSize()const{
        if(storePanel.active())return {ShopPanel::width,ShopPanel::height};
        return apartment.active?XrExtent2Df{Apartment::width,Apartment::height}:XrExtent2Df{3.2f,1.8f};
    }
    uint64_t pairs=0, sourceFrame=0, nextRetry=0;
    uint64_t lastFreshSource{}; // sourceFrame is synthetic during an XR-only repeat.
    WheelFrameStats wheelFrames;
    HeadsetDisplay::Settings display{};
    PFN_xrGetDisplayRefreshRateFB getRefresh{};
    uint64_t rateTick=0,ratePairs=0;
    XrDuration lastPeriod{};
    PairHistory history;
    ImagePass imagePass;
    InterfaceCapture::Stereo interfaceStereo;
    unsigned interfaceTicket{};
    ImageAdjust::Settings imageSaved{};
    bool imagePassLogged{};
    ControllerInput controller;
    IndependentTracking::Overlap overlap;
    // Controller profiles and binding log (IndexControllerProfile, FrameControllerProfile, ControllerBindingLog).
    ControllerInput::Profiles profiles;bool bindingLog=true;unsigned profileLines{};
    // Off unless asked for (December 7): [VR] RuntimePacingLog=1 logs each runtime frame-rate change,
    // MenuPointerLog=1 the in-game menu pointer changes (here) and stick-scroll steps (game side).
    bool pacingLog=false,menuPointerLog=false,menuWaitForRelease=true;
    SettingsMenu::State menuUI;
    GameMenuPointer::State gamePointer;bool gamePointerWasActive{},gamePointerWasDown{};
    uint32_t pointerDevice{};
    uint32_t menuRecenterRequest{};
    SettingsMenuDraw menuDraw;
    bool menuTranslucencyRequested{},cursorSuppressionRequested{},cursorWanted{};
    uint32_t cursorEpoch{};
    Transport::MenuState menuGame{};
    XrSwapchain menuChain{};
    std::vector<XrSwapchainImageD3D11KHR> menuImages;
    XrCompositionLayerQuad menuLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    bool menuReady{},menuFailed{};
    DXGI_FORMAT menuFormat=DXGI_FORMAT_UNKNOWN;
    std::vector<uint32_t> menuPixels;
    bool menuWasVisible{},menuWasOpen{};
    // Grenade landing marker (transport 20): a ring texture written once, shown
    // as a flat quad wherever the game DLL says the throw will first hit.
    XrSwapchain markerChain{};
    XrCompositionLayerQuad markerLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    bool markerReady{},markerFailed{},markerWasShown{};
    bool EnsureMarker() {
        if(markerReady)return true;
        if(markerFailed)return false;
        markerFailed=true;
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        if(XR_FAILED(xrGetSystemProperties(instance,system,&props))||props.graphicsProperties.maxLayerCount<2){Log("Throw marker unavailable: fewer than 2 layers");return false;}
        uint32_t n{};if(XR_FAILED(xrEnumerateSwapchainFormats(session,0,&n,nullptr)))return false;
        std::vector<int64_t> formats(n);if(XR_FAILED(xrEnumerateSwapchainFormats(session,n,&n,formats.data())))return false;
        DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
        for(auto candidate:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,
                            DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM}) {
            if(std::find(formats.begin(),formats.end(),int64_t(candidate))!=formats.end()){format=candidate;break;}
        }
        if(format==DXGI_FORMAT_UNKNOWN){Log("Throw marker unavailable: no RGBA/BGRA swapchain format");return false;}
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=format;ci.sampleCount=1;ci.width=ci.height=ThrowMarker::Size;ci.faceCount=ci.arraySize=ci.mipCount=1;
        if(XR_FAILED(xrCreateSwapchain(session,&ci,&markerChain))){Log("Throw marker swapchain creation failed");return false;}
        if(XR_FAILED(xrEnumerateSwapchainImages(markerChain,0,&n,nullptr)))return false;
        std::vector<XrSwapchainImageD3D11KHR> images(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        if(XR_FAILED(xrEnumerateSwapchainImages(markerChain,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()))))return false;
        auto pixels=ThrowMarker::Pixels();
        if(format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||format==DXGI_FORMAT_B8G8R8A8_UNORM)ThrowMarker::SwapRedBlue(pixels);
        // Every image gets the ring once, so whichever the runtime keeps shows it.
        for(uint32_t k=0;k<n;k++) {
            uint32_t index{};XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            if(XR_FAILED(xrAcquireSwapchainImage(markerChain,&ai,&index)))return false;
            XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=XR_INFINITE_DURATION;
            XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            if(XR_FAILED(xrWaitSwapchainImage(markerChain,&wi))){xrReleaseSwapchainImage(markerChain,&ri);return false;}
            if(index<images.size())context->UpdateSubresource(images[index].texture,0,nullptr,pixels.data(),ThrowMarker::Size*4,0);
            context->Flush();
            if(XR_FAILED(xrReleaseSwapchainImage(markerChain,&ri)))return false;
        }
        markerReady=true;markerFailed=false;
        Log("Throw marker ready format=%d images=%u transport=%u",int(format),n,Transport::Version);
        return true;
    }
    XrSwapchain crosshairChain{};
    XrCompositionLayerQuad crosshairLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    bool crosshairReady{},crosshairFailed{},crosshairWasShown{};
    // The two hand pointers: one texture, one cell per hand.
    XrSwapchain pointerChain{};
    XrCompositionLayerQuad pointerLayers[2]{{XR_TYPE_COMPOSITION_LAYER_QUAD},{XR_TYPE_COMPOSITION_LAYER_QUAD}};
    bool pointerReady{},pointerFailed{};
    bool EnsureHandPointers() {
        if(pointerReady)return true;
        if(pointerFailed)return false;
        pointerFailed=true;
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        if(XR_FAILED(xrGetSystemProperties(instance,system,&props))||props.graphicsProperties.maxLayerCount<6){Log("Hand pointers unavailable: fewer than 6 layers");return false;}
        uint32_t n{};if(XR_FAILED(xrEnumerateSwapchainFormats(session,0,&n,nullptr)))return false;
        std::vector<int64_t> formats(n);if(XR_FAILED(xrEnumerateSwapchainFormats(session,n,&n,formats.data())))return false;
        DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
        for(auto candidate:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,
                            DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM}) {
            if(std::find(formats.begin(),formats.end(),int64_t(candidate))!=formats.end()){format=candidate;break;}
        }
        if(format==DXGI_FORMAT_UNKNOWN){Log("Hand pointers unavailable: no RGBA/BGRA swapchain format");return false;}
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=format;ci.sampleCount=1;ci.width=HandPointer::AtlasWidth;ci.height=HandPointer::Cell;ci.faceCount=ci.arraySize=ci.mipCount=1;
        if(XR_FAILED(xrCreateSwapchain(session,&ci,&pointerChain))){Log("Hand pointer swapchain creation failed");return false;}
        if(XR_FAILED(xrEnumerateSwapchainImages(pointerChain,0,&n,nullptr)))return false;
        std::vector<XrSwapchainImageD3D11KHR> images(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        if(XR_FAILED(xrEnumerateSwapchainImages(pointerChain,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()))))return false;
        auto pixels=HandPointer::Pixels();
        if(format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||format==DXGI_FORMAT_B8G8R8A8_UNORM)ThrowMarker::SwapRedBlue(pixels);
        for(uint32_t k=0;k<n;k++) {
            uint32_t index{};XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            if(XR_FAILED(xrAcquireSwapchainImage(pointerChain,&ai,&index)))return false;
            XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=XR_INFINITE_DURATION;
            XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            if(XR_FAILED(xrWaitSwapchainImage(pointerChain,&wi))){xrReleaseSwapchainImage(pointerChain,&ri);return false;}
            if(index<images.size())context->UpdateSubresource(images[index].texture,0,nullptr,pixels.data(),HandPointer::AtlasWidth*4,0);
            context->Flush();
            if(XR_FAILED(xrReleaseSwapchainImage(pointerChain,&ri)))return false;
        }
        pointerReady=true;pointerFailed=false;
        Log("Hand pointers ready format=%d images=%u",int(format),n);
        return true;
    }
    XrSwapchain compassChain{};
    bool compassReady{},compassFailed{};
    unsigned compassMaxLayers{};
    bool EnsureCrosshair() {return EnsureIcon(false);}
    bool EnsureIcon(bool compass) {
        static_assert(RoomOrientation::Size==CoverCrosshair::Size);
        auto& chain=compass?compassChain:crosshairChain;
        auto& ready=compass?compassReady:crosshairReady;
        auto& failedIcon=compass?compassFailed:crosshairFailed;
        const char* label=compass?"Body arrow":"Cover crosshair";
        if(ready)return true;
        if(failedIcon)return false;
        failedIcon=true;
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        if(XR_FAILED(xrGetSystemProperties(instance,system,&props))||props.graphicsProperties.maxLayerCount<4){Log("%s unavailable: fewer than 4 layers",label);return false;}
        if(compass)compassMaxLayers=props.graphicsProperties.maxLayerCount;
        uint32_t n{};if(XR_FAILED(xrEnumerateSwapchainFormats(session,0,&n,nullptr)))return false;
        std::vector<int64_t> formats(n);if(XR_FAILED(xrEnumerateSwapchainFormats(session,n,&n,formats.data())))return false;
        DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
        for(auto candidate:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,
                            DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM}) {
            if(std::find(formats.begin(),formats.end(),int64_t(candidate))!=formats.end()){format=candidate;break;}
        }
        if(format==DXGI_FORMAT_UNKNOWN){Log("%s unavailable: no RGBA/BGRA swapchain format",label);return false;}
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=format;ci.sampleCount=1;ci.width=ci.height=CoverCrosshair::Size;ci.faceCount=ci.arraySize=ci.mipCount=1;
        if(XR_FAILED(xrCreateSwapchain(session,&ci,&chain))){Log("%s swapchain creation failed",label);return false;}
        if(XR_FAILED(xrEnumerateSwapchainImages(chain,0,&n,nullptr)))return false;
        std::vector<XrSwapchainImageD3D11KHR> images(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        if(XR_FAILED(xrEnumerateSwapchainImages(chain,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()))))return false;
        auto pixels=compass?RoomOrientation::pixels():CoverCrosshair::Pixels();
        if(format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||format==DXGI_FORMAT_B8G8R8A8_UNORM)ThrowMarker::SwapRedBlue(pixels);
        // Every image gets the ring once, so whichever the runtime keeps shows it.
        for(uint32_t k=0;k<n;k++) {
            uint32_t index{};XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            if(XR_FAILED(xrAcquireSwapchainImage(chain,&ai,&index)))return false;
            XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=XR_INFINITE_DURATION;
            XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            if(XR_FAILED(xrWaitSwapchainImage(chain,&wi))){xrReleaseSwapchainImage(chain,&ri);return false;}
            if(index<images.size())context->UpdateSubresource(images[index].texture,0,nullptr,pixels.data(),CoverCrosshair::Size*4,0);
            context->Flush();
            if(XR_FAILED(xrReleaseSwapchainImage(chain,&ri)))return false;
        }
        ready=true;failedIcon=false;
        Log("%s ready format=%d images=%u transport=%u",label,int(format),n,Transport::Version);
        return true;
    }
    uint32_t menuLastRequest{},menuLastAck{},menuLastResult{},menuLastSaved{};
    bool EnsureMenu() {
        if(menuReady)return true;
        if(menuFailed)return false;
        menuFailed=true;
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        if(XR_FAILED(xrGetSystemProperties(instance,system,&props))||props.graphicsProperties.maxLayerCount<3)return false;
        uint32_t n{};if(XR_FAILED(xrEnumerateSwapchainFormats(session,0,&n,nullptr)))return false;
        std::vector<int64_t> formats(n);if(XR_FAILED(xrEnumerateSwapchainFormats(session,n,&n,formats.data())))return false;
        for(auto candidate:{DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
                            DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM}) {
            if(std::find(formats.begin(),formats.end(),int64_t(candidate))!=formats.end()){menuFormat=candidate;break;}
        }
        if(menuFormat==DXGI_FORMAT_UNKNOWN){Log("Settings menu unavailable: no RGBA/BGRA swapchain format");return false;}
        menuDraw.srgb=menuFormat==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||menuFormat==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=menuFormat;ci.sampleCount=1;ci.width=SettingsMenu::Width;ci.height=SettingsMenu::Height;ci.faceCount=ci.arraySize=ci.mipCount=1;
        if(XR_FAILED(xrCreateSwapchain(session,&ci,&menuChain)))return false;
        if(XR_FAILED(xrEnumerateSwapchainImages(menuChain,0,&n,nullptr)))return false;
        menuImages.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        if(XR_FAILED(xrEnumerateSwapchainImages(menuChain,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(menuImages.data()))))return false;
        menuReady=menuDraw.Init();
        Log("Settings menu resources ready=%d format=%d transport=%u",int(menuReady),int(menuFormat),Transport::Version);
        return menuReady;
    }
    void MenuInput(Transport::Tracking& t,bool recenterPanel) {
        Transport::ReadMenu(trackingChannel,menuGame);
        ObserveStall(menuGame,t.tick,sourceFrame);
        bool eligible=Transport::Fresh(menuGame.gameTick,t.tick)&&(menuGame.pointerEligible&GameMenuPointer::FlatScreen)&&renderInfo.mode==0&&(anchorValid||apartment.active);
        if(!menuUI.request)menuUI.request=menuGame.acknowledged;
        if(!menuUI.devRequest)menuUI.devRequest=menuGame.devAcknowledged;
        if(!menuRecenterRequest)menuRecenterRequest=menuGame.recenterAck;
        const bool store=storePanel.active();
        const bool storeRoute=store&&DeviceScreen::matches(menuGame.pointerEligible,storePanel.tag)&&
            !(menuGame.pointerEligible&DeviceScreen::Surface);
        if(store&&DeviceScreen::tag(menuGame.pointerEligible)&&!storeRoute)eligible=false;
        if(store&&recenterPanel)eligible=false;
        const bool readyForTouch=eligible&&storeRoute&&state==XR_SESSION_STATE_FOCUSED&&
            !menuUI.open&&!menuUI.nativeCapture&&!menuUI.releaseGate&&controller.raw.active;
        const bool touching=storePanel.hand>=0;
        storePanel.sample(t,menuGame.activeWorldScale,readyForTouch&&
            (touching||controller.raw.rightTrigger<.05f),!(renderInfo.coverState&ShopPanel::latePoint));
        const auto screen=screenPose();const auto size=screenSize();
        // Game Over owns the whole TV, even if the menu mailbox still reports
        // a shortcut. Intersect its actual surface, including the top right.
        const bool death=Apartment::gameOver(renderInfo);
        float x{},y{};const auto panel=death||store?screen:SettingsMenu::PanelPose(screen);
        bool ray=t.rightController.valid&&SettingsMenu::Hit(t.rightController.aim,panel,x,y,size.width,size.height);
        if(apartment.active&&!death&&!menuUI.open&&!(ray&&SettingsMenu::Entry.Has(x,y)))
            ray=t.rightController.valid&&SettingsMenu::Hit(t.rightController.aim,screen,x,y,size.width,size.height);
        if(storePanel.hand>=0){
            ray=false;
            // Pulling RT during a touch cannot turn into a purchase on withdrawal.
            if(controller.raw.rightTrigger>=.05f)menuUI.releaseGate=true;
        }
        menuUI.Update(eligible&&(death||store||EnsureMenu()),state==XR_SESSION_STATE_FOCUSED,ray,x,y,
            controller.raw,menuGame,GetTickCount64(),death||!menuGame.eligible);
        if(menuUI.captureF8.Poll(t.tick,trackingChannel&&state==XR_SESSION_STATE_FOCUSED&&
            !menuUI.visible&&!menuUI.blocked&&Transport::Fresh(menuGame.gameTick,GetTickCount64())&&
            !menuGame.eligible&&!menuGame.pointerEligible&&renderInfo.mode==1&&renderInfo.eyeMask==3&&
            renderInfo.tracking.valid&&t.valid)){
            const auto stamp=uint32_t(t.tick);
            InterlockedExchange(&trackingChannel->menuCaptureTick,LONG(stamp?stamp:0xffffffffu));
            Log("VR settings F8 requested after resume");
        }
        // The in-game menu (inventory, map, objectives) is drawn in 3D on the HUD plane of the rendered head.
        const auto device=DeviceScreen::tag(menuGame.pointerEligible);
        const auto route=DeviceScreen::route(menuGame.pointerEligible);
        if(pointerDevice!=route){
            pointerDevice=route;
            gamePointer.Update(false,false,controller.raw.rightTrigger);
        }
        const bool devicePicture=DeviceScreen::matches(device,renderInfo.coverState)&&
            Transport::Fresh(renderInfo.tracking.tick,t.tick);
        const bool inventory=(menuGame.pointerEligible&GameMenuPointer::InGameMenu)&&!DeviceScreen::tag(renderInfo.coverState);
        const bool gameMenu=Transport::Fresh(menuGame.gameTick,t.tick)&&(inventory||devicePicture)&&
            renderInfo.mode==1&&renderInfo.eyeMask==3&&renderInfo.tracking.valid&&t.valid&&
            state==XR_SESSION_STATE_FOCUSED&&!menuUI.visible&&!menuUI.blocked;
        float gx{},gy{};bool gameRay=false;
        if(gameMenu&&(route&DeviceScreen::Surface)){
            // The game holds the local texture coordinates. Only gate the
            // existing trigger here, never intersect a second, distant panel.
            gameRay=t.rightController.valid&&controller.rightGripTracked&&
                DeviceScreen::contact(menuGame.pointerEligible);
        }else if(gameMenu) {
            auto hud=GameMenuPointer::Plane(renderInfo.tracking.head);
            if(frozenShift){XrPosef pose{};memcpy(&pose,&hud,sizeof(pose));pose=Shift(pose);memcpy(&hud,&pose,sizeof(hud));}
            gameRay=t.rightController.valid&&SettingsMenu::Hit(t.rightController.aim,hud,gx,gy);
        }
        const auto flags=menuGame.pointerEligible;
        const bool trackedSurface=devicePicture&&(route&DeviceScreen::Surface)&&!DeviceScreen::touching(flags)&&
            t.rightController.valid&&controller.rightGripTracked;
        // On the board also catch a left-stick move sampled with the trigger,
        // before the game can return the cursor's navigation decision.
        const bool navigating=(flags&DeviceScreen::Board)&&((flags&DeviceScreen::Pad)||
            std::abs(int(t.gamepad.leftX))>16000||std::abs(int(t.gamepad.leftY))>16000);
        gamePointer.Update(gameMenu,gameRay,controller.raw.rightTrigger,trackedSurface,
            (flags&DeviceScreen::Miss)||navigating);
        gamePointer.Filter(t.gamepad,gameMenu||(device&&renderInfo.mode!=0));
        menuUI.FilterTrigger(t.gamepad,controller.raw,menuWaitForRelease);
        if(gameMenu!=gamePointerWasActive||gamePointer.down!=gamePointerWasDown) {
            if(menuPointerLog)Log("Game-menu pointer active=%d down=%d ray=%d mode=%u eligible=%u renderedPose=%llu xy=%.0f/%.0f",int(gameMenu),int(gamePointer.down),
                int(gameRay),renderInfo.mode,menuGame.pointerEligible,static_cast<unsigned long long>(renderInfo.tracking.id),gx,gy);
            gamePointerWasActive=gameMenu;gamePointerWasDown=gamePointer.down;
        }
        const bool wantsCursor=cursorSuppressionRequested&&menuUI.visible&&menuUI.open;
        if(wantsCursor&&!cursorWanted){if(!++cursorEpoch)++cursorEpoch;}
        cursorWanted=wantsCursor;
        if(menuUI.visible!=menuWasVisible||menuUI.open!=menuWasOpen||menuUI.request!=menuLastRequest||
           menuGame.acknowledged!=menuLastAck||menuGame.result!=menuLastResult||menuGame.saved!=menuLastSaved) {
            Log("Settings menu visible=%d open=%d eligible=%u renderMode=%u pointer=%d xy=%.0f/%.0f request=%u ack=%u saved=%u result=%u angle=%.0f",
                int(menuUI.visible),int(menuUI.open),menuGame.eligible,renderInfo.mode,int(ray),x,y,
                menuUI.request,menuGame.acknowledged,menuGame.saved,menuGame.result,menuGame.degrees);
            menuWasVisible=menuUI.visible;menuWasOpen=menuUI.open;menuLastRequest=menuUI.request;
            menuLastAck=menuGame.acknowledged;menuLastResult=menuGame.result;menuLastSaved=menuGame.saved;
        }
        if(menuUI.recenterPulse)++menuRecenterRequest;
        if(menuUI.blocked){controller.SuppressMapping();t.gamepad={};t.gamepad.valid=1;t.controllerButtons=0;}
        if(Transport::LockMenu(trackingChannel)) {
            auto& m=trackingChannel->menu;m.hostTick=t.tick;m.blocked=menuUI.blocked;
            if(m.devReady){
                DiagnosticOptions::runtime=(m.devActive&(1u<<16))!=0;
                const bool wantTiming=(m.devActive&FrameTiming::Bit)&&
                    !((m.devFull|m.devErrors)&FrameTiming::Bit);
                if(FrameTiming::requested.load()!=wantTiming)FrameTiming::configure(wantTiming);
                m.devHostAck=(m.devActive&(1u<<16))|
                    (FrameTiming::live()?FrameTiming::Bit:wantTiming?FrameTiming::HostError:0u);
            }
            m.recenterRequest=menuRecenterRequest;
            m.requestedResponse=menuUI.requestedResponse;
            m.requestedWorldScale=menuUI.requestedScale;
            m.requestedDialogue=menuUI.requestedDialogue;
            m.requestedHandHud=menuUI.requestedHandHud;
            m.requestedThrowAim=menuUI.requestedThrowAim;m.requestedThrowMarker=menuUI.requestedThrowMarker;
            m.requestedMenuPointer=uint8_t(menuUI.requestedMenuPointer);m.requestedMenuScroll=uint8_t(menuUI.requestedMenuScroll);
            m.requestedScopeStyle=uint8_t(menuUI.requestedScopeStyle);m.requestedScopeSteady=uint8_t(menuUI.requestedSteady);m.requestedScopeShadow=uint8_t(menuUI.requestedShadow);m.requestedCrosshair=menuUI.requestedCrosshair;m.requestedHandPointers=menuUI.requestedHandPointers;m.requestedQuickBar=menuUI.requestedQuickBar;m.requestedBrightness=menuUI.requestedBrightness;m.requestedContrast=menuUI.requestedContrast;m.requestedCoverFollow=menuUI.requestedCoverFollow;m.requestedImmersiveScope=menuUI.requestedImmersiveScope;
            m.requestedScopeZoom=menuUI.requestedZoom;m.requestedHudSize=uint8_t(menuUI.requestedHudSize);
            m.requestedRenderPercent=menuUI.requestedImage.scale;
            m.requestedWheel=menuUI.requestedImage.wheel;
            m.requestedWristLayout=menuUI.requestedImage.wrist;
            m.requestedApartment=menuUI.requestedImage.apartment;
            m.requestedPages=menuUI.requestedPages;
            m.requestedSprint=uint8_t(menuUI.requestedSprint);
            m.requestedHandHit=uint8_t(menuUI.requestedHandHit);m.requestedWeaponHit=uint8_t(menuUI.requestedWeaponHit);m.requestedHitSpeed=uint8_t(menuUI.requestedHitSpeed);m.requestedHitSound=uint8_t(menuUI.requestedHitSound);m.requestedObjectSound=uint8_t(menuUI.requestedObjectSound);
            m.requestedInteraction=menuUI.requestedInteraction;m.resetBindings=menuUI.requestedReset;
            m.devRequest=menuUI.devRequest;m.devMask=menuUI.devMask;m.devValues=menuUI.devValues;
            m.devHitSound=menuUI.devHitRequest;m.devObjectSound=menuUI.devObjectRequest;
            m.request=menuUI.request;m.requestedDegrees=menuUI.requested;m.requestedSnap=menuUI.requestedSnap;m.requestedMovement=menuUI.requestedMovement;
            m.requestedBindings=menuUI.requestedBindings;m.bindingMask=menuUI.requestedBindingMask;
            m.requestedLeftHanded=menuUI.requestedLeftHanded;m.requestedSwapSticks=menuUI.requestedSwapSticks;
            for(size_t i=0;i<8;++i)m.requestedHoldMs[i]=menuUI.requestedHold[i];m.holdMask=menuUI.requestedHoldMask;
            m.pointerX=menuUI.x/SettingsMenu::Width;m.pointerY=menuUI.y/SettingsMenu::Height;
            m.pointerActive=menuUI.nativePointer;m.pointerDown=menuUI.nativeDown;
            if(gameMenu){m.pointerX=gx/SettingsMenu::Width;m.pointerY=gy/SettingsMenu::Height;m.pointerActive=gamePointer.pointer;m.pointerDown=gamePointer.down;}
            if(storeRoute&&storePanel.hand>=0&&!menuUI.blocked)storePanel.write(m);
            if(route!=DeviceScreen::route(m.pointerEligible)||
               ((route&DeviceScreen::Surface)&&(!gameMenu||!DeviceScreen::contact(m.pointerEligible))))
                m.pointerActive=m.pointerDown=0;
            m.pointerEligible=(m.pointerEligible&~DeviceScreen::TouchReady)|
                DeviceScreen::touchPermission(m.pointerEligible,route,gameMenu&&devicePicture,controller.raw.rightTrigger);
            m.cursorRequest=cursorWanted?cursorEpoch:0;
            Transport::UnlockMenu(trackingChannel);
        }
    }
    bool UploadMenu() {
        auto fail=[&]{
            menuReady=false;menuFailed=true;menuUI.visible=false;
            Log("Settings menu rendering failed; disabled until XR session restart");
            return false;
        };
        menuDraw.translucent=MenuCursorPolicy::Translucent(menuTranslucencyRequested,cursorSuppressionRequested,
            cursorWanted&&MenuCursorPolicy::Allows(cursorEpoch,menuGame.cursorAck,menuGame.cursorFrame,sourceFrame,
            Transport::Fresh(menuGame.gameTick,GetTickCount64())));
        auto pixels=menuDraw.Draw(menuUI,menuGame);if(!pixels)return fail();
        uint32_t index{};XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        if(XR_FAILED(xrAcquireSwapchainImage(menuChain,&ai,&index)))return fail();
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=XR_INFINITE_DURATION;
        if(XR_FAILED(xrWaitSwapchainImage(menuChain,&wi)))return fail();
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if(index>=menuImages.size()){xrReleaseSwapchainImage(menuChain,&ri);return fail();}
        if(menuFormat==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||menuFormat==DXGI_FORMAT_R8G8B8A8_UNORM) {
            auto src=static_cast<const uint32_t*>(pixels);menuPixels.resize(SettingsMenu::Width*SettingsMenu::Height);
            for(size_t i=0;i<menuPixels.size();++i)menuPixels[i]=(src[i]&0xff00ff00u)|((src[i]&0xffu)<<16)|((src[i]>>16)&0xffu);
            pixels=menuPixels.data();
        }
        auto* sample=titleTiming.sample;
        if(sample)sample->mark(context.Get(),7);
        context->UpdateSubresource(menuImages[index].texture,0,nullptr,pixels,SettingsMenu::Width*4,0);
        if(sample){sample->mark(context.Get(),8);sample->uploaded=true;}
        context->Flush();
        if(XR_FAILED(xrReleaseSwapchainImage(menuChain,&ri)))return fail();
        return true;
    }
    bool DrawMenu() {
        if(storePanel.active()||!menuUI.visible||!menuReady||Apartment::gameOver(renderInfo)||(!anchorValid&&!apartment.active)){idleShortcut=false;return false;}
        // Only the untouched title shortcut is invariant. OpenXR submits the last
        // released image again. Input, the two game images and pose still update.
        const bool idle=titleTiming.cache&&Apartment::title(renderInfo)&&menuUI.shortcutAvailable&&
            !menuUI.open&&!(menuUI.pointer&&SettingsMenu::Entry.Has(menuUI.x,menuUI.y));
        const bool reuse=idle&&idleShortcut&&menuLayer.subImage.swapchain==menuChain;
        idleShortcut=false;
        if(!reuse&&!UploadMenu())return false;
        idleShortcut=idle;
        if(titleTiming.row)titleTiming.row->reused=reuse;
        menuLayer={XR_TYPE_COMPOSITION_LAYER_QUAD};menuLayer.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        menuLayer.space=space;menuLayer.eyeVisibility=XR_EYE_VISIBILITY_BOTH;menuLayer.size=screenSize();
        {const auto lifted=SettingsMenu::PanelPose(screenPose());
         static_assert(sizeof(lifted)==sizeof(menuLayer.pose));memcpy(&menuLayer.pose,&lifted,sizeof(lifted));}
        menuLayer.subImage.swapchain=menuChain;menuLayer.subImage.imageRect={{0,0},{SettingsMenu::Width,SettingsMenu::Height}};
        return true;
    }
    bool historyArmed{},f10Down{};
    IDXGISwapChain* owner{};
    // Local patch (frozen-view reset): while the game's camera is stopped (in-game
    // menu, loading screens) every frame repeats one head pose, so the image stays
    // where it froze and the headset's reset cannot bring it in front. On a reset,
    // turn and move that frozen view onto the current head, like the virtual screen.
    bool resetPending{};XrTime resetTime{};
    uint64_t frozenId{};uint32_t frozenRepeats{};
    bool frozenShift{};float frozenTurn{};XrVector3f frozenFrom{},frozenTo{};

    // Heading about +Y of an orientation, from its forward (-Z) axis, or from its
    // right axis when looking straight up or down.
    static float Heading(const XrQuaternionf& q) {
        float fx=-2.f*(q.x*q.z+q.w*q.y),fz=-(1.f-2.f*(q.x*q.x+q.y*q.y));
        if(std::hypot(fx,fz)<.001f){float rx=1.f-2.f*(q.y*q.y+q.z*q.z),rz=2.f*(q.x*q.z-q.w*q.y);return std::atan2(-rz,rx);}
        return std::atan2(-fx,-fz);
    }
    void FrozenReset(const Transport::Tracking& t,XrTime now,bool recenter) {
        if(t.id!=frozenId){frozenId=t.id;frozenRepeats=0;frozenShift=false;}
        else ++frozenRepeats;
        if(recenter){resetPending=true;resetTime=now;}
        if(!resetPending || now<resetTime)return;
        resetPending=false;
        if(!frozenRepeats)return; // a live view already follows the reset on its next frame
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        if(!Good(xrLocateSpace(headSpace,space,now,&loc),"xrLocateSpace") || (loc.locationFlags&3)!=3)return;
        XrQuaternionf frozen{};memcpy(&frozen,&t.head.orientation,sizeof(frozen));
        frozenTurn=Heading(loc.pose.orientation)-Heading(frozen);
        memcpy(&frozenFrom,&t.head.position,sizeof(frozenFrom));
        frozenTo=loc.pose.position;frozenShift=true;
        Log("Frozen view re-placed after reset: pose=%llu turned %.1f deg",t.id,double(frozenTurn)*57.29577951);
    }
    // Turn a pose about the frozen head by frozenTurn and move that head onto the
    // current one. Offsets from the head (the eyes) are kept exactly.
    XrPosef Shift(XrPosef p) const {
        float c=std::cos(frozenTurn),s=std::sin(frozenTurn);
        float dx=p.position.x-frozenFrom.x,dy=p.position.y-frozenFrom.y,dz=p.position.z-frozenFrom.z;
        p.position={frozenTo.x+c*dx+s*dz,frozenTo.y+dy,frozenTo.z-s*dx+c*dz};
        XrQuaternionf r{0,std::sin(frozenTurn*.5f),0,std::cos(frozenTurn*.5f)},q=p.orientation;
        p.orientation={r.w*q.x+r.x*q.w+r.y*q.z-r.z*q.y,r.w*q.y-r.x*q.z+r.y*q.w+r.z*q.x,
                       r.w*q.z+r.x*q.y-r.y*q.x+r.z*q.w,r.w*q.w-r.x*q.x-r.y*q.y-r.z*q.z};
        return p;
    }

    void DestroySwapchain() {
        imagePass.Reset();
        images.clear();
        if(swapchain) xrDestroySwapchain(swapchain);
        swapchain=XR_NULL_HANDLE; width=height=0;
    }
    void Reset() {
        overlap.reset(); // Finish any XR work before destroying spaces or changing sessions.
        titleTiming.reset();idleShortcut=false;
        apartment.reset();
        wheelFrames.Finish(ReportWheelFrames);
        history.Reset();historyArmed=false;f10Down=false;
        interfaceStereo.reset();interfaceTicket=0;
        DestroySwapchain();
        menuImages.clear();if(menuChain)xrDestroySwapchain(menuChain);menuChain=XR_NULL_HANDLE;
        if(markerChain)xrDestroySwapchain(markerChain);markerChain=XR_NULL_HANDLE;markerReady=markerFailed=markerWasShown=false;
        if(pointerChain)xrDestroySwapchain(pointerChain);pointerChain=XR_NULL_HANDLE;pointerReady=pointerFailed=false;
        if(compassChain)xrDestroySwapchain(compassChain);
        compassChain=XR_NULL_HANDLE;compassReady=compassFailed=false;compassMaxLayers=0;
        if(crosshairChain)xrDestroySwapchain(crosshairChain);crosshairChain=XR_NULL_HANDLE;crosshairReady=crosshairFailed=crosshairWasShown=false;
        menuDraw.Reset();menuUI={};menuGame={};gamePointer={};gamePointerWasActive=gamePointerWasDown=false;menuRecenterRequest=0;menuReady=menuFailed=false;
        menuFormat=DXGI_FORMAT_UNKNOWN;menuPixels.clear();menuWasVisible=menuWasOpen=false;
        menuLastRequest=menuLastAck=menuLastResult=menuLastSaved=0;
        controller.Reset();
        if(headSpace) xrDestroySpace(headSpace);
        if(space) xrDestroySpace(space);
        if(session) xrDestroySession(session);
        if(instance) xrDestroyInstance(instance);
        headSpace=space=XR_NULL_HANDLE; session=XR_NULL_HANDLE; instance=XR_NULL_HANDLE;
        system=XR_NULL_SYSTEM_ID; running=anchorValid=false;storePanel={};
        context.Reset(); device.Reset(); owner=nullptr;
        state=XR_SESSION_STATE_UNKNOWN;
        display={};getRefresh=nullptr;lastPeriod=0;rateTick=ratePairs=0;
    }
    bool Init(ID3D11Device* dev) {
        uint32_t n=0;
        if(!Good(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr),"xrEnumerateInstanceExtensionProperties"))return false;
        std::vector<XrExtensionProperties> ext(n,{XR_TYPE_EXTENSION_PROPERTIES});
        if(!Good(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,ext.data()),"xrEnumerateInstanceExtensionProperties"))return false;
        if(std::none_of(ext.begin(),ext.end(),[](const auto& e){return !strcmp(e.extensionName,XR_KHR_D3D11_ENABLE_EXTENSION_NAME);})) {
            Log("Runtime lacks XR_KHR_D3D11_enable"); return false;
        }
        std::vector<const char*> enabled{XR_KHR_D3D11_ENABLE_EXTENSION_NAME};
        bool refreshExtension=std::any_of(ext.begin(),ext.end(),[](const auto& e){return !strcmp(e.extensionName,XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);});
        if(refreshExtension)enabled.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        {
            wchar_t profileConfig[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,profileConfig,nullptr);
            profiles.index=GetPrivateProfileIntW(L"VR",L"IndexControllerProfile",1,profileConfig)!=0;
            bindingLog=GetPrivateProfileIntW(L"VR",L"ControllerBindingLog",1,profileConfig)!=0; // stays on: startup lines and the player-facing missing-pose warning
            pacingLog=GetPrivateProfileIntW(L"VR",L"RuntimePacingLog",0,profileConfig)!=0;
            menuPointerLog=GetPrivateProfileIntW(L"VR",L"MenuPointerLog",0,profileConfig)!=0;
            menuWaitForRelease=GetPrivateProfileIntW(L"VR",L"MenuWaitForRelease",1,profileConfig)!=0;
            const bool frameWanted=GetPrivateProfileIntW(L"VR",L"FrameControllerProfile",1,profileConfig)!=0;
            const bool frameListed=std::any_of(ext.begin(),ext.end(),[](const auto& e){return !strcmp(e.extensionName,"XR_VALVE_frame_controller_interaction");});
            profiles.frame=frameWanted&&frameListed;
            if(profiles.frame)enabled.push_back("XR_VALVE_frame_controller_interaction");
            if(bindingLog)Log("Steam Frame controller profile: %s",profiles.frame?"offered (FrameControllerProfile=1)":
                !frameWanted?"off (FrameControllerProfile=0)":"runtime does not list XR_VALVE_frame_controller_interaction");
        }
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        strcpy_s(ci.applicationInfo.applicationName,"DeusExHRVR native stereo");
        ci.applicationInfo.applicationVersion=1; ci.applicationInfo.apiVersion=XR_API_VERSION_1_0;
        ci.enabledExtensionCount=uint32_t(enabled.size()); ci.enabledExtensionNames=enabled.data();
        if(!Good(xrCreateInstance(&ci,&instance),"xrCreateInstance"))return false;
        XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};
        if(Good(xrGetInstanceProperties(instance,&ip),"xrGetInstanceProperties"))Log("%u-bit runtime: %s",unsigned(sizeof(void*)*8),ip.runtimeName);
        XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO}; gi.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        if(!Good(xrGetSystem(instance,&gi,&system),"xrGetSystem (headset must be connected)"))return false;
        XrViewConfigurationView viewConfig[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        uint32_t views=0;
        if(!Good(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&views,viewConfig),"xrEnumerateViewConfigurationViews") || views!=2)return false;
        display.magic=HeadsetDisplay::Magic;
        uint32_t limitWidth=16384,limitHeight=8192;
        for(auto& v:viewConfig){
            display.width=std::max(display.width,v.recommendedImageRectWidth);display.height=std::max(display.height,v.recommendedImageRectHeight);
            if(v.maxImageRectWidth)limitWidth=std::min(limitWidth,v.maxImageRectWidth);
            if(v.maxImageRectHeight)limitHeight=std::min(limitHeight,v.maxImageRectHeight);
        }
        const auto roomWidth=std::min(display.width,limitWidth),roomHeight=std::min(display.height,limitHeight);
        {
            wchar_t imageConfig[MAX_PATH]{},scaleText[32]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,imageConfig,nullptr);
            menuTranslucencyRequested=GetPrivateProfileIntW(L"VR",L"MenuTranslucency",0,imageConfig)!=0;
            cursorSuppressionRequested=GetPrivateProfileIntW(L"VR",L"MenuCursorSuppression",0,imageConfig)!=0;
            if(GetPrivateProfileIntW(L"VR",L"NativeMenuCursor",1,imageConfig)!=0){
                // Mark (December 5): "it's definitely worth it to use the game's own". Players get the arrow from
                // their own game files; NativeMenuCursorExtract=0 never creates the file (an existing one is still used).
                const wchar_t* cursorFile=L"DeusExHRVR-menu.cursor";
                if(GetFileAttributesW(cursorFile)==INVALID_FILE_ATTRIBUTES&&GetPrivateProfileIntW(L"VR",L"NativeMenuCursorExtract",1,imageConfig)!=0){
                    std::vector<uint8_t> cache;std::string why;
                    if(!MenuCursorExtract::Extract(L"",cache,why))Log("Menu cursor not extracted from game files (%s).",why.c_str());
                    else{
                        const wchar_t* temp=L"DeusExHRVR-menu.cursor.tmp";
                        {std::ofstream out(temp,std::ios::binary|std::ios::trunc);out.write(reinterpret_cast<const char*>(cache.data()),std::streamsize(cache.size()));}
                        if(MoveFileExW(temp,cursorFile,MOVEFILE_WRITE_THROUGH))Log("Menu cursor extracted from the game's own files.");
                        else{DeleteFileW(temp);Log("Menu cursor extracted but not saved (error %lu).",GetLastError());}
                    }
                }
                if(!menuDraw.nativeCursor.Load(cursorFile))Log("Native menu cursor cache unavailable; using built-in arrow.");
            }
            imageSaved={ImageAdjust::Read(L"Brightness",imageConfig),ImageAdjust::Read(L"Contrast",imageConfig)};
            GetPrivateProfileStringW(L"VR",L"ExperimentalRenderScale",L"1",scaleText,32,imageConfig);
            const float scale=RenderScale::Parse(scaleText);
            if(scale!=RenderScale::Off) {
                const auto scaled=RenderScale::Apply(display.width,display.height,limitWidth,limitHeight,scale);
                Log("EXPERIMENTAL ExperimentalRenderScale=%.2f: eye %ux%u -> %ux%u. Can cause stutter or crashes; set it to 1.0 to turn it off.",scale,display.width,display.height,scaled.width,scaled.height);
                display.width=scaled.width;display.height=scaled.height;
            }
        }
        if(!HeadsetDisplay::Valid(display)){Log("Headset dimensions exceed the native pair texture limits");return false;}
        PFN_xrGetD3D11GraphicsRequirementsKHR requirements{};
        if(!Good(xrGetInstanceProcAddr(instance,"xrGetD3D11GraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&requirements)),"xrGetInstanceProcAddr"))return false;
        XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
        if(!Good(requirements(instance,system,&req),"xrGetD3D11GraphicsRequirementsKHR"))return false;
        ComPtr<ID3D11Device> queryDevice;
        if(!dev) {
            ComPtr<IDXGIFactory1> factory;ComPtr<IDXGIAdapter1> selected;
            if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return false;
            for(UINT i=0;;++i){
                ComPtr<IDXGIAdapter1> candidate;if(factory->EnumAdapters1(i,&candidate)==DXGI_ERROR_NOT_FOUND)break;
                DXGI_ADAPTER_DESC1 ad{};
                if(candidate && SUCCEEDED(candidate->GetDesc1(&ad)) && !memcmp(&ad.AdapterLuid,&req.adapterLuid,sizeof(LUID))){selected=candidate;break;}
            }
            if(!selected || FAILED(D3D11CreateDevice(selected.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&queryDevice,nullptr,nullptr)))return false;
            dev=queryDevice.Get();
        }
        ComPtr<IDXGIDevice> dxdev; ComPtr<IDXGIAdapter> adapter; DXGI_ADAPTER_DESC ad{};
        if(FAILED(dev->QueryInterface(IID_PPV_ARGS(&dxdev))) || FAILED(dxdev->GetAdapter(&adapter)) || FAILED(adapter->GetDesc(&ad)))return false;
        if(memcmp(&ad.AdapterLuid,&req.adapterLuid,sizeof(LUID)) || dev->GetFeatureLevel()<req.minFeatureLevel) {
            Log("Game device does not satisfy headset adapter/feature-level requirement"); return false;
        }
        XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR}; binding.device=dev;
        XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO}; si.next=&binding; si.systemId=system;
        if(!Good(xrCreateSession(instance,&si,&session),"xrCreateSession"))return false;
        if(refreshExtension && XR_SUCCEEDED(xrGetInstanceProcAddr(instance,"xrGetDisplayRefreshRateFB",reinterpret_cast<PFN_xrVoidFunction*>(&getRefresh))) && getRefresh)
            getRefresh(session,&display.refreshHz);
        Log("Headset recommended eye=%ux%u refresh=%.3f Hz (0=not exposed; use xrWaitFrame timing)",display.width,display.height,display.refreshHz);
        XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL; ri.poseInReferenceSpace.orientation.w=1;
        if(!Good(xrCreateReferenceSpace(session,&ri,&space),"xrCreateReferenceSpace LOCAL"))return false;
        ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        if(!Good(xrCreateReferenceSpace(session,&ri,&headSpace),"xrCreateReferenceSpace VIEW"))return false;
        wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
        levelScreen=GetPrivateProfileIntW(L"VR",L"LevelScreen",1,config)!=0;
        Log("Virtual screen placement: %s",levelScreen?"level (LevelScreen=1)":"follows head tilt (LevelScreen=0)");
        DiagnosticOptions::runtime=GetPrivateProfileIntW(L"VR",L"RuntimeDiagnosticLog",0,config)!=0;
        FrameTiming::configure(GetPrivateProfileIntW(L"VR",L"FrameTimingLog",0,config)!=0);
        int leftClickDelay=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"VR",L"LeftStickClickDelayMs",150,config)),0,1000);
        controller.SetLeftClickDelayMs(static_cast<uint64_t>(leftClickDelay));
        Log("Left stick click delay: %d ms (LeftStickClickDelayMs)",leftClickDelay);
        if(trackingChannel && DirectionConfig::MotionEnabled(config)) {
            bool ok=controller.Init(instance,session,profiles);Log("Motion controller aim, left/right grip poses and Xbox buttons (transport v%u): %s",Transport::Version,ok?"ready":"unavailable; native input retained");
            if(ok&&bindingLog)Log("Controller bindings offered: Touch, simple; Index %s (IndexControllerProfile=%d) result=%d; Steam Frame %s result=%d",
                profiles.index?"yes":"no",int(profiles.index),int(controller.indexResult),profiles.frame?controller.frameProfile:"no",int(controller.frameResult));
            if(!ok)controller.Reset();
        }
        device=dev; dev->GetImmediateContext(&context);
        // The display probe creates a temporary device too. Only the real
        // companion should load scenery or reserve room rendering resources.
        if(trackingChannel&&!queryDevice)
            apartment.preload(instance,system,session,dev,roomWidth,roomHeight,Log);
        Log("OpenXR session created. F6 switches experimental engine tracking; untracked frames use the stereo screen.");
        return true;
    }
    bool Poll() {
        XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER}; XrResult r;
        while((r=xrPollEvent(instance,&e))==XR_SUCCESS) {
            if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                auto& s=*reinterpret_cast<XrEventDataSessionStateChanged*>(&e);
                if(s.session==session) {
                    state=s.state; Log("OpenXR session state=%d",state);
                    if(state==XR_SESSION_STATE_READY && !running) {
                        XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                        running=Good(xrBeginSession(session,&bi),"xrBeginSession");
                        if(!running)return false;
                    }
                    if(state==XR_SESSION_STATE_STOPPING && running) {
                        Good(xrEndSession(session),"xrEndSession"); running=false;
                    }
                    if(state==XR_SESSION_STATE_LOSS_PENDING || state==XR_SESSION_STATE_EXITING)return false;
                }
            } else if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) return false;
            else if(e.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) {
                ButtonBindings::names=controller.Names(instance,session);
                if(bindingLog && profileLines<20) {
                    char text[2*XR_MAX_PATH_LENGTH+32]{};controller.CurrentProfiles(instance,session,text,sizeof(text));
                    Log("Controller profile in use (SteamVR): %s",text);if(++profileLines==20)Log("Controller profile lines: limit reached for this run");
                }
            }
            else if(e.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                anchorValid=false;
                resetPending=true;resetTime=reinterpret_cast<XrEventDataReferenceSpaceChangePending*>(&e)->changeTime;
                apartment.resetAt=resetTime;
            }
            e={XR_TYPE_EVENT_DATA_BUFFER};
        }
        return r==XR_EVENT_UNAVAILABLE || Good(r,"xrPollEvent");
    }
    // The native pair holds display-encoded pixels: it is what the desktop
    // path presents to an sRGB monitor. Prefer the sRGB sibling of the same
    // typeless family for the OpenXR swapchain so the runtime compositor
    // applies the correct transfer function; a bit-exact family copy needs
    // no conversion. Fall back to the native format only if the runtime
    // offers no sRGB variant (image may then render dark).
    static DXGI_FORMAT SrgbSibling(DXGI_FORMAT f) {
        switch(f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case DXGI_FORMAT_B8G8R8A8_UNORM: return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        default: return f; // already sRGB, or formats with no sRGB variant (float, 10:10:10:2)
        }
    }
    bool EnsureSwapchain(const D3D11_TEXTURE2D_DESC& d,UINT h) {
        DXGI_FORMAT want=SrgbSibling(d.Format);
        if(swapchain && width==d.Width && height==h && (format==want||format==d.Format))return true;
        DestroySwapchain();
        uint32_t n=0;
        if(!Good(xrEnumerateSwapchainFormats(session,0,&n,nullptr),"xrEnumerateSwapchainFormats"))return false;
        std::vector<int64_t> formats(n);
        if(!Good(xrEnumerateSwapchainFormats(session,n,&n,formats.data()),"xrEnumerateSwapchainFormats"))return false;
        auto supported=[&](DXGI_FORMAT f){return std::find(formats.begin(),formats.end(),int64_t(f))!=formats.end();};
        if(!supported(want)) {
            if(want!=d.Format && supported(d.Format)) {
                Log("Runtime lacks sRGB swapchain format %d; using native linear %d (image may appear dark)",want,d.Format);
                want=d.Format;
            } else {
                Log("Native texture format %d (sRGB variant %d) unsupported by runtime; no reinterpretation",d.Format,want); return false;
            }
        } else if(want!=d.Format) {
            Log("Using sRGB swapchain format %d for native format %d (gamma-correct compositor sampling)",want,d.Format);
        }
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT|XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=want; ci.sampleCount=1; ci.width=d.Width; ci.height=h; ci.faceCount=1; ci.arraySize=2; ci.mipCount=1;
        if(!Good(xrCreateSwapchain(session,&ci,&swapchain),"xrCreateSwapchain"))return false;
        if(!Good(xrEnumerateSwapchainImages(swapchain,0,&n,nullptr),"xrEnumerateSwapchainImages"))return false;
        images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        if(!Good(xrEnumerateSwapchainImages(swapchain,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),"xrEnumerateSwapchainImages"))return false;
        width=d.Width; height=h; format=want;
        Log("Native pair swapchain: %ux%u per eye, arraySize=2 format=%d images=%u",width,height,format,n);
        return true;
    }
    // While the menu is open its unsaved values preview on the game image.
    ImageAdjust::Settings ImageNow() const {
        if(menuUI.open&&menuUI.imageAvailable)return {menuUI.draftBrightness,menuUI.draftContrast};
        if(menuGame.brightness&&menuGame.contrast&&ImageAdjust::ValidWire(menuGame.brightness)&&ImageAdjust::ValidWire(menuGame.contrast))
            return {ImageAdjust::Decode(menuGame.brightness),ImageAdjust::Decode(menuGame.contrast)};
        return imageSaved;
    }
    void Frame(ID3D11Texture2D* pair,UINT h,bool swap,bool capture,bool recenter,bool fresh,const IndependentTracking::Wait& prior) {
        static uint32_t startupFrames{};
        bool trace=++startupFrames<=8;
        if(trace)Log("XR startup frame=%u source=%llu state=%d running=%d: enter",startupFrames,sourceFrame,state,running);
        D3D11_TEXTURE2D_DESC d{}; pair->GetDesc(&d);
        bool f10=(GetAsyncKeyState(VK_F10)&0x8000)!=0;
        if(f10&&!f10Down){historyArmed=!historyArmed;if(!historyArmed)history.Reset();Log("Rolling native-pair history %s (F8 saves previous 360 frames)",historyArmed?"armed":"off");}
        f10Down=f10;
        if(capture && history.Count()) {
            char folder[180];sprintf_s(folder,"DeusExHRVR-captures/history-%lu-%llu",GetCurrentProcessId(),sourceFrame);
            Log("History save: frames=%u success=%d folder=%s",history.Count(),int(history.Save(context.Get(),folder)),folder);
        }
        if(!running){Sleep(10);return;}
        auto* titleRow=titleTiming.begin(Apartment::title(renderInfo),device.Get(),context.Get(),
            trackingChannel?trackingChannel->pid:0u,lastFreshSource,fresh,Log);
        std::optional<FrameTiming::Submission> timing;
        if(FrameTiming::live())timing.emplace(FrameTiming::clockTicks(),lastFreshSource,fresh,renderInfo,
            trackingChannel?trackingChannel->pid:0u);
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO}; XrFrameState fs{XR_TYPE_FRAME_STATE};
        if(trace)Log("XR startup: before xrWaitFrame");
        if(prior.called)fs=prior.frame;
        const XrResult waitResult=prior.called?prior.result:xrWaitFrame(session,&wi,&fs);
        if(timing){
            timing->waitDone=prior.called?prior.done:FrameTiming::clockTicks();
            timing->earlyWait=prior.start;timing->earlyPublication=prior.published;
        }
        if(!Good(waitResult,"xrWaitFrame")) {failed=true; return;}
        const auto waited=titleRow?ApartmentTiming::now():0;
        if(titleRow){
            titleRow->waitXR=ApartmentTiming::us(titleRow->stamp,waited);
            titleRow->should=fs.shouldRender!=0;titleRow->focused=state==XR_SESSION_STATE_FOCUSED;
            titleRow->period=unsigned(fs.predictedDisplayPeriod/1000);
        }
        if(trace)Log("XR startup: after xrWaitFrame shouldRender=%u",fs.shouldRender);
        if(fs.predictedDisplayPeriod!=lastPeriod) {
            lastPeriod=fs.predictedDisplayPeriod;
            if(getRefresh)getRefresh(session,&display.refreshHz);
            if(pacingLog)Log("Runtime pacing: period=%.3f ms applicationTarget=%.3f Hz displayRefresh=%.3f Hz",double(lastPeriod)/1e6,lastPeriod>0?1e9/double(lastPeriod):0.,display.refreshHz);
        }
        Transport::Tracking tracking{};tracking.id=++trackingId;tracking.tick=GetTickCount64();tracking.displayTime=uint64_t(fs.predictedDisplayTime);
        if(timing){
            timing->located=tracking.id;
            timing->predicted=tracking.displayTime;timing->period=uint64_t(fs.predictedDisplayPeriod);
            timing->shouldRender=fs.shouldRender;timing->focused=state==XR_SESSION_STATE_FOCUSED;
        }
        XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locate.displayTime=fs.predictedDisplayTime;locate.space=space;
        XrViewState viewsState{XR_TYPE_VIEW_STATE};XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};uint32_t viewCount=0;
        XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
        if(XR_SUCCEEDED(xrLocateViews(session,&locate,&viewsState,2,&viewCount,views))&&viewCount==2&&
           (viewsState.viewStateFlags&3)==3&&XR_SUCCEEDED(xrLocateSpace(headSpace,space,fs.predictedDisplayTime,&head))&&
           (head.locationFlags&3)==3) {
            static_assert(sizeof(Transport::Pose)==sizeof(XrPosef));
            memcpy(&tracking.head,&head.pose,sizeof(head.pose));
            for(int eye=0;eye<2;eye++) {
                memcpy(&tracking.eyes[eye].pose,&views[eye].pose,sizeof(XrPosef));
                tracking.eyes[eye].left=views[eye].fov.angleLeft;tracking.eyes[eye].right=views[eye].fov.angleRight;
                tracking.eyes[eye].up=views[eye].fov.angleUp;tracking.eyes[eye].down=views[eye].fov.angleDown;
            }
            tracking.valid=1;
        }
        if(timing)timing->locateDone=FrameTiming::clockTicks();
        controller.Sample(session,space,fs.predictedDisplayTime,state==XR_SESSION_STATE_FOCUSED,tracking);
        if(timing)timing->sampleDone=FrameTiming::clockTicks();
        controller.ApplyHitHaptics(session,state==XR_SESSION_STATE_FOCUSED,renderInfo.hitHaptics);
        if(controller.posesMissing && !controller.posesMissingReported) {
            controller.posesMissingReported=true;
            if(bindingLog)Log("WARNING: controller buttons work but SteamVR gives no hand positions (no pose bound for %llu s). "
                "A custom SteamVR controller binding for this game that leaves out the poses causes this; "
                "set this game's controller binding in SteamVR back to the default.",static_cast<unsigned long long>(ControllerInput::PosesMissingMs/1000));
        }
        const auto previousAug=menuGame.augFeedback;
        if(timing)timing->menuStart=FrameTiming::clockTicks();
        apartment.prepare(renderInfo,tracking,recenter,instance,system,session,device.Get(),Log);
        constexpr auto headTracked=XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        if((head.locationFlags&headTracked)==headTracked)tracking.reserved|=Transport::HeadTracked;
        if(controller.rightGripTracked)tracking.reserved|=Transport::RightTracked;
        if(controller.leftGripTracked)tracking.reserved|=Transport::LeftTracked;
        storePanel.prepare(renderInfo,tracking,recenter);
        MenuInput(tracking,recenter);
        if(menuUI.recenterPulse&&apartment.active&&tracking.valid)apartment.visit.enter(false,tracking,true);
        if(menuUI.recenterPulse){recenter=true;Log("Menu recenter countdown completed");}
        if(titleRow){
            titleRow->panel=menuUI.open?3:(!menuUI.visible||!menuUI.shortcutAvailable)?0:
                menuUI.pointer&&SettingsMenu::Entry.Has(menuUI.x,menuUI.y)?2:1;
            titleRow->options=unsigned(apartment.optimize)|(unsigned(apartment.dim)<<1)|
                (unsigned(apartment.graphics.rays==ApartmentSettings::raysOn)<<2)|
                (unsigned(apartment.cullReflections)<<3)|(unsigned(titleTiming.cache)<<4);
            if(apartment.active&&tracking.valid){
                auto inverse=apartment.visit.tv.orientation;inverse.y=-inverse.y;
                const auto f=SettingsMenu::Rotate(inverse,SettingsMenu::Rotate(tracking.head.orientation,{0,0,-1}));
                titleTiming.direction(f.x,-f.z);
            }else titleTiming.direction(0,0);
        }
        tracking.reserved|=(crosshairReady?1u:0u)|Transport::PackGrips(controller.raw.leftGrip,controller.raw.rightGrip);
        if(ButtonBindings::names==ButtonBindings::Names::Frame)tracking.reserved|=Transport::FrameFaceButtons;
        if(timing)timing->publishStart=FrameTiming::clockTicks();
        const bool wrote=Transport::WriteTracking(trackingChannel,tracking);
        if(timing){
            timing->publishDone=FrameTiming::clockTicks();timing->wrote=wrote;
            timing->headValid=tracking.valid?((tracking.reserved&Transport::HeadTracked)?2u:1u):0u;
        }
        controller.ApplyAugHaptics(session,previousAug,menuGame,
            !recenter&&!menuUI.blocked&&state==XR_SESSION_STATE_FOCUSED,GetTickCount64());
        // Low-rate status for an ordinary later session; no calibration gesture needed.
        static uint64_t gripLogTick{};
        if(DiagnosticOptions::runtime && (!gripLogTick || tracking.tick-gripLogTick>=5000)) {
            gripLogTick=tracking.tick;
            Log("Controller poses v%u: head=%u aim=%u leftGrip=%u rightGrip=%u focused=%d sample=%llu hitHapticPulses=%llu",
                Transport::Version,tracking.valid,tracking.rightController.valid,
                tracking.leftGrip.valid,tracking.rightGrip.valid,int(state==XR_SESSION_STATE_FOCUSED),tracking.id,controller.hapticPulses);
        }
        if(frameReadyEvent){
            if(timing)timing->signalBegin=FrameTiming::clockTicks();
            const BOOL signaled=SetEvent(frameReadyEvent);
            if(timing&&signaled)timing->signal=FrameTiming::clockTicks();
            if(titleRow&&signaled)titleRow->signal=ApartmentTiming::now();
        }
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
        if(!Good(xrBeginFrame(session,&bi),"xrBeginFrame")){failed=true;return;}
        if(trace)Log("XR startup: after xrBeginFrame tracking=%u",tracking.valid);
        auto shot=interfaceStereo.begin(device.Get(),context.Get(),fresh?interfaceTicket:0,
            trackingChannel?trackingChannel->pid:0u,unsigned(sourceFrame));
        HRESULT sampled=E_PENDING;
        unsigned shotFlags=0;
        XrCompositionLayerQuad quads[2]{{XR_TYPE_COMPOSITION_LAYER_QUAD},{XR_TYPE_COMPOSITION_LAYER_QUAD}};
        XrCompositionLayerProjection projection{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerProjectionView projectionViews[2]{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        XrCompositionLayerQuad compassPanel{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* layers[7]{}; uint32_t layerCount=0;
        const auto nativeStart=titleRow?ApartmentTiming::now():0;
        if(titleRow)titleRow->setup=ApartmentTiming::us(waited,nativeStart);
        if(fs.shouldRender && EnsureSwapchain(d,h)) {
            uint32_t index=0; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            if(Good(xrAcquireSwapchainImage(swapchain,&ai,&index),"xrAcquireSwapchainImage")) {
                XrSwapchainImageWaitInfo iw{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; iw.timeout=XR_INFINITE_DURATION;
                XrResult wait=xrWaitSwapchainImage(swapchain,&iw);
                if(wait==XR_SUCCESS && index<images.size()) {
                    // The two GPU copies read one native texture at ONE Present boundary.
                    // They target the same acquired image and are released together.
                    if(titleRow){
                        titleRow->nativeWait=ApartmentTiming::us(nativeStart,ApartmentTiming::now());
                        if(apartment.active&&tracking.valid&&apartment.renderer&&apartment.renderer->enhanced)
                            titleTiming.startGPU(context.Get());
                    }
                    const auto image=ImageNow();
                    // First-person takedowns: the game asks for a brief fade.
                    const float visibility=1.f-float(renderInfo.markerReserved&255u)/255.f;
                    const bool adjusted=!image.Neutral()||visibility<1.f;
                    for(UINT eye=0;eye<2;eye++) {
                        UINT srcEye=swap?1-eye:eye;
                        if(adjusted&&imagePass.Draw(device.Get(),context.Get(),pair,images[index].texture,eye,srcEye*h,d.Width,h,image,visibility))continue;
                        if(adjusted&&imagePass.Failed()&&!imagePassLogged){imagePassLogged=true;Log("Brightness/contrast unavailable; using the plain image");}
                        D3D11_BOX box{0,srcEye*h,0,d.Width,(srcEye+1)*h,1};
                        context->CopySubresourceRegion(images[index].texture,eye,0,0,0,pair,0,&box);
                    }
                    if(titleTiming.sample)titleTiming.sample->mark(context.Get(),1);
                    if(shot){
                        shotFlags=unsigned(adjusted)|(unsigned(imagePass.Failed())<<1)|(unsigned(visibility<1.f)<<2);
                        sampled=interfaceStereo.record(*shot,device.Get(),context.Get(),images[index].texture);
                    }
                    context->Flush();
                    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                    if(Good(xrReleaseSwapchainImage(swapchain,&ri),"xrReleaseSwapchainImage")) {
                        bool tracked=renderInfo.mode==1 && renderInfo.eyeMask==3 && renderInfo.tracking.valid;
                        if(tracked) {
                            // Place the next interaction screen in front of the
                            // user, rather than at the startup menu's old anchor.
                            anchorValid=false;
                            FrozenReset(renderInfo.tracking,fs.predictedDisplayTime,recenter);
                            for(UINT eye=0;eye<2;eye++) {
                                auto& v=projectionViews[eye];auto& e=renderInfo.tracking.eyes[eye];
                                memcpy(&v.pose,&e.pose,sizeof(v.pose));v.fov={e.left,e.right,e.up,e.down};
                                if(frozenShift)v.pose=Shift(v.pose);
                                v.subImage.swapchain=swapchain;v.subImage.imageArrayIndex=eye;
                                v.subImage.imageRect={{0,0},{int32_t(d.Width),int32_t(h)}};
                            }
                            projection.space=space;projection.viewCount=2;projection.views=projectionViews;
                            layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&projection);
                            if(timing)timing->projection=1;

                            bool crosshair=(renderInfo.coverState&1) && EnsureCrosshair();
                            if(crosshair) {
                                const auto& head=renderInfo.tracking.head.position;
                                float dx=head.x-renderInfo.coverPosition[0],dy=head.y-renderInfo.coverPosition[1],dz=head.z-renderInfo.coverPosition[2];
                                float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
                                crosshair=std::isfinite(distance)&&distance>.05f;
                                if(crosshair) {
                                    auto o=ThrowMarker::Facing(dx,dy,dz);
                                    XrPosef pose{{o.x,o.y,o.z,o.w},{renderInfo.coverPosition[0],renderInfo.coverPosition[1],renderInfo.coverPosition[2]}};
                                    if(frozenShift)pose=Shift(pose);
                                    crosshairLayer={XR_TYPE_COMPOSITION_LAYER_QUAD};
                                    crosshairLayer.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                                    crosshairLayer.space=space;crosshairLayer.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
                                    crosshairLayer.pose=pose;
                                    float size=CoverCrosshair::Width(distance);crosshairLayer.size={size,size};
                                    crosshairLayer.subImage.swapchain=crosshairChain;
                                    crosshairLayer.subImage.imageRect={{0,0},{int32_t(CoverCrosshair::Size),int32_t(CoverCrosshair::Size)}};
                                    layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&crosshairLayer);
                                }
                            }
                            if(crosshair!=crosshairWasShown){crosshairWasShown=crosshair;Log("Cover crosshair %s",crosshair?"shown":"hidden");}
                            // Where each hand's interaction line lands.
                            if((renderInfo.handPointerState&3)&&EnsureHandPointers()) {
                                const auto& head=renderInfo.tracking.head.position;
                                for(uint32_t hand=0;hand<2;hand++) {
                                    if(!(renderInfo.handPointerState&(1u<<hand)))continue;
                                    const float* at=renderInfo.handPointer[hand];
                                    float dx=head.x-at[0],dy=head.y-at[1],dz=head.z-at[2];
                                    const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
                                    if(!std::isfinite(distance)||distance<=.05f)continue;
                                    auto o=ThrowMarker::Facing(dx,dy,dz);
                                    XrPosef pose{{o.x,o.y,o.z,o.w},{at[0],at[1],at[2]}};
                                    if(frozenShift)pose=Shift(pose);
                                    auto& q=pointerLayers[hand];
                                    q={XR_TYPE_COMPOSITION_LAYER_QUAD};
                                    q.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                                    q.space=space;q.eyeVisibility=XR_EYE_VISIBILITY_BOTH;q.pose=pose;
                                    const float size=HandPointer::Width(distance);q.size={size,size};
                                    q.subImage.swapchain=pointerChain;
                                    q.subImage.imageRect={{int32_t(hand*HandPointer::Cell),0},{int32_t(HandPointer::Cell),int32_t(HandPointer::Cell)}};
                                    layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&q);
                                }
                            }

                            // The landing marker shares this frame's space and tracking.
                            bool marker=(renderInfo.markerState&ThrowMarker::StateShow) && EnsureMarker();
                            if(marker) {
                                markerLayer={XR_TYPE_COMPOSITION_LAYER_QUAD};markerLayer.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                                markerLayer.space=space;markerLayer.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
                                // Lie on the surface it hits: flat on a floor, upright on a wall.
                                auto o=(renderInfo.markerState&ThrowMarker::StateNormal)?
                                    ThrowMarker::Facing(renderInfo.markerNormal[0],renderInfo.markerNormal[1],renderInfo.markerNormal[2]):ThrowMarker::Flat();
                                XrPosef pose{{o.x,o.y,o.z,o.w},{renderInfo.markerPosition[0],renderInfo.markerPosition[1],renderInfo.markerPosition[2]}};
                                if(frozenShift)pose=Shift(pose);
                                markerLayer.pose=pose;markerLayer.size={ThrowMarker::DiameterMetres,ThrowMarker::DiameterMetres};
                                markerLayer.subImage.swapchain=markerChain;
                                markerLayer.subImage.imageRect={{0,0},{int32_t(ThrowMarker::Size),int32_t(ThrowMarker::Size)}};
                                layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&markerLayer);
                            }
                            // Reserve the menu's layer. Use the pose from this exact rendered pair.
                            if((renderInfo.handPointerState&RoomOrientation::Visible)&&!menuUI.blocked&&
                               !frozenShift&&EnsureIcon(true)&&layerCount+1<compassMaxLayers&&layerCount<6){
                                const auto p=RoomOrientation::panel(renderInfo.tracking.head,renderInfo.handPointerState);
                                compassPanel.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                                compassPanel.space=space;compassPanel.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
                                compassPanel.pose={{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w},
                                    {p.position.x,p.position.y,p.position.z}};
                                compassPanel.size={.082f,.082f};
                                compassPanel.subImage.swapchain=compassChain;
                                compassPanel.subImage.imageRect={{0,0},{int32_t(RoomOrientation::Size),int32_t(RoomOrientation::Size)}};
                                layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&compassPanel);
                            }
                            if(marker!=markerWasShown){markerWasShown=marker;Log("Throw marker %s at %.2f,%.2f,%.2f facing %s %.2f,%.2f,%.2f",marker?"shown":"hidden",
                                renderInfo.markerPosition[0],renderInfo.markerPosition[1],renderInfo.markerPosition[2],
                                (renderInfo.markerState&ThrowMarker::StateNormal)?"surface":"flat",
                                renderInfo.markerNormal[0],renderInfo.markerNormal[1],renderInfo.markerNormal[2]);}
                        }
                        // The virtual screen handles its own reset through anchorValid.
                        if(!tracked){resetPending=false;frozenShift=false;frozenId=0;}
                        if(!tracked && (!anchorValid || recenter)) {
                            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
                            if(Good(xrLocateSpace(headSpace,space,fs.predictedDisplayTime,&loc),"xrLocateSpace") &&
                               (loc.locationFlags&(XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT))==
                               (XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
                                anchor=loc.pose;
                                auto q=anchor.orientation;
                                if(levelScreen) {
                                    // Local patch: keep only the heading, so the screen stands
                                    // upright and level 2 m straight ahead at head height,
                                    // however the head was tilted when it was placed. Same
                                    // treatment as LevelReference() in EngineCamera.cpp.
                                    float fx=-2.f*(q.x*q.z+q.w*q.y),fz=-(1.f-2.f*(q.x*q.x+q.y*q.y)); // forward (-Z)
                                    float yaw;
                                    if(std::hypot(fx,fz)<.001f) { // looking straight up or down: use the head's right side
                                        float rx=1.f-2.f*(q.y*q.y+q.z*q.z),rz=2.f*(q.x*q.z-q.w*q.y);
                                        yaw=std::atan2(-rz,rx);
                                    } else yaw=std::atan2(-fx,-fz);
                                    anchor.orientation={0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)};
                                    anchor.position.x-=2.f*std::sin(yaw);
                                    anchor.position.z-=2.f*std::cos(yaw);
                                } else {
                                    anchor.position.x-=4.f*(q.x*q.z+q.w*q.y);
                                    anchor.position.y-=4.f*(q.y*q.z-q.w*q.x);
                                    anchor.position.z-=2.f*(1.f-2.f*(q.x*q.x+q.y*q.y));
                                }
                                anchorValid=true;
                            }
                        }
                        if(!tracked && renderInfo.mode==0 && apartment.active){
                            const auto roomStart=titleRow?ApartmentTiming::now():0;
                            if(titleRow)titleRow->nativeCPU=ApartmentTiming::us(nativeStart,roomStart);
                            if(auto background=apartment.draw(context.Get(),space,tracking,Log,titleRow?&titleTiming:nullptr)){
                                layers[layerCount++]=background;
                                if(titleRow){
                                    titleRow->room=1;titleRow->width=apartment.renderer->w();titleRow->height=apartment.renderer->h();
                                    titleRow->samples=apartment.renderer->enhanced?apartment.renderer->enhanced->sampleCount:1;
                                }
                            }
                            if(titleRow)titleRow->roomCPU=ApartmentTiming::us(roomStart,ApartmentTiming::now());
                        }
                        if(!tracked && renderInfo.mode==0 && (anchorValid||apartment.active))for(UINT eye=0;eye<2;eye++) {
                            auto& q=quads[eye]; q.space=space;
                            q.eyeVisibility=eye?XR_EYE_VISIBILITY_RIGHT:XR_EYE_VISIBILITY_LEFT;
                            q.subImage.swapchain=swapchain; q.subImage.imageArrayIndex=eye;
                            q.subImage.imageRect={{0,0},{int32_t(d.Width),int32_t(h)}};
                            // The native screen camera retains its 16:9 logical
                            // aspect even when rendering to tall headset textures.
                            const auto screen=screenPose();
                            memcpy(&q.pose,&screen,sizeof(q.pose));q.size=screenSize();
                            layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&q);
                        }
                    } else failed=true;
                } else {Good(wait,"xrWaitSwapchainImage"); failed=true;}
            } else failed=true;
        }
        // Dialogue has no player hand mesh. Place the two existing index
        // markers on the same plane used for shop drawing and hit testing.
        if(fs.shouldRender&&layerCount==2&&storePanel.active()&&storePanel.hand>=0&&EnsureHandPointers()){
            for(unsigned i=0;i<2;++i){
                const auto& p=storePanel.tips[i];
                if(!p.live)continue;
                auto& q=pointerLayers[i];
                q={XR_TYPE_COMPOSITION_LAYER_QUAD};
                q.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                q.space=space;q.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
                memcpy(&q.pose,&p.marker,sizeof(q.pose));
                const float diameter=p.depth<=.002f?.008f:.011f;
                q.size={diameter,diameter};
                q.subImage.swapchain=pointerChain;
                q.subImage.imageRect={{int32_t(i*HandPointer::Cell),0},{int32_t(HandPointer::Cell),int32_t(HandPointer::Cell)}};
                layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&q);
            }
        }
        const auto uiStart=titleRow?ApartmentTiming::now():0;
        if(fs.shouldRender&&layerCount&&DrawMenu())layers[layerCount++]=reinterpret_cast<XrCompositionLayerBaseHeader*>(&menuLayer);
        else idleShortcut=false;
        if(titleRow){
            titleRow->uiCPU=ApartmentTiming::us(uiStart,ApartmentTiming::now());
            titleTiming.endGPU(context.Get());
        }
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO}; ei.displayTime=fs.predictedDisplayTime;
        ei.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE; ei.layerCount=layerCount; ei.layers=layers;
        if(timing){timing->layers=layerCount;timing->endStart=FrameTiming::clockTicks();}
        const auto submitStart=titleRow?ApartmentTiming::now():0;
        const XrResult endResult=xrEndFrame(session,&ei);
        if(titleRow)titleTiming.finish(submitStart,ApartmentTiming::now(),layerCount,XR_SUCCEEDED(endResult));
        if(shot){
            unsigned mask=0;
            for(unsigned i=0;i<layerCount;++i){
                const void* layer=layers[i];
                mask|=(layer==&projection||layer==&apartment.layer)?1u:layer==&quads[0]?2u:layer==&quads[1]?4u:
                    layer==&crosshairLayer?8u:layer==&pointerLayers[0]?16u:layer==&pointerLayers[1]?32u:
                    layer==&markerLayer?64u:layer==&compassPanel?128u:layer==&menuLayer?256u:512u;
            }
            InterfaceCapture::Stereo::finish(shot,sampled,layerCount,mask,unsigned(endResult),
                renderInfo.mode,renderInfo.eyeMask,unsigned(renderInfo.tracking.id),swap,shotFlags);
        }
        if(timing){timing->endDone=FrameTiming::clockTicks();timing->ended=XR_SUCCEEDED(endResult)?1u:2u;timing->endResult=uint32_t(endResult);}
        const bool ended=Good(endResult,"xrEndFrame");
        if((renderInfo.coverState&Transport::WheelFrameLog)||wheelFrames.lastTime){
            const auto now=std::chrono::steady_clock::now().time_since_epoch();
            wheelFrames.Observe(renderInfo,sourceFrame,fresh,std::chrono::duration_cast<std::chrono::microseconds>(now).count(),
                tracking.valid&&(tracking.reserved&Transport::HeadTracked),fs.shouldRender!=0,layerCount,ended,ReportWheelFrames);
        }
        if(ended) {
            if(trace)Log("XR startup: after xrEndFrame layers=%u",layerCount);
            if(layerCount) {
                pairs++;
                static uint32_t lastMode=99;
                if(pairs==1 || capture || (DiagnosticOptions::runtime && lastMode!=renderInfo.mode))Log("submittedPairs=%llu sourceFrame=%llu leftFrame=%llu rightFrame=%llu mode=%s pose=%llu eyeMask=%u",pairs,sourceFrame,sourceFrame,sourceFrame,renderInfo.mode?"native-tracked-projection":"native-stereo-screen",renderInfo.tracking.id,renderInfo.eyeMask);
                lastMode=renderInfo.mode;
                auto now=GetTickCount64();
                if(!rateTick){rateTick=now;ratePairs=pairs;}
                else if(capture && now>rateTick){Log("Measured submission rate=%.2f pairs/s eye=%ux%u displayRefresh=%.3f Hz",1000.*double(pairs-ratePairs)/double(now-rateTick),width,height,display.refreshHz);rateTick=now;ratePairs=pairs;}
            }
        } else if(layerCount && layers[0]==reinterpret_cast<const XrCompositionLayerBaseHeader*>(&apartment.layer) &&
                  (endResult==XR_ERROR_LAYER_LIMIT_EXCEEDED||endResult==XR_ERROR_LAYER_INVALID||
                   endResult==XR_ERROR_SWAPCHAIN_RECT_INVALID)){
            apartment.fallback(Log,"runtime rejected the room layer");
        } else failed=true;
        if(historyArmed && !history.Record(device.Get(),context.Get(),pair,{sourceFrame,GetTickCount64(),uint64_t(fs.predictedDisplayTime),layerCount,uint32_t(fs.shouldRender),uint32_t(swap),renderInfo})) {
            Log("Rolling history initialization/copy failed; recording disabled");historyArmed=false;history.Reset();
        }
        // If the game has already used this pose, overlap the next ordinary
        // XR wait with image delivery. Poll before starting that frame. Keep
        // menus, scopes, recovery and the producer's wake-up path independent.
        if(ended&&fresh&&wrote&&projection.viewCount==2&&trackingChannel&&
           menuGame.pages.on(PlayerPages::Independent)&&!menuGame.eligible&&!menuGame.pointerEligible&&
           !menuUI.visible&&!menuUI.blocked&&!capture&&!historyArmed&&!recenter&&!resetPending&&!frozenShift&&
           state==XR_SESSION_STATE_FOCUSED&&IndependentTracking::receipt(trackingChannel->preview)==tracking.id){
            if(!Poll()){failed=true;return;}
            if(running&&state==XR_SESSION_STATE_FOCUSED&&!resetPending)
                overlap.begin(session,controller.TrackingSpaces<IndependentTracking::Spaces>(space,headSpace),
                              trackingChannel,tracking,FrameTiming::live());
        }
    }
};
Bridge bridge;
bool f8Down=false,f9Down=false;
uint64_t externalFrame=0;
FrameCapture::Receiver receiver;
}
bool ValidatePair(const D3D11_TEXTURE2D_DESC& d,UINT h) {
    return h>0 && h<=D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION/2 && d.Width>0 &&
           d.Width<=D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION && d.Height==2*h &&
           d.ArraySize==1 && d.MipLevels==1 && d.SampleDesc.Count==1 &&
           d.Format!=DXGI_FORMAT_UNKNOWN;
}
void Present(IDXGISwapChain* chain,ID3D11Texture2D* pair,UINT h,bool swap) {
    std::lock_guard lock(mutex);
    if(!pair)return;
    D3D11_TEXTURE2D_DESC d{}; pair->GetDesc(&d);
    if(!ValidatePair(d,h))return;
    ComPtr<ID3D11Device> dev; pair->GetDevice(&dev);
    if(bridge.device && bridge.device.Get()!=dev.Get())bridge.Reset();
    if(bridge.owner && chain!=bridge.owner)return;
    bridge.sourceFrame=externalFrame?externalFrame:bridge.sourceFrame+1;
    const bool fresh=externalFrame!=0;
    if(fresh)bridge.lastFreshSource=externalFrame;
    externalFrame=0;
    bool f8=(GetAsyncKeyState(VK_F8)&0x8000)!=0, f9=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
    bool capture=receiver.Take(f8&&!f8Down,fresh),recenter=f9&&!f9Down; f8Down=f8; f9Down=f9;
    // The private input is valid even if XR cannot initialize or poll.
    if(capture) {
        ComPtr<ID3D11DeviceContext> context;dev->GetImmediateContext(&context);
        PairEvidence e;
        const bool linked=receiver.mode==FrameCapture::Linked;
        const bool ok=CaptureNativePair(dev.Get(),context.Get(),pair,h,bridge.sourceFrame,true,linked?&e:nullptr);
        if(linked)Log("Linked companion frame=%llu eye=%ux%u read=%d files=%d nonBlack=%u,%u grid=%08x,%08x",
            bridge.sourceFrame,d.Width,h,int(e.read),int(ok),e.nonBlack[0],e.nonBlack[1],e.grid[0],e.grid[1]);
        else Log("Capture companion sourceFrame=%llu success=%d",bridge.sourceFrame,int(ok));
    }
    if(!bridge.instance) {
        if(GetTickCount64()<bridge.nextRetry)return;
        if(!bridge.Init(dev.Get())) {bridge.Reset();bridge.nextRetry=GetTickCount64()+5000;return;}
        bridge.owner=chain;
    }
    const auto prior=bridge.overlap.finish();
    if(!prior.called&&!bridge.Poll()) {bridge.Reset();bridge.nextRetry=GetTickCount64()+5000;return;}
    bridge.Frame(pair,h,swap,capture,recenter,fresh,prior);
    if(bridge.failed) {bridge.Reset();bridge.failed=false;bridge.nextRetry=GetTickCount64()+5000;}
}
void Shutdown() {std::lock_guard lock(mutex);bridge.Reset();FrameTiming::configure(false);}
uint64_t SubmittedPairs() {std::lock_guard lock(mutex);return bridge.pairs;}
void SetSourceFrame(uint64_t frame,uint32_t captureMode,uint32_t interfaceTicket) {
    std::lock_guard lock(mutex);externalFrame=frame;
    bridge.interfaceTicket=interfaceTicket;
    receiver.mode=static_cast<FrameCapture::Mode>(captureMode);
}
void SetTrackingChannel(Transport::Header* shared) {
    std::lock_guard lock(mutex);bridge.overlap.reset();trackingChannel=shared;
    if(frameReadyEvent)CloseHandle(frameReadyEvent);frameReadyEvent=nullptr;
    if(shared){wchar_t name[96];Transport::FrameEventName(name,shared->pid);frameReadyEvent=OpenEventW(EVENT_MODIFY_STATE,FALSE,name);}
}
void SetRenderInfo(const Transport::RenderInfo& info) {std::lock_guard lock(mutex);renderInfo=info;}
bool QueryDisplaySettings(HeadsetDisplay::Settings& settings) {
    std::lock_guard lock(mutex);Bridge query;
    bool ok=query.Init(nullptr);
    if(ok)settings=query.display;
    query.Reset();return ok && HeadsetDisplay::Valid(settings);
}
}
