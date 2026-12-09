#pragma once

#include <windows.h>

namespace mh::gdi_overlay {

// Draws the HUD into a transparent layered window over the target window.
// Used as a fallback for backends without a native draw path (Vulkan, D3D12).
void setTargetWindow(HWND window) noexcept;
void draw() noexcept;
void shutdown() noexcept;
unsigned drawCount() noexcept;

} // namespace mh::gdi_overlay
