#include "NativeBridge.h"
#include "HostFailureLog.h"
#include "SharedPair.h"
#include "FrameTiming.h"
#include "ApartmentTiming.h"
#include <wrl/client.h>
#include <cstdio>
#include <cstdlib>
using Microsoft::WRL::ComPtr;
int wmain(int argc,wchar_t** argv) {
    if(argc>=2 && !wcscmp(argv[1],L"--display-query")) {
        HeadsetDisplay::Settings display{};
        if(!NativeBridge::QueryDisplaySettings(display))return 10;
        if(argc==2){printf("{\"width\":%u,\"height\":%u,\"refreshHz\":%.3f}\n",display.width,display.height,display.refreshHz);return 0;}
        if(argc!=3)return 1;
        DWORD pid=wcstoul(argv[2],nullptr,10);if(!pid)return 1;
        wchar_t name[96];HeadsetDisplay::Name(name,pid);
        HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);if(!mapping)return 11;
        auto* shared=static_cast<HeadsetDisplay::Settings*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(display)));
        if(!shared){CloseHandle(mapping);return 12;}
        *shared=display;UnmapViewOfFile(shared);CloseHandle(mapping);return 0;
    }
    if(argc!=3||wcscmp(argv[1],L"--game-pid"))return 1;
    DWORD pid=wcstoul(argv[2],nullptr,10);if(!pid)return 1;
    HANDLE game=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!game)return 2;
    wchar_t name[96];Transport::Name(name,pid);
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);if(!mapping){CloseHandle(game);return 3;}
    auto* header=static_cast<Transport::Header*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Transport::Header)));
    if(!Transport::Compatible(header,pid)) {
        if(header)UnmapViewOfFile(header);
        CloseHandle(mapping);CloseHandle(game);return 4;
    }
    ComPtr<IDXGIFactory1> factory;if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return 5;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;ComPtr<ID3D11Texture2D> shared,pair;
    ComPtr<IDXGIKeyedMutex> keyed;LONG generation=0;UINT height=0;bool fatal=false;
    NativeBridge::SetTrackingChannel(header);
    bool haveFrame=false;bool lastSwap=false;
    const HostFailureLog::Reporter exits{pid};
    while(WaitForSingleObject(game,0)==WAIT_TIMEOUT&&!fatal) {
        LONG next=header->generation;MemoryBarrier();
        if(next && next!=generation) {
            // The preview worker can still be publishing into the old generation.
            Transport::Header desc{};memcpy(&desc,header,offsetof(Transport::Header,frameId));MemoryBarrier();
            if(header->generation!=next)continue;
            haveFrame=false;NativeBridge::Shutdown();keyed.Reset();shared.Reset();pair.Reset();ctx.Reset();dev.Reset();
            ComPtr<IDXGIAdapter1> selected;
            for(UINT i=0;;i++) {
                ComPtr<IDXGIAdapter1> a;if(factory->EnumAdapters1(i,&a)==DXGI_ERROR_NOT_FOUND)break;
                DXGI_ADAPTER_DESC1 ad{};if(a&&SUCCEEDED(a->GetDesc1(&ad))&&!memcmp(&ad.AdapterLuid,&desc.adapter,sizeof(LUID))){selected=a;break;}
            }
            if(!selected){exits.record(next,HostFailureLog::Adapter);break;}
            D3D_FEATURE_LEVEL fl;
            HRESULT result=D3D11CreateDevice(selected.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,&fl,&ctx);
            if(FAILED(result)){exits.record(next,HostFailureLog::Device,result);break;}
            result=dev->OpenSharedResource(reinterpret_cast<HANDLE>(uintptr_t(desc.sharedHandle)),IID_PPV_ARGS(&shared));
            if(FAILED(result)){exits.record(next,HostFailureLog::Shared,result);break;}
            result=shared.As(&keyed);
            if(FAILED(result)){exits.record(next,HostFailureLog::Mutex,result);break;}
            D3D11_TEXTURE2D_DESC td{};shared->GetDesc(&td);
            if(td.Width!=desc.width||td.Height!=desc.height*2||td.Format!=desc.format||!NativeBridge::ValidatePair(td,desc.height)){
                exits.record(next,HostFailureLog::Layout);break;
            }
            td.MiscFlags=0;result=dev->CreateTexture2D(&td,nullptr,&pair);
            if(FAILED(result)){exits.record(next,HostFailureLog::Texture,result);break;}
            height=desc.height;generation=next;
        }
        if(!keyed){
            // After an abandoned picture, keep showing the last copy at the
            // normal wait cadence until the game publishes a new generation.
            if(haveFrame){Sleep(10);NativeBridge::Present(nullptr,pair.Get(),height,lastSwap);}
            else Sleep(2);
            continue;
        }
        const auto timingStart=FrameTiming::mark();
        auto& title=ApartmentTiming::input;
        if(title.watch)title.start=FrameTiming::clockTicks();
        HRESULT hr=keyed->AcquireSync(1,10);
        if(title.watch)title.acquired=FrameTiming::clockTicks();
        if(timingStart){
            FrameTiming::hostAcquire=timingStart;
            FrameTiming::hostAcquired=FrameTiming::clockTicks();
        }
        if(hr==WAIT_TIMEOUT){
            // Continue pumping XR from the last complete image if the game stalls.
            // Eligibility expires separately; stale state cannot accept edits.
            if(haveFrame)NativeBridge::Present(nullptr,pair.Get(),height,lastSwap);
            continue;
        }
        if(hr==WAIT_ABANDONED){
            // The game dropped this picture while still holding it (its ReleaseSync
            // failed). It keeps the channel and rebuilds the picture under a new
            // generation after its retry delay. Release ours and wait for that
            // instead of exiting; a game exit still ends the loop above.
            keyed.Reset();shared.Reset();
            continue;
        }
        if(hr!=S_OK){exits.record(generation,HostFailureLog::Acquire,hr);break;}
        if(header->generation!=generation){keyed->ReleaseSync(0);continue;}
        uint64_t frame=header->frameId;bool swap=header->swapEyes!=0;
        auto rendered=header->rendered;
        if(title.watch)title.offer=header->titleOffer;
        const auto captureMode=header->captureMode;
        const auto interfaceTicket=header->interfaceTicket;
        ctx->CopyResource(pair.Get(),shared.Get());ctx->Flush();
        hr=keyed->ReleaseSync(0);
        if(FAILED(hr)){exits.record(generation,HostFailureLog::Release,hr);break;}
        // Private snapshot remains stable even while producer writes the next pair.
        NativeBridge::SetSourceFrame(frame,captureMode,interfaceTicket);
        NativeBridge::SetRenderInfo(rendered);
        haveFrame=true;lastSwap=swap;NativeBridge::Present(nullptr,pair.Get(),height,swap);
    }
    NativeBridge::Shutdown();NativeBridge::SetTrackingChannel(nullptr);UnmapViewOfFile(header);CloseHandle(mapping);CloseHandle(game);return 0;
}
