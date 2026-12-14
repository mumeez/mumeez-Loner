#include "gfx/framebuffer.h"

#include <algorithm>
#include <cstring>

namespace eink {

Rect Rect::unionWith(const Rect& other) const {
    if (empty()) return other;
    if (other.empty()) return *this;
    int x0 = std::min(x, other.x);
    int y0 = std::min(y, other.y);
    int x1 = std::max(x + w, other.x + other.w);
    int y1 = std::max(y + h, other.y + other.h);
    return Rect{x0, y0, x1 - x0, y1 - y0};
}

Rect Rect::clampToScreen() const {
    if (empty()) return {};
    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(kScreenWidth, x + w);
    int y1 = std::min(kScreenHeight, y + h);
    if (x1 <= x0 || y1 <= y0) return {};
    return Rect{x0, y0, x1 - x0, y1 - y0};
}

Rect Rect::alignTo8Px() const {
    Rect c = clampToScreen();
    if (c.empty()) return {};
    int x0 = (c.x / 8) * 8;
    int x1 = ((c.x + c.w + 7) / 8) * 8;
    x1 = std::min(kScreenWidth, x1);
    return Rect{x0, c.y, x1 - x0, c.h};
}

RefreshMode RefreshPolicy::decide(bool forceFull) {
    if (forceFull) {
        partialCount_ = 0;
        return RefreshMode::Full;
    }
    ++partialCount_;
    if (partialCount_ >= threshold_) {
        partialCount_ = 0;
        return RefreshMode::Full;
    }
    return RefreshMode::Partial;
}

void RefreshPolicy::setThreshold(int threshold) {
    threshold_ = threshold > 0 ? threshold : 8;
    if (partialCount_ >= threshold_) {
        partialCount_ = 0;
    }
}

Framebuffer::Framebuffer() : buffer_(static_cast<size_t>(kRowBytes * kScreenHeight), 0) {}

void Framebuffer::clear(bool ink) {
    std::memset(buffer_.data(), ink ? 0xFF : 0x00, buffer_.size());
    markDirty(Rect{0, 0, kScreenWidth, kScreenHeight});
}

void Framebuffer::setPixel(int x, int y, bool ink) {
    if (x < 0 || x >= kScreenWidth || y < 0 || y >= kScreenHeight) return;
    size_t idx = static_cast<size_t>(y * kRowBytes + (x >> 3));
    uint8_t mask = static_cast<uint8_t>(0x80 >> (x & 7));
    if (ink) {
        buffer_[idx] |= mask;
    } else {
        buffer_[idx] &= static_cast<uint8_t>(~mask);
    }
    markDirty(Rect{x, y, 1, 1});
}

bool Framebuffer::getPixel(int x, int y) const {
    if (x < 0 || x >= kScreenWidth || y < 0 || y >= kScreenHeight) return false;
    size_t idx = static_cast<size_t>(y * kRowBytes + (x >> 3));
    uint8_t mask = static_cast<uint8_t>(0x80 >> (x & 7));
    return (buffer_[idx] & mask) != 0;
}

void Framebuffer::drawHLine(int x, int y, int len, bool ink) {
    if (len <= 0 || y < 0 || y >= kScreenHeight) return;
    int x0 = std::max(0, x);
    int x1 = std::min(kScreenWidth, x + len);
    for (int px = x0; px < x1; ++px) {
        setPixel(px, y, ink);
    }
}

void Framebuffer::drawVLine(int x, int y, int len, bool ink) {
    if (len <= 0 || x < 0 || x >= kScreenWidth) return;
    int y0 = std::max(0, y);
    int y1 = std::min(kScreenHeight, y + len);
    for (int py = y0; py < y1; ++py) {
        setPixel(x, py, ink);
    }
}

void Framebuffer::drawRect(int x, int y, int w, int h, bool ink) {
    if (w <= 0 || h <= 0) return;
    drawHLine(x, y, w, ink);
    drawHLine(x, y + h - 1, w, ink);
    drawVLine(x, y, h, ink);
    drawVLine(x + w - 1, y, h, ink);
}

void Framebuffer::fillRect(int x, int y, int w, int h, bool ink) {
    if (w <= 0 || h <= 0) return;
    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(kScreenWidth, x + w);
    int y1 = std::min(kScreenHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            setPixel(px, py, ink);
        }
    }
}

void Framebuffer::blit1Bit(const uint8_t* srcBits, int srcW, int srcH, int dstX, int dstY) {
    if (!srcBits || srcW <= 0 || srcH <= 0) return;
    int srcRowBytes = (srcW + 7) / 8;
    for (int sy = 0; sy < srcH; ++sy) {
        int py = dstY + sy;
        if (py < 0 || py >= kScreenHeight) continue;
        for (int sx = 0; sx < srcW; ++sx) {
            int px = dstX + sx;
            if (px < 0 || px >= kScreenWidth) continue;
            uint8_t byte = srcBits[sy * srcRowBytes + (sx >> 3)];
            bool ink = (byte & (0x80 >> (sx & 7))) != 0;
            setPixel(px, py, ink);
        }
    }
}

void Framebuffer::markDirty(const Rect& r) {
    Rect clamped = r.clampToScreen();
    if (!clamped.empty()) {
        dirty_ = dirty_.unionWith(clamped);
    }
}

}  // namespace eink
