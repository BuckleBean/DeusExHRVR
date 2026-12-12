#pragma once
#include <cstdint>
namespace TerminalKeyboard {
void TickCursor();
bool Install(uintptr_t base,const wchar_t* config);
}
