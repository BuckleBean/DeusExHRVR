#pragma once
#include <cstdint>
namespace SaveNotices {
void start(const wchar_t* path,bool developer,uintptr_t base);
void mode(int camera,uint64_t frame);
void configureLogs(unsigned changed,unsigned saved);
unsigned active();
}
