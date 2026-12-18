#include "test_framework.h"
#include "apps/desk/desk_app.h"
#include "apps/notes/notes_app.h"
#include "apps/stats/stats_app.h"
#include "apps/writer/writer_app.h"
#include "core/state.h"
#include "core/os.h"

#include <map>

using namespace eink;

namespace {

class SimpleStorage : public hal::Storage {
public:
    bool failWrites = false;
    bool exists(const std::string& p) const override { return files.count(p) > 0; }
    bool mkdirs(const std::string&) override { return true; }
    bool readFile(const std::string& p, std::string& out) const override {
        auto it = files.find(p);
        if (it == files.end()) return false;
        out = it->second;
        return true;
    }
    bool writeFile(const std::string& p, std::string_view data) override {
        if (failWrites) return false;
        files[p] = std::string(data);
        return true;
    }
    bool removeFile(const std::string& p) override { return files.erase(p) > 0; }
    std::vector<hal::DirEntry> listDir(const std::string& dir) const override {
        std::string prefix = dir;
        if (prefix.empty() || prefix.back() != '/') prefix += '/';
        std::vector<hal::DirEntry> out;
        for (const auto& [k, v] : files) {
            if (k.rfind(prefix, 0) == 0 && k.find('/', prefix.size()) == std::string::npos) {
                out.push_back(hal::DirEntry{k.substr(prefix.size()), k, false, v.size(), 0});
            }
        }
        return out;
    }
    std::map<std::string, std::string> files;
};

class UnsyncedClock : public hal::Clock {
public:
    uint64_t millis() const override { return 0; }
    bool isSynced() const override { return false; }
    hal::DateTime now() const override { return {}; }
    void setManualTime(const hal::DateTime&) override {}
};

}  // namespace

TEST_CASE(writer_types_live_markdown_and_autosaves_plain_md) {
    SimpleStorage storage;
    UnsyncedClock clock;
    StateStore state;
    AppContext ctx;
    ctx.platform.storage = &storage;
    ctx.platform.clock = &clock;
    ctx.state = &state;

    WriterApp writer;
    writer.onEnter(ctx, "");
    CHECK_EQ(writer.currentNotePath(), std::string("/notes/note-001.md"));

    auto typeStr = [&](const std::string& s) {
        for (char c : s) {
            hal::InputEvent ev;
            ev.type = hal::EventType::KeyPress;
            ev.key = hal::KeyCode::Character;
            ev.utf8 = std::string(1, c);
            writer.onEvent(ctx, ev);
        }
    };
    typeStr("# Hello");
    hal::InputEvent enterEv{hal::EventType::KeyPress, hal::KeyCode::Enter};
    writer.onEvent(ctx, enterEv);
    typeStr("- [ ] Buy paper");

    std::string saved;
    CHECK(storage.readFile("/notes/note-001.md", saved));
    CHECK_EQ(saved, std::string("# Hello\n- [ ] Buy paper"));
}

TEST_CASE(notes_viewer_toggles_checkbox_with_rocker_push_and_persists) {
    SimpleStorage storage;
    storage.writeFile("/notes/todo.md", "# Tasks\n- [ ] Ship e-ink OS");
    StateStore state;
    AppContext ctx;
    ctx.platform.storage = &storage;
    ctx.state = &state;

    NotesApp notes;
    notes.onEnter(ctx, "");
    hal::InputEvent push{hal::EventType::RockerPush};
    notes.onEvent(ctx, push);
    CHECK(notes.isViewing());

    Framebuffer fb;
    notes.render(ctx, fb);  // discovers firstCheckboxLine
    notes.onEvent(ctx, push);

    std::string updated;
    CHECK(storage.readFile("/notes/todo.md", updated));
    CHECK(updated.find("- [x] Ship e-ink OS") != std::string::npos);
}

TEST_CASE(desk_and_stats_render_cleanly_when_clock_unsynced) {
    SimpleStorage storage;
    UnsyncedClock clock;
    StateStore state;
    AppContext ctx;
    ctx.platform.storage = &storage;
    ctx.platform.clock = &clock;
    ctx.state = &state;

    Framebuffer fb1, fb2;
    DeskApp desk;
    desk.render(ctx, fb1);
    CHECK(!fb1.dirtyRect().empty());

    StatsApp stats;
    stats.render(ctx, fb2);
    CHECK(!fb2.dirtyRect().empty());
}

TEST_CASE(writer_keeps_failed_draft_until_retry) {
    SimpleStorage storage;
    storage.failWrites = true;
    hal::Platform platform{};
    platform.storage = &storage;
    StateStore state;
    MumeezOS os(platform, state);
    auto app = std::make_unique<WriterApp>();
    auto* writer = app.get();
    os.registerApp(std::move(app));
    os.start(AppId::Writer);
    os.handleEvent({hal::EventType::KeyPress, hal::KeyCode::Character, {}, "Z"});
    CHECK(writer->document().isDirty());
    os.handleEvent({hal::EventType::MenuLong});
    os.enterSleep();
    CHECK(!os.isSleeping());
    CHECK(os.activeAppId() == AppId::Writer);
    storage.failWrites = false;
    os.handleEvent({hal::EventType::RockerPush});
    CHECK(!writer->document().isDirty());
    CHECK_EQ(storage.files[writer->currentNotePath()], "Z");
    os.switchTo(AppId::Launcher);
    os.switchTo(AppId::Writer, state.lastNote());
    CHECK_EQ(writer->document().cursorCol(), 1);
}

TEST_CASE(writer_requires_explicit_confirmation_to_discard_failed_edits) {
    SimpleStorage storage;
    const std::string path = "/notes/original.md";
    storage.files[path] = "Saved";
    hal::Platform platform{};
    platform.storage = &storage;
    StateStore state;
    MumeezOS os(platform, state);
    auto app = std::make_unique<WriterApp>();
    auto* writer = app.get();
    os.registerApp(std::move(app));
    os.switchTo(AppId::Writer, path);
    storage.failWrites = true;
    using E = hal::EventType;
    os.handleEvent({E::KeyPress, hal::KeyCode::Character, {}, "Z"});
    os.handleEvent({E::Exit});
    CHECK(os.activeAppId() == AppId::Writer);
    CHECK(!os.activeWantsTextInput());
    os.handleEvent({E::Exit});
    CHECK(os.activeWantsTextInput());
    CHECK(writer->document().isDirty());
    os.handleEvent({E::Exit});
    os.handleEvent({E::MenuShort});
    CHECK(os.activeAppId() == AppId::Launcher);
    CHECK_EQ(storage.files[path], "Saved");
    CHECK(!writer->document().isDirty());
    os.enterSleep();
    CHECK(os.isSleeping());
}
