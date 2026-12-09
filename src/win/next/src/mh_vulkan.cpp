#include "mh_vulkan.h"

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

#include <cstring>
#include <windows.h>

#include "mh_gdi_overlay.h"
#include "mh_hook.h"
#include "mh_runtime.h"

namespace {

using mh::Runtime;

using GetProcAddressFn = FARPROC(WINAPI*)(HMODULE, LPCSTR);
using VkGetProcFn = void*(WINAPI*)(void*, const char*);
using VkCreateInstanceFn = int(WINAPI*)(const void*, const void*, void**);
using VkGetDeviceProcFn = void*(WINAPI*)(void*, const char*);
using VkQueuePresentFn = int(WINAPI*)(void*, const void*);
using VkCreateSurfaceFn = int(WINAPI*)(void*, const void*, const void*, void**);

struct Win32SurfaceInfo {
    int sType;
    const void* pNext;
    unsigned int flags;
    HWND hwnd;
    HINSTANCE instance;
};

void* WINAPI wrappedGetInstanceProc(void*, const char*) noexcept;
int WINAPI wrappedCreateInstance(const void*, const void*, void**) noexcept;
void* WINAPI wrappedGetDeviceProc(void*, const char*) noexcept;
int WINAPI wrappedCreateSurface(void*, const void*, const void*, void**) noexcept;
int WINAPI wrappedQueuePresent(void*, const void*) noexcept;

void* real_instance_proc = nullptr;
void* real_create_instance = nullptr;
void* real_device_proc = nullptr;
void* real_queue_present = nullptr;
void* real_create_surface = nullptr;
unsigned present_calls = 0;

void* WINAPI wrappedGetInstanceProc(void* instance, const char* name) noexcept {
    if (!real_instance_proc || !name)
        return nullptr;
    const auto real = reinterpret_cast<VkGetProcFn>(real_instance_proc);
    void* proc = real(instance, name);
    if (!proc)
        return nullptr;
    if (std::strcmp(name, "vkGetInstanceProcAddr") == 0)
        return reinterpret_cast<void*>(&wrappedGetInstanceProc);
    if (std::strcmp(name, "vkCreateInstance") == 0) {
        real_create_instance = proc;
        return reinterpret_cast<void*>(&wrappedCreateInstance);
    }
    if (std::strcmp(name, "vkGetDeviceProcAddr") == 0) {
        real_device_proc = proc;
        return reinterpret_cast<void*>(&wrappedGetDeviceProc);
    }
    if (std::strcmp(name, "vkCreateWin32SurfaceKHR") == 0) {
        real_create_surface = proc;
        return reinterpret_cast<void*>(&wrappedCreateSurface);
    }
    return proc;
}

int WINAPI wrappedCreateInstance(const void* create_info, const void* allocator,
                                 void** instance) noexcept {
    if (!real_create_instance) {
        const auto query = reinterpret_cast<VkGetProcFn>(real_instance_proc);
        real_create_instance = query ? query(nullptr, "vkCreateInstance") : nullptr;
    }
    const auto real = reinterpret_cast<VkCreateInstanceFn>(real_create_instance);
    return real ? real(create_info, allocator, instance) : -3; // VK_ERROR_INITIALIZATION_FAILED
}

void* WINAPI wrappedGetDeviceProc(void* device, const char* name) noexcept {
    if (!real_device_proc || !name)
        return nullptr;
    const auto real = reinterpret_cast<VkGetDeviceProcFn>(real_device_proc);
    void* proc = real(device, name);
    if (!proc)
        return nullptr;
    if (std::strcmp(name, "vkGetDeviceProcAddr") == 0)
        return reinterpret_cast<void*>(&wrappedGetDeviceProc);
    if (std::strcmp(name, "vkQueuePresentKHR") == 0) {
        real_queue_present = proc;
        return reinterpret_cast<void*>(&wrappedQueuePresent);
    }
    return proc;
}

int WINAPI wrappedCreateSurface(void* instance, const void* create_info, const void* allocator,
                                void** surface) noexcept {
    const auto real = reinterpret_cast<VkCreateSurfaceFn>(real_create_surface);
    const int result = real ? real(instance, create_info, allocator, surface) : -3;
    if (result >= 0 && create_info) {
        const auto* info = static_cast<const Win32SurfaceInfo*>(create_info);
        if (info->hwnd)
            mh::gdi_overlay::setTargetWindow(info->hwnd);
    }
    return result;
}

int WINAPI wrappedQueuePresent(void* queue, const void* present_info) noexcept {
    ++present_calls;
    Runtime::instance().onPresent();
    mh::gdi_overlay::draw();
    const auto real = reinterpret_cast<VkQueuePresentFn>(real_queue_present);
    return real ? real(queue, present_info) : -3;
}

mh::IATHook get_proc_hook;
void* original_get_proc = nullptr;

FARPROC WINAPI hookedGetProcAddress(HMODULE module, LPCSTR name) noexcept {
    const auto original = reinterpret_cast<GetProcAddressFn>(original_get_proc);
    FARPROC result = original ? original(module, name) : nullptr;
    if (result && name && std::strcmp(name, "vkGetInstanceProcAddr") == 0) {
        if (!real_instance_proc)
            real_instance_proc = reinterpret_cast<void*>(result);
        return reinterpret_cast<FARPROC>(&wrappedGetInstanceProc);
    }
    return result;
}

} // namespace

namespace mh::vulkan {

bool install() noexcept {
    return get_proc_hook.installGlobal("kernel32.dll", "GetProcAddress",
                                       reinterpret_cast<void*>(&hookedGetProcAddress),
                                       &original_get_proc);
}

void shutdown() noexcept {
    get_proc_hook.uninstall();
    original_get_proc = nullptr;
    real_instance_proc = nullptr;
    real_create_instance = nullptr;
    real_device_proc = nullptr;
    real_queue_present = nullptr;
    real_create_surface = nullptr;
}

unsigned presentCalls() noexcept {
    return present_calls;
}

} // namespace mh::vulkan
