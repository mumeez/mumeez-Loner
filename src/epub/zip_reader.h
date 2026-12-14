#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace eink::epub {

struct ZipEntry {
    std::string name;
    uint16_t method = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
    uint32_t localHeaderOffset = 0;
};

class ZipReader {
public:
    bool openFromBuffer(std::string data);
    bool isOpen() const { return !entries_.empty(); }
    const std::vector<ZipEntry>& entries() const { return entries_; }
    bool hasEntry(std::string_view name) const;
    bool extractEntry(std::string_view name, std::string& out, size_t maxBytes = 4 * 1024 * 1024) const;

private:
    std::string raw_;
    std::vector<ZipEntry> entries_;
};

}  // namespace eink::epub
