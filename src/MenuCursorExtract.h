#pragma once
// The game's own menu arrow, read from the player's installed game files at companion start
// (Claude, December 5; Mark: "it's definitely worth it to use the game's own"). Same steps as
// tools/extract_menu_cursor.py (Codex): find pc-w\globalscaleformdatabase.drm in BIGFILE.000's
// index, unpack its CDRM blocks, find the 128 x 128 DXT5 arrow texture and decode it.
// Reads game files only; never writes them. No game artwork is bundled with the mod.
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace MenuCursorExtract {

inline uint32_t U32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
inline uint32_t U32(const std::vector<uint8_t>& d,size_t at){return at+4<=d.size()?U32(d.data()+at):0;}
inline size_t Align(size_t n){return (n+15)&~size_t(15);}
inline uint8_t Reverse8(uint8_t b){uint8_t r=0;for(int i=0;i<8;++i)if(b&(1u<<i))r|=uint8_t(0x80u>>i);return r;}
inline uint32_t Reverse32(uint32_t v){uint32_t r=0;for(int i=0;i<32;++i)if(v&(1u<<i))r|=0x80000000u>>i;return r;}
inline uint32_t Crc32(const uint8_t* data,size_t size){
    uint32_t h=0xFFFFFFFFu;
    for(size_t i=0;i<size;++i){h^=data[i];for(int j=0;j<8;++j)h=(h>>1)^(0xEDB88320u&(0u-(h&1u)));}
    return ~h;
}
// The archive's name key: CRC32 of the bit-reversed bytes, bit-reversed (as the Python tool computes it).
inline uint32_t NameKey(const char* name){
    std::vector<uint8_t> b;for(const char* c=name;*c;++c)b.push_back(Reverse8(uint8_t(*c)));
    return Reverse32(Crc32(b.data(),b.size()));
}

// Minimal zlib (RFC 1950/1951) decoder: stored, fixed and dynamic Huffman blocks.
// Returns false on any malformed input or if the output would exceed `limit`.
class Inflater {
    const uint8_t* in;size_t size,pos=0;uint32_t bitBuf=0;int bitCount=0;bool bad=false;
    int Bit(){if(!bitCount){if(pos>=size){bad=true;return 0;}bitBuf=in[pos++];bitCount=8;}int b=bitBuf&1;bitBuf>>=1;--bitCount;return b;}
    uint32_t Bits(int n){uint32_t v=0;for(int i=0;i<n;++i)v|=uint32_t(Bit())<<i;return v;}
    struct Huffman{uint16_t count[16]{},symbol[288]{};};
    static bool Build(Huffman& h,const uint8_t* lengths,int n){
        for(int i=0;i<16;++i)h.count[i]=0;
        for(int i=0;i<n;++i)h.count[lengths[i]]++;
        h.count[0]=0;int left=1;
        for(int len=1;len<16;++len){left<<=1;left-=h.count[len];if(left<0)return false;}
        uint16_t offs[16]{};for(int len=1;len<15;++len)offs[len+1]=uint16_t(offs[len]+h.count[len]);
        for(int i=0;i<n;++i)if(lengths[i])h.symbol[offs[lengths[i]]++]=uint16_t(i);
        return true;
    }
    int Decode(const Huffman& h){
        int code=0,first=0,index=0;
        for(int len=1;len<16;++len){
            code|=Bit();int count=h.count[len];
            if(code-count<first)return h.symbol[index+(code-first)];
            index+=count;first+=count;first<<=1;code<<=1;
            if(bad)return -1;
        }
        return -1;
    }
public:
    Inflater(const uint8_t* data,size_t n):in(data),size(n){}
    bool Run(std::vector<uint8_t>& out,size_t limit){
        static const uint16_t lenBase[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
        static const uint8_t lenExtra[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
        static const uint16_t distBase[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
        static const uint8_t distExtra[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
        if(size<2)return false;
        const uint8_t cmf=in[0],flg=in[1];
        if((cmf&15)!=8||(cmf>>4)>7||((cmf<<8)|flg)%31||(flg&32))return false;
        pos=2;
        for(bool last=false;!last;){
            last=Bit()!=0;const uint32_t type=Bits(2);if(bad)return false;
            if(type==0){
                bitCount=0;if(pos+4>size)return false;
                const uint32_t len=in[pos]|in[pos+1]<<8,nlen=in[pos+2]|in[pos+3]<<8;pos+=4;
                if((len^0xFFFFu)!=nlen||pos+len>size||out.size()+len>limit)return false;
                out.insert(out.end(),in+pos,in+pos+len);pos+=len;continue;
            }
            Huffman lit,dist;uint8_t lengths[320]{};
            if(type==1){
                int i=0;for(;i<144;++i)lengths[i]=8;for(;i<256;++i)lengths[i]=9;for(;i<280;++i)lengths[i]=7;for(;i<288;++i)lengths[i]=8;
                for(i=0;i<30;++i)lengths[288+i]=5;
                if(!Build(lit,lengths,288)||!Build(dist,lengths+288,30))return false;
            }else if(type==2){
                const int nlit=int(Bits(5))+257,ndist=int(Bits(5))+1,ncode=int(Bits(4))+4;
                if(nlit>286||ndist>30)return false;
                static const uint8_t order[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
                uint8_t codeLengths[19]{};for(int i=0;i<ncode;++i)codeLengths[order[i]]=uint8_t(Bits(3));
                Huffman lencode;if(!Build(lencode,codeLengths,19))return false;
                for(int i=0;i<nlit+ndist;){
                    int sym=Decode(lencode);if(sym<0||bad)return false;
                    if(sym<16){lengths[i++]=uint8_t(sym);continue;}
                    int repeat=0;uint8_t value=0;
                    if(sym==16){if(!i)return false;value=lengths[i-1];repeat=3+int(Bits(2));}
                    else if(sym==17)repeat=3+int(Bits(3));
                    else repeat=11+int(Bits(7));
                    if(i+repeat>nlit+ndist)return false;
                    while(repeat--)lengths[i++]=value;
                }
                if(!lengths[256])return false;
                if(!Build(lit,lengths,nlit)||!Build(dist,lengths+nlit,ndist))return false;
            }else return false;
            for(;;){
                int sym=Decode(lit);if(sym<0||bad)return false;
                if(sym<256){if(out.size()>=limit)return false;out.push_back(uint8_t(sym));continue;}
                if(sym==256)break;
                sym-=257;if(sym>=29)return false;
                const size_t len=lenBase[sym]+Bits(lenExtra[sym]);
                int d=Decode(dist);if(d<0||d>=30||bad)return false;
                const size_t back=distBase[d]+Bits(distExtra[d]);
                if(bad||back>out.size()||out.size()+len>limit)return false;
                for(size_t k=0;k<len;++k)out.push_back(out[out.size()-back]);
            }
        }
        // Adler-32 trailer, as zlib checks it.
        bitCount=0;if(pos+4>size)return false;
        uint32_t a=1,b=0;for(uint8_t c:out){a=(a+c)%65521;b=(b+a)%65521;}
        const uint32_t want=uint32_t(in[pos])<<24|uint32_t(in[pos+1])<<16|uint32_t(in[pos+2])<<8|in[pos+3];
        return ((b<<16)|a)==want;
    }
};

// DXT5 128 x 128 to BGRA (bytes b,g,r,a), integer arithmetic exactly as the Python tool.
inline std::vector<uint8_t> DecodeDxt5(const uint8_t* dxt){
    std::vector<uint8_t> out(128*128*4);
    for(int block=0;block<1024;++block){
        const uint8_t* p=dxt+block*16;const unsigned a0=p[0],a1=p[1];unsigned alphas[8]{a0,a1};
        if(a0>a1)for(unsigned i=1;i<7;++i)alphas[1+i]=((7-i)*a0+i*a1)/7;
        else{for(unsigned i=1;i<5;++i)alphas[1+i]=((5-i)*a0+i*a1)/5;alphas[6]=0;alphas[7]=255;}
        uint64_t abits=0;for(int i=0;i<6;++i)abits|=uint64_t(p[2+i])<<(8*i);
        const unsigned c0=p[8]|p[9]<<8,c1=p[10]|p[11]<<8;const uint32_t bits=U32(p+12);
        unsigned colors[4][3];
        auto rgb=[](unsigned c,unsigned* o){unsigned r=c>>11,g=(c>>5)&63,b=c&31;o[0]=(r<<3)|(r>>2);o[1]=(g<<2)|(g>>4);o[2]=(b<<3)|(b>>2);};
        rgb(c0,colors[0]);rgb(c1,colors[1]);
        for(int k=0;k<3;++k){colors[2][k]=(2*colors[0][k]+colors[1][k])/3;colors[3][k]=(colors[0][k]+2*colors[1][k])/3;}
        for(int i=0;i<16;++i){
            const int x=(block%32)*4+i%4,y=(block/32)*4+i/4;const unsigned* c=colors[(bits>>(2*i))&3];
            uint8_t* o=&out[size_t(y*128+x)*4];
            o[0]=uint8_t(c[2]);o[1]=uint8_t(c[1]);o[2]=uint8_t(c[0]);o[3]=uint8_t(alphas[(abits>>(3*i))&7]);
        }
    }
    return out;
}

inline bool ReadAt(const std::wstring& path,uint64_t offset,size_t size,std::vector<uint8_t>& out){
    std::ifstream f(path,std::ios::binary);if(!f)return false;
    f.seekg(std::streamoff(offset));out.resize(size);
    f.read(reinterpret_cast<char*>(out.data()),std::streamsize(size));
    return size_t(f.gcount())==size;
}

// Fills `cache` with the DXHRCSR1 cache file's bytes (8-byte magic + 128*128 BGRA). `why` names the
// step that failed. `game` is the game folder with a trailing separator, or empty for the current folder.
inline bool Extract(const std::wstring& game,std::vector<uint8_t>& cache,std::string& why){
    std::vector<uint8_t> head,index,packed;
    if(!ReadAt(game+L"BIGFILE.000",68,4,head)){why="BIGFILE.000 not readable";return false;}
    const uint32_t count=U32(head.data());
    if(!count||count>2000000){why="invalid archive index";return false;}
    if(!ReadAt(game+L"BIGFILE.000",72,size_t(count)*20,index)){why="truncated archive index";return false;}
    const uint32_t key=NameKey("pc-w\\globalscaleformdatabase.drm");
    bool found=false;uint32_t size=0,offset=0;
    for(uint32_t i=0;i<count&&!found;++i){
        if(U32(index,size_t(i)*4)!=key)continue;
        const size_t e=size_t(count)*4+size_t(i)*16;
        if((U32(index,e+8)&0xbfff0001u)==0xbfff0001u){size=U32(index,e);offset=U32(index,e+4);found=true;}
    }
    if(!found){why="menu archive not found";return false;}
    if(size>64u*1024*1024){why="unexpected menu archive size";return false;}
    const uint64_t at=uint64_t(offset)*2048,segment=at/0x7ff00000ull,position=at%0x7ff00000ull;
    wchar_t name[32];swprintf_s(name,L"BIGFILE.%03u",unsigned(segment));
    if(!ReadAt(game+name,position,size,packed)||packed.size()<16||memcmp(packed.data(),"CDRM",4)){why="unsupported menu archive";return false;}
    const uint32_t blocks=U32(packed,8);
    if(!blocks||blocks>16384){why="invalid block count";return false;}
    size_t cursor=Align(16+size_t(blocks)*8),total=0;std::vector<uint8_t> data;
    for(uint32_t i=0;i<blocks;++i){
        const uint32_t info=U32(packed,16+size_t(i)*8),partSize=U32(packed,20+size_t(i)*8),expected=info>>8;
        total+=Align(expected);
        if(total>128u*1024*1024||cursor+partSize>packed.size()){why="invalid block size";return false;}
        std::vector<uint8_t> part;
        if((info&255)==2){if(!Inflater(packed.data()+cursor,partSize).Run(part,expected)){why="invalid compressed block";return false;}}
        else if((info&255)==1)part.assign(packed.begin()+cursor,packed.begin()+cursor+partSize);
        else{why="unsupported block compression";return false;}
        cursor+=Align(partSize);
        if(part.size()!=expected){why="block length mismatch";return false;}
        part.resize(Align(part.size()),0);data.insert(data.end(),part.begin(),part.end());
    }
    const uint32_t sections=U32(data,24);
    if(sections>65536||data.size()<32+size_t(sections)*20){why="invalid section count";return false;}
    size_t at2=Align(32+size_t(sections)*20+U32(data,4)+U32(data,8));
    for(uint32_t i=0;i<sections;++i){
        const size_t h=32+size_t(i)*20;const uint32_t sectionSize=U32(data,h),reloc=U32(data,h+8)>>8;
        at2=Align(at2+reloc);const size_t start=at2;at2=Align(at2+sectionSize);
        if(U32(data,h+12)!=9545||start+28>data.size()||memcmp(data.data()+start,"PCD9DXT5",8))continue;
        const uint8_t* p=data.data()+start;
        if(p[16]!=128||p[17]||p[18]!=128||p[19]||sectionSize<28+16384||start+28+16384>data.size()){why="unexpected arrow texture layout";return false;}
        const auto pixels=DecodeDxt5(p+28);
        cache.assign({'D','X','H','R','C','S','R','1'});cache.insert(cache.end(),pixels.begin(),pixels.end());
        return true;
    }
    why="arrow texture not found";return false;
}

}
