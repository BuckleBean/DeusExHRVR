#include "NativeBridge.h"
#include "SharedPair.h"
#include "PairCapture.h"
#include "FrameCapture.h"
#include "FailureLog.h"
#include "FrameTiming.h"
#include "SlowFrameGpu.h"
#include "SlowFrameDetail.h"
#include "RenderPrep.h"
#if defined(_M_IX86)
#include "InterfaceRecorder.h"
#include "ShopDraw.h"
#endif
#include "EngineCamera.h"
#include "GamepadBridge.h"
#include "DisplayFollow.h"
#include "LogState.h"
#include "SessionTrace.h"
#include "NativeCursorVisibility.h"
#include <wrl/client.h>
#include <mutex>
#include <cstdio>
#include <cstdarg>
#include <d3d11sdklayers.h>
using Microsoft::WRL::ComPtr;
namespace NativeBridge {
namespace {
std::mutex guard;
void Log(const char* fmt,...) {
    char line[512];va_list a;va_start(a,fmt);vsnprintf_s(line,sizeof(line),_TRUNCATE,fmt,a);va_end(a);
    FILE* f{};if(!fopen_s(&f,"DeusExHRVR-transport.log","a")){fprintf(f,"[%llu] %s\n",GetTickCount64(),line);fclose(f);}
}
struct Producer {
    HANDLE mapping{},process{},frameEvent{};Transport::Header* header{};
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> shared;ComPtr<IDXGIKeyedMutex> keyed;
    UINT width{},height{};DXGI_FORMAT format{};uint64_t frame{},sent{},retry{};
    IDXGISwapChain* owner{};FrameCapture::Request f8;
    uint64_t rateTick{},rateFrame{},rateSent{};
    void ClearTexture(){SlowFrame::gpu.reset();keyed.Reset();shared.Reset();device.Reset();context.Reset();width=height=0;}
    uint64_t textureFailureTick{};
    void TextureFailed(const char* reason) {
        // The companion still owns a view of this mapping. Closing our side
        // would strand it on the old generation and prevent us recreating it.
        const auto now=GetTickCount64();
        if(!textureFailureTick){
            textureFailureTick=now;
            FailureLog::record("picture",reason,frame,header->generation,now,now);
        }
        ClearTexture();
        retry=now+5000;
    }
    void Reset(){
        textureFailureTick=0;
        f8.pending=false;
        NativeCursorVisibility::Release();
        NativeCursorVisibility::requests={};
        ClearTexture();GamepadBridge::SetChannel(nullptr);EngineCamera::SetChannel(nullptr);if(header)UnmapViewOfFile(header);if(mapping)CloseHandle(mapping);if(process)CloseHandle(process);
        if(frameEvent)CloseHandle(frameEvent);frameEvent=nullptr;
        header=nullptr;mapping=process=nullptr;owner=nullptr;
    }
    bool Init(ID3D11Device* dev,const D3D11_TEXTURE2D_DESC& d,UINT h) {
        if(!mapping) {
            wchar_t name[96];Transport::Name(name,GetCurrentProcessId());
            mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Transport::Header),name);
            if(!mapping)return false;
            if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);mapping=nullptr;return false;}
            header=static_cast<Transport::Header*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Transport::Header)));
            if(!header)return false;
            header->magic=Transport::Magic;header->version=Transport::Version;header->pid=GetCurrentProcessId();
            Transport::FrameEventName(name,GetCurrentProcessId());frameEvent=CreateEventW(nullptr,FALSE,FALSE,name);
            EngineCamera::SetChannel(header);
            GamepadBridge::SetChannel(header);
        }
        ClearTexture();device=dev;dev->GetImmediateContext(&context);
        auto sd=d;sd.Usage=D3D11_USAGE_DEFAULT;sd.CPUAccessFlags=0;
        sd.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        sd.MiscFlags=D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
        HRESULT hr=dev->CreateTexture2D(&sd,nullptr,&shared);
        if(FAILED(hr)){
            Log("Shared texture failed hr=%08lx W=%u H=%u mip=%u array=%u fmt=%u samples=%u quality=%u usage=%u bind=%u cpu=%u misc=%u feature=%x",hr,sd.Width,sd.Height,sd.MipLevels,sd.ArraySize,sd.Format,sd.SampleDesc.Count,sd.SampleDesc.Quality,sd.Usage,sd.BindFlags,sd.CPUAccessFlags,sd.MiscFlags,dev->GetFeatureLevel());
            ComPtr<ID3D11InfoQueue> info;
            if(SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&info)))) {
                UINT64 n=info->GetNumStoredMessagesAllowedByRetrievalFilter();
                for(UINT64 i=n>12?n-12:0;i<n;i++) {
                    SIZE_T len=0;info->GetMessage(i,nullptr,&len);std::vector<unsigned char> data(len);
                    auto msg=reinterpret_cast<D3D11_MESSAGE*>(data.data());
                    if(SUCCEEDED(info->GetMessage(i,msg,&len)))Log("D3D11 diagnostic %d: %s",msg->ID,msg->pDescription);
                }
                info->ClearStoredMessages();
            }
            return false;
        }
        ComPtr<IDXGIResource> resource;ComPtr<IDXGIDevice> dxdev;ComPtr<IDXGIAdapter> adapter;
        HANDLE handle{};DXGI_ADAPTER_DESC ad{};
        if(FAILED(shared.As(&keyed))||FAILED(shared.As(&resource))||FAILED(resource->GetSharedHandle(&handle))||
           FAILED(dev->QueryInterface(IID_PPV_ARGS(&dxdev)))||FAILED(dxdev->GetAdapter(&adapter))||FAILED(adapter->GetDesc(&ad)))return false;
        header->width=d.Width;header->height=h;header->format=d.Format;
        header->adapter=ad.AdapterLuid;header->sharedHandle=uint64_t(reinterpret_cast<uintptr_t>(handle));
        MemoryBarrier();InterlockedIncrement(&header->generation);
        width=d.Width;height=h;format=d.Format;
        Log("Native shared pair %ux%u (each eye %ux%u), generation=%ld",d.Width,d.Height,d.Width,h,header->generation);
        // Luma port: the engine's D3D11 device is now known. Forward it to
        // ShaderSwap so it can build replacement shaders and issue
        // PSSetShader overrides. Producer::Init and RenderStateHook both run
        // on the render thread, so the cached pointers stay race-free.
        EngineCamera::SetShaderSwapDevice(dev);
        SlowFrame::gpu.attach(dev,context.Get());
        return true;
    }
    bool Launch() {
        if(process)return true;
        wchar_t module[MAX_PATH]{};HMODULE self{};
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&Present),&self);
        GetModuleFileNameW(self,module,MAX_PATH);wchar_t* slash=wcsrchr(module,L'\\');if(!slash)return false;
        slash[1]=0;std::wstring dir=module,exe=dir+L"DeusExHRVR\\DeusExHRVRHost.exe";
        wchar_t cmd[1024];swprintf_s(cmd,L"\"%s\" --game-pid %lu",exe.c_str(),GetCurrentProcessId());
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe.c_str(),cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,dir.c_str(),&si,&pi)) {
            Log("Companion launch failed error=%lu",GetLastError());return false;
        }
        CloseHandle(pi.hThread);process=pi.hProcess;Log("64-bit OpenXR companion started pid=%lu",pi.dwProcessId);return true;
    }
};
Producer p;
}
void Present(IDXGISwapChain* chain,ID3D11Texture2D* pair,UINT h,bool swap) {
    std::lock_guard lock(guard);if(!pair||h==0)return;
    D3D11_TEXTURE2D_DESC d{};pair->GetDesc(&d);
    if(d.Height!=h*2||d.ArraySize!=1||d.MipLevels!=1||d.SampleDesc.Count!=1)return;
    if(p.owner&&p.owner!=chain)return;
    ++p.frame;
    SlowFrame::OfferGuard offer(p.frame);
    std::optional<FrameTiming::Producer> timing;
    if(FrameTiming::live())timing.emplace(FrameTiming::clockTicks(),p.frame);
    bool captureKey=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
    static const bool linked=[] {
        wchar_t config[MAX_PATH]{};
        GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
        return GetPrivateProfileIntW(L"VR",L"LinkedPairCapture",0,config)==1;
    }();
    const auto stamp=p.header?InterlockedExchange(&p.header->menuCaptureTick,0):0;
    const auto captureTick=GetTickCount64();
    const bool menuShot=FrameCapture::Recent(uint32_t(stamp),uint32_t(captureTick))&&!EngineCamera::CurrentScreenReasons();
    // A menu click has no keyboard edge in the companion. Tag exactly one
    // delivered pair, including after a dropped frame, without changing the INI.
    const bool capture=p.f8.Poll(captureKey,linked,captureTick,menuShot);
    GamepadBridge::OnPresent(capture);
#if defined(_M_IX86)
    ShopDraw::PairScope shopResources;
#endif
    auto rendered=EngineCamera::OnPresent(p.frame,capture);
    const auto seq=SlowFrame::sourceCamera;
    offer.span.flags=unsigned(rendered.eyeMask)|(unsigned(rendered.mode)<<8)|(unsigned(capture)<<16);
    SlowFrame::gpu.arrive(p.frame,offer.span.token);
    SlowFrame::uploads.report(p.frame,offer.span.token);
    SlowFrame::Detail::finish(p.frame,offer.span.token,seq);
    SlowFrame::Prep::finish(p.frame,offer.span.token,seq);
    if(timing){
        timing->sequence=FrameTiming::presentCamera;timing->capture=capture;
        timing->frameSet=FrameTiming::presentStamp;
        timing->pose=rendered.tracking.id;timing->display=rendered.tracking.displayTime;
        timing->mode=rendered.mode;timing->mask=rendered.eyeMask;
    }
#if defined(_M_IX86)
    // Defer shop input until we know what reached the headset pair.
    // On a dropped pair also release any outstanding mouse-down.
    struct TradeInput {
        unsigned tag,frame,flags;
        const char* transfer{"before-copy"};
        const char* result{"not-drawn"};
        bool drawn{};
        void finish(bool released){
            if(!tag)return;
            const auto* picture=released&&drawn?ShopDraw::watching:nullptr;
            const auto gate=DeviceSurface::shopPresented(tag,picture?picture->page:DeviceSurface::Source{},
                picture?picture->tracking.reserved:0u,GetTickCount64());
            ShopDraw::report(tag,frame,flags,picture?gate:result,released?"released":transfer);
            tag=0;
            GamepadBridge::MenuTick(EngineCamera::CurrentScreenReasons());
        }
        ~TradeInput(){finish(false);}
    } trade{DeviceScreen::session.shopVisit.load(),unsigned(p.frame),unsigned(rendered.eyeMask)|(unsigned(rendered.mode)<<8)};
    if(!trade.tag)
#endif
        GamepadBridge::MenuTick(EngineCamera::CurrentScreenReasons());
    SessionTrace::heartbeat(p.frame,EngineCamera::CurrentScreenReasons());
    // Optional cursor setup also probes version-specific addresses.
    if(EngineCamera::GameLayoutAccepted())NativeCursorVisibility::Tick(p.header,p.frame);
    if(p.process&&WaitForSingleObject(p.process,0)==WAIT_OBJECT_0){p.Reset();p.retry=GetTickCount64()+5000;}
#if defined(_M_IX86)
    trade.transfer="retry-delay";
#endif
    if(GetTickCount64()<p.retry)return;
    ComPtr<ID3D11Device> dev;pair->GetDevice(&dev);
    if(!p.shared||p.device.Get()!=dev.Get()||d.Width!=p.width||h!=p.height||d.Format!=p.format) {
        if(!p.Init(dev.Get(),d,h)){
#if defined(_M_IX86)
            trade.transfer="setup-failed";
#endif
            if(p.header)p.TextureFailed("shared texture setup failed");
            else {p.Reset();p.retry=GetTickCount64()+5000;} // Incomplete mapping.
            return;
        }
        p.owner=chain;
    }
    // Tag only the pair actually transferred. Resume recording after the
    // transport's own copies. A dropped pair cannot tag a later image.
    unsigned interfaceTicket=0;
#if defined(_M_IX86)
    InterfaceRecorder::Resume nextInterval;
    if(InterfaceRecorder::requested()){
        const auto reasons=EngineCamera::InterfaceReasons();
        interfaceTicket=InterfaceRecorder::tick(p.context.Get(),unsigned(p.frame),reasons,
            (reasons&1)?DeviceStatus::owners():0,rendered.eyeMask|(rendered.mode<<8),unsigned(rendered.tracking.id),
            DeviceScreen::tag(rendered.coverState));
    }
    if(SlowFrame::eyeMode(offer.span.token)){
        auto c=p.context.Get();
        SlowFrame::Eyes::observe(offer.span.token,InterfaceRecorder::observeIndexed(c)?c:nullptr,
            InterfaceRecorder::recorder.active!=nullptr);
    }else if(offer.span.token&&!(p.frame&3)){
        auto c=p.context.Get();
        if(SlowFrame::targeted(offer.span.token))
            SlowFrame::Prep::begin(p.frame+1,offer.span.token,InterfaceRecorder::recorder.active!=nullptr);
        else SlowFrame::Detail::begin(p.frame+1,offer.span.token,
            InterfaceRecorder::observeIndexed(c)?c:nullptr,InterfaceRecorder::recorder.active!=nullptr);
    }
#endif
    if(capture&&!linked&&!menuShot) {
        Log("Capture native frame=%llu success=%d",p.frame,int(CaptureNativePair(p.device.Get(),p.context.Get(),pair,h,p.frame)));
    }
#if defined(_M_IX86)
    trade.transfer="companion-failed";
#endif
    if(!p.Launch()){
        p.Reset();p.retry=GetTickCount64()+5000;return;
    }
    uint32_t titleOffer=0;
    if(rendered.coverState&Transport::TitleScreen){
        static ULONGLONG nextRead{};
        static bool logTitle{};
        const auto tick=GetTickCount64();
        if(tick>=nextRead){
            wchar_t ini[MAX_PATH]{};
            const auto n=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,ini,nullptr);
            logTitle=n&&n<MAX_PATH&&GetPrivateProfileIntW(L"VR",L"ApartmentTimingLog",0,ini)!=0;
            nextRead=tick+500;
        }
        if(logTitle)titleOffer=uint32_t(FrameTiming::clockTicks());
    }
    SlowFrame::Span acquire(SlowFrame::Acquire,p.frame,seq);
    if(timing)timing->acquire=FrameTiming::clockTicks();
    HRESULT hr=p.keyed->AcquireSync(0,100);
    if(timing){timing->acquired=FrameTiming::clockTicks();timing->key=uint32_t(hr);timing->outcome=1;}
    acquire.end(DWORD(hr));
