#include "gfx/dither.h"

#include <algorithm>
#include <vector>

namespace eink {

namespace {

static const uint8_t kBayer4[4][4] = {
    {  0, 128,  32, 160 },
    {192,  64, 224,  96 },
    { 48, 176,  16, 144 },
    {240, 112, 208,  80 }
};

void resizeBilinear(const uint8_t* src, int srcW, int srcH, std::vector<float>& dst, int dstW, int dstH) {
    dst.resize(static_cast<size_t>(dstW * dstH));
    for (int y = 0; y < dstH; ++y) {
        float sy = (dstH > 1) ? (static_cast<float>(y) * (srcH - 1) / (dstH - 1)) : 0.0f;
        int y0 = static_cast<int>(sy);
        int y1 = std::min(srcH - 1, y0 + 1);
        float fy = sy - y0;
        for (int x = 0; x < dstW; ++x) {
            float sx = (dstW > 1) ? (static_cast<float>(x) * (srcW - 1) / (dstW - 1)) : 0.0f;
            int x0 = static_cast<int>(sx);
            int x1 = std::min(srcW - 1, x0 + 1);
            float fx = sx - x0;
            float p00 = src[y0 * srcW + x0];
            float p10 = src[y0 * srcW + x1];
            float p01 = src[y1 * srcW + x0];
            float p11 = src[y1 * srcW + x1];
            float top = p00 + (p10 - p00) * fx;
            float bot = p01 + (p11 - p01) * fx;
            dst[static_cast<size_t>(y * dstW + x)] = top + (bot - top) * fy;
        }
    }
}

void runDither(std::vector<float>& buf, int w, int h, DitherMode mode, std::vector<uint8_t>& outInk) {
    outInk.assign(static_cast<size_t>(w * h), 0);
    if (mode == DitherMode::Bayer4x4) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float v = buf[static_cast<size_t>(y * w + x)];
                outInk[static_cast<size_t>(y * w + x)] = (v < static_cast<float>(kBayer4[y & 3][x & 3])) ? 1 : 0;
            }
        }
        return;
    }

    // Atkinson error diffusion (crisp highlights & clean e-ink paper whites)
    auto addErr = [&](int x, int y, float e) {
        if (x >= 0 && x < w && y >= 0 && y < h) {
            buf[static_cast<size_t>(y * w + x)] += e;
        }
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float oldVal = buf[static_cast<size_t>(y * w + x)];
            bool ink = oldVal < 128.0f;
            outInk[static_cast<size_t>(y * w + x)] = ink ? 1 : 0;
            float newVal = ink ? 0.0f : 255.0f;
            float err = (oldVal - newVal) / 8.0f;
            addErr(x + 1, y, err);
            addErr(x + 2, y, err);
            addErr(x - 1, y + 1, err);
            addErr(x, y + 1, err);
            addErr(x + 1, y + 1, err);
            addErr(x, y + 2, err);
        }
    }
}

}  // namespace

void ditherGrayTo1Bit(
    const uint8_t* gray,
    int srcW,
    int srcH,
    Framebuffer& fb,
    int dstX,
    int dstY,
    int dstW,
    int dstH,
    DitherMode mode) {
    if (!gray || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return;
    std::vector<float> scaled;
    resizeBilinear(gray, srcW, srcH, scaled, dstW, dstH);
    std::vector<uint8_t> ink;
    runDither(scaled, dstW, dstH, mode, ink);
    for (int y = 0; y < dstH; ++y) {
        for (int x = 0; x < dstW; ++x) {
            fb.setPixel(dstX + x, dstY + y, ink[static_cast<size_t>(y * dstW + x)] != 0);
        }
    }
}

void ditherGrayToPacked1Bit(
    const uint8_t* gray,
    int srcW,
    int srcH,
    uint8_t* dstBits,
    int dstW,
    int dstH,
    DitherMode mode) {
    if (!gray || !dstBits || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return;
    std::vector<float> scaled;
    resizeBilinear(gray, srcW, srcH, scaled, dstW, dstH);
    std::vector<uint8_t> ink;
    runDither(scaled, dstW, dstH, mode, ink);

    int rowBytes = (dstW + 7) / 8;
    std::fill(dstBits, dstBits + rowBytes * dstH, 0);
    for (int y = 0; y < dstH; ++y) {
        for (int x = 0; x < dstW; ++x) {
            if (ink[static_cast<size_t>(y * dstW + x)] != 0) {
                dstBits[y * rowBytes + (x >> 3)] |= static_cast<uint8_t>(0x80 >> (x & 7));
            }
        }
    }
}

}  // namespace eink
