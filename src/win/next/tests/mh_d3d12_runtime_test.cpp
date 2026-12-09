#include <windows.h>

#include <d3d12.h>
#include <dxgi.h>

#include <cstdio>

#include "mh_config.h"
#include "mh_dxgi.h"
#include "mh_overlay.h"
#include "mh_present.h"
#include "mh_runtime.h"

namespace {

// MinGW's uuid import library predates D3D12, so define these locally.
const IID iid_device = {
    0x5c6e61c8, 0x9062, 0x4c6b, {0x8c, 0xdb, 0x61, 0x0e, 0xca, 0x6a, 0x4a, 0x95}};
const IID iid_command_queue = {
    0x420e5474, 0xb34f, 0x4c36, {0xbf, 0xc5, 0x8f, 0x58, 0x59, 0xf0, 0x82, 0xb5}};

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

} // namespace

int main() {
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = &windowProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"MangoHudD3D12RuntimeTest";
    if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        std::printf("SKIP: cannot register window class\n");
        return 0;
    }
    HWND window = CreateWindowExW(0, window_class.lpszClassName, L"MangoHudD3D12RuntimeTest",
                                  WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr, nullptr,
                                  window_class.hInstance, nullptr);
    if (!window) {
        std::printf("SKIP: cannot create window\n");
        return 0;
    }

    mh::Runtime::instance().initialize(mh::Config{});
    CHECK(mh::dxgi::install());

    IDXGIFactory* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_IDXGIFactory,
                                  reinterpret_cast<void**>(&factory)))) {
        std::printf("SKIP: no DXGI factory\n");
        mh::dxgi::shutdown();
        DestroyWindow(window);
        return 0;
    }

    ID3D12Device* device = nullptr;
    for (UINT adapter_index = 0; !device; ++adapter_index) {
        IDXGIAdapter* adapter = nullptr;
        if (FAILED(factory->EnumAdapters(adapter_index, &adapter)))
            break;
        D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, iid_device,
                          reinterpret_cast<void**>(&device));
        adapter->Release();
    }
    if (!device) {
        std::printf("SKIP: no D3D12 device (hardware or WARP) available\n");
        mh::dxgi::shutdown();
        factory->Release();
        DestroyWindow(window);
        return 0;
    }

    D3D12_COMMAND_QUEUE_DESC queue_desc{};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ID3D12CommandQueue* queue = nullptr;
    if (FAILED(device->CreateCommandQueue(&queue_desc, iid_command_queue,
                                          reinterpret_cast<void**>(&queue)))) {
        std::printf("SKIP: cannot create D3D12 command queue\n");
        mh::dxgi::shutdown();
        device->Release();
        factory->Release();
        DestroyWindow(window);
        return 0;
    }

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

    IDXGISwapChain* swapchain = nullptr;
    if (FAILED(factory->CreateSwapChain(reinterpret_cast<IUnknown*>(queue), &desc, &swapchain))) {
        std::printf("SKIP: cannot create D3D12 swapchain\n");
        mh::dxgi::shutdown();
        queue->Release();
        device->Release();
        factory->Release();
        DestroyWindow(window);
        return 0;
    }

    CHECK(mh::presentHooked());
    const unsigned calls_before = mh::presentCallCount();
    for (int i = 0; i < 10; ++i) {
        swapchain->Present(0, 0);
        Sleep(16);
    }
    Sleep(300);
    swapchain->Present(0, 0);

    std::printf("D3D12 present calls: %u, overlay draws: %u\n",
                mh::presentCallCount() - calls_before, mh::overlayDrawCount());
    CHECK(mh::presentCallCount() > calls_before);
    CHECK(mh::Runtime::instance().frameStats().frames > 0);

    mh::dxgi::shutdown();
    mh::shutdownPresentHook();
    mh::shutdownOverlay();
    mh::Runtime::instance().shutdown();

    swapchain->Release();
    queue->Release();
    device->Release();
    factory->Release();
    DestroyWindow(window);

    if (failures == 0)
        std::printf("mh_d3d12_runtime_test: D3D12 Present hook and metrics path executed\n");
    else
        std::printf("mh_d3d12_runtime_test: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
