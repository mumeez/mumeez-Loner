#include "test_framework.h"
#include "hal/esp32/crowpanel_protocol.h"

using namespace eink;
using namespace eink::esp32;

TEST_CASE(crowpanel_dual_ssd1683_buffer_split_and_polarity) {
    Framebuffer fb;
    fb.clear(false);  // all white paper

    // Set top-left pixel (0, 0) in master half and bottom-right pixel (791, 271) in slave half
    fb.setPixel(0, 0, true);
    fb.setPixel(791, 271, true);

    std::vector<uint8_t> left, right;
    splitDualSsd1683Buffers(fb, left, right);

    CHECK_EQ(left.size(), kHalfBufferBytes);
    CHECK_EQ(right.size(), kHalfBufferBytes);

    // Master (0, 0) -> byte 0, bit 7 cleared to 0 (SSD1683 black)
    CHECK_EQ(left[0], static_cast<uint8_t>(0x7F));
    CHECK_EQ(left[1], static_cast<uint8_t>(0xFF));

    // Slave (791 - 396 = 395, 271) -> row 271, col 395 (byte 49, bit 3 -> mask 0x10 cleared -> 0xEF)
    size_t rxIdx = static_cast<size_t>(271 * kHalfRowBytes + (395 >> 3));
    uint8_t expectedMask = static_cast<uint8_t>(~(0x80 >> (395 & 7)));
    CHECK_EQ(right[rxIdx], expectedMask);
}
