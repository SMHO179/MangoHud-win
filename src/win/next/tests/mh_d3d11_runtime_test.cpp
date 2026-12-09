#include <windows.h>

#include <d3d11.h>
#include <dxgi.h>

#include <cstdio>

#include "mh_config.h"
#include "mh_d3d11.h"
#include "mh_overlay.h"
#include "mh_present.h"
#include "mh_runtime.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                         \
    do {                                                                         \
        if (!(condition)) {                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);    \
            ++failures;                                                          \
        }                                                                        \
    } while (false)

LRESULT WINAPI windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

int main() {
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = &windowProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"MangoHudRuntimeTest";
    if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        std::printf("SKIP: cannot register window class\n");
        return 0;
    }

    HWND window = CreateWindowExW(0, window_class.lpszClassName, L"MangoHudRuntimeTest",
                                  WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr, nullptr,
                                  window_class.hInstance, nullptr);
    if (!window) {
        std::printf("SKIP: cannot create window\n");
        return 0;
    }

    mh::Config disabled;
    disabled.enabled = false;
    mh::Runtime::instance().initialize(disabled);
    CHECK(mh::d3d11::install());

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = 320;
    desc.BufferDesc.Height = 240;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = window;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapchain = nullptr;
    D3D_FEATURE_LEVEL level{};

    HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc,
        &swapchain, &device, &level, &context);
    if (FAILED(result)) {
        result = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc,
            &swapchain, &device, &level, &context);
    }

    if (FAILED(result)) {
        std::printf("SKIP: no D3D11 device available (0x%08lx)\n", static_cast<unsigned long>(result));
        mh::d3d11::shutdown();
        DestroyWindow(window);
        return 0;
    }

    CHECK(mh::presentHooked());
    constexpr int kTimedPresents = 200;

    // Baseline: Present through our hook with the HUD disabled.
    for (int i = 0; i < 10; ++i)
        swapchain->Present(0, 0);
    const std::uint64_t base_start = mh::nowTicks();
    for (int i = 0; i < kTimedPresents; ++i)
        swapchain->Present(0, 0);
    const std::uint64_t base_end = mh::nowTicks();
    const double base_us =
        mh::ticksToMs(base_end - base_start) * 1000.0 / kTimedPresents;

    // Full path: metrics plus overlay draw.
    mh::Runtime::instance().initialize(mh::Config{});
    for (int i = 0; i < 10; ++i)
        swapchain->Present(0, 0);
    const std::uint64_t full_start = mh::nowTicks();
    for (int i = 0; i < kTimedPresents; ++i)
        swapchain->Present(0, 0);
    const std::uint64_t full_end = mh::nowTicks();
    const double full_us =
        mh::ticksToMs(full_end - full_start) * 1000.0 / kTimedPresents;

    Sleep(300);
    swapchain->Present(0, 0);

    std::printf("present calls: %u, overlay draws: %u, hooked: %d\n", mh::presentCallCount(),
                mh::overlayDrawCount(), mh::presentHooked() ? 1 : 0);
    std::printf("present: %.1f us/call, full: %.1f us/call, overlay+metrics delta: %.1f us/call\n",
                base_us, full_us, full_us - base_us);
    CHECK(mh::presentCallCount() >= 400);
    CHECK(mh::overlayDrawCount() > 0);
    CHECK(mh::Runtime::instance().frameStats().frames > 0);
    CHECK(mh::Runtime::instance().frameStats().avg_ms > 0.0);

    mh::d3d11::shutdown();
    mh::shutdownPresentHook();
    mh::shutdownOverlay();
    mh::Runtime::instance().shutdown();

    swapchain->Release();
    context->Release();
    device->Release();
    DestroyWindow(window);

    if (failures == 0)
        std::printf("mh_d3d11_runtime_test: D3D11 Present hook and overlay path executed\n");
    else
        std::printf("mh_d3d11_runtime_test: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
