#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdint>
#include <initializer_list>

// PCLetterbox is a black frame outside the original 1280 x 720 picture.
// Use only the constants of the draw that the engine has just bound. The
// primitive's index count alone also matches ordinary menu artwork.
namespace MenuBorder {
inline bool Eligible(bool enabled, unsigned reasons) {
    return enabled && reasons == 32u; // NsGameMenu alone
}
struct Shaders { uint32_t vs, ps; };

// EngineShaderTrace shadow slot 4, counted in float4 rows. Test the cheap
// fields first. Only the candidate needs shader identification (no cache
// of engine addresses that can be reused after a UI rebuild).
template<class Identify>
bool Match(const float* c, unsigned rows, Identify identify) {
    if(!c || rows < 5) return false;
    constexpr float scale = 2.09241f;
    auto nearValue=[](float x,float expected) {
        return std::isfinite(x) && std::abs(x-expected)<0.0001f;
    };
    if(!nearValue(c[0],scale) || !nearValue(c[5],scale)) return false;
    for(unsigned i : {1u,2u,3u,4u,6u,7u,16u,17u,18u})
        if(!nearValue(c[i],0.f)) return false;
    if(!nearValue(c[19],1.f)) return false;
    const auto shaders=identify();
    return shaders.vs==0x44E5EEB5u && shaders.ps==0x9CB44B83u;
}

// Render thread, scoped to a single UI submission. No changes to the game's
// own buffers, shader objects, render targets or depth/stencil state.
class ColorMask {
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    Microsoft::WRL::ComPtr<ID3D11BlendState> masked, original;
    float factors[4]{};
    UINT samples{};
    bool applied{};
public:
    ID3D11DeviceContext* TraceContext() const {return context.Get();}
    void SetDevice(ID3D11Device* device) {
        Restore();
        context.Reset();
        masked.Reset();
        if(!device) return;
        CD3D11_BLEND_DESC desc(D3D11_DEFAULT);
        desc.RenderTarget[0].RenderTargetWriteMask=0; // IndependentBlendEnable is false
        if(SUCCEEDED(device->CreateBlendState(&desc,&masked)))
            device->GetImmediateContext(&context);
    }
    bool Apply() {
        if(!context || !masked || applied) return false;
        context->OMGetBlendState(&original,factors,&samples);
        context->OMSetBlendState(masked.Get(),factors,samples);
        applied=true;
        return true;
    }
    void Restore() {
        if(!applied) return;
        context->OMSetBlendState(original.Get(),factors,samples);
        original.Reset();
        applied=false;
    }
};
}
