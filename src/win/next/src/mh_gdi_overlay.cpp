#include "mh_gdi_overlay.h"

#include <cstdio>
#include <cstring>

#include "mh_font.h"
#include "mh_gpu_metrics.h"
#include "mh_runtime.h"

namespace {

constexpr wchar_t kWindowClass[] = L"MangoHudLayeredOverlay";

HWND target_window = nullptr;
HWND overlay_window = nullptr;
HDC screen_dc = nullptr;
HDC memory_dc = nullptr;
HBITMAP bitmap = nullptr;
void* bits = nullptr;
int width = 0;
int height = 0;
unsigned draw_count = 0;
bool class_registered = false;

LRESULT WINAPI overlayProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    return DefWindowProcW(window, message, wparam, lparam);
}

bool ensureClass() noexcept {
    if (class_registered)
        return true;
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = &overlayProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = kWindowClass;
    class_registered = RegisterClassW(&window_class) != 0 ||
                       GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    return class_registered;
}

void releaseResources() noexcept {
    if (bitmap)
        DeleteObject(bitmap);
    if (memory_dc)
        DeleteDC(memory_dc);
    if (screen_dc)
        ReleaseDC(nullptr, screen_dc);
    if (overlay_window)
        DestroyWindow(overlay_window);
    bitmap = nullptr;
    memory_dc = nullptr;
    screen_dc = nullptr;
    overlay_window = nullptr;
    bits = nullptr;
    width = 0;
    height = 0;
}

bool ensureSurface(int new_width, int new_height) noexcept {
    if (overlay_window && width == new_width && height == new_height && bits)
        return true;
    releaseResources();

    width = new_width;
    height = new_height;
    if (width <= 0 || height <= 0 || !ensureClass())
        return false;

    screen_dc = GetDC(nullptr);
    memory_dc = CreateCompatibleDC(screen_dc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height; // Top-down.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    bitmap = CreateDIBSection(memory_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits)
        return false;
    SelectObject(memory_dc, bitmap);

    RECT client{};
    GetClientRect(target_window, &client);
    POINT origin{0, 0};
    ClientToScreen(target_window, &origin);

    overlay_window = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kWindowClass,
        L"MangoHudOverlay", WS_POPUP, origin.x, origin.y, width, height, nullptr, nullptr,
        GetModuleHandleW(nullptr), nullptr);
    if (!overlay_window)
        return false;
    ShowWindow(overlay_window, SW_SHOWNOACTIVATE);
    return true;
}

void blendPixel(int x, int y, unsigned char r, unsigned char g, unsigned char b,
                unsigned char alpha) noexcept {
    if (x < 0 || y < 0 || x >= width || y >= height)
        return;
    unsigned char* pixel = static_cast<unsigned char*>(bits) + (y * width + x) * 4;
    const unsigned int a = alpha;
    const unsigned int inverse = 255 - a;
    pixel[0] = static_cast<unsigned char>((b * a + pixel[0] * inverse) / 255);
    pixel[1] = static_cast<unsigned char>((g * a + pixel[1] * inverse) / 255);
    pixel[2] = static_cast<unsigned char>((r * a + pixel[2] * inverse) / 255);
    pixel[3] = static_cast<unsigned char>((a + pixel[3] * inverse) / 255);
}

void fillRect(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b,
              unsigned char alpha) noexcept {
    for (int row = y; row < y + h; ++row) {
        for (int column = x; column < x + w; ++column)
            blendPixel(column, row, r, g, b, alpha);
    }
}

void drawGlyph(const mh::FontGlyph& glyph, int x, int y) noexcept {
    const int glyph_width = static_cast<int>(glyph.width);
    const int glyph_height = static_cast<int>(glyph.height);
    const int atlas_x = static_cast<int>(glyph.u0 * mh::FontAtlas::kSize);
    const int atlas_y = static_cast<int>(glyph.v0 * mh::FontAtlas::kSize);
    for (int row = 0; row < glyph_height; ++row) {
        for (int column = 0; column < glyph_width; ++column) {
            const unsigned char alpha =
                mh::fontAtlas().pixels[((atlas_y + row) * mh::FontAtlas::kSize + atlas_x + column) *
                                       4 +
                                       3];
            if (alpha)
                blendPixel(x + column, y + row, 255, 255, 255, alpha);
        }
    }
}

} // namespace

namespace mh::gdi_overlay {

void setTargetWindow(HWND window) noexcept {
    target_window = window;
}

void draw() noexcept {
    if (!target_window || !IsWindow(target_window) || !Runtime::instance().enabled())
        return;

    RECT client{};
    if (!GetClientRect(target_window, &client))
        return;
    const int new_width = client.right - client.left;
    const int new_height = client.bottom - client.top;
    if (!ensureSurface(new_width, new_height) || !bits)
        return;

    std::memset(bits, 0, static_cast<std::size_t>(width) * height * 4);

    const Config& config = Runtime::instance().config();
    const FrameStats& frame = Runtime::instance().frameStats();
    const SystemStats& system = Runtime::instance().systemStats();
    const FontAtlas& font = fontAtlas();

    char lines[5][96];
    int line_count = 0;
    if (config.fps)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "FPS %.1f", frame.fps);
    if (config.frametime)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "Frame %.2f ms  p95 %.2f",
                      frame.avg_ms, frame.p95_ms);
    if (config.cpu)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "CPU %.1f%%", system.cpu_percent);
    if (config.ram)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "RAM %.1f / %.1f GB",
                      system.ram_used / 1073741824.0, system.ram_total / 1073741824.0);
    if (config.gpu) {
        const mh::GpuStats& gpu = mh::gpuStats();
        if (gpu.available)
            std::snprintf(lines[line_count++], sizeof(lines[0]), "GPU %.1f%%", gpu.usage_percent);
        else
            std::snprintf(lines[line_count++], sizeof(lines[0]), "GPU N/A");
    }

    int y = 10;
    for (int line = 0; line < line_count; ++line) {
        const char* text = lines[line];
        float advance = 0.0f;
        for (const char* p = text; *p; ++p) {
            const int index = static_cast<unsigned char>(*p) - FontAtlas::kFirstChar;
            if (index >= 0 && index < FontAtlas::kGlyphCount)
                advance += font.glyphs[index].advance;
        }
        fillRect(6, y, static_cast<int>(advance) + 10,
                 static_cast<int>(font.line_height) + 2, 0, 0, 0, 158);

        int x = 10;
        for (const char* p = text; *p; ++p) {
            const int index = static_cast<unsigned char>(*p) - FontAtlas::kFirstChar;
            if (index < 0 || index >= FontAtlas::kGlyphCount)
                continue;
            const FontGlyph& glyph = font.glyphs[index];
            if (glyph.width > 0.0f && glyph.height > 0.0f) {
                drawGlyph(glyph, x + static_cast<int>(glyph.offset_x),
                          y + static_cast<int>(glyph.offset_y));
            }
            x += static_cast<int>(glyph.advance);
        }
        y += static_cast<int>(font.line_height);
    }

    POINT origin{0, 0};
    ClientToScreen(target_window, &origin);
    POINT destination{origin.x, origin.y};
    SIZE size{static_cast<LONG>(width), static_cast<LONG>(height)};
    POINT source{0, 0};
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(overlay_window, screen_dc, &destination, &size, memory_dc, &source, 0,
                        &blend, ULW_ALPHA);
    ++draw_count;
}

void shutdown() noexcept {
    target_window = nullptr;
    releaseResources();
}

unsigned drawCount() noexcept {
    return draw_count;
}

} // namespace mh::gdi_overlay
