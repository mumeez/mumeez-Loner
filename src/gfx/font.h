#pragma once

#include <cstdint>
#include <string_view>

#include "gfx/framebuffer.h"

namespace eink {

enum class FontFamily {
    Serif,
    Sans,
    Mono,
    Atkinson
};

inline FontFamily nextReadingFont(FontFamily family) {
    if (family == FontFamily::Serif) return FontFamily::Sans;
    if (family == FontFamily::Sans) return FontFamily::Atkinson;
    return FontFamily::Serif;
}

enum class FontWeight {
    Regular,
    Bold,
    Italic
};

enum class FontSize {
    Small,
    Medium,
    Large,
    H3,
    H2,
    H1,
    Display,
    Pt6,
    Pt8,
    Pt10
};

inline FontSize nextReadingSize(FontSize size) {
    if (size == FontSize::Pt6) return FontSize::Pt8;
    if (size == FontSize::Pt8) return FontSize::Pt10;
    return FontSize::Pt6;
}

inline const char* readingSizeName(FontSize size) {
    if (size == FontSize::Pt6) return "6 pt";
    if (size == FontSize::Pt10) return "10 pt";
    return "8 pt";
}

struct Glyph {
    uint32_t codepoint;
    uint16_t width;
    uint16_t height;
    int16_t xOffset;
    int16_t yOffset;  // Offset from baseline (positive = downward from top of line box)
    uint16_t xAdvance;
    uint32_t bitmapOffset;
};

struct Font {
    const char* name;
    int lineHeight;
    int ascent;
    const Glyph* glyphs;
    int glyphCount;
    const uint8_t* bitmap;
};

const Font& getFont(FontFamily family, FontWeight weight, FontSize size);
uint32_t nextUtf8Codepoint(std::string_view& s);
const Glyph* findGlyph(const Font& font, uint32_t codepoint);
int measureText(const Font& font, std::string_view utf8);
int drawText(Framebuffer& fb, const Font& font, int x, int y, std::string_view utf8, int maxWidth = -1, bool wordFocus = false);

}  // namespace eink