#if defined(_M_IX86)
    trade.transfer=hr==WAIT_TIMEOUT?"acquire-timeout":"acquire-failed";
#endif
    if(hr==WAIT_TIMEOUT)return; // Drop the WHOLE pair if companion has not consumed it.
    if(hr!=S_OK){Log("Producer keyed mutex failed=%08lx",hr);p.TextureFailed("AcquireSync failed");return;}
    const bool gpuCopy=offer.span.token&&SlowFrame::gpu.startCopy();
    SlowFrame::Span copy(SlowFrame::Copy,p.frame,seq);
    p.context->CopyResource(p.shared.Get(),pair);
    copy.end();
    if(gpuCopy)SlowFrame::gpu.endCopy();
    EngineCamera::DrawScopeLens(p.context.Get(),p.shared.Get(),h,swap);
#if defined(_M_IX86)
    if(trade.tag){
        const auto tag=DeviceScreen::tag(rendered.coverState);
        trade.transfer="release-failed";
        if(tag!=trade.tag)trade.result="picture-tag-mismatch";
        // OnPresent also marks a one-eye pair as mixed. Keep the more
        // specific missing-eye reason ahead of that general mode.
        else if(rendered.eyeMask!=3)trade.result="incomplete-eyes";
        else if(rendered.mode!=1)trade.result="not-stereo";
        else if(!ShopDraw::watching)trade.result="no-renderer";
        else{
            auto& renderer=*ShopDraw::watching;
            trade.drawn=renderer.draw(p.context.Get(),p.shared.Get(),h,swap,tag,rendered.tracking.id,GetTickCount64());
            trade.result=trade.drawn?"drawn":renderer.failure;
        }
        if(!trade.drawn)rendered.coverState&=~DeviceScreen::Mask;
    }
