#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

// Optional local cache extracted from the owner's game; no game artwork is bundled.
namespace MenuArtwork {
inline float Linear(float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);}
inline float Encoded(float c){return c<=.0031308f?c*12.92f:1.055f*std::pow(c,1.f/2.4f)-.055f;}
inline uint8_t Byte(float c){return uint8_t(std::clamp(std::lround(c*255),0l,255l));}
inline uint32_t Premultiplied(uint32_t rgb,uint8_t alpha,bool srgb){
    uint32_t out=uint32_t(alpha)<<24;
    for(unsigned shift:{0u,8u,16u}){float c=float((rgb>>shift)&255)/255;
        out|=uint32_t(Byte(srgb?Encoded(Linear(c)*alpha/255.f):c*alpha/255.f))<<shift;}
    return out;
}
struct Cursor {
    std::array<uint32_t,128*128> pixels{};bool ready{};
    bool Load(const wchar_t* path){
        ready=false;FILE* f{};if(_wfopen_s(&f,path,L"rb"))return false;
        char magic[8]{};std::array<uint32_t,128*128> candidate{};
        bool ok=fread(magic,1,8,f)==8&&memcmp(magic,"DXHRCSR1",8)==0&&
            fread(candidate.data(),4,candidate.size(),f)==candidate.size()&&fgetc(f)==EOF;
        fclose(f);if(!ok)return false;
        pixels=candidate;ready=true;return true;
    }
    // Authored movie is ~38 pixels on a 1280-wide stage; our canvas is 1600.
    // Texture padding is retained. Tip alignment (6,6) is pending headset validation.
    void Draw(uint32_t* dst,int width,int height,int tipX,int tipY,bool srgb)const{
        constexpr int size=48,hotspot=6;
        for(int y=0;y<size;++y)for(int x=0;x<size;++x){
            int dx=tipX+x-hotspot,dy=tipY+y-hotspot;if(dx<0||dy<0||dx>=width||dy>=height)continue;
            uint32_t src=pixels[(y*128/size)*128+x*128/size];float a=float(src>>24)/255;if(!a)continue;
            auto& d=dst[dy*width+dx];uint32_t out=uint32_t(Byte(a+float(d>>24)/255*(1-a)))<<24;
            for(unsigned shift:{0u,8u,16u}){
                float s=float((src>>shift)&255)/255,b=float((d>>shift)&255)/255;
                float c=srgb?Encoded(Linear(s)*a+Linear(b)*(1-a)):s*a+b*(1-a);
                out|=uint32_t(Byte(c))<<shift;
            }d=out;
        }
    }
};
}
