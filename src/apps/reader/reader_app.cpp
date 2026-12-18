#include "apps/reader/reader_app.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "gfx/font.h"

namespace eink {

namespace {

bool hasExt(const std::string& name, const std::string& ext) {
    if (name.size() < ext.size()) return false;
    std::string tail = name.substr(name.size() - ext.size());
    for (char& c : tail) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return tail == ext;
}

std::string stripExt(const std::string& name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos) return name;
    return name.substr(0, dot);
}

std::string parentDir(const std::string& dir) {
    if (dir == "/books" || dir == "/books/" || dir.empty()) return "";
    std::string d = dir;
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    size_t slash = d.rfind('/');
    if (slash == std::string::npos || slash == 0) return "/books";
    return d.substr(0, slash);
}

int marginPx(int marginLevel) {
    if (marginLevel <= 0) return 20;
    if (marginLevel >= 2) return 76;
    return 44;
}

int lineSpacingPx(int spacingLevel) {
    if (spacingLevel <= 0) return 2;
    if (spacingLevel >= 2) return 10;
    return 6;
}

const char* fontName(FontFamily f) { return f == FontFamily::Atkinson ? "Atkinson" : f == FontFamily::Sans ? "Sans" : "Serif"; }
const char* spacingName(int v) { return v <= 0 ? "Compact" : (v >= 2 ? "Relaxed" : "Normal"); }
const char* marginName(int v) { return v <= 0 ? "Narrow" : (v >= 2 ? "Wide" : "Medium"); }

}  // namespace

void ReaderApp::onEnter(const AppContext& ctx, const std::string& arg) {
    drawerOpen_ = false;
    drawerSelected_ = 0;
    if (!arg.empty()) {
        if (openBook(ctx, arg)) return;
    }
    onSleep(ctx);
    mode_ = Mode::Library;
    scanDirectory(ctx, currentDir_.empty() ? "/books" : currentDir_);
}

void ReaderApp::onExit(const AppContext& ctx) {
    if (mode_ == Mode::Reading) {
        onSleep(ctx);
        saveProgress(ctx);
    }
}

void ReaderApp::scanDirectory(const AppContext& ctx, const std::string& dir) {
    currentDir_ = dir;
    items_.clear();
    shelfSelected_ = 0;
    if (!ctx.platform.storage) return;
    ctx.platform.storage->mkdirs("/books");

    auto entries = ctx.platform.storage->listDir(currentDir_);
    std::sort(entries.begin(), entries.end(), [](const hal::DirEntry& a, const hal::DirEntry& b) {
        if (a.isDir != b.isDir) return a.isDir > b.isDir;
        return a.name < b.name;
    });
    for (const auto& e : entries) {
        if (!e.isDir && !hasExt(e.name, ".epub") && !hasExt(e.name, ".md") && !hasExt(e.name, ".txt")) {
            continue;
        }
        ShelfItem item;
        item.entry = e;
        item.displayTitle = e.isDir ? e.name : stripExt(e.name);
        if (!e.isDir && hasExt(e.name, ".epub")) {
            // Fast path: check cached cover first without opening zip unless needed
            if (epub::CoverCache::loadCached(*ctx.platform.storage, e.fullPath, item.cover)) {
                item.hasCover = true;
            } else {
                epub::EpubReader tmp;
                if (tmp.open(*ctx.platform.storage, e.fullPath)) {
                    if (!tmp.meta().title.empty()) item.displayTitle = tmp.meta().title;
                    item.author = tmp.meta().author;
                    item.hasCover = epub::CoverCache::ensureCover(*ctx.platform.storage, tmp, item.cover, 96, 144);
                }
            }
        }
        items_.push_back(std::move(item));
    }
}

