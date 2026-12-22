#pragma once
#include <cstdint>
namespace TerminalKeyboard {
void UpdateCursorOnGameThread();
bool Install(uintptr_t base,const wchar_t* config);
}
