#pragma once

#include <string>
#include <vector>

#include "epub/zip_reader.h"
#include "hal/hal.h"

namespace eink::epub {

struct BookMeta {
    std::string path;
    std::string title;
    std::string author;
    std::string coverZipPath;
    bool isEpub = false;
};

struct TocEntry {
    std::string title;
    int spineIndex = 0;
};

class EpubReader {
public:
    bool open(const hal::Storage& storage, const std::string& path);
    bool isOpen() const { return open_; }
    const BookMeta& meta() const { return meta_; }
    const std::vector<TocEntry>& toc() const { return toc_; }
    int spineCount() const { return static_cast<int>(spinePaths_.size()); }
    std::string extractChapterText(int spineIndex, bool* extracted = nullptr) const;
    bool extractCoverBytes(std::string& outBytes) const;

    static std::string stripXhtmlToPlainText(std::string_view xhtml);

private:
    bool open_ = false;
    ZipReader zip_;
    BookMeta meta_;
    std::vector<std::string> spinePaths_;
    std::vector<TocEntry> toc_;
};

}  // namespace eink::epub