bool ReaderApp::openBook(const AppContext& ctx, const std::string& path) {
    if (!ctx.platform.storage) return false;
    bookPath_ = path;
    isEpub_ = hasExt(path, ".epub");

    if (isEpub_) {
        if (!epub_.open(*ctx.platform.storage, path)) return false;
        bookTitle_ = epub_.meta().title;
        if (!ctx.platform.storage->exists(epub::CoverCache::cachePathForBook(path))) {
            epub::CachedCover thumbnail;
            epub::CoverCache::ensureCover(*ctx.platform.storage, epub_, thumbnail);
        }
    } else {
        std::string raw;
        if (!ctx.platform.storage->readFile(path, raw)) return false;
        chapterText_ = std::move(raw);
        size_t slash = path.rfind('/');
        bookTitle_ = stripExt(slash == std::string::npos ? path : path.substr(slash + 1));
    }

    if (ctx.state) {
        progress_ = ctx.state->getBookProgress(bookPath_);
    } else {
        progress_ = BookProgress{};
    }

    if (isEpub_) {
        progress_.spineIndex = std::clamp(progress_.spineIndex, 0, std::max(0, epub_.spineCount() - 1));
        int start = progress_.spineIndex;
        if (!loadReadableChapter(start, 1) && !loadReadableChapter(start - 1, -1)) return false;
    }
    repaginate();
    mode_ = Mode::Reading;
    drawerOpen_ = false;
    if (ctx.state) ctx.state->remember(*ctx.platform.storage, path, true);
    onWake(ctx);
    return true;
}

bool ReaderApp::loadReadableChapter(int start, int direction) {
    for (int i = start; i >= 0 && i < epub_.spineCount(); i += direction) {
        bool extracted = false;
        auto text = epub_.extractChapterText(i, &extracted);
        if (!extracted) return false;
        if (text.find_first_not_of(" \t\r\n") == std::string::npos) continue;
        if (progress_.spineIndex != i) progress_.charOffset = 0;
        progress_.spineIndex = i;
        chapterText_ = std::move(text);
        return true;
    }
    return false;
}

void ReaderApp::onWake(const AppContext& ctx) {
    timing_ = mode_ == Mode::Reading && ctx.platform.clock;
    if (timing_) startedMs_ = ctx.platform.clock->millis();
}

void ReaderApp::onSleep(const AppContext& ctx) {
    checkpoint(ctx);
    timing_ = false;
}

void ReaderApp::checkpoint(const AppContext& ctx, int pages) {
    if (!timing_ || !ctx.state || !ctx.platform.storage) return;
    auto& clock = *ctx.platform.clock;
    uint32_t now = clock.millis();
    uint32_t elapsed = now - startedMs_;  // Arduino millis wraps at 32 bits.
    startedMs_ = now;
    if (!elapsed && !pages) return;
    auto date = clock.isSynced() ? StateStore::formatDateYmd(clock.now()) : "unsynced";
    ctx.state->recordReadingActivity(date, bookPath_, pages, 0, elapsed);
    ctx.state->saveStats(*ctx.platform.storage);
}

