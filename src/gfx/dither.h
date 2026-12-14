#pragma once

#include <cstdint>

#include "gfx/framebuffer.h"

namespace eink {

enum class DitherMode {
    Atkinson,
    Bayer4x4
};

// Converts an 8-bit grayscale buffer (0 = black/ink, 255 = white/paper)
// with bilinear scaling to 1-bit monochrome inside fb at [dstX, dstY, dstW, dstH].
void ditherGrayTo1Bit(
    const uint8_t* gray,
    int srcW,
    int srcH,
    Framebuffer& fb,
    int dstX,
    int dstY,
    int dstW,
    int dstH,
    DitherMode mode = DitherMode::Atkinson);

// Same as above, writing packed 1-bit rows (MSB first, 1 = ink) into dstBits.
void ditherGrayToPacked1Bit(
    const uint8_t* gray,
    int srcW,
    int srcH,
    uint8_t* dstBits,
    int dstW,
    int dstH,
    DitherMode mode = DitherMode::Atkinson);

}  // namespace eink
