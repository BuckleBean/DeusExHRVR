// Offline checks for the lens scope probe's pure parts (ScopeLensProbe.h): the
// half and small-float decoders, each picture format's texel to blue/green/red,
// the quarter-size BMP layout, and the GPU-time arithmetic. No game, no GPU.
#include "ScopeLensProbe.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace {
void Check(bool ok,const char* why){if(!ok){std::printf("FAIL %s\n",why);std::exit(1);}std::printf("PASS %s\n",why);}
bool Near(double a,double b,double e){return std::fabs(a-b)<=e;}
uint32_t U32(const std::vector<uint8_t>& v,size_t at){uint32_t x;memcpy(&x,&v[at],4);return x;}
uint16_t U16(const std::vector<uint8_t>& v,size_t at){uint16_t x;memcpy(&x,&v[at],2);return x;}
}

int main() {
    using namespace ScopeLensProbe;
    // 1. Number decoders.
    Check(Half(0x3c00)==1.f && Half(0x3800)==.5f && Half(0xc000)==-2.f && Half(0)==0.f,"half: 1, 0.5, -2, 0");
    Check(Half(0x0001)==std::ldexp(1.f,-24) && std::isinf(Half(0x7c00)) && std::isnan(Half(0x7e00)),"half: smallest subnormal, infinity, NaN");
    Check(SmallFloat(15u<<6,6)==1.f && SmallFloat(15u<<5,5)==1.f && SmallFloat((14u<<6)|32u,6)==.75f,"11- and 10-bit floats: 1 and 0.75");
    Check(SmallFloat(1,6)==std::ldexp(1.f,-20) && std::isinf(SmallFloat(31u<<5,5)),"small float: subnormal and infinity");
    // 2. Texels to blue, green, red.
    uint8_t bgr[3];
    const uint8_t rgba[4]={10,20,30,40};
    Check(ToBgr(DXGI_FORMAT_R8G8B8A8_UNORM,rgba,bgr)&&bgr[0]==30&&bgr[1]==20&&bgr[2]==10,"RGBA8 swaps red and blue");
    Check(ToBgr(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,rgba,bgr)&&bgr[0]==30,"RGBA8 sRGB kept as stored");
    Check(ToBgr(DXGI_FORMAT_B8G8R8A8_UNORM,rgba,bgr)&&bgr[0]==10&&bgr[1]==20&&bgr[2]==30,"BGRA8 kept in order");
    {
        const uint32_t v=1023u|(0u<<10)|(512u<<20)|(3u<<30);uint8_t t[4];memcpy(t,&v,4);
        Check(ToBgr(DXGI_FORMAT_R10G10B10A2_UNORM,t,bgr)&&bgr[2]==255&&bgr[1]==0&&bgr[0]==128,"10-bit: red full, green none, blue half");
    }
    {
        const uint16_t h[4]={0x3c00,0x0000,0x3800,0x3c00};uint8_t t[8];memcpy(t,h,8);
        Check(ToBgr(DXGI_FORMAT_R16G16B16A16_FLOAT,t,bgr)&&bgr[2]==255&&bgr[1]==0&&bgr[0]==uint8_t(std::pow(.5f,1/2.2f)*255+.5f),"half-float HDR: clamped, viewing gamma");
        const uint16_t big[4]={0x4800,0xbc00,0x7e00,0};memcpy(t,big,8);
        Check(ToBgr(DXGI_FORMAT_R16G16B16A16_FLOAT,t,bgr)&&bgr[2]==255&&bgr[1]==0&&bgr[0]==0,"half-float: above 1, negative and NaN stay in range");
    }
    {
        const uint32_t v=(15u<<6)|((14u<<6)<<11)|(0u<<22);uint8_t t[4];memcpy(t,&v,4);
        Check(ToBgr(DXGI_FORMAT_R11G11B10_FLOAT,t,bgr)&&bgr[2]==255&&bgr[1]==uint8_t(std::pow(.5f,1/2.2f)*255+.5f)&&bgr[0]==0,"R11G11B10: 1, 0.5, 0");
    }
    Check(!ToBgr(DXGI_FORMAT_R32_FLOAT,rgba,bgr) && BytesPerTexel(DXGI_FORMAT_R32_FLOAT)==0,"unknown format refused");
    Check(BytesPerTexel(DXGI_FORMAT_R16G16B16A16_FLOAT)==8 && BytesPerTexel(DXGI_FORMAT_B8G8R8X8_UNORM)==4,"texel sizes");
    // 3. BMP: 5x3 RGBA8 with row padding in the source, every 2nd texel -> 3x2.
    {
        const uint32_t w=5,h=3,pitch=24;
        std::vector<uint8_t> src(size_t(pitch)*h,0xee);
        for(uint32_t y=0;y<h;y++)for(uint32_t x=0;x<w;x++){uint8_t* t=&src[y*pitch+x*4];t[0]=uint8_t(x*10);t[1]=uint8_t(y*10);t[2]=uint8_t(100+x+y);t[3]=255;}
        auto b=Bmp(DXGI_FORMAT_R8G8B8A8_UNORM,src.data(),pitch,w,h,2);
        Check(b.size()==54+12*2 && b[0]=='B' && b[1]=='M' && U32(b,2)==b.size() && U32(b,10)==54,"BMP size and file header");
        Check(U32(b,14)==40 && U32(b,18)==3 && U32(b,22)==2 && U16(b,26)==1 && U16(b,28)==24 && U32(b,34)==24,"BMP info header: 3x2, 24-bit, padded rows");
        // A BMP stores the picture's bottom row first: source row 2, then source row 0.
        const uint8_t* bottom=&b[54];const uint8_t* top=&b[54+12];
        Check(top[0]==100 && top[1]==0 && top[2]==0,"source row 0, texel 0 stored last (top of the picture) as blue/green/red");
        Check(top[3]==102 && top[5]==20 && top[6]==104 && top[8]==40,"source row 0, texels 2 and 4");
        Check(bottom[0]==102 && bottom[1]==20 && bottom[2]==0 && bottom[6]==106 && bottom[8]==40,"source row 2 stored first (bottom of the picture)");
        Check(bottom[9]==0 && bottom[10]==0 && bottom[11]==0,"row padding is zero");
        Check(Bmp(DXGI_FORMAT_R32_FLOAT,src.data(),pitch,w,h,2).empty() && Bmp(DXGI_FORMAT_R8G8B8A8_UNORM,nullptr,pitch,w,h,2).empty() && Bmp(DXGI_FORMAT_R8G8B8A8_UNORM,src.data(),pitch,w,h,0).empty(),"BMP refuses unknown format, no data, step 0");
        auto full=Bmp(DXGI_FORMAT_B8G8R8A8_UNORM,src.data(),pitch,w,h,1);
        Check(full.size()==54+16*3 && U32(full,18)==5 && full[54+15]==0,"step 1: 5 wide, 16-byte rows");
    }
    // 4. GPU time.
    Check(Near(Ms(1000,3000,1000000),2.0,1e-12) && Ms(5,4,1000)==0 && Ms(1,2,0)==0,"timestamp ticks to milliseconds; backwards or no frequency gives 0");
    return 0;
}