void ReaderApp::repaginate() {
    pageStarts_.clear();
    pageStarts_.push_back(0);

    const Font& font = getFont(progress_.typo.font, FontWeight::Regular, progress_.typo.size);
    int mx = marginPx(progress_.typo.margin);
    int contentW = kScreenWidth - 2 * mx;
    int topPad = progress_.typo.focusedMode ? 12 : 14;
    int bottomPad = progress_.typo.focusedMode ? 12 : 34;
    int contentH = kScreenHeight - topPad - bottomPad;
    int lineH = font.lineHeight + lineSpacingPx(progress_.typo.lineSpacing);
    int maxLines = std::max(1, contentH / lineH);

    int pos = 0;
    int n = static_cast<int>(chapterText_.size());
    int lineOnPage = 0;

    while (pos < n) {
        // Consume one visual wrapped line starting at `pos`
        int lineStart = pos;
        int lineW = 0;
        int lastSpacePos = -1;
        int cur = pos;

        while (cur < n) {
            if (chapterText_[static_cast<size_t>(cur)] == '\n') {
                ++cur;
                break;
            }
            std::string_view sv(chapterText_.data() + cur, static_cast<size_t>(n - cur));
            std::string_view before = sv;
            uint32_t cp = nextUtf8Codepoint(sv);
            int cpLen = static_cast<int>(before.size() - sv.size());
            const Glyph* g = findGlyph(font, cp);
            int adv = g ? g->xAdvance : 6;

            if (lineW > 0 && lineW + adv > contentW) {
                if (lastSpacePos > lineStart) {
                    cur = lastSpacePos + 1;
                }
                break;
            }
            if (cp == ' ') lastSpacePos = cur;
            lineW += adv;
            cur += cpLen;
        }

        if (cur == pos) ++cur;  // Always advance
        pos = cur;
        ++lineOnPage;

        if (lineOnPage >= maxLines && pos < n) {
            pageStarts_.push_back(pos);
            lineOnPage = 0;
        }
    }

    // Restore page matching progress_.charOffset
    currentPage_ = 0;
    for (int i = 0; i < static_cast<int>(pageStarts_.size()); ++i) {
        if (pageStarts_[static_cast<size_t>(i)] <= progress_.charOffset) {
            currentPage_ = i;
        } else {
            break;
        }
    }
}

void ReaderApp::saveProgress(const AppContext& ctx) {
    if (!ctx.state || !ctx.platform.storage || bookPath_.empty()) return;
    if (currentPage_ >= 0 && currentPage_ < static_cast<int>(pageStarts_.size())) {
        progress_.charOffset = pageStarts_[static_cast<size_t>(currentPage_)];
    }
    ctx.state->setBookProgress(bookPath_, progress_);
    ctx.state->saveReading(*ctx.platform.storage);
}

