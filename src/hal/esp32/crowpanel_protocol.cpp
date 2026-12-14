#include "hal/esp32/crowpanel_protocol.h"

#include <algorithm>

namespace eink::esp32 {

void splitDualSsd1683Buffers(
    const Framebuffer& fb,
    std::vector<uint8_t>& leftMaster,
    std::vector<uint8_t>& rightSlave) {
    // SSD1683 RAM: 0xFF = white paper, 0x00 = black ink
    leftMaster.assign(kHalfBufferBytes, 0xFF);
    rightSlave.assign(kHalfBufferBytes, 0xFF);

    for (int y = 0; y < kScreenHeight; ++y) {
        // Left half: x in [0, 396) -> columns 0..395 of master SSD1683
        for (int x = 0; x < 396; ++x) {
            if (fb.getPixel(x, y)) {
                size_t idx = static_cast<size_t>(y * kHalfRowBytes + (x >> 3));
                leftMaster[idx] &= static_cast<uint8_t>(~(0x80 >> (x & 7)));
            }
        }
        // Right half: x in [396, 792) -> columns 0..395 of slave SSD1683
        for (int x = 396; x < kScreenWidth; ++x) {
            if (fb.getPixel(x, y)) {
                int rx = x - 396;
                size_t idx = static_cast<size_t>(y * kHalfRowBytes + (rx >> 3));
                rightSlave[idx] &= static_cast<uint8_t>(~(0x80 >> (rx & 7)));
            }
        }
    }
}

}  // namespace eink::esp32
