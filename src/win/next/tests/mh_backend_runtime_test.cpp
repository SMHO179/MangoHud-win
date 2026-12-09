#include <windows.h>

#include <cstdio>

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

#include "mh_config.h"
#include "mh_gdi_overlay.h"
#include "mh_metrics.h"
#include "mh_runtime.h"
#include "mh_vulkan.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);  \
            ++failures;                                                        \
        }                                                                      \
    } while (false)

LRESULT WINAPI windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    return DefWindowProcW(window, message, wparam, lparam);
}

using VkGetProcFn = void*(WINAPI*)(void*, const char*);
using VkPresentFn = int(WINAPI*)(void*, const void*);

} // namespace

int main() {
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = &windowProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"MangoHudBackendRuntimeTest";
    if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        std::printf("FAIL: cannot register window class\n");
        return 1;
    }
    HWND window = CreateWindowExW(0, window_class.lpszClassName, L"MangoHudBackendRuntimeTest",
                                  WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr, nullptr,
                                  window_class.hInstance, nullptr);
    if (!window) {
        std::printf("FAIL: cannot create window\n");
        return 1;
    }

    mh::Runtime::instance().initialize(mh::Config{});
    mh::gdi_overlay::setTargetWindow(window);
    mh::gdi_overlay::draw();
    CHECK(mh::gdi_overlay::drawCount() > 0);

    constexpr int kTimedDraws = 200;
    const std::uint64_t enabled_start = mh::nowTicks();
    for (int i = 0; i < kTimedDraws; ++i)
        mh::gdi_overlay::draw();
    const double enabled_us =
        mh::ticksToMs(mh::nowTicks() - enabled_start) * 1000.0 / kTimedDraws;

    mh::Config disabled;
    disabled.enabled = false;
    mh::Runtime::instance().initialize(disabled);
    const std::uint64_t disabled_start = mh::nowTicks();
    for (int i = 0; i < kTimedDraws; ++i)
        mh::gdi_overlay::draw();
    const double disabled_us =
        mh::ticksToMs(mh::nowTicks() - disabled_start) * 1000.0 / kTimedDraws;
    mh::Runtime::instance().initialize(mh::Config{});

    CHECK(mh::vulkan::install());
    HMODULE stub = LoadLibraryA("vk_stub.dll");
    CHECK(stub != nullptr);
    if (stub) {
        FARPROC address = GetProcAddress(stub, "vkGetInstanceProcAddr");
        CHECK(address != nullptr);
        if (address) {
            const auto getInstanceProc = reinterpret_cast<VkGetProcFn>(address);
            void* deviceProc = getInstanceProc(nullptr, "vkGetDeviceProcAddr");
            CHECK(deviceProc != nullptr);
            if (deviceProc) {
                const auto getDeviceProc = reinterpret_cast<VkGetProcFn>(deviceProc);
                void* present = getDeviceProc(nullptr, "vkQueuePresentKHR");
                CHECK(present != nullptr);
                if (present) {
                    const unsigned before = mh::vulkan::presentCalls();
                    reinterpret_cast<VkPresentFn>(present)(nullptr, nullptr);
                    CHECK(mh::vulkan::presentCalls() == before + 1);
                }
            }
        }
    }

    HMODULE vulkan = LoadLibraryA("vulkan-1.dll");
    if (vulkan) {
        FARPROC address = GetProcAddress(vulkan, "vkGetInstanceProcAddr");
        CHECK(address != nullptr);
        if (address) {
            const auto getInstanceProc = reinterpret_cast<VkGetProcFn>(address);
            CHECK(getInstanceProc(nullptr, "vkGetInstanceProcAddr") != nullptr);
            CHECK(getInstanceProc(nullptr, "vkEnumeratePhysicalDevices") != nullptr);
        }
        std::printf("Vulkan loader present; dispatch intercepted (no device validation)\n");
        FreeLibrary(vulkan);
    } else {
        std::printf("Vulkan loader absent\n");
    }

    std::printf("GDI draws: %u, Vulkan present calls: %u\n", mh::gdi_overlay::drawCount(),
                mh::vulkan::presentCalls());
    std::printf("GDI overlay: %.1f us/call (disabled: %.1f, delta: %.1f)\n", enabled_us,
                disabled_us, enabled_us - disabled_us);
    mh::vulkan::shutdown();
    mh::gdi_overlay::shutdown();
    mh::Runtime::instance().shutdown();
    if (stub)
        FreeLibrary(stub);
    DestroyWindow(window);

    if (failures == 0)
        std::printf("mh_backend_runtime_test: GDI overlay and Vulkan dispatch executed\n");
    else
        std::printf("mh_backend_runtime_test: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
