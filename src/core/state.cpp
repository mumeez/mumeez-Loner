#include "core/state.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <sstream>

namespace eink {

namespace {

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out.push_back(c);
    }
    return out;
}

// Lightweight line-oriented JSON value extractors for our flat/structured state files
std::string extractJsonString(const std::string& line, const std::string& key) {
    std::string needle = "\"" + key + "\":\"";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return {};
    pos += needle.size();
    std::string out;
    while (pos < line.size() && line[pos] != '"') {
        if (line[pos] == '\\' && pos + 1 < line.size()) {
            ++pos;
            char esc = line[pos];
            if (esc == 'n') out.push_back('\n');
            else if (esc == 't') out.push_back('\t');
            else out.push_back(esc);
        } else {
            out.push_back(line[pos]);
        }
        ++pos;
    }
    return out;
}

int extractJsonInt(const std::string& line, const std::string& key, int defVal) {
    std::string needle = "\"" + key + "\":";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return defVal;
    pos += needle.size();
    try {
        return std::stoi(line.substr(pos));
    } catch (...) {
        return defVal;
    }
}

bool extractJsonBool(const std::string& line, const std::string& key, bool defVal) {
    std::string needle = "\"" + key + "\":";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return defVal;
    pos += needle.size();
    if (line.compare(pos, 4, "true") == 0) return true;
    if (line.compare(pos, 5, "false") == 0) return false;
    return defVal;
}

std::vector<int> extractJsonIntArray(const std::string& line, const std::string& key) {
    std::vector<int> out;
    std::string needle = "\"" + key + "\":[";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return out;
    pos += needle.size();
    size_t end = line.find(']', pos);
    if (end == std::string::npos) return out;
    std::stringstream ss(line.substr(pos, end - pos));
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) {
            try { out.push_back(std::stoi(tok)); } catch (...) {}
        }
    }
    return out;
}

const char* fontToStr(FontFamily f) {
    if (f == FontFamily::Sans) return "sans";
    if (f == FontFamily::Mono) return "mono";
    return "serif";
}
FontFamily strToFont(const std::string& s) {
    if (s == "sans") return FontFamily::Sans;
    if (s == "mono") return FontFamily::Mono;
    return FontFamily::Serif;
}

const char* sizeToStr(FontSize s) {
    if (s == FontSize::Small) return "small";
    if (s == FontSize::Large) return "large";
    return "medium";
}
FontSize strToSize(const std::string& s) {
    if (s == "small") return FontSize::Small;
    if (s == "large") return FontSize::Large;
    return FontSize::Medium;
}

}  // namespace

bool StateStore::loadAll(const hal::Storage& storage) {
    reading_.clear();
    sessions_.clear();

    std::string cfg;
    if (storage.readFile("/state/config.json", cfg)) {
        config_.wifiSsid = extractJsonString(cfg, "wifiSsid");
        config_.wifiPass = extractJsonString(cfg, "wifiPass");
        config_.sleepMinutes = extractJsonInt(cfg, "sleepMinutes", 10);
        config_.deskRefreshMinutes = extractJsonInt(cfg, "deskRefreshMinutes", 30);
        config_.readerFullRefreshEvery = extractJsonInt(cfg, "readerFullRefreshEvery", 8);
        config_.defaultTypo.font = strToFont(extractJsonString(cfg, "defaultFont"));
        config_.defaultTypo.size = strToSize(extractJsonString(cfg, "defaultSize"));
        config_.defaultTypo.lineSpacing = extractJsonInt(cfg, "defaultSpacing", 1);
        config_.defaultTypo.margin = extractJsonInt(cfg, "defaultMargin", 1);
        config_.defaultTypo.focusedMode = extractJsonBool(cfg, "defaultFocused", false);
    }

    std::string rraw;
    if (storage.readFile("/state/reading.json", rraw)) {
        std::istringstream iss(rraw);
        std::string line;
        while (std::getline(iss, line)) {
            std::string path = extractJsonString(line, "path");
            if (path.empty()) continue;
            BookProgress bp;
            bp.spineIndex = extractJsonInt(line, "spine", 0);
            bp.charOffset = extractJsonInt(line, "offset", 0);
            bp.bookmarks = extractJsonIntArray(line, "bookmarks");
            bp.hasCustomTypo = extractJsonBool(line, "customTypo", false);
            bp.typo.font = strToFont(extractJsonString(line, "font"));
            bp.typo.size = strToSize(extractJsonString(line, "size"));
            bp.typo.lineSpacing = extractJsonInt(line, "spacing", 1);
            bp.typo.margin = extractJsonInt(line, "margin", 1);
            bp.typo.focusedMode = extractJsonBool(line, "focused", false);
            reading_[path] = std::move(bp);
        }
    }

    std::string sraw;
    if (storage.readFile("/state/stats.json", sraw)) {
        std::istringstream iss(sraw);
        std::string line;
        while (std::getline(iss, line)) {
            std::string date = extractJsonString(line, "date");
            if (date.empty()) continue;
            ReadingSession rs;
            rs.dateYmd = date;
            rs.bookPath = extractJsonString(line, "book");
            rs.pagesTurned = extractJsonInt(line, "pages", 0);
            rs.minutes = extractJsonInt(line, "minutes", 0);
            sessions_.push_back(std::move(rs));
        }
    }
    return true;
}

