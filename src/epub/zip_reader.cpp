#include "epub/zip_reader.h"

#include "stb_image.h"
#include <climits>

#include <algorithm>
#include <cstring>

namespace eink::epub {

namespace {

uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

bool ZipReader::openFromBuffer(std::string data) {
    entries_.clear();
    raw_ = std::move(data);
    const size_t n = raw_.size();
    if (n < 22) return false;

    const auto* bytes = reinterpret_cast<const uint8_t*>(raw_.data());

    // Locate End of Central Directory (EOCD) signature 0x06054b50
    size_t minPos = (n > 65557) ? (n - 65557) : 0;
    size_t eocd = std::string::npos;
    for (size_t i = n - 22; ; --i) {
        if (bytes[i] == 0x50 && bytes[i + 1] == 0x4B &&
            bytes[i + 2] == 0x05 && bytes[i + 3] == 0x06) {
            eocd = i;
            break;
        }
        if (i == minPos) break;
    }
    if (eocd == std::string::npos) return false;

    uint16_t totalEntries = readU16(bytes + eocd + 10);
    uint32_t cdSize = readU32(bytes + eocd + 12);
    uint32_t cdOffset = readU32(bytes + eocd + 16);
    if (cdOffset + cdSize > n) return false;

    size_t pos = cdOffset;
    for (uint16_t i = 0; i < totalEntries; ++i) {
        if (pos + 46 > n) return false;
        if (readU32(bytes + pos) != 0x02014B50u) return false;
        ZipEntry e;
        e.method = readU16(bytes + pos + 10);
        e.compressedSize = readU32(bytes + pos + 20);
        e.uncompressedSize = readU32(bytes + pos + 24);
        uint16_t nameLen = readU16(bytes + pos + 28);
        uint16_t extraLen = readU16(bytes + pos + 30);
        uint16_t commentLen = readU16(bytes + pos + 32);
        e.localHeaderOffset = readU32(bytes + pos + 42);
        if (pos + 46 + nameLen + extraLen + commentLen > n) return false;
        e.name.assign(reinterpret_cast<const char*>(bytes + pos + 46), nameLen);
        entries_.push_back(std::move(e));
        pos += 46 + nameLen + extraLen + commentLen;
    }
    return !entries_.empty();
}

bool ZipReader::hasEntry(std::string_view name) const {
    for (const auto& e : entries_) {
        if (e.name == name) return true;
    }
    return false;
}

bool ZipReader::extractEntry(std::string_view name, std::string& out, size_t maxBytes) const {
    out.clear();
    const ZipEntry* found = nullptr;
    for (const auto& e : entries_) {
        if (e.name == name) {
            found = &e;
            break;
        }
    }
    if (!found) return false;
    if (found->uncompressedSize > maxBytes) return false;

    const auto* bytes = reinterpret_cast<const uint8_t*>(raw_.data());
    const size_t n = raw_.size();
    size_t lhof = found->localHeaderOffset;
    if (lhof > n || n - lhof < 30 || readU32(bytes + lhof) != 0x04034B50u) return false;

    uint16_t nameLen = readU16(bytes + lhof + 26);
    uint16_t extraLen = readU16(bytes + lhof + 28);
    size_t dataOff = lhof + 30 + nameLen + extraLen;
    if (dataOff > n || found->compressedSize > n - dataOff) return false;

    if (found->method == 0) {
        if (found->compressedSize != found->uncompressedSize) return false;
        out.assign(reinterpret_cast<const char*>(bytes + dataOff), found->compressedSize);
        return true;
    }
    if (found->method != 8) return false;

    // EPUB entries use raw DEFLATE. Share the PNG decoder's bounded inflater.
    if (found->compressedSize > INT_MAX || found->uncompressedSize > INT_MAX) return false;
    out.resize(found->uncompressedSize);
    int decoded = stbi_zlib_decode_noheader_buffer(
        out.data(), static_cast<int>(out.size()), reinterpret_cast<const char*>(bytes + dataOff),
        static_cast<int>(found->compressedSize));
    if (decoded != static_cast<int>(out.size())) {
        out.clear();
        return false;
    }
    return true;
}

}  // namespace eink::epub
