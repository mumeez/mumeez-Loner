#pragma once

#include <cstdint>
#include <string_view>

#include "gfx/framebuffer.h"

namespace eink {

enum class FontFamily {
    Serif,
    Sans,
    Mono
};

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
    Display
};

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
int drawText(Framebuffer& fb, const Font& font, int x, int y, std::string_view utf8, int maxWidth = -1);

}  // namespace eink
