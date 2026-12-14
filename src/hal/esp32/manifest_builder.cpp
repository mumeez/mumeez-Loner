#include "hal/esp32/manifest_builder.h"

#include <sstream>
#include <vector>

namespace eink::esp32 {

namespace {

void collectRecursive(const hal::Storage& storage, const std::string& dir, std::vector<hal::DirEntry>& out) {
    auto items = storage.listDir(dir);
    for (const auto& e : items) {
        if (e.isDir) {
            collectRecursive(storage, e.fullPath, out);
        } else {
            out.push_back(e);
        }
    }
}

std::string escapeStr(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else out.push_back(c);
    }
    return out;
}

}  // namespace

std::string buildManifestJson(const hal::Storage& storage) {
    std::vector<hal::DirEntry> files;
    collectRecursive(storage, "/books", files);
    collectRecursive(storage, "/notes", files);
    collectRecursive(storage, "/cheatsheets", files);

    std::ostringstream oss;
    oss << "{\"version\":1,\"files\":[";
    for (size_t i = 0; i < files.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "{\"path\":\"" << escapeStr(files[i].fullPath)
            << "\",\"size\":" << files[i].size
            << ",\"mtime\":" << files[i].mtime << "}";
    }
    oss << "]}";
    return oss.str();
}

}  // namespace eink::esp32
