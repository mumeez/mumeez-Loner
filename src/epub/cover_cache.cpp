#include "epub/cover_cache.h"
#include "gfx/dither.h"

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <memory>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace eink::epub {

namespace {

uint64_t fnv1a64(std::string_view s) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

}  // namespace

std::string CoverCache::cachePathForBook(const std::string& bookPath) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(fnv1a64(bookPath)));
    return "/state/covers/" + std::string(buf) + ".1bit";
}

bool CoverCache::loadCached(const hal::Storage& storage, const std::string& bookPath, CachedCover& out) {
    std::string raw;
    if (!storage.readFile(cachePathForBook(bookPath), raw)) return false;
    if (raw.size() < 4) return false;
    const auto* p = reinterpret_cast<const uint8_t*>(raw.data());
    int w = p[0] | (p[1] << 8);
    int h = p[2] | (p[3] << 8);
    size_t expected = 4 + static_cast<size_t>(((w + 7) / 8) * h);
    if (w <= 0 || h <= 0 || w > 96 || h > 144 || raw.size() != expected) return false;
    out.width = w;
    out.height = h;
    out.bits.assign(p + 4, p + raw.size());
    return true;
}

bool CoverCache::ensureCover(
    hal::Storage& storage,
    const EpubReader& epub,
    CachedCover& out,
    int thumbW,
    int thumbH) {
    if (loadCached(storage, epub.meta().path, out)) {
        return true;
    }

    std::string coverBytes;
    if (!epub.extractCoverBytes(coverBytes)) return false;

    const auto* bytes = reinterpret_cast<const stbi_uc*>(coverBytes.data());
    int length = static_cast<int>(coverBytes.size());
    int srcW = 0, srcH = 0, channels = 0;
    if (!stbi_info_from_memory(bytes, length, &srcW, &srcH, &channels) ||
        srcW <= 0 || srcH <= 0 || srcW > 4096 || srcH > 4096 ||
        thumbW <= 0 || thumbH <= 0 || thumbW > 96 || thumbH > 144) return false;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> gray(
        stbi_load_from_memory(bytes, length, &srcW, &srcH, &channels, 1), stbi_image_free);
    if (!gray) return false;

    // Average source pixels before thresholding so fine strokes survive reduction.
    if (srcW >= 2 * thumbW && srcH >= 2 * thumbH) {
        for (int y = 0; y < thumbH; ++y) {
            int top = y * srcH / thumbH, bottom = (y + 1) * srcH / thumbH;
            for (int x = 0; x < thumbW; ++x) {
                int left = x * srcW / thumbW, right = (x + 1) * srcW / thumbW;
                uint64_t sum = 0;
                for (int row = top; row < bottom; ++row)
                    for (int col = left; col < right; ++col)
                        sum += gray.get()[row * srcW + col];
                auto avg = sum / ((bottom - top) * (right - left));
                gray.get()[y * thumbW + x] = static_cast<uint8_t>(std::sqrt(avg * 255.0));
            }
        }
        srcW = thumbW;
        srcH = thumbH;
    }

    int rowBytes = (thumbW + 7) / 8;
    out.width = thumbW;
    out.height = thumbH;
    out.bits.assign(static_cast<size_t>(rowBytes * thumbH), 0);
    ditherGrayToPacked1Bit(gray.get(), srcW, srcH, out.bits.data(), thumbW, thumbH, DitherMode::Atkinson);

    storage.mkdirs("/state/covers");
    std::string serialized;
    serialized.resize(4 + out.bits.size());
    serialized[0] = static_cast<char>(thumbW & 0xFF);
    serialized[1] = static_cast<char>((thumbW >> 8) & 0xFF);
    serialized[2] = static_cast<char>(thumbH & 0xFF);
    serialized[3] = static_cast<char>((thumbH >> 8) & 0xFF);
    std::memcpy(serialized.data() + 4, out.bits.data(), out.bits.size());
    storage.writeFile(cachePathForBook(epub.meta().path), serialized);
    return true;
}

}  // namespace eink::epub