bool StateStore::saveConfig(hal::Storage& storage) const {
    storage.mkdirs("/state");
    std::ostringstream oss;
    oss << "{\n"
        << "  \"wifiSsid\":\"" << jsonEscape(config_.wifiSsid) << "\",\n"
        << "  \"wifiPass\":\"" << jsonEscape(config_.wifiPass) << "\",\n"
        << "  \"sleepMinutes\":" << config_.sleepMinutes << ",\n"
        << "  \"deskRefreshMinutes\":" << config_.deskRefreshMinutes << ",\n"
        << "  \"readerFullRefreshEvery\":" << config_.readerFullRefreshEvery << ",\n"
        << "  \"defaultFont\":\"" << fontToStr(config_.defaultTypo.font) << "\",\n"
        << "  \"defaultSize\":\"" << sizeToStr(config_.defaultTypo.size) << "\",\n"
        << "  \"defaultSpacing\":" << config_.defaultTypo.lineSpacing << ",\n"
        << "  \"defaultMargin\":" << config_.defaultTypo.margin << ",\n"
        << "  \"defaultFocused\":" << (config_.defaultTypo.focusedMode ? "true" : "false") << "\n"
        << "}\n";
    return storage.writeFile("/state/config.json", oss.str());
}

bool StateStore::saveReading(hal::Storage& storage) const {
    storage.mkdirs("/state");
    std::ostringstream oss;
    oss << "[\n";
    size_t idx = 0;
    for (const auto& [path, bp] : reading_) {
        oss << "  {\"path\":\"" << jsonEscape(path)
            << "\",\"spine\":" << bp.spineIndex
            << ",\"offset\":" << bp.charOffset
            << ",\"customTypo\":" << (bp.hasCustomTypo ? "true" : "false")
            << ",\"font\":\"" << fontToStr(bp.typo.font)
            << "\",\"size\":\"" << sizeToStr(bp.typo.size)
            << "\",\"spacing\":" << bp.typo.lineSpacing
            << ",\"margin\":" << bp.typo.margin
            << ",\"focused\":" << (bp.typo.focusedMode ? "true" : "false")
            << ",\"bookmarks\":[";
        for (size_t i = 0; i < bp.bookmarks.size(); ++i) {
            if (i > 0) oss << ",";
            oss << bp.bookmarks[i];
        }
        oss << "]}" << (++idx < reading_.size() ? "," : "") << "\n";
    }
    oss << "]\n";
    return storage.writeFile("/state/reading.json", oss.str());
}

bool StateStore::saveStats(hal::Storage& storage) const {
    storage.mkdirs("/state");
    std::ostringstream oss;
    oss << "[\n";
    for (size_t i = 0; i < sessions_.size(); ++i) {
        const auto& s = sessions_[i];
        oss << "  {\"date\":\"" << jsonEscape(s.dateYmd)
            << "\",\"book\":\"" << jsonEscape(s.bookPath)
            << "\",\"pages\":" << s.pagesTurned
            << ",\"minutes\":" << s.minutes << "}"
            << (i + 1 < sessions_.size() ? "," : "") << "\n";
    }
    oss << "]\n";
    return storage.writeFile("/state/stats.json", oss.str());
}

BookProgress StateStore::getBookProgress(const std::string& bookPath) const {
    auto it = reading_.find(bookPath);
    if (it != reading_.end()) {
        BookProgress bp = it->second;
        if (!bp.hasCustomTypo) bp.typo = config_.defaultTypo;
        return bp;
    }
    BookProgress bp;
    bp.typo = config_.defaultTypo;
    return bp;
}

void StateStore::setBookProgress(const std::string& bookPath, const BookProgress& progress) {
    reading_[bookPath] = progress;
}

void StateStore::recordReadingActivity(
    const std::string& dateYmd,
    const std::string& bookPath,
    int pagesDelta,
    int minutesDelta) {
    for (auto& s : sessions_) {
        if (s.dateYmd == dateYmd && s.bookPath == bookPath) {
            s.pagesTurned += pagesDelta;
            s.minutes += minutesDelta;
            return;
        }
    }
    sessions_.push_back(ReadingSession{dateYmd, bookPath, pagesDelta, minutesDelta});
}

int StateStore::totalPagesRead() const {
    int total = 0;
    for (const auto& s : sessions_) total += s.pagesTurned;
    return total;
}

int StateStore::currentStreakDays(const std::string& todayYmd) const {
    std::set<std::string> activeDays;
    for (const auto& s : sessions_) {
        if (s.pagesTurned > 0 && !s.dateYmd.empty()) activeDays.insert(s.dateYmd);
    }
    if (activeDays.empty()) return 0;
    int streak = 0;
    // Count distinct active days ending at or before todayYmd (lexicographical YYYY-MM-DD)
    for (auto it = activeDays.rbegin(); it != activeDays.rend(); ++it) {
        if (*it <= todayYmd) ++streak;
    }
    return streak;
}

std::string StateStore::formatDateYmd(const hal::DateTime& dt) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", dt.year, dt.month, dt.day);
    return std::string(buf);
}

std::string StateStore::nextNotePath(const hal::Storage& storage, const hal::Clock& clock) {
    if (clock.isSynced()) {
        auto dt = clock.now();
        char base[48];
        std::snprintf(base, sizeof(base), "/notes/%04d-%02d-%02d-%02d%02d",
                      dt.year, dt.month, dt.day, dt.hour, dt.minute);
        std::string candidate = std::string(base) + ".md";
        if (!storage.exists(candidate)) return candidate;
        for (int i = 2; i < 100; ++i) {
            candidate = std::string(base) + "-" + std::to_string(i) + ".md";
            if (!storage.exists(candidate)) return candidate;
        }
    }

    for (int i = 1; i < 10000; ++i) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "/notes/note-%03d.md", i);
        if (!storage.exists(buf)) return std::string(buf);
    }
    return "/notes/note.md";
}

}  // namespace eink
