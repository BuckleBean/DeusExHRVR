#pragma once
#include "ApartmentQuality.h"
#include "ApartmentTiming.h"
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <future>

namespace Apartment {
// XR actions and immediate context operations stay on the frame thread.
// A worker only builds private resources and records deferred commands.
struct Room {
    struct Prepared {
        std::shared_ptr<const RoomData> data;
        std::unique_ptr<QualityRenderer> enhanced;
        std::unique_ptr<Renderer> original;
        unsigned w()const{return enhanced?enhanced->w:Renderer::resolution;}
        unsigned h()const{return enhanced?enhanced->h:Renderer::resolution;}
    };
    XrSwapchain chain{};
    std::vector<XrSwapchainImageD3D11KHR> images;
    std::unique_ptr<Prepared> renderer;
    std::shared_ptr<const RoomData> cache;
    std::future<std::unique_ptr<Prepared>> pending;
    XrCompositionLayerProjection layer{};
    XrCompositionLayerProjectionView views[2]{};
    DXGI_FORMAT format{};
    Visit visit;
    bool active{},enabled{},failed{},quality{true},basic{},discard{},warming{};
    bool gameOverEnabled{},nightFailed{};
    uint32_t eyeW{},eyeH{};
    ApartmentSettings::Values graphics{};
    bool cullReflections{true},dim{true},optimize{true};
    uint64_t lastVisit{},nextRead{},warmUntil{};
    XrTime resetAt{};
    using Logger=void(*)(const char*,...);