bool ReaderApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    if (mode_ == Mode::Library) {
        if (ev.type == hal::EventType::RockerUp && !items_.empty()) {
            shelfSelected_ = (shelfSelected_ + static_cast<int>(items_.size()) - 1) % static_cast<int>(items_.size());
            return true;
        }
        if (ev.type == hal::EventType::RockerDown && !items_.empty()) {
            shelfSelected_ = (shelfSelected_ + 1) % static_cast<int>(items_.size());
            return true;
        }
        if (ev.type == hal::EventType::RockerPush && !items_.empty()) {
            const auto& item = items_[static_cast<size_t>(shelfSelected_)];
            if (item.entry.isDir) {
                scanDirectory(ctx, item.entry.fullPath);
                return true;
            }
            return openBook(ctx, item.entry.fullPath);
        }
        if (ev.type == hal::EventType::Exit) {
            std::string parent = parentDir(currentDir_);
            if (!parent.empty()) {
                scanDirectory(ctx, parent);
                return true;
            }
            ctx.navigate(AppId::Launcher);
            return false;
        }
        if (ev.type == hal::EventType::MenuShort) {
            ctx.navigate(AppId::Launcher);
            return false;
        }
        return false;
    }

    if (mode_ == Mode::Toc) {
        const auto& toc = epub_.toc();
        if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
            mode_ = Mode::Reading;
            return true;
        }
        if (ev.type == hal::EventType::RockerUp && !toc.empty()) {
            tocSelected_ = (tocSelected_ + static_cast<int>(toc.size()) - 1) % static_cast<int>(toc.size());
            return true;
        }
        if (ev.type == hal::EventType::RockerDown && !toc.empty()) {
            tocSelected_ = (tocSelected_ + 1) % static_cast<int>(toc.size());
            return true;
        }
        if (ev.type == hal::EventType::RockerPush && !toc.empty()) {
            int target = toc[static_cast<size_t>(tocSelected_)].spineIndex;
            if (loadReadableChapter(target, 1) || loadReadableChapter(target, -1)) {
                progress_.charOffset = 0;
                repaginate();
                saveProgress(ctx);
            }
            mode_ = Mode::Reading;
            return true;
        }
        return false;
    }

    // Reading Mode — Drawer open
    constexpr int kDrawerItems = 10;
    if (drawerOpen_) {
        if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
            drawerOpen_ = false;
            return true;
        }
        if (ev.type == hal::EventType::RockerUp) {
            drawerSelected_ = (drawerSelected_ + kDrawerItems - 1) % kDrawerItems;
            return true;
        }
        if (ev.type == hal::EventType::RockerDown) {
            drawerSelected_ = (drawerSelected_ + 1) % kDrawerItems;
            return true;
        }
        if (ev.type == hal::EventType::RockerPush) {
            switch (drawerSelected_) {
                case 0:
                    progress_.typo.wordFocus = !progress_.typo.wordFocus;
                    progress_.hasCustomTypo = true;
                    saveProgress(ctx);
                    return true;
                case 9:  // Hide footer
                    progress_.typo.focusedMode = !progress_.typo.focusedMode;
                    progress_.hasCustomTypo = true;
                    repaginate();
                    saveProgress(ctx);
                    return true;
                case 1: {  // Font Family
                    auto& family = progress_.typo.font;
                    family = nextReadingFont(family);
                    progress_.hasCustomTypo = true;
                    repaginate();
                    saveProgress(ctx);
                    return true;
                }
                case 2:  // Font Size
                    progress_.typo.size = nextReadingSize(progress_.typo.size);
                    progress_.hasCustomTypo = true;
                    repaginate();
                    saveProgress(ctx);
                    return true;
                case 3:  // Line Spacing
                    progress_.typo.lineSpacing = (progress_.typo.lineSpacing + 1) % 3;
                    progress_.hasCustomTypo = true;
                    repaginate();
                    saveProgress(ctx);
                    return true;
                case 4:  // Margins
                    progress_.typo.margin = (progress_.typo.margin + 1) % 3;
                    progress_.hasCustomTypo = true;
                    repaginate();
                    saveProgress(ctx);
                    return true;
                case 5: {  // Toggle Bookmark
                    auto off = std::make_pair(progress_.spineIndex, pageStarts_[currentPage_]);
                    auto it = std::find(progress_.bookmarks.begin(), progress_.bookmarks.end(), off);
                    if (it != progress_.bookmarks.end()) progress_.bookmarks.erase(it);
                    else progress_.bookmarks.push_back(off);
                    saveProgress(ctx);
                    return true;
                }
                case 6:  // Table of Contents
                    if (isEpub_ && !epub_.toc().empty()) {
                        const auto& toc = epub_.toc();
                        tocSelected_ = 0;
                        for (int i = 0; i < static_cast<int>(toc.size()); ++i) {
                            if (toc[static_cast<size_t>(i)].spineIndex <= progress_.spineIndex) {
                                tocSelected_ = i;
                            }
                        }
                        drawerOpen_ = false;
                        mode_ = Mode::Toc;
                    }
                    return true;
                case 7:  // Clean Refresh
                    drawerOpen_ = false;
                    ctx.forceFullRefresh();
                    return true;
                case 8:  // Back to Library
                    saveProgress(ctx);
                    drawerOpen_ = false;
                    onSleep(ctx);
                    mode_ = Mode::Library;
                    scanDirectory(ctx, currentDir_);
                    return true;
                default:
                    return false;
            }
        }
        return false;
    }

    // Reading Mode — Drawer closed (conflict-free 5-button controls)
    if (ev.type == hal::EventType::MenuShort) {
        drawerOpen_ = true;
        drawerSelected_ = 0;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush) {
        // Keep the rocker shortcut independent of word emphasis.
        progress_.typo.focusedMode = !progress_.typo.focusedMode;
        progress_.hasCustomTypo = true;
        repaginate();
        saveProgress(ctx);
        return true;
    }
    if (ev.type == hal::EventType::RockerDown) {
        if (currentPage_ + 1 < static_cast<int>(pageStarts_.size())) {
            ++currentPage_;
        } else if (isEpub_ && loadReadableChapter(progress_.spineIndex + 1, 1)) {
            repaginate();
        } else {
            return false;
        }
        saveProgress(ctx);
        checkpoint(ctx, 1);
        return true;
    }
    if (ev.type == hal::EventType::RockerUp) {
        if (currentPage_ > 0) {
            --currentPage_;
            saveProgress(ctx);
            return true;
        }
        if (isEpub_ && loadReadableChapter(progress_.spineIndex - 1, -1)) {
            repaginate();
            currentPage_ = std::max(0, static_cast<int>(pageStarts_.size()) - 1);
            saveProgress(ctx);
            return true;
        }
        return false;
    }
    if (ev.type == hal::EventType::Exit) {
        saveProgress(ctx);
        onSleep(ctx);
        mode_ = Mode::Library;
        scanDirectory(ctx, currentDir_);
        return true;
    }
    return false;
}

