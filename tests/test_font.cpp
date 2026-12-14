#include "test_framework.h"
#include "gfx/font.h"

#include <cstring>

using namespace eink;

TEST_CASE(font_families_return_distinct_valid_fonts) {
    const Font& serif = getFont(FontFamily::Serif, FontWeight::Regular, FontSize::Medium);
    const Font& sans = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Medium);
    const Font& mono = getFont(FontFamily::Mono, FontWeight::Regular, FontSize::Medium);

    CHECK(serif.lineHeight > 10);
    CHECK(sans.lineHeight > 10);
    CHECK(mono.lineHeight > 10);
    CHECK(serif.glyphCount > 100);
    CHECK(sans.glyphCount > 100);
    CHECK(std::strcmp(serif.name, sans.name) != 0);
}

TEST_CASE(font_utf8_decoding_and_invalid_bytes) {
    std::string_view s = "El Faro — Mazatlán “Hola”";
    int count = 0;
    bool sawAccentedA = false;
    bool sawEmDash = false;
    while (!s.empty()) {
        uint32_t cp = nextUtf8Codepoint(s);
        ++count;
        if (cp == 0x00E1) sawAccentedA = true;
        if (cp == 0x2014) sawEmDash = true;
    }
    CHECK(count == 25);
    CHECK(sawAccentedA);
    CHECK(sawEmDash);

    // Invalid / truncated UTF-8 sequence must not hang and must return '?'
    std::string bad = "A";
    bad.push_back(static_cast<char>(0xE2));  // truncated 3-byte sequence
    std::string_view badView(bad);
    CHECK_EQ(nextUtf8Codepoint(badView), static_cast<uint32_t>('A'));
    CHECK_EQ(nextUtf8Codepoint(badView), static_cast<uint32_t>('?'));
    CHECK(badView.empty());
}

TEST_CASE(font_measure_and_draw_within_bounds) {
    Framebuffer fb;
    const Font& serif = getFont(FontFamily::Serif, FontWeight::Regular, FontSize::Medium);
    int w = measureText(serif, "El Faro — Mazatlán");
    CHECK(w > 50);

    int drawnW = drawText(fb, serif, 20, 30, "El Faro — Mazatlán", 80);
    CHECK(drawnW > 0);
    CHECK(drawnW <= 80);
    CHECK(!fb.dirtyRect().empty());
    CHECK(fb.dirtyRect().x >= 18);
    CHECK(fb.dirtyRect().x + fb.dirtyRect().w <= 102);
}
