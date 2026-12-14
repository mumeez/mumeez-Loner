#include "epub/cover_cache.h"
#include "gfx/dither.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace eink::epub {

namespace {

uint32_t readBE32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

uint64_t fnv1a64(std::string_view s) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = static_cast<int>(a) + static_cast<int>(b) - static_cast<int>(c);
    int pa = std::abs(p - a);
    int pb = std::abs(p - b);
    int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

// Lightweight portable 8-bit PNG decoder (Grayscale, RGB, RGBA, Gray+Alpha) -> 8-bit grayscale
bool decodePngToGray(const std::string& bytes, std::vector<uint8_t>& outGray, int& outW, int& outH) {
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (bytes.size() < 33 || std::memcmp(bytes.data(), kSig, 8) != 0) return false;

    const auto* p = reinterpret_cast<const uint8_t*>(bytes.data());
    size_t pos = 8;
    int w = 0, h = 0;
    uint8_t bitDepth = 0, colorType = 0;
    std::vector<uint8_t> idat;

    while (pos + 12 <= bytes.size()) {
        uint32_t len = readBE32(p + pos);
        uint32_t type = readBE32(p + pos + 4);
        if (pos + 12 + len > bytes.size()) return false;
        const uint8_t* chunk = p + pos + 8;

        if (type == 0x49484452u && len >= 13) {  // IHDR
            w = static_cast<int>(readBE32(chunk));
            h = static_cast<int>(readBE32(chunk + 4));
            bitDepth = chunk[8];
            colorType = chunk[9];
            uint8_t interlace = chunk[12];
            if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || bitDepth != 8 || interlace != 0) {
                return false;
            }
        } else if (type == 0x49444154u) {  // IDAT
            idat.insert(idat.end(), chunk, chunk + len);
        } else if (type == 0x49454E44u) {  // IEND
            break;
        }
        pos += 12 + len;
    }

    int bpp = 0;
    if (colorType == 0) bpp = 1;       // Gray
    else if (colorType == 2) bpp = 3;  // RGB
    else if (colorType == 4) bpp = 2;  // Gray+Alpha
    else if (colorType == 6) bpp = 4;  // RGBA
    else return false;

    size_t stride = static_cast<size_t>(w) * bpp;
    size_t rawSize = (stride + 1) * static_cast<size_t>(h);
    if (rawSize == 0 || rawSize > 32 * 1024 * 1024) return false;

    std::vector<uint8_t> raw(rawSize);
    uLongf destLen = static_cast<uLongf>(rawSize);
    if (uncompress(raw.data(), &destLen, idat.data(), static_cast<uLong>(idat.size())) != Z_OK) {
        return false;
    }

    std::vector<uint8_t> prevRow(stride, 0);
    std::vector<uint8_t> curRow(stride, 0);
    outGray.resize(static_cast<size_t>(w * h));
    outW = w;
    outH = h;

    for (int y = 0; y < h; ++y) {
        const uint8_t* src = raw.data() + static_cast<size_t>(y) * (stride + 1);
        uint8_t filter = src[0];
        for (size_t i = 0; i < stride; ++i) {
            uint8_t x = src[1 + i];
            uint8_t a = (i >= static_cast<size_t>(bpp)) ? curRow[i - bpp] : 0;
            uint8_t b = prevRow[i];
            uint8_t c = (i >= static_cast<size_t>(bpp)) ? prevRow[i - bpp] : 0;
            switch (filter) {
                case 0: curRow[i] = x; break;
                case 1: curRow[i] = static_cast<uint8_t>(x + a); break;
                case 2: curRow[i] = static_cast<uint8_t>(x + b); break;
                case 3: curRow[i] = static_cast<uint8_t>(x + ((a + b) >> 1)); break;
                case 4: curRow[i] = static_cast<uint8_t>(x + paeth(a, b, c)); break;
                default: return false;
            }
        }
        for (int x = 0; x < w; ++x) {
            uint8_t luma = 255;
            if (colorType == 0 || colorType == 4) {
                luma = curRow[static_cast<size_t>(x * bpp)];
            } else {
                uint8_t r = curRow[static_cast<size_t>(x * bpp)];
                uint8_t g = curRow[static_cast<size_t>(x * bpp + 1)];
                uint8_t b = curRow[static_cast<size_t>(x * bpp + 2)];
                luma = static_cast<uint8_t>((77 * r + 150 * g + 29 * b) >> 8);
            }
            outGray[static_cast<size_t>(y * w + x)] = luma;
        }
        prevRow.swap(curRow);
    }
    return true;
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
    if (w <= 0 || h <= 0 || raw.size() != expected) return false;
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

    std::vector<uint8_t> gray;
    int srcW = 0, srcH = 0;
    if (!decodePngToGray(coverBytes, gray, srcW, srcH)) {
        return false;
    }

    int rowBytes = (thumbW + 7) / 8;
    out.width = thumbW;
    out.height = thumbH;
    out.bits.assign(static_cast<size_t>(rowBytes * thumbH), 0);
    ditherGrayToPacked1Bit(gray.data(), srcW, srcH, out.bits.data(), thumbW, thumbH, DitherMode::Atkinson);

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