void ReaderApp::render(const AppContext& ctx, Framebuffer& fb) {
    if (mode_ == Mode::Library) {
        renderLibrary(ctx, fb);
    } else if (mode_ == Mode::Toc) {
        renderToc(fb);
    } else {
        renderReading(ctx, fb);
        if (drawerOpen_) renderDrawer(fb);
    }
}

void ReaderApp::renderToc(Framebuffer& fb) {
    fb.clear(false);
    const Font& headerF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& metaF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);
    const Font& itemF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Medium);
    const Font& selF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Medium);

    const auto& toc = epub_.toc();
    drawText(fb, headerF, 16, 8, "CONTENTS · " + bookTitle_, kScreenWidth - 140);
    if (!toc.empty()) {
        std::string count = std::to_string(tocSelected_ + 1) + "/" + std::to_string(toc.size());
        int cw = measureText(metaF, count);
        drawText(fb, metaF, kScreenWidth - cw - 16, 8, count);
    }
    fb.drawHLine(16, 26, kScreenWidth - 32, true);

    constexpr int kVisible = 7;
    constexpr int kRowH = 29;
    int total = static_cast<int>(toc.size());
    int start = 0;
    if (total > kVisible) {
        start = std::clamp(tocSelected_ - kVisible / 2, 0, total - kVisible);
    }
    int y = 34;
    for (int i = start; i < std::min(total, start + kVisible); ++i) {
        bool sel = (i == tocSelected_);
        bool current = (toc[static_cast<size_t>(i)].spineIndex == progress_.spineIndex);
        const Font& f = sel ? selF : itemF;
        std::string label = (current ? "• " : "  ") + toc[static_cast<size_t>(i)].title;
        int w = drawText(fb, f, 20, y, label, kScreenWidth - 40);
        if (sel) {
            fb.fillRect(20, y + f.lineHeight, w, 2, true);
        }
        y += kRowH;
    }

    fb.drawHLine(16, kScreenHeight - 24, kScreenWidth - 32, true);
    drawText(fb, metaF, 16, kScreenHeight - 20, "Up/Down: Browse · Push: Jump to chapter · Exit: Back");
}

