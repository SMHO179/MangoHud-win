#include <windows.h>

#include <cstdio>

#include "mh_config.h"
#include "mh_gl.h"
#include "mh_metrics.h"
#include "mh_runtime.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);   \
            ++failures;                                                         \
        }                                                                       \
    } while (false)

LRESULT WINAPI windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    return DefWindowProcW(window, message, wparam, lparam);
}

using WglCreateContextAttribsFn = HGLRC(APIENTRY*)(HDC, HGLRC, const int*);

} // namespace

int main() {
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = &windowProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"MangoHudGlRuntimeTest";
    if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        std::printf("SKIP: cannot register window class\n");
        return 0;
    }
    HWND window = CreateWindowExW(0, window_class.lpszClassName, L"MangoHudGlRuntimeTest",
                                  WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr, nullptr,
                                  window_class.hInstance, nullptr);
    if (!window) {
        std::printf("SKIP: cannot create window\n");
        return 0;
    }

    HDC dc = GetDC(window);
    PIXELFORMATDESCRIPTOR descriptor{};
    descriptor.nSize = sizeof(descriptor);
    descriptor.nVersion = 1;
    descriptor.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    descriptor.iPixelType = PFD_TYPE_RGBA;
    descriptor.cColorBits = 32;
    descriptor.cDepthBits = 24;
    descriptor.iLayerType = PFD_MAIN_PLANE;
    const int pixel_format = ChoosePixelFormat(dc, &descriptor);
    if (pixel_format == 0 || !SetPixelFormat(dc, pixel_format, &descriptor)) {
        std::printf("SKIP: cannot set pixel format\n");
        ReleaseDC(window, dc);
        DestroyWindow(window);
        return 0;
    }

    HGLRC context = wglCreateContext(dc);
    if (!context || !wglMakeCurrent(dc, context)) {
        std::printf("SKIP: cannot create GL context\n");
        ReleaseDC(window, dc);
        DestroyWindow(window);
        return 0;
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
    const auto create_attribs =
        reinterpret_cast<WglCreateContextAttribsFn>(wglGetProcAddress("wglCreateContextAttribsARB"));
#pragma GCC diagnostic pop
    constexpr int attribs[] = {0x2091, 3, 0x2092, 3, 0x9126, 0x00000001, 0};
    HGLRC core = create_attribs ? create_attribs(dc, nullptr, attribs) : nullptr;
    if (!core) {
        std::printf("SKIP: OpenGL 3.3 core context unavailable\n");
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context);
        ReleaseDC(window, dc);
        DestroyWindow(window);
        return 0;
    }
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(context);
    context = core;
    wglMakeCurrent(dc, context);

    mh::Runtime::instance().initialize(mh::Config{});
    CHECK(mh::gl::install());

    for (int i = 0; i < 10; ++i)
        SwapBuffers(dc);
    constexpr int kTimedPresents = 200;
    const std::uint64_t start = mh::nowTicks();
    for (int i = 0; i < kTimedPresents; ++i)
        SwapBuffers(dc);
    const std::uint64_t end = mh::nowTicks();
    const double us_per_call = mh::ticksToMs(end - start) * 1000.0 / kTimedPresents;

    Sleep(300);
    SwapBuffers(dc);

    std::printf("GL draws: %u, present+overlay: %.1f us/call\n", mh::gl::drawCount(), us_per_call);
    CHECK(mh::gl::drawCount() > 0);
    CHECK(mh::Runtime::instance().frameStats().frames > 0);

    mh::gl::shutdown();
    mh::Runtime::instance().shutdown();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(context);
    ReleaseDC(window, dc);
    DestroyWindow(window);

    if (failures == 0)
        std::printf("mh_gl_runtime_test: OpenGL 3.3 Present hook and overlay executed\n");
    else
        std::printf("mh_gl_runtime_test: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
