#include "mh_d3d11.h"

#include <d3d11.h>

#include "mh_hook.h"
#include "mh_present.h"

namespace {

using CreateFn = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT,
                                  const D3D_FEATURE_LEVEL*, UINT, UINT,
                                  const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**,
                                  ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);

mh::IATHook create_hook;
void* original_create = nullptr;

HRESULT WINAPI hkCreateDeviceAndSwapChain(IDXGIAdapter* adapter, D3D_DRIVER_TYPE driver_type,
                                          HMODULE software, UINT flags,
                                          const D3D_FEATURE_LEVEL* feature_levels,
                                          UINT feature_level_count, UINT sdk_version,
                                          const DXGI_SWAP_CHAIN_DESC* desc,
                                          IDXGISwapChain** swapchain, ID3D11Device** device,
                                          D3D_FEATURE_LEVEL* selected_level,
                                          ID3D11DeviceContext** context) noexcept {
    const auto original = reinterpret_cast<CreateFn>(original_create);
    const HRESULT result = original ? original(adapter, driver_type, software, flags, feature_levels,
                                               feature_level_count, sdk_version, desc, swapchain,
                                               device, selected_level, context)
                                    : E_FAIL;

    if (SUCCEEDED(result) && swapchain && *swapchain)
        mh::installPresentHook(*swapchain);
    return result;
}

} // namespace

namespace mh::d3d11 {

bool install() noexcept {
    return create_hook.installGlobal("d3d11.dll", "D3D11CreateDeviceAndSwapChain",
                                     reinterpret_cast<void*>(&hkCreateDeviceAndSwapChain),
                                     &original_create);
}

void shutdown() noexcept {
    create_hook.uninstall();
    original_create = nullptr;
}

} // namespace mh::d3d11
