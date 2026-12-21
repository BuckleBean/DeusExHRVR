#pragma once
#include "ApartmentRenderer.h"
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <future>

namespace Apartment {
// Keep all XR calls, immediate context access and ownership changes on the
// frame thread. The worker owns only the device and private scene resources.
struct Room {
    XrSwapchain chain{};
    std::vector<XrSwapchainImageD3D11KHR> images;
    std::unique_ptr<Renderer> renderer;
    std::future<std::unique_ptr<Renderer>> pending;
    XrCompositionLayerProjection layer{};
    XrCompositionLayerProjectionView views[2]{};
    DXGI_FORMAT format{};
    Transport::Pose tv{};
    bool active{},enabled{},failed{},placed{};
    uint64_t lastTitle{},nextRead{};
    XrTime resetAt{};
    using Logger=void(*)(const char*,...);

    void release(){
        images.clear();
        if(chain)xrDestroySwapchain(chain);
        chain=XR_NULL_HANDLE;renderer.reset();
    }
    void reset(){
        if(pending.valid())pending.wait();
        pending={};release();
        active=enabled=failed=placed=false;lastTitle=nextRead=0;resetAt=0;
    }
    void fallback(Logger log,const char* why){
        active=placed=false;failed=true;
        log("Main menu apartment unavailable (%s), using regular screen",why);
    }
    void start(XrInstance instance,XrSystemId system,XrSession session,ID3D11Device* device,
               const std::wstring& game=L""){
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        require(XR_SUCCEEDED(xrGetSystemProperties(instance,system,&props))&&
                props.graphicsProperties.maxLayerCount>=4&&
                props.graphicsProperties.maxSwapchainImageWidth>=Renderer::resolution&&
                props.graphicsProperties.maxSwapchainImageHeight>=Renderer::resolution,"layer or size limit");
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
        pending=std::async(std::launch::async,[dev=ComPtr<ID3D11Device>(device),target,game](){
            return std::make_unique<Renderer>(dev.Get(),game,target);
        });
    }
    void finish(XrSession session){
        renderer=pending.get();
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT|XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=format;ci.sampleCount=ci.faceCount=ci.mipCount=1;
        ci.width=ci.height=Renderer::resolution;ci.arraySize=2;
        require(XR_SUCCEEDED(xrCreateSwapchain(session,&ci,&chain)),"room swapchain");
        uint32_t n{};
        require(XR_SUCCEEDED(xrEnumerateSwapchainImages(chain,0,&n,nullptr))&&n&&n<=16,"image count");
        images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        require(XR_SUCCEEDED(xrEnumerateSwapchainImages(chain,n,&n,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()))),"room images");
    }
    void prepare(const Transport::RenderInfo& pair,const Transport::Tracking& t,bool recenter,
                 XrInstance instance,XrSystemId system,XrSession session,ID3D11Device* device,Logger log){
        active=false;
        const bool requested=title(pair);
        if(requested&&t.tick>=nextRead){
            wchar_t ini[MAX_PATH]{};
            DWORD n=GetFullPathNameW(L"DeusExHRVR.ini",MAX_PATH,ini,nullptr);
            enabled=n&&n<MAX_PATH&&GetPrivateProfileIntW(L"VR",L"MainMenuApartment",1,ini)!=0;
            nextRead=t.tick+500;
            if(!enabled)failed=false;
        }
        const bool ready=pending.valid()&&pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
        if(!requested||!enabled||failed){
            placed=false;resetAt=0;
            if(!requested)nextRead=0;
            // Do not block a transition on an unfinished read. Drop the
            // completed allocation if its title picture has already left.
            if(ready)pending={};
            if((renderer||chain)&&(!enabled||failed||t.tick-lastTitle>1000))release();
            return;
        }
        lastTitle=t.tick;
        try{
            if(!renderer&&!pending.valid())start(instance,system,session,device);
            if(ready){
                finish(session);
                log("Main menu apartment ready, stereo %u, TV 7 ft",Renderer::resolution);
            }
            // Place the live menu immediately, so finishing the load never
            // shifts the TV or the pointer under a held trigger.
            if(recenter||(resetAt&&XrTime(t.displayTime)>=resetAt)){placed=false;resetAt=0;}
            if(!placed&&t.valid){tv=place(t.head);placed=true;}
            active=placed;
        }catch(const char* why){fallback(log,why);}
        catch(...){fallback(log,"scene load");}
    }
    const XrCompositionLayerBaseHeader* draw(ID3D11DeviceContext* ctx,XrSpace space,
                                              const Transport::Tracking& t,Logger log){
        if(!active||!renderer||!chain||!t.valid)return nullptr;
        XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};uint32_t index{};
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wait.timeout=XR_INFINITE_DURATION;
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if(XR_FAILED(xrAcquireSwapchainImage(chain,&ai,&index))||xrWaitSwapchainImage(chain,&wait)!=XR_SUCCESS){
            fallback(log,"room acquire/wait");return nullptr;
        }
        if(index>=images.size()||!images[index].texture){
            xrReleaseSwapchainImage(chain,&ri);fallback(log,"missing image");return nullptr;
        }
        for(UINT i=0;i<2;++i){
            const auto& eye=t.eyes[i];
            renderer->draw(ctx,camera(tv,eye),images[index].texture,i);
            auto& v=views[i];v={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
            std::memcpy(&v.pose,&eye.pose,sizeof(v.pose));v.fov={eye.left,eye.right,eye.up,eye.down};
            v.subImage.swapchain=chain;v.subImage.imageArrayIndex=i;
            v.subImage.imageRect={{0,0},{Renderer::resolution,Renderer::resolution}};
        }
        ctx->Flush();
        if(XR_FAILED(xrReleaseSwapchainImage(chain,&ri))){fallback(log,"room release");return nullptr;}
        layer={XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;layer.viewCount=2;layer.views=views;
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
    }
};
}
