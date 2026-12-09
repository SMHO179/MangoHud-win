#pragma once

struct IDXGISwapChain;

namespace mh {

// Patches IDXGISwapChain::Present (vtable slot 8). Safe to call repeatedly;
// only the first installation has any effect.
void installPresentHook(IDXGISwapChain* swapchain) noexcept;
bool presentHooked() noexcept;
unsigned presentCallCount() noexcept;
void shutdownPresentHook() noexcept;

} // namespace mh
