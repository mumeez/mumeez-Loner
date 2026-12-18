#include "test_framework.h"
#include "core/os.h"
#include "core/state.h"
#include "apps/reader/reader_app.h"
#include "apps/launcher/launcher_app.h"

#include <map>

using namespace eink;

namespace {

class MockStorage : public hal::Storage {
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
    std::vector<hal::DirEntry> listDir(const std::string&) const override { return {}; }
    std::map<std::string, std::string> files;
};

class MockClock : public hal::Clock {
public:
    uint64_t millis() const override { return nowMs; }
    bool isSynced() const override { return synced; }
    hal::DateTime now() const override { return dt; }
    void setManualTime(const hal::DateTime& d) override { dt = d; synced = true; }
    uint64_t nowMs = 0;
    bool synced = false;
    hal::DateTime dt{2026, 12, 13, 21, 30, 0};
};

class MockDisplay : public hal::Display {
public:
    void present(const Framebuffer&, RefreshMode mode, const Rect&) override {
        lastMode = mode;
        ++presentCount;
    }
    RefreshMode lastMode = RefreshMode::None;
    int presentCount = 0;
};

class MockPower : public hal::Power {
public:
    int batteryPercent() const override { return 90; }
    bool isCharging() const override { return false; }
    void enterDeepSleep(uint32_t s) override { slept = true; lastWakeSec = s; }
    bool slept = false;
    uint32_t lastWakeSec = 0;
};

class DummyApp : public App {
public:
    explicit DummyApp(AppId i) : id_(i) {}
    AppId id() const override { return id_; }
    const char* title() const override { return "Dummy"; }
    bool onEvent(const AppContext&, const hal::InputEvent&) override { return true; }
    void render(const AppContext&, Framebuffer& fb) override { fb.clear(false); }
private:
    AppId id_;
};

}  // namespace

TEST_CASE(state_store_round_trips_per_book_typography_and_stats) {
    MockStorage storage;
    StateStore store;
    BookProgress bp;
    bp.spineIndex = 2;
    bp.charOffset = 450;
    bp.bookmarks = {{1, 120}, {2, 450}};
    bp.hasCustomTypo = true;
    bp.typo = {FontFamily::Sans, FontSize::Pt10, 2, 0, true};
    store.setBookProgress("/books/dune.epub", bp);
    store.recordReadingActivity("2026-12-13", "/books/dune.epub", 14, 20);
    store.mutableConfig().defaultTypo.size = FontSize::Pt6;
    store.mutableConfig().sleepMinutes = 15;
    store.saveReading(storage);
    store.saveStats(storage);
    store.saveConfig(storage);

    StateStore loaded;
    CHECK(loaded.loadAll(storage));
    auto got = loaded.getBookProgress("/books/dune.epub");
    CHECK_EQ(got.spineIndex, 2);
    CHECK_EQ(got.charOffset, 450);
    CHECK(got.hasCustomTypo);
    CHECK(got.typo == bp.typo);
    CHECK(got.bookmarks == bp.bookmarks);
    CHECK_EQ(loaded.totalPagesRead(), 14);
    CHECK(loaded.config().defaultTypo.size == FontSize::Pt6);
    CHECK_EQ(loaded.config().sleepMinutes, 15);
}

TEST_CASE(state_store_unsynced_clock_fallback_note_naming) {
    MockStorage storage;
    MockClock clock;
    clock.synced = false;

    storage.writeFile("/notes/note-001.md", "existing");
    CHECK_EQ(StateStore::nextNotePath(storage, clock), std::string("/notes/note-002.md"));

    clock.synced = true;
    CHECK_EQ(StateStore::nextNotePath(storage, clock), std::string("/notes/2026-12-13-2130.md"));
}

TEST_CASE(os_idle_sleep_and_menu_long_home_navigation) {
    MockStorage storage;
    MockClock clock;
    MockDisplay display;
    MockPower power;
    StateStore store;
    store.mutableConfig().sleepMinutes = 5;
    store.saveConfig(storage);

    hal::Platform plat{&display, &storage, &clock, &power, nullptr};
    MumeezOS os(plat, store);
    os.registerApp(std::make_unique<DummyApp>(AppId::Launcher));
    os.registerApp(std::make_unique<DummyApp>(AppId::Reader));
    os.start(AppId::Reader);

    // MenuLong from Reader returns to Launcher
    hal::InputEvent menuLong;
    menuLong.type = hal::EventType::MenuLong;
    os.handleEvent(menuLong);
    CHECK(os.activeAppId() == AppId::Launcher);
    CHECK(!os.isSleeping());

    // Idle timeout triggers El Faro full-refresh sleep
    clock.nowMs = 6ULL * 60ULL * 1000ULL;
    os.tick();
    CHECK(os.isSleeping());
    CHECK(power.slept);
    CHECK(display.lastMode == RefreshMode::Full);
}