    void release(){
        images.clear();
        if(chain)xrDestroySwapchain(chain);
        chain=XR_NULL_HANDLE;renderer.reset();
    }
    void reset(){
        if(pending.valid())pending.wait();
        pending={};release();cache.reset();
        active=enabled=failed=basic=discard=warming=gameOverEnabled=nightFailed=false;
        visit.clear();
        quality=true;lastVisit=nextRead=warmUntil=0;resetAt=0;eyeW=eyeH=0;graphics={};cullReflections=dim=optimize=true;
    }
    void fallback(Logger log,const char* why,bool death=false){
        active=warming=false;
        if(death||visit.night>0){
            nightFailed=true;
            release();
            log("Game Over apartment unavailable (%s), using regular screen",why);
        }else{
            failed=true;
            log("Main menu apartment unavailable (%s), using regular screen",why);
        }
        visit.clear();
    }
    void settings(){
        wchar_t ini[MAX_PATH]{};
        DWORD n=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,ini,nullptr);
        bool on=n&&n<MAX_PATH&&GetPrivateProfileIntW(L"VR",L"MainMenuApartment",1,ini)!=0;
        const auto next=on?ApartmentSettings::Read(ini):ApartmentSettings::Values{};
        const bool high=next.available();
        const bool atNight=high&&GetPrivateProfileIntW(L"VR",L"GameOverApartment",1,ini)!=0;
        if(gameOverEnabled!=atNight){
            if(visit.night>0)visit.clear();
            gameOverEnabled=atNight;nightFailed=false;
        }
        const bool fast=high&&GetPrivateProfileIntW(L"VR",L"MainMenuApartmentOptimize",1,ini)!=0;
        cullReflections=!high||GetPrivateProfileIntW(L"VR",L"MainMenuApartmentCullReflections",1,ini)!=0;
        dim=high&&GetPrivateProfileIntW(L"VR",L"MainMenuApartmentDim",1,ini)!=0;
        // Lighting is updated with each eye's camera. Keep the room, its
        // pending preload, and the TV pose intact on a lighting-only change.
        if(on!=enabled||high!=quality||fast!=optimize||next.percent!=graphics.percent||next.samples!=graphics.samples){
            // Never wait on, or publish, an obsolete job after a live change.
            discard=pending.valid();release();
            if(!high||fast!=optimize)cache.reset();
            optimize=fast;
            enabled=on;quality=high;basic=failed=nightFailed=false;
            if(visit.night>0)visit.clear();
            visit.waiting=false;visit.fadeStart=0;
            if(!high)warming=false;
        }
        graphics=next;
    }
    void start(XrInstance instance,XrSystemId system,XrSession session,ID3D11Device* device,
               const std::wstring& game=L""){
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        require(XR_SUCCEEDED(xrGetSystemProperties(instance,system,&props))&&
                props.graphicsProperties.maxLayerCount>=4,"layer limit");
        auto w=std::min(graphics.dimension(eyeW),props.graphicsProperties.maxSwapchainImageWidth);
        auto h=std::min(graphics.dimension(eyeH),props.graphicsProperties.maxSwapchainImageHeight);
        bool high=quality&&!basic&&w&&h;
        require(high||(props.graphicsProperties.maxSwapchainImageWidth>=Renderer::resolution&&
                props.graphicsProperties.maxSwapchainImageHeight>=Renderer::resolution),"room size");
        uint32_t n{};
        require(XR_SUCCEEDED(xrEnumerateSwapchainFormats(session,0,&n,nullptr))&&n&&n<1024,"formats");
        std::vector<int64_t> formats(n);
        require(XR_SUCCEEDED(xrEnumerateSwapchainFormats(session,n,&n,formats.data())),"formats");
        auto supported=[&](DXGI_FORMAT f){return std::find(formats.begin(),formats.end(),int64_t(f))!=formats.end();};
        format=supported(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)?DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        require(supported(format),"sRGB swapchain");
        auto target=format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_B8G8R8A8_UNORM;
        require(device->GetFeatureLevel()>=D3D_FEATURE_LEVEL_11_0&&
                !(device->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED),"graphics device");
        pending=std::async(std::launch::async,[dev=ComPtr<ID3D11Device>(device),target,game,high,w,h,samples=graphics.samples,data=cache,fast=optimize](){
            auto job=std::make_unique<Prepared>();
            if(high){
                job->data=data?data:std::make_shared<RoomData>(game,fast);
                job->enhanced=std::make_unique<QualityRenderer>(dev.Get(),*job->data,target,w,h,samples);
            }else job->original=std::make_unique<Renderer>(dev.Get(),game,target);
            return job;
        });
    }
    void preload(XrInstance instance,XrSystemId system,XrSession session,ID3D11Device* device,
                 uint32_t w,uint32_t h,Logger log,const std::wstring& game=L""){
        eyeW=w;eyeH=h;
        settings();
        if(!quality||!enabled)return;
        try{
            start(instance,system,session,device,game);
            warming=true;warmUntil=GetTickCount64()+60000;
        }catch(...){
            // A runtime may not be ready for a layer query until the first frame.
            log("Main menu apartment preload unavailable, retrying at title");
        }
    }
    void finish(XrSession session,ID3D11Device* device){
        renderer=pending.get();
        if(renderer->enhanced)cache=renderer->data;
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT|XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=format;ci.sampleCount=ci.faceCount=ci.mipCount=1;
        ci.width=renderer->w();ci.height=renderer->h();ci.arraySize=2;
        require(XR_SUCCEEDED(xrCreateSwapchain(session,&ci,&chain)),"room swapchain");
        uint32_t n{};
        require(XR_SUCCEEDED(xrEnumerateSwapchainImages(chain,0,&n,nullptr))&&n&&n<=16,"image count");
        images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        require(XR_SUCCEEDED(xrEnumerateSwapchainImages(chain,n,&n,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()))),"room images");
        if(renderer->enhanced){
            ComPtr<ID3D11DeviceContext> ctx;
            device->GetImmediateContext(&ctx);
            renderer->enhanced->prepare(ctx.Get());
        }
    }
    void prepare(const Transport::RenderInfo& pair,const Transport::Tracking& t,bool recenter,
                 XrInstance instance,XrSystemId system,XrSession session,ID3D11Device* device,Logger log){
        active=false;
        const bool main=title(pair),death=gameOver(pair);
        if((main||death||warming)&&t.tick>=nextRead){
            settings();nextRead=t.tick+500;
        }
        const bool requested=main||(death&&gameOverEnabled&&!nightFailed&&!basic&&eyeW&&eyeH);
        const bool reset=recenter||(resetAt&&XrTime(t.displayTime)>=resetAt);
        if(reset)resetAt=0;
        bool ready=pending.valid()&&pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
        if(discard&&ready){pending={};discard=ready=false;}
        if(requested)warming=false;
        else{
            visit.leave(pair,t,reset||resetAt!=0);
            if(warming&&(pair.mode==1||pair.eyeMask||t.tick>=warmUntil))warming=false;
            if(!warming&&!death)nextRead=0;
        }
        if((!requested&&!warming)||!enabled||failed){
            if(!enabled||failed){visit.clear();resetAt=0;cache.reset();}
            if(ready)pending={};
            if((renderer||chain)&&(!enabled||failed||t.tick-lastVisit>1000))release();
            return;
        }
        try{
            if(requested){
                lastVisit=t.tick;
                if(!renderer&&!pending.valid())start(instance,system,session,device);
            }
            if(ready&&pending.valid()){
                try{
                    finish(session,device);
                    log("Main menu apartment ready, stereo %ux%u, %ux MSAA, TV 7 ft (%s)",
                        renderer->w(),renderer->h(),renderer->enhanced?renderer->enhanced->sampleCount:1u,
                        warming?"preloaded":visit.waiting?"late":death?"at Game Over":"at title");
                    if(renderer->enhanced&&!renderer->enhanced->night.commands){
                        nightFailed=true;
                        log("Game Over lighting unavailable, using regular screen");
                    }
                }catch(...){
                    release();cache.reset();
                    if(death||!quality||basic||!eyeW||!eyeH)throw;
                    basic=true;warming=false;
                    log("Main menu apartment high quality unavailable, retrying original room");
                }
            }
            if(!requested)return;
            if(death&&renderer&&(!renderer->enhanced||!renderer->enhanced->night.commands)){
                visit.clear();return;
            }
            // Keep TV placement and input independent of scenery readiness.
            active=visit.enter(death,t,reset);
        }catch(const char* why){fallback(log,why,death);}
        catch(...){fallback(log,"scene load",death);}
    }
    const XrCompositionLayerBaseHeader* draw(ID3D11DeviceContext* ctx,XrSpace space,
                                              const Transport::Tracking& t,Logger log,ApartmentTiming::Recorder* timer=nullptr){
        if(!active||!t.valid)return nullptr;
        const auto roomStart=timer?ApartmentTiming::now():0;
        // Only fade if a live menu actually had to be presented by itself.
        if(!renderer||!chain){visit.waiting=true;return nullptr;}
        XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};uint32_t index{};
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wait.timeout=XR_INFINITE_DURATION;
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if(XR_FAILED(xrAcquireSwapchainImage(chain,&ai,&index))||xrWaitSwapchainImage(chain,&wait)!=XR_SUCCESS){
            fallback(log,"room acquire/wait");return nullptr;
        }
        if(index>=images.size()||!images[index].texture){
            xrReleaseSwapchainImage(chain,&ri);fallback(log,"missing image");return nullptr;
        }
        auto* sample=timer&&renderer->enhanced?timer->sample:nullptr;
        if(timer)timer->row->roomWait=ApartmentTiming::us(roomStart,ApartmentTiming::now());
        if(sample)sample->mark(ctx,2);
        const float light=renderer->enhanced?visit.brightness(t.displayTime):1.f;
        for(UINT i=0;i<2;++i){
            const auto& eye=t.eyes[i];
            auto view=camera(visit.tv,eye);
            view.night=visit.night;
            if(renderer->enhanced)renderer->enhanced->draw(ctx,view,images[index].texture,i,light,cullReflections,
                graphics.rays==ApartmentSettings::raysOn,dim,sample?sample->t[3+2*i].Get():nullptr);
            else renderer->original->draw(ctx,view,images[index].texture,i);
            if(sample)sample->mark(ctx,4+2*i);
            auto& v=views[i];v={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
            std::memcpy(&v.pose,&eye.pose,sizeof(v.pose));v.fov={eye.left,eye.right,eye.up,eye.down};
            v.subImage.swapchain=chain;v.subImage.imageArrayIndex=i;
            v.subImage.imageRect={{0,0},{int32_t(renderer->w()),int32_t(renderer->h())}};
        }
        if(sample)sample->valid=true;
        ctx->Flush();
        if(XR_FAILED(xrReleaseSwapchainImage(chain,&ri))){fallback(log,"room release");return nullptr;}
        if(visit.lastDeath&&light>0)visit.nightVisible=true;
        layer={XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;layer.viewCount=2;layer.views=views;
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
    }
};
}
