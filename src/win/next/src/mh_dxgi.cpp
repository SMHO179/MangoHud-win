#include "mh_dxgi.h"

#include <dxgi.h>

#include "mh_gdi_overlay.h"
#include "mh_hook.h"
#include "mh_present.h"

namespace {

using CreateFactory1Fn = HRESULT(WINAPI*)(REFIID, void**);
using CreateFactory2Fn = HRESULT(WINAPI*)(UINT, REFIID, void**);
using CreateSwapChainFn = HRESULT(WINAPI*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*,
                                           IDXGISwapChain**);
// The bundled MinGW headers predate DXGI 1.2; these signatures only forward
// opaque pointers, so void* is ABI-identical to the real interface types.
using CreateSwapChainForHwndFn =
    HRESULT(WINAPI*)(void*, IUnknown*, HWND, const void*, const void*, void*, void**);

mh::IATHook factory1_hook;
mh::IATHook factory2_hook;
mh::VTableHook swapchain_hook;
mh::VTableHook swapchain_hwnd_hook;
void* original_factory1 = nullptr;
void* original_factory2 = nullptr;

HRESULT WINAPI hkCreateSwapChain(IDXGIFactory* factory, IUnknown* device,
                                 DXGI_SWAP_CHAIN_DESC* desc,
                                 IDXGISwapChain** swapchain) noexcept {
    const auto original = reinterpret_cast<CreateSwapChainFn>(swapchain_hook.original());
    const HRESULT result = original ? original(factory, device, desc, swapchain) : E_FAIL;
    if (SUCCEEDED(result) && swapchain && *swapchain) {
        DXGI_SWAP_CHAIN_DESC description{};
        if (SUCCEEDED((*swapchain)->GetDesc(&description)))
            mh::gdi_overlay::setTargetWindow(description.OutputWindow);
        mh::installPresentHook(*swapchain);
    }
    return result;
}

HRESULT WINAPI hkCreateSwapChainForHwnd(void* factory, IUnknown* device, HWND window,
                                        const void* desc, const void* fullscreen, void* target,
                                        void** swapchain) noexcept {
    const auto original =
        reinterpret_cast<CreateSwapChainForHwndFn>(swapchain_hwnd_hook.original());
    const HRESULT result = original ? original(factory, device, window, desc, fullscreen, target,
                                               swapchain)
                                    : E_FAIL;
    if (SUCCEEDED(result) && swapchain && *swapchain) {
        if (window)
            mh::gdi_overlay::setTargetWindow(window);
        mh::installPresentHook(reinterpret_cast<IDXGISwapChain*>(*swapchain));
    }
    return result;
}

void patchFactory(void* factory) noexcept {
    if (!factory)
        return;
    if (!swapchain_hook.installed())
        swapchain_hook.install(factory, 10, reinterpret_cast<void*>(&hkCreateSwapChain));

    // Slot 14 only exists on IDXGIFactory2; writing it on an older factory
    // would corrupt memory past the end of its vtable.
    static const IID iid_factory2 = {
        0x50c83a1c, 0xe072, 0x4c48, {0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0xa6, 0xd0}};
    auto* unknown = reinterpret_cast<IUnknown*>(factory);
    void* factory2 = nullptr;
    if (SUCCEEDED(unknown->QueryInterface(iid_factory2, &factory2))) {
        static_cast<IUnknown*>(factory2)->Release();
        if (!swapchain_hwnd_hook.installed()) {
            swapchain_hwnd_hook.install(factory, 14,
                                        reinterpret_cast<void*>(&hkCreateSwapChainForHwnd));
        }
    }
}

HRESULT WINAPI hkCreateDXGIFactory1(REFIID riid, void** factory) noexcept {
    const auto original = reinterpret_cast<CreateFactory1Fn>(original_factory1);
    const HRESULT result = original ? original(riid, factory) : E_FAIL;
    if (SUCCEEDED(result) && factory)
        patchFactory(*factory);
    return result;
}

HRESULT WINAPI hkCreateDXGIFactory2(UINT flags, REFIID riid, void** factory) noexcept {
    const auto original = reinterpret_cast<CreateFactory2Fn>(original_factory2);
    const HRESULT result = original ? original(flags, riid, factory) : E_FAIL;
    if (SUCCEEDED(result) && factory)
        patchFactory(*factory);
    return result;
}

} // namespace

namespace mh::dxgi {

bool install() noexcept {
    const bool factory1 = factory1_hook.installGlobal(
        "dxgi.dll", "CreateDXGIFactory1", reinterpret_cast<void*>(&hkCreateDXGIFactory1),
        &original_factory1);
    const bool factory2 = factory2_hook.installGlobal(
        "dxgi.dll", "CreateDXGIFactory2", reinterpret_cast<void*>(&hkCreateDXGIFactory2),
        &original_factory2);
    return factory1 || factory2;
}

void shutdown() noexcept {
    swapchain_hook.uninstall();
    swapchain_hwnd_hook.uninstall();
    factory1_hook.uninstall();
    factory2_hook.uninstall();
    original_factory1 = nullptr;
    original_factory2 = nullptr;
}

} // namespace mh::dxgi
