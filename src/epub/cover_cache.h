#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "epub/epub_reader.h"
#include "hal/hal.h"

namespace eink::epub {

struct CachedCover {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bits;  // Packed 1-bit MSB-first, 1 = ink
};

class CoverCache {
public:
    static std::string cachePathForBook(const std::string& bookPath);

    // Ensures a dithered 1-bit cover exists in /state/covers/<hash>.1bit.
    // Returns true if loaded from cache or newly extracted; false if book has no valid cover.
    static bool ensureCover(
        hal::Storage& storage,
        const EpubReader& epub,
        CachedCover& out,
        int thumbW = 96,
        int thumbH = 144);

    static bool loadCached(const hal::Storage& storage, const std::string& bookPath, CachedCover& out);
};

}  // namespace eink::epub
