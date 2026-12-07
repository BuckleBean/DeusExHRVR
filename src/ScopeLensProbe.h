#pragma once
// Lens scope, step 1 probe (December 6, 2026). DEV only, off by default:
// [VR] ScopeLensProbe=1. While the immersive scope is up, the game replays each
// recorded scene one extra time before the left eye, and this file keeps what
// that extra replay drew and how long it took. Nothing is shown in the headset.
//   ScopeLensProbeLog=1 (default 1, only with the probe): DeusExHRVR-scope-lens-probe.log,
//     GPU time of the extra replays and of the left eye's own replays, at most 1,500 lines.
//   ScopeLensProbeImages=1 (default 1, only with the probe): on the 45th scoped frame of
//     the first two scope entries, saves what the extra replay of each scene drew as
//     DeusExHRVR-scope-lens-probe-<capture>-<scene>.bmp (quarter size), plus the left
//     eye's own picture of the last scene (...-eye.bmp) to compare. The frame that saves
//     them stalls briefly.
// The pure parts (texel conversion, the BMP layout, the timing sums) are checked
// offline in tools/ScopeLensProbeChecks.cpp.
#include <windows.h>
#include <d3d11.h>
#include <dxgiformat.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>

namespace ScopeLensProbe {

inline float Half(uint16_t h) {
    const uint32_t sign=(h>>15)&1u,exp=(h>>10)&31u,man=h&1023u;
    float v;
    if(exp==0)v=std::ldexp(float(man),-24);
    else if(exp==31)v=man?NAN:INFINITY;
    else v=std::ldexp(float(man|1024u),int(exp)-25);
    return sign?-v:v;
}
// An unsigned small float with a 5-bit exponent (bias 15), as in R11G11B10_FLOAT.
inline float SmallFloat(uint32_t bits,unsigned mantissaBits) {
    const uint32_t man=bits&((1u<<mantissaBits)-1u),exp=(bits>>mantissaBits)&31u;
    if(exp==0)return std::ldexp(float(man),-14-int(mantissaBits));
    if(exp==31)return man?NAN:INFINITY;
    return std::ldexp(float(man|(1u<<mantissaBits)),int(exp)-15-int(mantissaBits));
}

inline unsigned BytesPerTexel(DXGI_FORMAT f) {
    switch(f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8X8_TYPELESS: case DXGI_FORMAT_B8G8R8X8_UNORM: case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R11G11B10_FLOAT:
        return 4;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: case DXGI_FORMAT_R16G16B16A16_FLOAT:
        return 8;
    default: return 0;
    }
}

inline uint8_t Unit(float v,bool linear) {
    if(!(v>0))return 0; // also NaN
    if(v>=1)return 255;
    if(linear)v=std::pow(v,1.f/2.2f); // HDR targets hold linear light; only for viewing
    return uint8_t(v*255.f+.5f);
}

// One texel of a supported format to blue, green, red. False for formats it doesn't know.
inline bool ToBgr(DXGI_FORMAT f,const uint8_t* t,uint8_t bgr[3]) {
    switch(f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        bgr[0]=t[2];bgr[1]=t[1];bgr[2]=t[0];return true;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8X8_TYPELESS: case DXGI_FORMAT_B8G8R8X8_UNORM: case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
        bgr[0]=t[0];bgr[1]=t[1];bgr[2]=t[2];return true;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM: {
        uint32_t v;memcpy(&v,t,4);
        bgr[2]=uint8_t(((v&1023u)*255u+511u)/1023u);bgr[1]=uint8_t((((v>>10)&1023u)*255u+511u)/1023u);
        bgr[0]=uint8_t((((v>>20)&1023u)*255u+511u)/1023u);return true;
    }
    case DXGI_FORMAT_R11G11B10_FLOAT: {
        uint32_t v;memcpy(&v,t,4);
        bgr[2]=Unit(SmallFloat(v&2047u,6),true);bgr[1]=Unit(SmallFloat((v>>11)&2047u,6),true);
        bgr[0]=Unit(SmallFloat(v>>22,5),true);return true;
    }
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: case DXGI_FORMAT_R16G16B16A16_FLOAT: {
        uint16_t c[3];memcpy(c,t,6);
        bgr[2]=Unit(Half(c[0]),true);bgr[1]=Unit(Half(c[1]),true);bgr[0]=Unit(Half(c[2]),true);return true;
    }
    default: return false;
    }
}

// A 24-bit bottom-up BMP of every step-th texel. Empty if the format is unknown.
inline std::vector<uint8_t> Bmp(DXGI_FORMAT f,const uint8_t* data,uint32_t rowPitch,uint32_t width,uint32_t height,uint32_t step) {
    const unsigned bpp=BytesPerTexel(f);
    if(!bpp||!data||!width||!height||!step)return {};
    const uint32_t w=(width+step-1)/step,h=(height+step-1)/step,row=(w*3+3)&~3u;
    std::vector<uint8_t> out(54+size_t(row)*h,0);
    auto put32=[&](size_t at,uint32_t v){memcpy(&out[at],&v,4);};
    auto put16=[&](size_t at,uint16_t v){memcpy(&out[at],&v,2);};
    out[0]='B';out[1]='M';put32(2,uint32_t(out.size()));put32(10,54);
    put32(14,40);put32(18,w);put32(22,h);put16(26,1);put16(28,24);put32(34,uint32_t(row)*h);
    for(uint32_t y=0;y<h;y++) {
        const uint8_t* src=data+size_t(y*step)*rowPitch;
        uint8_t* dst=&out[54+size_t(h-1-y)*row];
        for(uint32_t x=0;x<w;x++)if(!ToBgr(f,src+size_t(x*step)*bpp,dst+x*3))return {};
    }
    return out;
}

// GPU time sums for one frame, from timestamp pairs in ticks of the given frequency.
struct Sums {double scopeMs{},eyeMs{};unsigned scopes{},eyes{};};
inline double Ms(uint64_t begin,uint64_t end,uint64_t frequency) {
    return frequency&&end>=begin?double(end-begin)*1000.0/double(frequency):0.0;
}

#if defined(_M_IX86) || defined(_M_X64)
// The runtime side: render thread only. Uses the game's own device context.
class Runtime {
public:
    static constexpr unsigned Slots=4,MaxScenes=32;
    // A new frame of scoped replays. Reads the slot written four frames ago.
    void BeginFrame(ID3D11DeviceContext* context,uint64_t frame,FILE* log) {
        if(context!=ctx){Release();ctx=context;ctx->GetDevice(&device);}
        if(!device)return;
        if(open){ctx->End(slots[current].disjoint);open=false;slots[current].pending=true;}
        current=(current+1)%Slots;
        Read(slots[current],log);
        auto& s=slots[current];
        if(!s.disjoint) {
            D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT,0};if(FAILED(device->CreateQuery(&d,&s.disjoint)))return;
            d.Query=D3D11_QUERY_TIMESTAMP;
            for(auto& p:s.scope)for(auto& q:p)if(FAILED(device->CreateQuery(&d,&q)))return;
            for(auto& p:s.eye)for(auto& q:p)if(FAILED(device->CreateQuery(&d,&q)))return;
        }
        s.frame=frame;s.scenes=0;s.pending=false;ctx->Begin(s.disjoint);open=true;
    }
    // Timestamps around the extra replay (scope) or the left eye's own replay of one scene.
    void Mark(bool scope,unsigned scene,bool end) {
        if(!open||scene>=MaxScenes)return;
        auto& s=slots[current];auto q=(scope?s.scope:s.eye)[scene][end?1:0];
        if(q)ctx->End(q);
        if(end)s.scenes=std::max(s.scenes,scene+1);
    }
    // Gives Save a device without starting the probe's timing (lens markings pictures).
    void Attach(ID3D11DeviceContext* context){if(context&&context!=ctx){Release();ctx=context;ctx->GetDevice(&device);}}
    // Saves what the given texture holds now. Stalls until the GPU has drawn it.
    bool Save(ID3D11Resource* resource,const char* path,FILE* log) {
        if(!device||!resource)return false;
        ID3D11Texture2D* texture{};if(FAILED(resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture))))return false;
        D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
        ID3D11Resource* source=texture;ID3D11Texture2D* resolved{};
        bool ok=false;
        if(d.SampleDesc.Count>1) {
            D3D11_TEXTURE2D_DESC r=d;r.SampleDesc={1,0};r.BindFlags=0;r.MiscFlags=0;r.Usage=D3D11_USAGE_DEFAULT;r.CPUAccessFlags=0;
            DXGI_FORMAT resolveFormat=d.Format;
            if(resolveFormat==DXGI_FORMAT_R8G8B8A8_TYPELESS)resolveFormat=DXGI_FORMAT_R8G8B8A8_UNORM;
            if(resolveFormat==DXGI_FORMAT_B8G8R8A8_TYPELESS)resolveFormat=DXGI_FORMAT_B8G8R8A8_UNORM;
            if(resolveFormat==DXGI_FORMAT_R16G16B16A16_TYPELESS)resolveFormat=DXGI_FORMAT_R16G16B16A16_FLOAT;
            if(SUCCEEDED(device->CreateTexture2D(&r,nullptr,&resolved))){ctx->ResolveSubresource(resolved,0,texture,0,resolveFormat);source=resolved;}
            else source=nullptr;
        }
        D3D11_TEXTURE2D_DESC s=d;s.SampleDesc={1,0};s.BindFlags=0;s.MiscFlags=0;s.Usage=D3D11_USAGE_STAGING;s.CPUAccessFlags=D3D11_CPU_ACCESS_READ;s.MipLevels=1;s.ArraySize=1;
        ID3D11Texture2D* staging{};
        if(source && (d.MipLevels==1&&d.ArraySize==1?SUCCEEDED(device->CreateTexture2D(&s,nullptr,&staging)):false)) {
            ctx->CopyResource(staging,source);
            D3D11_MAPPED_SUBRESOURCE m{};
            if(SUCCEEDED(ctx->Map(staging,0,D3D11_MAP_READ,0,&m))) {
                auto bmp=Bmp(d.Format,static_cast<const uint8_t*>(m.pData),m.RowPitch,d.Width,d.Height,4);
                ctx->Unmap(staging,0);
                FILE* f{};
                if(!bmp.empty() && !fopen_s(&f,path,"wb")&&f){ok=fwrite(bmp.data(),1,bmp.size(),f)==bmp.size();fclose(f);}
            }
        }
        if(log)fprintf(log,"image %s ok=%d width=%u height=%u format=%d samples=%u mips=%u array=%u\n",path,int(ok),d.Width,d.Height,int(d.Format),d.SampleDesc.Count,d.MipLevels,d.ArraySize);
        if(staging)staging->Release();
        if(resolved)resolved->Release();
        texture->Release();
        return ok;
    }
    ~Runtime(){Release();}
