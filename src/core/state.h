#pragma once

#include <map>
#include <string>
#include <vector>

#include "gfx/font.h"
#include "hal/hal.h"

namespace eink {

struct BookTypography {
    FontFamily font = FontFamily::Atkinson;
    FontSize size = FontSize::Pt8;
    int lineSpacing = 0;  // 0 = Compact, 1 = Normal, 2 = Relaxed
    int margin = 0;       // 0 = Narrow, 1 = Medium, 2 = Wide
    bool focusedMode = false;  // Legacy footer preference
    bool wordFocus = false;

    bool operator==(const BookTypography& o) const {
        return font == o.font && size == o.size && lineSpacing == o.lineSpacing &&
               margin == o.margin && focusedMode == o.focusedMode && wordFocus == o.wordFocus;
    }
};

struct BookProgress {
    int spineIndex = 0;
    int charOffset = 0;
    std::vector<std::pair<int, int>> bookmarks;  // spine index, chapter byte offset
    BookTypography typo;
    bool hasCustomTypo = false;
};

struct GlobalConfig {
    std::string wifiSsid;
    std::string wifiPass;
    int sleepMinutes = 10;
    int deskRefreshMinutes = 30;
    int readerFullRefreshEvery = 8;
    BookTypography defaultTypo;
};

struct ReadingSession {
    std::string dateYmd;  // "YYYY-MM-DD"
    std::string bookPath;
    int pagesTurned = 0;
    int minutes = 0;
    int remainderMs = 0;
};

class StateStore {
public:
    bool loadAll(const hal::Storage& storage);
    bool saveReading(hal::Storage& storage) const;
    bool saveStats(hal::Storage& storage) const;
    bool saveConfig(hal::Storage& storage) const;

    BookProgress getBookProgress(const std::string& bookPath) const;
    void setBookProgress(const std::string& bookPath, const BookProgress& progress);

    const GlobalConfig& config() const { return config_; }
    GlobalConfig& mutableConfig() { return config_; }

    const std::vector<ReadingSession>& sessions() const { return sessions_; }
    void recordReadingActivity(const std::string& dateYmd, const std::string& bookPath, int pagesDelta, int minutesDelta, uint32_t elapsedMs = 0);
    void remember(hal::Storage& storage, const std::string& path, bool book);
    const std::string& lastBook() const { return lastBook_; }
    const std::string& lastNote() const { return lastNote_; }
    int totalPagesRead() const;
    int currentStreakDays(const std::string& todayYmd) const;

    static std::string nextNotePath(const hal::Storage& storage, const hal::Clock& clock);
    static std::string formatDateYmd(const hal::DateTime& dt);
    static std::string formatDateUs(const hal::DateTime& dt);
    static std::string formatTime12h(const hal::DateTime& dt);

private:
    std::string lastBook_, lastNote_;
    std::map<std::string, BookProgress> reading_;
    std::vector<ReadingSession> sessions_;
    GlobalConfig config_;
};

}  // namespace eink
