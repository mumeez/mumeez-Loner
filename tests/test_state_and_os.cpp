#include "test_framework.h"
#include "core/os.h"
#include "core/state.h"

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
    bp.bookmarks = {120, 450};
    bp.hasCustomTypo = true;
    bp.typo = {FontFamily::Sans, FontSize::Large, 2, 0, true};
    store.setBookProgress("/books/dune.epub", bp);
    store.recordReadingActivity("2026-12-13", "/books/dune.epub", 14, 20);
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
    CHECK_EQ(got.bookmarks.size(), static_cast<size_t>(2));
    CHECK_EQ(loaded.totalPagesRead(), 14);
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
