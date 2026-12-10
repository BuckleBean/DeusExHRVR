// Execute the actual x86 pass-through stub against a fake original, never the game.
#include "PocketSecretaryProbe.h"
#include <cstdio>
#include <cstring>
#if defined(_M_IX86)
alignas(16) unsigned char beforeFx[512], expectedFx[512], actualFx[512];
unsigned expectedFlags,actualFlags,actualRegs[7],called,extensionCalled;
unsigned char fakeInstance[0x300]{};
__declspec(naked) void Original(){__asm pushfd __asm inc called __asm popfd __asm ret}
__declspec(naked) void Extension(){
    __asm pushfd __asm inc extensionCalled __asm popfd
    __asm jmp dword ptr [PocketSecretaryProbe::originals+9*4]
}
__declspec(naked) void Exercise(){
    __asm pushad
    __asm pushfd
    __asm fxsave beforeFx
    __asm fninit
    __asm fld1
    __asm pcmpeqd xmm0,xmm0
    __asm fxsave expectedFx
    __asm mov eax,11111111h
    __asm mov ebx,22222222h
    __asm lea ecx,fakeInstance
    __asm mov edx,33333333h
    __asm mov esi,44444444h
    __asm mov edi,55555555h
    __asm mov ebp,66666666h
    __asm stc
    __asm pushfd
    __asm pop expectedFlags
    __asm call PocketSecretaryProbe::Stub9
    __asm pushfd
    __asm pop actualFlags
    __asm mov actualRegs[0],eax
    __asm mov actualRegs[4],ebx
    __asm mov actualRegs[8],ecx
    __asm mov actualRegs[12],edx
    __asm mov actualRegs[16],esi
    __asm mov actualRegs[20],edi
    __asm mov actualRegs[24],ebp
    __asm fxsave actualFx
    __asm fxrstor beforeFx
    __asm popfd
    __asm popad
    __asm ret
}
#endif
int main(){
#if defined(_M_IX86)
    using namespace PocketSecretaryProbe;
    originals[9]=(void*)&Original;routes[9]=originals[9];
    // Force real logging (and CRT/SRW operations), not just an early return.
    if(tmpfile_s(&PocketSecretaryProbe::log))return 1;
    tracked[0]={reinterpret_cast<uintptr_t>(fakeInstance),1,0,0,0};
    SetLastError(12345);Exercise();
    const unsigned expected[]={0x11111111,0x22222222,reinterpret_cast<unsigned>(fakeInstance),0x33333333,0x44444444,0x55555555,0x66666666};
    bool ok=called==1 && lines==1 && GetLastError()==12345 && actualFlags==expectedFlags && !memcmp(expected,actualRegs,sizeof(expected));
    // Architectural portions: control/status/tag, MXCSR, x87 and XMM values.
    ok=ok && !memcmp(expectedFx,actualFx,5) && !memcmp(expectedFx+24,actualFx+24,8) && !memcmp(expectedFx+32,actualFx+32,256);
    uint32_t frame[14]{};frame[7]=reinterpret_cast<uint32_t>(fakeInstance);
    Observe(8,frame); // destructor entry must not lose subsequent input cleanup
    ok=ok && tracked[0].instance!=0;
    Observe(3,frame);
    frame[10]=reinterpret_cast<uint32_t>(fakeInstance);Observe(12,frame);
    ok=ok && tracked[0].instance==0 && lines==4;
    Observe(3,frame);ok=ok && lines==4; // retired instance ignored
    routes[9]=(void*)&Extension;called=0;Exercise();
    ok=ok && extensionCalled==1 && called==1 && lines==4 && actualFlags==expectedFlags &&
        !memcmp(expected,actualRegs,sizeof(expected));
    fclose(PocketSecretaryProbe::log);PocketSecretaryProbe::log=nullptr;
    printf("%s probe stub preserves registers, flags, floating-point state and last-error while logging\n",ok?"PASS":"FAIL");
    return ok?0:1;
#else
    puts("PASS probe excluded from x64");return 0;
#endif
}
