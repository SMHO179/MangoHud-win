#include <windows.h>

#include "mh_config.h"
#include "mh_d3d11.h"
#include "mh_dxgi.h"
#include "mh_gl.h"
#include "mh_runtime.h"
#include "mh_vulkan.h"

namespace {

DWORD WINAPI initializeThread(LPVOID) noexcept {
    mh::Runtime::instance().initialize(mh::loadConfig());
    mh::d3d11::install();
    mh::dxgi::install();
    mh::gl::install();
    mh::vulkan::install();
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        HANDLE thread = CreateThread(nullptr, 0, initializeThread, nullptr, 0, nullptr);
        if (thread)
            CloseHandle(thread);
    }
    return TRUE;
}
