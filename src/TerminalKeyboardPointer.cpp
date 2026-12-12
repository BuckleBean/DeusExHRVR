#include "TerminalKeyboardPointer.h"
#include "TerminalKeyboardRuntime.h"
namespace TerminalKeyboard {
bool Install(uintptr_t base,const wchar_t* config){
#if defined(_M_IX86)
    return Runtime::Install(base,config);
#else
    return false;
#endif
}
}
