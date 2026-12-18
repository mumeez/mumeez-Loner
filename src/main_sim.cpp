#include <SDL.h>

#include <iostream>
#include <memory>
#include <string>

#include "apps/desk/desk_app.h"
#include "apps/launcher/launcher_app.h"
#include "apps/notes/notes_app.h"
#include "apps/reader/reader_app.h"
#include "apps/settings/settings_app.h"
#include "apps/stats/stats_app.h"
#include "apps/wifidrop/wifidrop_app.h"
#include "apps/writer/writer_app.h"
#include "core/os.h"
#include "hal/sim/sim_hal.h"

namespace {

void seedSampleFiles(eink::hal::Storage& storage) {
    storage.mkdirs("/books");
    storage.mkdirs("/notes");
    storage.mkdirs("/cheatsheets");
    storage.mkdirs("/state");

    if (!storage.exists("/books/El Faro Sample.txt")) {
        storage.writeFile("/books/El Faro Sample.txt",
            "El Faro stands high above Cerro del Crestón, looking out across the Pacific bay of Mazatlán.\n\n"
            "This is the Mumeez E-Ink Reader running in crisp light mode on a 792 by 272 landscape strip. "
            "Press Rocker Push (Space/Enter or F5) to toggle Focused Reading mode instantly, or press Menu (M or F1) "
            "to dial in Serif vs. Sans-Serif fonts, font size, line spacing, and margins per book.\n\n"
            "Every book remembers its own exact position, bookmarks, and typography settings in plain JSON on the MicroSD card. "
            "Warm and still, crisp and quick, with zero distractions between you and the page.");
    }
    if (!storage.exists("/notes/welcome.md")) {
        storage.writeFile("/notes/welcome.md",
            "# Welcome to Mumeez E-Ink\n"
            "Type in **bold**, *italic*, or `inline code` and watch syntax hide live.\n"
            "- [ ] Pair a BLE keyboard\n"
            "- [x] Test Obsidian-style live Markdown\n"
            "- Press Enter to continue lists automatically\n"
            "1. First thought\n"
            "2. Second thought");
    }
    if (!storage.exists("/cheatsheets/controls.md")) {
        storage.writeFile("/cheatsheets/controls.md",
            "# 5-Button Controls\n"
            "- **Rocker Up/Down** (Up/Down or F3/F4): Browse, turn pages, scroll\n"
            "- **Rocker Push** (Enter/Space or F5): Open, confirm, or toggle Focused Reading\n"
            "- **Menu Short** (M or F1): Open context drawer\n"
            "- **Menu Long** (Shift+M or Shift+F1): Home to Launcher from anywhere\n"
            "- **Exit** (Esc or F2): Always back, close drawer, or up one folder");
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string snapshotPath;
    eink::AppId startApp = eink::AppId::Launcher;
    int scale = 0;  // 0 = 1:1 physical CrowPanel 5.79" size
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--snapshot" && i + 1 < argc) snapshotPath = argv[++i];
        else if (arg == "--actual-size") scale = 0;
        else if (arg == "--scale" && i + 1 < argc) scale = std::stoi(argv[++i]);
        else if (arg == "--app" && i + 1 < argc) {
            std::string a = argv[++i];
            if (a == "reader") startApp = eink::AppId::Reader;
            else if (a == "writer") startApp = eink::AppId::Writer;
            else if (a == "desk") startApp = eink::AppId::Desk;
            else if (a == "notes") startApp = eink::AppId::Notes;
        }
    }

    bool headless = !snapshotPath.empty();
    eink::sim::SimDisplay display(headless, scale);
    if (!display.init()) {
        std::cerr << "Failed to initialize SDL2 simulator display\n";
        return 1;
    }

    eink::sim::SimStorage storage("./sim_storage");
    seedSampleFiles(storage);
    eink::sim::SimClock clock;
    eink::sim::SimPower power;
    eink::sim::SimNet net;
    eink::StateStore state;

    eink::hal::Platform plat{&display, &storage, &clock, &power, &net};
    eink::MumeezOS os(plat, state);
    os.registerApp(std::make_unique<eink::LauncherApp>());
    os.registerApp(std::make_unique<eink::ReaderApp>());
    os.registerApp(std::make_unique<eink::WriterApp>());
    os.registerApp(std::make_unique<eink::NotesApp>());
    os.registerApp(std::make_unique<eink::DeskApp>());
    os.registerApp(std::make_unique<eink::StatsApp>());
    os.registerApp(std::make_unique<eink::WifiDropApp>());
    os.registerApp(std::make_unique<eink::SettingsApp>());
    os.start(startApp);

    if (!snapshotPath.empty()) {
        display.savePgm(os.framebuffer(), snapshotPath);
        return 0;
    }

    bool running = true;
    while (running) {
        display.setTextInputMode(os.activeWantsTextInput());
        auto ev = display.pollEvent();
        if (ev.type == eink::hal::EventType::Quit) {
            os.switchTo(eink::AppId::Launcher);
            running = os.activeAppId() != eink::AppId::Launcher;
        } else if (ev.type != eink::hal::EventType::None) {
            os.handleEvent(ev);
        }
        os.tick();
        SDL_Delay(16);
    }
    return 0;
}
