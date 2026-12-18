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

TEST_CASE(focus_boldens_only_the_word_start_without_reflow) {
    for (auto size : {FontSize::Pt6, FontSize::Pt8, FontSize::Pt10}) {
        const auto& font = getFont(FontFamily::Atkinson, FontWeight::Regular, size);
        CHECK(std::strstr(font.name, "Atkinson") != nullptr);
        Framebuffer plain, focus;
        auto width = drawText(plain, font, 0, 0, "Élan, tide");
        CHECK_EQ(drawText(focus, font, 0, 0, "Élan, tide", -1, true), width);
        int added = 0;
        for (int y = 0; y < font.lineHeight; ++y) {
            for (int x = 0; x < width; ++x) {
                if (plain.getPixel(x,y) == focus.getPixel(x,y)) continue;
                CHECK(focus.getPixel(x,y));
                CHECK(x <= measureText(font, "Él") ||
                      (x >= measureText(font, "Élan, ") && x <= measureText(font, "Élan, ti")));
                ++added;
            }
        }
        CHECK(added > 0);
    }
}

TEST_CASE(reader_cycles_three_point_sizes_in_each_family) {
    CHECK(nextReadingSize(FontSize::Pt6) == FontSize::Pt8);
    CHECK(nextReadingSize(FontSize::Pt8) == FontSize::Pt10);
    CHECK(nextReadingSize(FontSize::Pt10) == FontSize::Pt6);
    for (auto family : {FontFamily::Serif, FontFamily::Sans, FontFamily::Atkinson}) {
        int previous = 0;
        for (auto size : {FontSize::Pt6, FontSize::Pt8, FontSize::Pt10}) {
            const auto& font = getFont(family, FontWeight::Regular, size);
            CHECK(std::strstr(font.name, readingSizeName(size)) != nullptr);
            CHECK(font.lineHeight > previous);
            previous = font.lineHeight;
        }
    }
}
