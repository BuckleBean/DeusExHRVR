#pragma once
#include <atomic>
// These flags gate observation only; never gate rendering or validation.
namespace DiagnosticOptions {
inline std::atomic<bool> hands{},runtime{};
inline bool liveHandConfig{};
}
