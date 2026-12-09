#include "mh_font.h"

#include <windows.h>

#include <cstddef>
#include <new>

namespace mh {
namespace {

FontAtlas atlas;

void buildAtlas() noexcept {
    if (atlas.ready)
        return;

    HFONT font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!font)
        font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           FIXED_PITCH | FF_MODERN, L"Courier New");
    HDC dc = CreateCompatibleDC(nullptr);
    if (!font || !dc) {
        if (font)
            DeleteObject(font);
        if (dc)
            DeleteDC(dc);
        return;
    }

    HGDIOBJ old_font = SelectObject(dc, font);
    TEXTMETRICW metrics;
    GetTextMetricsW(dc, &metrics);
    atlas.line_height = static_cast<float>(metrics.tmHeight + 4);

    MAT2 transform{};
    transform.eM11.value = 1;
    transform.eM22.value = 1;

    constexpr int size = FontAtlas::kSize;
    int cursor_x = 0;
    int cursor_y = 0;
    for (int code = FontAtlas::kFirstChar; code <= FontAtlas::kLastChar; ++code) {
        FontGlyph& glyph = atlas.glyphs[code - FontAtlas::kFirstChar];
        GLYPHMETRICS gm{};
        const DWORD bytes = GetGlyphOutlineW(dc, static_cast<UINT>(code), GGO_GRAY8_BITMAP, &gm,
                                             0, nullptr, &transform);
        if (bytes == GDI_ERROR || bytes == 0) {
            glyph.advance = static_cast<float>(metrics.tmAveCharWidth);
            continue;
        }

        unsigned char* bits = new (std::nothrow) unsigned char[bytes];
        if (!bits)
            break;
        if (GetGlyphOutlineW(dc, static_cast<UINT>(code), GGO_GRAY8_BITMAP, &gm, bytes, bits,
                             &transform) == GDI_ERROR) {
            delete[] bits;
            continue;
        }

        const int width = static_cast<int>(gm.gmBlackBoxX);
        const int height = static_cast<int>(gm.gmBlackBoxY);
        if (width > 0 && height > 0 && cursor_x + width < size && cursor_y + height < size) {
            const int pitch = (width + 3) & ~3;
            for (int row = 0; row < height; ++row) {
                for (int column = 0; column < width; ++column) {
                    const int value = bits[row * pitch + column] * 255 / 64;
                    const std::size_t offset =
                        (static_cast<std::size_t>(cursor_y + row) * size + cursor_x + column) * 4;
                    atlas.pixels[offset] = 255;
                    atlas.pixels[offset + 1] = 255;
                    atlas.pixels[offset + 2] = 255;
                    atlas.pixels[offset + 3] = static_cast<unsigned char>(value);
                }
            }

            glyph.u0 = static_cast<float>(cursor_x) / size;
            glyph.v0 = static_cast<float>(cursor_y) / size;
            glyph.u1 = static_cast<float>(cursor_x + width) / size;
            glyph.v1 = static_cast<float>(cursor_y + height) / size;
            glyph.width = static_cast<float>(width);
            glyph.height = static_cast<float>(height);
            glyph.offset_x = static_cast<float>(gm.gmptGlyphOrigin.x);
            glyph.offset_y = static_cast<float>(metrics.tmAscent - gm.gmptGlyphOrigin.y);

            cursor_x += width + 1;
            if (cursor_x + 16 >= size) {
                cursor_x = 0;
                cursor_y += metrics.tmHeight + 2;
            }
        }
        glyph.advance = static_cast<float>(gm.gmCellIncX);
        delete[] bits;
    }

    // Reserved opaque texel for solid rectangles.
    const std::size_t white = (static_cast<std::size_t>(size - 1) * size + size - 1) * 4;
    atlas.pixels[white] = atlas.pixels[white + 1] = atlas.pixels[white + 2] = 255;
    atlas.pixels[white + 3] = 255;

    SelectObject(dc, old_font);
    DeleteObject(font);
    DeleteDC(dc);
    atlas.ready = true;
}

} // namespace

const FontAtlas& fontAtlas() noexcept {
    buildAtlas();
    return atlas;
}

} // namespace mh
