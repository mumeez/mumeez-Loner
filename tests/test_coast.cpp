#include "test_framework.h"
#include "art/coast.h"
#include "gfx/dither.h"

#include <vector>

using namespace eink;

TEST_CASE(dither_gray_to_1bit_balance_and_white) {
    std::vector<uint8_t> mid(64 * 64, 128);
    Framebuffer fb;
    ditherGrayTo1Bit(mid.data(), 64, 64, fb, 0, 0, 64, 64, DitherMode::Atkinson);

    int inkCount = 0;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            if (fb.getPixel(x, y)) ++inkCount;
        }
    }
    CHECK(inkCount > 64 * 64 * 35 / 100);
    CHECK(inkCount < 64 * 64 * 65 / 100);

    std::vector<uint8_t> white(32 * 32, 255);
    Framebuffer fbWhite;
    ditherGrayTo1Bit(white.data(), 32, 32, fbWhite, 0, 0, 32, 32, DitherMode::Atkinson);
    int whiteInk = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            if (fbWhite.getPixel(x, y)) ++whiteInk;
    CHECK_EQ(whiteInk, 0);
}

TEST_CASE(el_faro_coast_renders_deterministically_inside_bounds) {
    Framebuffer fb1, fb2;
    Rect bounds{40, 20, 420, 210};
    art::drawElFaroCoast(fb1, bounds, 0);
    art::drawElFaroCoast(fb2, bounds, 0);

    int ink = 0;
    for (int y = 0; y < kScreenHeight; ++y) {
        for (int x = 0; x < kScreenWidth; ++x) {
            bool p1 = fb1.getPixel(x, y);
            bool p2 = fb2.getPixel(x, y);
            CHECK_EQ(p1, p2);
            if (p1) {
                CHECK(x >= bounds.x && x < bounds.x + bounds.w);
                CHECK(y >= bounds.y && y < bounds.y + bounds.h);
                ++ink;
            }
        }
    }
    int total = bounds.w * bounds.h;
    CHECK(ink > total * 10 / 100);
    CHECK(ink < total * 70 / 100);
}

TEST_CASE(mumeez_wordmark_draws_pixels) {
    Framebuffer fb;
    art::drawMumeezWordmark(fb, 16, 12, 2);
    CHECK(!fb.dirtyRect().empty());
    CHECK(fb.dirtyRect().x >= 16);
    CHECK(fb.dirtyRect().y >= 12);
}
