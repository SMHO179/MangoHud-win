#include <windows.h>

namespace {

void* WINAPI fakeProc(void*, ...) {
    return reinterpret_cast<void*>(&fakeProc);
}

} // namespace

extern "C" __declspec(dllexport) void* WINAPI vkGetInstanceProcAddr(void*, const char*) {
    return reinterpret_cast<void*>(&fakeProc);
}
