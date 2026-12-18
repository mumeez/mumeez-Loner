#pragma once

#include <string>
#include <vector>

#include "core/app.h"
#include "core/state.h"
#include "epub/cover_cache.h"
#include "epub/epub_reader.h"

namespace eink {

class ReaderApp : public App {
public:
    AppId id() const override { return AppId::Reader; }
    const char* title() const override { return "Reader"; }

    void onEnter(const AppContext& ctx, const std::string& arg) override;
    void onExit(const AppContext& ctx) override;
    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

    // Inspection helpers for unit tests
    bool isInLibrary() const { return mode_ == Mode::Library; }
    bool isInToc() const { return mode_ == Mode::Toc; }
    bool isDrawerOpen() const { return drawerOpen_; }
    const std::string& currentDir() const { return currentDir_; }
    const BookProgress& currentProgress() const { return progress_; }
    int currentPageIndex() const { return currentPage_; }
    int totalPages() const { return static_cast<int>(pageStarts_.size()); }

private:
    enum class Mode { Library, Reading, Toc };

    struct ShelfItem {
        hal::DirEntry entry;
        std::string displayTitle;
        std::string author;
        bool hasCover = false;
        epub::CachedCover cover;
    };

    void scanDirectory(const AppContext& ctx, const std::string& dir);
    bool openBook(const AppContext& ctx, const std::string& path);
    bool loadReadableChapter(int start, int direction);
    void onSleep(const AppContext& ctx) override;
    void onWake(const AppContext& ctx) override;
    void checkpoint(const AppContext& ctx, int pages = 0);
    uint32_t startedMs_ = 0;
    bool timing_ = false;
    void repaginate();
    void saveProgress(const AppContext& ctx);
    void renderLibrary(const AppContext& ctx, Framebuffer& fb);
    void renderReading(const AppContext& ctx, Framebuffer& fb);
    void renderToc(Framebuffer& fb);
    void renderDrawer(Framebuffer& fb);

    Mode mode_ = Mode::Library;
    std::string currentDir_ = "/books";
    std::vector<ShelfItem> items_;
    int shelfSelected_ = 0;

    std::string bookPath_;
    std::string bookTitle_;
    bool isEpub_ = false;
    epub::EpubReader epub_;
    BookProgress progress_;
    std::string chapterText_;
    std::vector<int> pageStarts_;
    int currentPage_ = 0;

    bool drawerOpen_ = false;
    int drawerSelected_ = 0;
    int tocSelected_ = 0;
};

}  // namespace eink
