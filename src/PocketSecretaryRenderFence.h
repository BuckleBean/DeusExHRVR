#pragma once
// DXHRDC DX11 render-completion sample. This is NOT a UI mutation lock.
// Use only on the validated native thread, outside UI traversals, before the
// next submission. A result must never be saved and reused later in the frame.
#include <windows.h>
#include <cstdint>

namespace PocketSecretaryRenderFence {
enum class Result { Unvalidated, WrongThread, Unreadable, UnsupportedRenderer,
                    IdentityMismatch, FrameBuilding, Busy, Failed, Complete };

// Reader returns false for inaccessible memory, including address overflow.
// Poll must inspect an event without consuming it; the native event below is
// manual-reset. Never poll the neighboring auto-reset handshake/present events.
template<class Reader, class Poll>
Result Sample(std::uintptr_t image, bool bindingsValidated, unsigned thread,
              Reader&& read, Poll&& poll) {
    if (!bindingsValidated || !image || image > UINT32_MAX - 0xeab943u)
        return Result::Unvalidated;
    const auto address = [image](std::uint32_t preferred) {
        return image + preferred - 0x400000u;
    };
    const auto field = [&read](std::uint32_t object, std::uint32_t offset,
                               std::uint32_t& value) {
        if (object > UINT32_MAX - offset - 3u) return false;
        return read(std::uintptr_t(object) + offset, value);
    };
    std::uint32_t startup{}, renderer{}, graphics{}, vtable{}, baseVtable{};
    std::uint32_t creator{}, event{}, graphicsEvent{}, rendererAgain{}, graphicsAgain{};
    std::uint32_t frameFlags{};
    if (!read(address(0xe50700), startup)) return Result::Unreadable;
    if (!thread || !startup || startup != thread) return Result::WrongThread;
    if (!read(address(0xeaab48), renderer) ||
        !read(address(0x12ab940), graphics)) return Result::Unreadable;
    if (!renderer || !graphics || renderer < 0x10u) return Result::IdentityMismatch;
    if (!read(renderer, vtable) || !read(renderer - 0x10u, baseVtable))
        return Result::Unreadable;
    if (vtable != address(0xa976fc) || baseVtable != address(0xa978a4))
        return Result::UnsupportedRenderer;
    if (!field(renderer, 0x40u, frameFlags)) return Result::Unreadable;
    if (frameFlags & 0xffu) return Result::FrameBuilding;
    if (!field(graphics, 0x178u, creator) ||
        !field(graphics, 0x17cu, graphicsEvent) ||
        !field(renderer, 0x111584u, event)) return Result::Unreadable;
    if (creator != thread) return Result::WrongThread;
    if (!event || event == UINT32_MAX || event != graphicsEvent)
        return Result::IdentityMismatch;
    const DWORD wait = poll(event);
    // Recheck identity, not a replacement for exclusion against future submits.
    if (!read(address(0xeaab48), rendererAgain) ||
        !read(address(0x12ab940), graphicsAgain)) return Result::Unreadable;
    if (rendererAgain != renderer || graphicsAgain != graphics)
        return Result::IdentityMismatch;
    if (!field(renderer, 0x40u, frameFlags)) return Result::Unreadable;
    if (frameFlags & 0xffu) return Result::FrameBuilding;
    if (wait == WAIT_OBJECT_0) return Result::Complete;
    if (wait == WAIT_TIMEOUT) return Result::Busy;
    return Result::Failed;
}

inline bool Read32(std::uintptr_t address, std::uint32_t& value) {
    if (!address || address > UINT32_MAX - sizeof(value) + 1u) return false;
    __try { value = *reinterpret_cast<const std::uint32_t*>(address); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline Result SampleNative(std::uintptr_t image, bool bindingsValidated, DWORD timeoutMs=0) {
    if(timeoutMs>8)return Result::Unvalidated;
    const DWORD savedError = GetLastError();
    const auto result = Sample(image, bindingsValidated, GetCurrentThreadId(), Read32,
        [timeoutMs](std::uint32_t event) {
            return WaitForSingleObject(reinterpret_cast<HANDLE>(std::uintptr_t(event)), timeoutMs);
        });
    SetLastError(savedError);
    return result;
}
} // namespace PocketSecretaryRenderFence