TEST_CASE(reader_counts_awake_time_and_resumes_after_restart) {
    MockClock clock;
    MockStorage storage;
    storage.files["/books/test.txt"] = std::string(3500, 'a');
    hal::Platform platform{};
    platform.clock = &clock;
    platform.storage = &storage;
    StateStore state;
    MumeezOS os(platform, state);
    os.registerApp(std::make_unique<ReaderApp>());
    os.registerApp(std::make_unique<LauncherApp>());
    os.start();
    os.switchTo(AppId::Reader, "/books/test.txt");
    os.handleEvent({hal::EventType::RockerDown});
    CHECK_EQ(state.sessions().size(), 1u);
    CHECK_EQ(state.sessions().front().minutes, 0);
    clock.nowMs = 30000;
    os.enterSleep();
    clock.nowMs += 600000;
    os.handleEvent({hal::EventType::RockerPush});
    clock.nowMs += 30000;
    os.switchTo(AppId::Launcher);
    os.start();
    CHECK_EQ(state.sessions().front().minutes, 1);
    os.handleEvent({hal::EventType::RockerPush});
    CHECK(os.activeAppId() == AppId::Reader);
    CHECK_EQ(state.lastBook(), "/books/test.txt");
    os.handleEvent({hal::EventType::RockerUp});
    CHECK_EQ(state.getBookProgress("/books/test.txt").charOffset, 0);
}

TEST_CASE(tools_returns_to_home_without_sleep) {
    MockStorage storage;
    hal::Platform platform{};
    platform.storage = &storage;
    StateStore state;
    MumeezOS os(platform, state);
    os.registerApp(std::make_unique<LauncherApp>());
    os.start();
    for (int i = 0; i < 4; ++i) os.handleEvent({hal::EventType::RockerDown});
    os.handleEvent({hal::EventType::RockerPush});
    CHECK(os.activeAppId() == AppId::Launcher);
    os.handleEvent({hal::EventType::Exit});
    CHECK(!os.isSleeping());
}

TEST_CASE(legacy_marks_follow_saved_chapter_and_missing_files_fall_back) {
    MockStorage storage;
    storage.files["/state/reading.json"] =
        R"({"path":"/books/old.epub","spine":4,"bookmarks":[0,72]})";
    storage.files["/state/recent.json"] =
        R"({"book":"/books/old.epub","note":"/notes/../other.md"})";
    StateStore state;
    state.loadAll(storage);
    auto book = state.getBookProgress("/books/old.epub");
    CHECK_EQ(book.bookmarks.size(), 2u);
    CHECK(book.bookmarks[1] == std::make_pair(4, 72));
    CHECK(state.lastNote().empty());
    hal::Platform platform{};
    platform.storage = &storage;
    MumeezOS os(platform, state);
    os.registerApp(std::make_unique<LauncherApp>());
    auto reader = std::make_unique<ReaderApp>();
    auto* app = reader.get();
    os.registerApp(std::move(reader));
    os.start();
    os.handleEvent({hal::EventType::RockerPush});
    CHECK(app->isInLibrary());
}

TEST_CASE(home_shows_only_the_current_books_cached_cover) {
    MockStorage storage;
    StateStore state;
    hal::Platform platform{};
    platform.storage = &storage;
    MumeezOS os(platform, state);
    os.registerApp(std::make_unique<LauncherApp>());
    os.start();
    std::string path = "/books/novel.epub";
    storage.files[path] = "book";
    storage.files[epub::CoverCache::cachePathForBook(path)] =
        std::string("\x60\0\x90\0", 4) + std::string(12 * 144, '\xff');
    state.remember(storage, path, true);
    os.switchTo(AppId::Launcher);
    CHECK(os.framebuffer().getPixel(446, 113));
    storage.files["/books/no-cover.txt"] = "text";
    state.remember(storage, "/books/no-cover.txt", true);
    os.switchTo(AppId::Launcher);
    CHECK(!os.framebuffer().getPixel(446, 113));
}

TEST_CASE(reader_defaults_to_eight_atkinson_compact_narrow_and_migrates_old_sizes) {
    MockStorage storage;
    StateStore state;
    CHECK(state.config().defaultTypo.font == FontFamily::Atkinson);
    CHECK(state.config().defaultTypo.size == FontSize::Pt8);
    CHECK_EQ(state.config().defaultTypo.lineSpacing, 0);
    CHECK_EQ(state.config().defaultTypo.margin, 0);
    storage.files["/state/config.json"] = R"({"defaultSize":"14pt"})";
    storage.files["/state/reading.json"] =
        R"({"path":"/books/one.epub","size":"large","customTypo":true})";
    state.loadAll(storage);
    CHECK(state.getBookProgress("/books/new.epub").typo.size == FontSize::Pt8);
    CHECK(state.getBookProgress("/books/one.epub").typo.size == FontSize::Pt10);
    CHECK(state.saveConfig(storage));
    CHECK(storage.files["/state/config.json"].find("8pt") != std::string::npos);
}
