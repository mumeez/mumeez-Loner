#include "test_framework.h"
#include "apps/reader/reader_app.h"
#include "core/state.h"

#include <map>
#include <set>

using namespace eink;

namespace {

class TreeStorage : public hal::Storage {
public:
    bool exists(const std::string& p) const override { return files.count(p) > 0; }
    bool mkdirs(const std::string&) override { return true; }
    bool readFile(const std::string& p, std::string& out) const override {
        auto it = files.find(p);
        if (it == files.end()) return false;
        out = it->second;
        return true;
    }
    bool writeFile(const std::string& p, std::string_view data) override {
        files[p] = std::string(data);
        return true;
    }
    bool removeFile(const std::string& p) override { return files.erase(p) > 0; }
    std::vector<hal::DirEntry> listDir(const std::string& dir) const override {
        std::string prefix = dir;
        if (prefix.empty() || prefix.back() != '/') prefix += '/';
        std::set<std::string> seenDirs;
        std::vector<hal::DirEntry> out;
        for (const auto& [path, content] : files) {
            if (path.rfind(prefix, 0) != 0) continue;
            std::string rest = path.substr(prefix.size());
            size_t slash = rest.find('/');
            if (slash != std::string::npos) {
                std::string sub = rest.substr(0, slash);
                if (seenDirs.insert(sub).second) {
                    out.push_back(hal::DirEntry{sub, prefix + sub, true, 0, 0});
                }
            } else {
                out.push_back(hal::DirEntry{rest, path, false, content.size(), 0});
            }
        }
        return out;
    }
    std::map<std::string, std::string> files;
};

}  // namespace

TEST_CASE(reader_nested_folders_focused_mode_and_per_book_typography) {
    TreeStorage storage;
    std::string longBook;
    for (int i = 0; i < 60; ++i) {
        longBook += "El Faro shines over Mazatlan bay across the quiet water. ";
    }
    storage.writeFile("/books/sci-fi/dune.txt", longBook);
    storage.writeFile("/books/other.txt", "Short second book.");

    StateStore state;
    AppId navigatedTo = AppId::Reader;
    AppContext ctx;
    ctx.platform.storage = &storage;
    ctx.state = &state;
    ctx.osUser = &navigatedTo;
    ctx.switchApp = [](void* u, AppId target, const std::string&) { *static_cast<AppId*>(u) = target; };

    ReaderApp app;
    app.onEnter(ctx, "");
    CHECK(app.isInLibrary());
    CHECK_EQ(app.currentDir(), std::string("/books"));

    // Enter nested folder /books/sci-fi with RockerPush
    hal::InputEvent push;
    push.type = hal::EventType::RockerPush;
    app.onEvent(ctx, push);
    CHECK(app.isInLibrary());
    CHECK_EQ(app.currentDir(), std::string("/books/sci-fi"));

    // Open dune.txt
    app.onEvent(ctx, push);
    CHECK(!app.isInLibrary());
    CHECK(app.totalPages() > 1);

    // RockerDown then RockerUp returns cleanly to page 0
    hal::InputEvent down{hal::EventType::RockerDown};
    hal::InputEvent up{hal::EventType::RockerUp};
    app.onEvent(ctx, down);
    CHECK_EQ(app.currentPageIndex(), 1);
    app.onEvent(ctx, up);
    CHECK_EQ(app.currentPageIndex(), 0);

    // RockerPush quick-toggles Focused Reading ON without opening drawer
    CHECK(app.currentProgress().typo.font == FontFamily::Atkinson);
    CHECK(app.currentProgress().typo.size == FontSize::Pt8);
    CHECK_EQ(app.currentProgress().typo.lineSpacing, 0);
    CHECK_EQ(app.currentProgress().typo.margin, 0);
    CHECK(!app.currentProgress().typo.focusedMode);
    app.onEvent(ctx, push);
    CHECK(app.currentProgress().typo.focusedMode);
    CHECK(!app.isDrawerOpen());

    // MenuShort opens drawer; Exit closes drawer first without exiting book
    hal::InputEvent menu{hal::EventType::MenuShort};
    hal::InputEvent exitEv{hal::EventType::Exit};
    app.onEvent(ctx, menu);
    CHECK(app.isDrawerOpen());

    // Switch Font Family from Atkinson -> Serif -> Sans inside drawer (item 1)
    app.onEvent(ctx, down);
    app.onEvent(ctx, push);
    CHECK(app.currentProgress().typo.font == FontFamily::Serif);

    app.onEvent(ctx, push);
    CHECK(app.currentProgress().typo.font == FontFamily::Sans);
    app.onEvent(ctx, up);
    int pages = app.totalPages();
    app.onEvent(ctx, push);
    CHECK(app.currentProgress().typo.wordFocus);
    CHECK(app.currentProgress().typo.focusedMode);
    CHECK_EQ(app.totalPages(), pages);
    state.loadAll(storage);
    CHECK(state.getBookProgress("/books/sci-fi/dune.txt").typo.wordFocus);

    // Exit closes drawer, stays in book
    app.onEvent(ctx, exitEv);
    CHECK(!app.isDrawerOpen());
    CHECK(!app.isInLibrary());

    // Per-book typography did not mutate /books/other.txt
    CHECK(state.getBookProgress("/books/sci-fi/dune.txt").typo.font == FontFamily::Sans);
    CHECK(state.getBookProgress("/books/other.txt").typo.font == FontFamily::Atkinson);

    // Exit from book -> Library (/books/sci-fi) -> Exit -> /books -> Exit -> Launcher
    app.onEvent(ctx, exitEv);
    CHECK(app.isInLibrary());
    CHECK_EQ(app.currentDir(), std::string("/books/sci-fi"));
    app.onEvent(ctx, exitEv);
    CHECK_EQ(app.currentDir(), std::string("/books"));
    app.onEvent(ctx, exitEv);
    CHECK(navigatedTo == AppId::Launcher);
}
