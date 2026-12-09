#pragma once

namespace mh::vulkan {

// Hooks GetProcAddress so vkGetInstanceProcAddr / vkQueuePresentKHR are wrapped.
bool install() noexcept;
void shutdown() noexcept;
unsigned presentCalls() noexcept;

} // namespace mh::vulkan
