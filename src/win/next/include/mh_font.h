#pragma once

namespace mh {

struct FontGlyph {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    float width = 0, height = 0;
    float offset_x = 0, offset_y = 0;
    float advance = 0;
};

struct FontAtlas {
    static constexpr int kSize = 256;
    static constexpr int kFirstChar = 32;
    static constexpr int kLastChar = 126;
    static constexpr int kGlyphCount = kLastChar - kFirstChar + 1;

    unsigned char pixels[kSize * kSize * 4]{};
    FontGlyph glyphs[kGlyphCount]{};
    float line_height = 20.0f;
    bool ready = false;
};

// Generated once from a GDI fixed-pitch font. Shared by all backends.
const FontAtlas& fontAtlas() noexcept;

} // namespace mh