void ReaderApp::renderLibrary(const AppContext&, Framebuffer& fb) {
    fb.clear(false);
    const Font& headerFont = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& titleFont = getFont(FontFamily::Serif, FontWeight::Regular, FontSize::Small);
    const Font& metaFont = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    // Breadcrumb header
    drawText(fb, headerFont, 16, 8, "LIBRARY  " + currentDir_ + "/");
    drawText(fb, metaFont, kScreenWidth - 260, 8, "Rocker: Browse · Push: Open · Exit: Up");
    fb.drawHLine(16, 28, kScreenWidth - 32, true);

    if (items_.empty()) {
        drawText(fb, titleFont, 32, 110, "No books in " + currentDir_ + "/ — drop .epub, .md, or .txt files via Wi-Fi Drop.");
        return;
    }

    constexpr int kCardW = 112;
    constexpr int kCardH = 196;
    constexpr int kGap = 16;
    constexpr int kVisible = 6;
    int first = std::max(0, shelfSelected_ - kVisible + 1);
    int startX = 20;
    int startY = 44;

    for (int i = 0; i < kVisible && (first + i) < static_cast<int>(items_.size()); ++i) {
        int idx = first + i;
        const auto& item = items_[static_cast<size_t>(idx)];
        int cx = startX + i * (kCardW + kGap);
        bool sel = (idx == shelfSelected_);

        if (sel) {
            fb.drawRect(cx - 3, startY - 3, kCardW + 6, kCardH + 6, true);
            fb.drawRect(cx - 2, startY - 2, kCardW + 4, kCardH + 4, true);
        }
        fb.drawRect(cx, startY, kCardW, 152, true);

        if (item.entry.isDir) {
            fb.drawRect(cx + 18, startY + 42, 76, 56, true);
            fb.drawRect(cx + 18, startY + 34, 34, 9, true);
            drawText(fb, metaFont, cx + 26, startY + 62, "FOLDER");
        } else if (item.hasCover) {
            fb.blit1Bit(item.cover.bits.data(), item.cover.width, item.cover.height, cx + 8, startY + 4);
        } else {
            // Crisp typographic placeholder cover
            fb.drawRect(cx + 6, startY + 6, kCardW - 12, 140, true);
            drawText(fb, titleFont, cx + 12, startY + 24, item.displayTitle, kCardW - 24);
            if (!item.author.empty()) {
                drawText(fb, metaFont, cx + 12, startY + 118, item.author, kCardW - 24);
            }
        }

        drawText(fb, sel ? headerFont : metaFont, cx + 2, startY + 158, item.displayTitle, kCardW - 4);
    }
}

void ReaderApp::renderReading(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    const Font& font = getFont(progress_.typo.font, FontWeight::Regular, progress_.typo.size);
    int mx = marginPx(progress_.typo.margin);
    int contentW = kScreenWidth - 2 * mx;
    int topPad = progress_.typo.focusedMode ? 12 : 14;
    int bottomPad = progress_.typo.focusedMode ? 12 : 34;
    int lineH = font.lineHeight + lineSpacingPx(progress_.typo.lineSpacing);
    int maxY = kScreenHeight - bottomPad;

    int startOff = pageStarts_.empty() ? 0 : pageStarts_[static_cast<size_t>(currentPage_)];
    int endOff = (currentPage_ + 1 < static_cast<int>(pageStarts_.size()))
        ? pageStarts_[static_cast<size_t>(currentPage_ + 1)]
        : static_cast<int>(chapterText_.size());

    int pos = startOff;
    int y = topPad;
    while (pos < endOff && y + font.lineHeight <= maxY) {
        int lineStart = pos;
        int lineW = 0;
        int lastSpacePos = -1;
        int cur = pos;
        while (cur < endOff) {
            if (chapterText_[static_cast<size_t>(cur)] == '\n') {
                ++cur;
                break;
            }
            std::string_view sv(chapterText_.data() + cur, static_cast<size_t>(endOff - cur));
            std::string_view before = sv;
            uint32_t cp = nextUtf8Codepoint(sv);
            int cpLen = static_cast<int>(before.size() - sv.size());
            const Glyph* g = findGlyph(font, cp);
            int adv = g ? g->xAdvance : 6;
            if (lineW > 0 && lineW + adv > contentW) {
                if (lastSpacePos > lineStart) cur = lastSpacePos + 1;
                break;
            }
            if (cp == ' ') lastSpacePos = cur;
            lineW += adv;
            cur += cpLen;
        }
        int drawLen = cur - lineStart;
        while (drawLen > 0 && (chapterText_[static_cast<size_t>(lineStart + drawLen - 1)] == '\n' ||
                               chapterText_[static_cast<size_t>(lineStart + drawLen - 1)] == ' ')) {
            --drawLen;
        }
        if (drawLen > 0) {
            drawText(fb, font, mx, y, std::string_view(chapterText_.data() + lineStart, static_cast<size_t>(drawLen)), contentW, progress_.typo.wordFocus);
        }
        if (cur == pos) ++cur;
        pos = cur;
        y += lineH;
    }

    // Bottom progress strip (hidden completely in Focused Reading mode!)
    if (!progress_.typo.focusedMode) {
        int barY = kScreenHeight - 24;
        fb.drawHLine(mx, barY, contentW, true);
        const Font& barFont = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);
        std::string left = bookTitle_;
        if (isEpub_) {
            left += " · Ch " + std::to_string(progress_.spineIndex + 1) + "/" + std::to_string(epub_.spineCount());
        }
        drawText(fb, barFont, mx, barY + 4, left, contentW - 180);

        int pct = pageStarts_.empty() ? 100 : ((currentPage_ + 1) * 100 / static_cast<int>(pageStarts_.size()));
        std::string right = std::to_string(currentPage_ + 1) + "/" + std::to_string(pageStarts_.size()) +
                            " (" + std::to_string(pct) + "%)";
        if (ctx.platform.power) {
            right += " · " + std::to_string(ctx.platform.power->batteryPercent()) + "%";
        }
        int rw = measureText(barFont, right);
        drawText(fb, barFont, kScreenWidth - mx - rw, barY + 4, right);
    }
}

