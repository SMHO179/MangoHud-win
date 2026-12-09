#include "mh_present.h"

#include <dxgi.h>

#include "mh_gdi_overlay.h"
#include "mh_hook.h"
#include "mh_overlay.h"
#include "mh_runtime.h"

namespace {

using PresentFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT);

mh::VTableHook present_hook;
unsigned present_calls = 0;

HRESULT WINAPI hkPresent(IDXGISwapChain* swapchain, UINT interval, UINT flags) noexcept {
    ++present_calls;
    mh::Runtime::instance().onPresent();
    if (!mh::renderOverlay(swapchain))
        mh::gdi_overlay::draw();
    const auto original = reinterpret_cast<PresentFn>(present_hook.original());
    return original ? original(swapchain, interval, flags) : S_OK;
}

} // namespace

namespace mh {

void installPresentHook(IDXGISwapChain* swapchain) noexcept {
    if (swapchain && !present_hook.installed()) {
        present_hook.install(swapchain, 8, reinterpret_cast<void*>(&hkPresent));
    }
}

bool presentHooked() noexcept {
    return present_hook.installed();
}

unsigned presentCallCount() noexcept {
    return present_calls;
}

void shutdownPresentHook() noexcept {
    present_hook.uninstall();
}

} // namespace mh
