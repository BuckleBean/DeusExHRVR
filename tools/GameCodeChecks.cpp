// Runs the mod's own game-code checks, as compiled, against the real game file laid out in
// memory the way Windows lays it out: at addresses other than the one it was built for,
// with every address inside it rewritten to match. A check that would turn a feature off in
// the running game fails here, before anything is installed. Nothing in the game is run.
#include "HandPunch.h"
#include "NativeCursorSignature.h"
#include "HandPushNative.h"
#include "SprintDirection.h"
#include "CarryAttachmentNative.h"
#include <windows.h>
#include <cstdio>
#include <vector>
namespace {
std::vector<unsigned char> Read(const wchar_t* path) {
    std::vector<unsigned char> out;FILE* f{};
    if(_wfopen_s(&f,path,L"rb")||!f)return out;
    fseek(f,0,SEEK_END);out.resize(size_t(ftell(f)));fseek(f,0,SEEK_SET);
    if(fread(out.data(),1,out.size(),f)!=out.size())out.clear();
    fclose(f);return out;
}
// The image at the address it asks for plus delta. Returns how many addresses were rewritten.
size_t Lay(const std::vector<unsigned char>& file,std::vector<unsigned char>& image,uint32_t delta) {
    auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(file.data());
    auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(file.data()+dos->e_lfanew);
    if(nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||nt->OptionalHeader.ImageBase!=0x400000)return 0;
    image.assign(nt->OptionalHeader.SizeOfImage,0);
    auto* s=IMAGE_FIRST_SECTION(nt);
    for(int i=0;i<nt->FileHeader.NumberOfSections;i++,s++) {
        const size_t size=std::min<size_t>(s->SizeOfRawData,std::max<DWORD>(s->Misc.VirtualSize,s->SizeOfRawData));
        if(s->PointerToRawData+size>file.size()||s->VirtualAddress+size>image.size())return 0;
        memcpy(image.data()+s->VirtualAddress,file.data()+s->PointerToRawData,size);
    }
    const auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    size_t count=0;
    for(uint32_t at=dir.VirtualAddress;at+8<=dir.VirtualAddress+dir.Size;) {
        uint32_t page{},bytes{};
        memcpy(&page,image.data()+at,4);memcpy(&bytes,image.data()+at+4,4);
        if(bytes<8)break;
        for(uint32_t k=8;k+2<=bytes;k+=2) {
            uint16_t w{};memcpy(&w,image.data()+at+k,2);
            if(w>>12!=IMAGE_REL_BASED_HIGHLOW)continue;
            const uint32_t where=page+(w&0xfff);
            if(where+4>image.size())return 0;
            uint32_t v{};memcpy(&v,image.data()+where,4);v+=delta;memcpy(image.data()+where,&v,4);
            ++count;
        }
        at+=bytes;
    }
    return count;
}
}
int main() {
    int fail=0;
    auto check=[&](bool ok,const char* what,uint32_t delta,uintptr_t at){
        printf("%s %s, game loaded at %08X",ok?"PASS":"FAIL",what,0x400000u+delta);
        if(!ok&&at)printf(" (differs at %06X)",unsigned(at));
        printf("\n");if(!ok)++fail;
    };
    const wchar_t* path=L"E:\\SteamLibrary\\steamapps\\common\\Deus Ex Human Revolution Director's Cut\\DXHRDC.exe";
    const auto file=Read(path);
    if(file.size()<0x1000){printf("FAIL could not read the game file\n");return 1;}
    for(const uint32_t delta:{0u,0x10000u,0xc30000u,0x10c50000u}) {
        std::vector<unsigned char> image;
        if(Lay(file,image,delta)<100000){printf("FAIL could not lay out the game file\n");return 1;}
        const auto base=reinterpret_cast<uintptr_t>(image.data());
        check(NativeCursorSignature::Matches(base,0x400000u+delta),"native cursor visibility functions match",delta,0);
        image[0x81a4b0-0x400000]^=1;
        check(!NativeCursorSignature::Matches(base,0x400000u+delta),"changed cursor function is rejected",delta,0);
        image[0x81a4b0-0x400000]^=1;
        const auto punch=HandPunch::Differs(base);
        check(!punch,"hits turn on",delta,punch);
        const auto knockdown=HandPunch::KnockdownDiffers(base);
        check(!knockdown,"temporary knockdown calls match",delta,knockdown);
        check(HandPushNative::Matches(base),"hands pushing objects turns on",delta,0);
        check(CarryAttachmentNative::Matches(base),"carrying turns on",delta,0);
        const auto sprint=SprintDirection::Differs(base);
        check(!sprint,"sprint direction turns on",delta,sprint);
        // The test must be able to fail: one wrong byte in the running game is noticed.
        image[0x6694e0-0x400000]^=1;
        check(HandPunch::Differs(base)==0x6694e0,"a wrong byte is noticed",delta,0);
    }
    return fail;
}
