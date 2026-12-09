#pragma once

namespace mh::dxgi {

// Hooks CreateDXGIFactory1/2 and the factory's swapchain creation methods so
// D3D11 and D3D12 swapchains are captured regardless of how they are created.
bool install() noexcept;
void shutdown() noexcept;

} // namespace mh::dxgi