void ReaderApp::renderDrawer(Framebuffer& fb) {
    // Sleek, box-free bottom ribbon so you can see your book typography update live above it:
    // '|' vertical separators between options and a crisp 2px underline under the active option.
    int barH = 66;
    int barY = kScreenHeight - barH;
    fb.fillRect(0, barY, kScreenWidth, barH, false);
    fb.drawHLine(16, barY, kScreenWidth - 32, true);

    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& itemF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    bool bookmarked = !pageStarts_.empty() &&
                      std::find(progress_.bookmarks.begin(), progress_.bookmarks.end(),
                                std::make_pair(progress_.spineIndex, pageStarts_[currentPage_])) != progress_.bookmarks.end();

    std::vector<std::string> labels = {
        std::string("Focus:") + (progress_.typo.wordFocus ? "ON" : "OFF"),
        std::string("Font:") + fontName(progress_.typo.font),
        std::string("Size:") + readingSizeName(progress_.typo.size),
        std::string("Space:") + spacingName(progress_.typo.lineSpacing),
        std::string("Margin:") + marginName(progress_.typo.margin),
        bookmarked ? "Mark:On" : "Mark",
        isEpub_ ? "Contents" : "Ch1",
        "Refresh",
        "Library",
        std::string("Hide bar:") + (progress_.typo.focusedMode ? "ON" : "OFF")
    };

    // Keep actions on stable rows as the selected label changes weight.
    int curX = 20;
    int rowY = barY + 5;
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        bool sel = (i == drawerSelected_);
        const Font& f = sel ? boldF : itemF;
        int w = measureText(f, labels[static_cast<size_t>(i)]);
        if (i == 5) {
            curX = 20;
            rowY += 29;
        }
        drawText(fb, f, curX, rowY, labels[static_cast<size_t>(i)]);
        if (sel) {
            fb.fillRect(curX, rowY + f.lineHeight + 1, w, 2, true);
        }
        curX += w;
        if (i != 4 && i + 1 < static_cast<int>(labels.size())) {
            int nextW = measureText(itemF, labels[static_cast<size_t>(i + 1)]);
            if (curX + 18 + nextW <= kScreenWidth - 20) {
                curX += 8;
                fb.drawVLine(curX, rowY + 2, f.lineHeight - 4, true);
                curX += 9;
            }
        }
    }
}

}  // namespace eink