#endif
    SlowFrame::Span flush(SlowFrame::Flush,p.frame,seq);
    p.context->Flush();
    flush.end();
    p.header->frameId=p.frame;p.header->swapEyes=swap;
    p.header->interfaceTicket=interfaceTicket;
    p.header->rendered=rendered;
    p.header->titleOffer=titleOffer;
    if(p.f8.menu&&(rendered.mode!=1||rendered.eyeMask!=3||EngineCamera::CurrentScreenReasons())){
        Log("VR settings F8 cancelled on screen change");p.f8.pending=false;
    }
    p.header->captureMode=p.f8.Next(linked);
    SlowFrame::Span release(SlowFrame::Release,p.frame,seq);
    MemoryBarrier();hr=p.keyed->ReleaseSync(1);
    release.end(DWORD(hr));
    if(timing){timing->released=FrameTiming::clockTicks();timing->release=uint32_t(hr);timing->outcome=FAILED(hr)?2:3;}
    if(FAILED(hr)){Log("Producer ReleaseSync failed=%08lx",hr);p.TextureFailed("ReleaseSync failed");return;}
#if defined(_M_IX86)
    trade.finish(true);
#endif
    if(p.textureFailureTick){
        FailureLog::record("picture","new pair released",p.frame,p.header->generation,GetTickCount64(),p.textureFailureTick);
        p.textureFailureTick=0;
    }
    // Read the still-owned game image only after releasing the shared texture.
    if(p.f8.pending) {
        p.f8.pending=false;
        PairEvidence e;
        const bool ok=CaptureNativePair(p.device.Get(),p.context.Get(),pair,h,p.frame,false,&e);
        Log("Linked native frame=%llu eye=%ux%u read=%d files=%d nonBlack=%u,%u grid=%08x,%08x",
            p.frame,d.Width,h,int(e.read),int(ok),e.nonBlack[0],e.nonBlack[1],e.grid[0],e.grid[1]);
    }
    ++p.sent;if(p.sent==1||capture)Log("sentPairs=%llu nativePresent=%llu",p.sent,p.frame);
    // One game pair per OpenXR frame request. A bounded wait leaves the game
    // responsive if the headset is removed, the session stops, or the host exits.
    Transport::Tracking tracking{};
    const bool read=p.frameEvent && Transport::ReadTracking(p.header,tracking);
    const bool wait=read && tracking.tick && GetTickCount64()-tracking.tick<250;
    if(timing){timing->read=!p.frameEvent?0:!read?1:!wait?2:3;timing->observed=tracking.id;}
    if(wait){
        HANDLE waits[]={p.frameEvent,p.process};
        SlowFrame::Span eventTime(SlowFrame::Event,p.frame,seq);
        if(timing)timing->wait=FrameTiming::clockTicks();
        const DWORD result=WaitForMultipleObjects(2,waits,FALSE,100);
        if(timing){timing->done=FrameTiming::clockTicks();timing->result=result;}
        eventTime.end(result,tracking.id,rendered.tracking.id);
    }
    auto now=GetTickCount64();
    if(!p.rateTick){p.rateTick=now;p.rateFrame=p.frame;p.rateSent=p.sent;}
    else if(capture && now>p.rateTick){
        double seconds=double(now-p.rateTick)/1000.;
        Log("Measured native=%.2f pairs/s delivered=%.2f pairs/s eye=%ux%u",double(p.frame-p.rateFrame)/seconds,double(p.sent-p.rateSent)/seconds,p.width,p.height);
        p.rateTick=now;p.rateFrame=p.frame;p.rateSent=p.sent;
    }
}
void DisplayReplaced(IDXGISwapChain* oldChain,IDXGISwapChain* newChain) {
    std::lock_guard lock(guard);
    auto* owner=DisplayFollow::Owner(p.owner,oldChain,newChain);
    if(DisplayFollow::Log())Log("Display follow: game replaced its display %p -> %p, pairs %s, sentPairs=%llu",oldChain,newChain,
        owner!=p.owner?"follow":p.owner?"stay with another display":"not started",p.sent);
    p.owner=owner;
}
void Shutdown(){std::lock_guard lock(guard);p.Reset();}
uint64_t SubmittedPairs(){std::lock_guard lock(guard);return p.sent;}
}
namespace DisplayFollow {
static bool Setting(const wchar_t* name,int value) {
    wchar_t config[MAX_PATH]{};GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,config,nullptr);
    return GetPrivateProfileIntW(L"VR",name,value,config)!=0;
}
bool Enabled(){static const bool on=Setting(L"DisplayFollow",1);return on;}
bool Log(){
    static const bool startup=Setting(L"DisplayFollowLog",0);
    const int next=LogState::displayOverride.load();
    const bool on=next<0?startup:next!=0;
    if(on)LogState::note(17);
    return on;
}
}
