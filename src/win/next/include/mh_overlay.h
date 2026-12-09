#pragma once

struct IDXGISwapChain;

namespace mh {

// Draws the HUD into the swapchain backbuffer before Present. Currently only
// D3D11 swapchains are rendered; other backends still get frame metrics.
// Returns true when the native D3D11 draw was performed.
bool renderOverlay(IDXGISwapChain* swapchain) noexcept;
unsigned overlayDrawCount() noexcept;
void shutdownOverlay() noexcept;

} // namespace mh
