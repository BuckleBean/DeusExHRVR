#include "TerminalKeyboardPointer.h"
#include "TerminalKeyboardRuntime.h"
namespace TerminalKeyboard {
void UpdateCursorOnGameThread(){
#if defined(_M_IX86)
    Runtime::UpdateCursor([]{Runtime::At<void(__cdecl*)()>(0x81a130)();});
#endif
}
bool Install(uintptr_t base,const wchar_t* config){
#if defined(_M_IX86)
    return Runtime::Install(base,config);
#else
    return false;
#endif
}
}
