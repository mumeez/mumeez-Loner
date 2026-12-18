#include "gfx/font.h"
#include "gfx/fonts_generated.h"

#include <algorithm>

namespace eink {

const Font& getFont(FontFamily family, FontWeight weight, FontSize size) {
    if (size == FontSize::Pt6 || size == FontSize::Pt8 || size == FontSize::Pt10) {
        if (family == FontFamily::Atkinson) {
            if (size == FontSize::Pt6) return fonts::atkinson_6pt;
            if (size == FontSize::Pt10) return fonts::atkinson_10pt;
            return fonts::atkinson_8pt;
        }
        if (family == FontFamily::Sans) {
            if (size == FontSize::Pt6) return fonts::sans_6pt;
            if (size == FontSize::Pt10) return fonts::sans_10pt;
            return fonts::sans_8pt;
        }
        if (size == FontSize::Pt6) return fonts::serif_6pt;
        if (size == FontSize::Pt10) return fonts::serif_10pt;
        return fonts::serif_8pt;
    }
    if (family == FontFamily::Mono) {
        return (size == FontSize::Small) ? fonts::mono_reg_sm : fonts::mono_reg_md;
    }

    if (family == FontFamily::Sans) {
        if (size == FontSize::Display) return fonts::sans_display;
        if (size == FontSize::H1) return fonts::sans_bold_h1;
        if (size == FontSize::H2) return fonts::sans_bold_h2;
        if (size == FontSize::H3) return fonts::sans_bold_h3;
        if (weight == FontWeight::Bold) return fonts::sans_bold_md;
        if (weight == FontWeight::Italic) return fonts::sans_ital_md;
        if (size == FontSize::Small) return fonts::sans_reg_sm;
        if (size == FontSize::Large) return fonts::sans_reg_lg;
        return fonts::sans_reg_md;
    }

    // Default: Serif (Georgia)
    if (size == FontSize::H1) return fonts::serif_bold_h1;
    if (size == FontSize::H2) return fonts::serif_bold_h2;
    if (size == FontSize::H3) return fonts::serif_bold_h3;
    if (weight == FontWeight::Bold) return fonts::serif_bold_md;
    if (weight == FontWeight::Italic) return fonts::serif_ital_md;
    if (size == FontSize::Small) return fonts::serif_reg_sm;
    if (size == FontSize::Large) return fonts::serif_reg_lg;
    return fonts::serif_reg_md;
}

uint32_t nextUtf8Codepoint(std::string_view& s) {
    if (s.empty()) return 0;
    uint8_t c0 = static_cast<uint8_t>(s[0]);
    if (c0 < 0x80) {
        s.remove_prefix(1);
        return c0;
    }
    if ((c0 & 0xE0) == 0xC0) {
        if (s.size() < 2) {
            s.remove_prefix(s.size());
            return '?';
        }
        uint8_t c1 = static_cast<uint8_t>(s[1]);
        if ((c1 & 0xC0) != 0x80) {
            s.remove_prefix(1);
            return '?';
        }
        s.remove_prefix(2);
        return ((c0 & 0x1Fu) << 6) | (c1 & 0x3Fu);
    }
    if ((c0 & 0xF0) == 0xE0) {
        if (s.size() < 3) {
            s.remove_prefix(s.size());
            return '?';
        }
        uint8_t c1 = static_cast<uint8_t>(s[1]);
        uint8_t c2 = static_cast<uint8_t>(s[2]);
        if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) {
            s.remove_prefix(1);
            return '?';
        }
        s.remove_prefix(3);
        return ((c0 & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
    }
    if ((c0 & 0xF8) == 0xF0) {
        if (s.size() < 4) {
            s.remove_prefix(s.size());
            return '?';
        }
        uint8_t c1 = static_cast<uint8_t>(s[1]);
        uint8_t c2 = static_cast<uint8_t>(s[2]);
        uint8_t c3 = static_cast<uint8_t>(s[3]);
        if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80) {
            s.remove_prefix(1);
            return '?';
        }
        s.remove_prefix(4);
        return ((c0 & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
    }
    s.remove_prefix(1);
    return '?';
}

const Glyph* findGlyph(const Font& font, uint32_t codepoint) {
    int lo = 0;
    int hi = font.glyphCount - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        uint32_t midCp = font.glyphs[mid].codepoint;
        if (midCp == codepoint) return &font.glyphs[mid];
        if (midCp < codepoint) lo = mid + 1;
        else hi = mid - 1;
    }
    // Fallback to '?'
    if (codepoint != '?') return findGlyph(font, '?');
    return nullptr;
}

int measureText(const Font& font, std::string_view utf8) {
    int width = 0;
    while (!utf8.empty()) {
        uint32_t cp = nextUtf8Codepoint(utf8);
        if (const Glyph* g = findGlyph(font, cp)) {
            width += g->xAdvance;
        }
    }
    return width;
}

// Latin letters supported by the baked fonts. Keep punctuation at normal weight.
static bool isLetter(uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
           (cp >= 0xc0 && cp <= 0xff && cp != 0xd7 && cp != 0xf7);
}

int drawText(Framebuffer& fb, const Font& font, int x, int y, std::string_view utf8,
             int maxWidth, bool wordFocus) {
    bool inWord = false;
    int boldLeft = 0;
    int curX = x;
    int baselineY = y + font.ascent;
    while (!utf8.empty()) {
        uint32_t cp = nextUtf8Codepoint(utf8);
        if (wordFocus) {
            bool letter = isLetter(cp);
            if (!letter) boldLeft = 0;
            else if (!inWord) {
                auto rest = utf8;
                int length = 1;
                while (length < 7 && !rest.empty() && isLetter(nextUtf8Codepoint(rest))) ++length;
                boldLeft = (length + 1) / 2;
            }
            inWord = letter;
        }
        const Glyph* g = findGlyph(font, cp);
        if (!g) continue;
        if (maxWidth >= 0 && (curX - x) + g->xAdvance > maxWidth) {
            break;
        }
        if (g->width > 0 && g->height > 0) {
            int gx = curX + g->xOffset;
            int gy = baselineY + g->yOffset;
            int rowBytes = (g->width + 7) / 8;
            const uint8_t* bmp = font.bitmap + g->bitmapOffset;
            for (int ry = 0; ry < g->height; ++ry) {
                for (int rx = 0; rx < g->width; ++rx) {
                    uint8_t byte = bmp[ry * rowBytes + (rx >> 3)];
                    if (byte & (0x80 >> (rx & 7))) {
                        fb.setPixel(gx + rx, gy + ry, true);
                        if (boldLeft > 0) fb.setPixel(gx + rx + 1, gy + ry, true);
                    }
                }
            }
        }
        if (boldLeft > 0) --boldLeft;
        curX += g->xAdvance;
    }
    return curX - x;
}

}  // namespace eink
