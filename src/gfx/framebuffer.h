#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace eink {

constexpr int kScreenWidth = 792;
constexpr int kScreenHeight = 272;
constexpr int kRowBytes = kScreenWidth / 8;  // 99 bytes per row

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool empty() const { return w <= 0 || h <= 0; }
    Rect unionWith(const Rect& other) const;
    Rect clampToScreen() const;
    Rect alignTo8Px() const;

    bool operator==(const Rect& o) const {
        return x == o.x && y == o.y && w == o.w && h == o.h;
    }
    bool operator!=(const Rect& o) const { return !(*this == o); }
};

enum class RefreshMode {
    None,
    Partial,
    Full
};

class RefreshPolicy {
public:
    explicit RefreshPolicy(int fullRefreshThreshold = 8)
        : threshold_(fullRefreshThreshold > 0 ? fullRefreshThreshold : 8) {}

    RefreshMode decide(bool forceFull);
    void setThreshold(int threshold);
    int threshold() const { return threshold_; }
    int partialCount() const { return partialCount_; }
    void reset() { partialCount_ = 0; }

private:
    int threshold_;
    int partialCount_ = 0;
};

class Framebuffer {
public:
    Framebuffer();

    // ink == false -> matte white paper (0); ink == true -> dark ink (1)
    void clear(bool ink = false);
    void setPixel(int x, int y, bool ink);
    bool getPixel(int x, int y) const;

    void drawHLine(int x, int y, int len, bool ink = true);
    void drawVLine(int x, int y, int len, bool ink = true);
    void drawRect(int x, int y, int w, int h, bool ink = true);
    void fillRect(int x, int y, int w, int h, bool ink = true);
    void blit1Bit(const uint8_t* srcBits, int srcW, int srcH, int dstX, int dstY);

    Rect dirtyRect() const { return dirty_; }
    void markDirty(const Rect& r);
    void clearDirty() { dirty_ = {}; }

    const uint8_t* data() const { return buffer_.data(); }
    uint8_t* mutableData() { return buffer_.data(); }
    size_t sizeBytes() const { return buffer_.size(); }

private:
    std::vector<uint8_t> buffer_;
    Rect dirty_;
};

}  // namespace eink