private:
    struct Slot {
        ID3D11Query* disjoint{};ID3D11Query* scope[MaxScenes][2]{};ID3D11Query* eye[MaxScenes][2]{};
        uint64_t frame{};unsigned scenes{};bool pending{};
    };
    void Read(Slot& s,FILE* log) {
        if(!s.pending)return;
        s.pending=false;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
        if(ctx->GetData(s.disjoint,&dj,sizeof(dj),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK){if(log)fprintf(log,"frame=%llu timing not ready, skipped\n",s.frame);return;}
        if(dj.Disjoint){if(log)fprintf(log,"frame=%llu timing disjoint, skipped\n",s.frame);return;}
        Sums sum{};
        char detail[MaxScenes*24]{};size_t used=0;
        for(unsigned i=0;i<s.scenes;i++) {
            uint64_t t[4]{};bool got[4]{};
            ID3D11Query* q[4]={s.scope[i][0],s.scope[i][1],s.eye[i][0],s.eye[i][1]};
            for(int k=0;k<4;k++)got[k]=q[k]&&ctx->GetData(q[k],&t[k],sizeof(t[k]),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK;
            double a=got[0]&&got[1]?Ms(t[0],t[1],dj.Frequency):-1,b=got[2]&&got[3]?Ms(t[2],t[3],dj.Frequency):-1;
            if(a>=0){sum.scopeMs+=a;++sum.scopes;}
            if(b>=0){sum.eyeMs+=b;++sum.eyes;}
            if(used<sizeof(detail)-24)used+=size_t(snprintf(detail+used,sizeof(detail)-used," %u:%.3f/%.3f",i,a,b));
        }
        if(log)fprintf(log,"frame=%llu scenes=%u extraReplayMs=%.3f leftEyeReplayMs=%.3f (scene:extra/leftEye%s)\n",
            s.frame,s.scenes,sum.scopeMs,sum.eyeMs,detail);
    }
    void Release() {
        for(auto& s:slots) {
            if(s.disjoint){s.disjoint->Release();s.disjoint=nullptr;}
            for(auto& p:s.scope)for(auto& q:p)if(q){q->Release();q=nullptr;}
            for(auto& p:s.eye)for(auto& q:p)if(q){q->Release();q=nullptr;}
            s.pending=false;
        }
        if(device){device->Release();device=nullptr;}
        ctx=nullptr;open=false;
    }
    ID3D11DeviceContext* ctx{};ID3D11Device* device{};
    Slot slots[Slots]{};unsigned current{};bool open{};
};
#endif
} // namespace ScopeLensProbe
