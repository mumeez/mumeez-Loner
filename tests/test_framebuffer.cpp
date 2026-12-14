#include "test_framework.h"
#include "gfx/framebuffer.h"

using namespace eink;

TEST_CASE(framebuffer_starts_white_and_tracks_dirty) {
    Framebuffer fb;
    CHECK_EQ(fb.sizeBytes(), static_cast<size_t>(kRowBytes * kScreenHeight));
    CHECK(!fb.getPixel(0, 0));
    CHECK(!fb.getPixel(791, 271));
    CHECK(fb.dirtyRect().empty());

    fb.setPixel(10, 5, true);
    CHECK(fb.getPixel(10, 5));
    CHECK(!fb.getPixel(11, 5));
    CHECK(fb.dirtyRect() == (Rect{10, 5, 1, 1}));

    fb.setPixel(20, 15, true);
    CHECK(fb.dirtyRect() == (Rect{10, 5, 11, 11}));

    fb.clearDirty();
    CHECK(fb.dirtyRect().empty());
}

TEST_CASE(framebuffer_ignores_out_of_bounds) {
    Framebuffer fb;
    fb.setPixel(-1, 0, true);
    fb.setPixel(0, -1, true);
    fb.setPixel(792, 0, true);
    fb.setPixel(0, 272, true);
    CHECK(fb.dirtyRect().empty());
    CHECK(!fb.getPixel(-1, 0));
    CHECK(!fb.getPixel(792, 272));
}

TEST_CASE(rect_align_to_8px_and_clamp) {
    Rect r{3, 10, 10, 20};
    Rect aligned = r.alignTo8Px();
    CHECK(aligned == (Rect{0, 10, 16, 20}));

    Rect edge{789, 260, 20, 30};
    Rect clamped = edge.alignTo8Px();
    CHECK(clamped == (Rect{784, 260, 8, 12}));
}

TEST_CASE(refresh_policy_escalates_to_full_at_threshold) {
    RefreshPolicy policy(8);
    for (int i = 0; i < 7; ++i) {
        CHECK(policy.decide(false) == RefreshMode::Partial);
    }
    CHECK(policy.decide(false) == RefreshMode::Full);
    CHECK_EQ(policy.partialCount(), 0);
    CHECK(policy.decide(false) == RefreshMode::Partial);
    CHECK(policy.decide(true) == RefreshMode::Full);
    CHECK_EQ(policy.partialCount(), 0);
}
