#ifdef ARDUINO

#include <Arduino.h>

#include <memory>

#include "apps/desk/desk_app.h"
#include "apps/launcher/launcher_app.h"
#include "apps/notes/notes_app.h"
#include "apps/reader/reader_app.h"
#include "apps/settings/settings_app.h"
#include "apps/stats/stats_app.h"
#include "apps/wifidrop/wifidrop_app.h"
#include "apps/writer/writer_app.h"
#include "core/os.h"
#include "hal/esp32/crowpanel_display.h"
#include "hal/esp32/esp32_hal.h"
#include "hal/esp32/esp32_net.h"

namespace {
eink::esp32::CrowPanelDisplay gDisplay;
eink::esp32::Esp32Storage gStorage;
eink::esp32::Esp32Clock gClock;
eink::esp32::Esp32Power gPower(&gDisplay);
eink::esp32::Esp32Net gNet(&gStorage, &gClock);
eink::esp32::Esp32Buttons gButtons;
eink::StateStore gState;
eink::MumeezOS* gOs = nullptr;
}  // namespace

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.printf("[Loner] Booting on CrowPanel 5.79... (PSRAM free: %u bytes)\n",
                  static_cast<unsigned>(ESP.getFreePsram()));
    gDisplay.init();
    Serial.println("[Loner] Display initialized");
    if (gStorage.init()) {
        Serial.println("[Loner] SD card mounted");
        gStorage.mkdirs("/books");
        gStorage.mkdirs("/notes");
        gStorage.mkdirs("/cheatsheets");
        gStorage.mkdirs("/state");
    } else {
        Serial.println("[Loner] WARNING: SD card mount failed (check FAT32 format & seating)");
    }
    gButtons.init();

    eink::hal::Platform plat{&gDisplay, &gStorage, &gClock, &gPower, &gNet};
    gOs = new eink::MumeezOS(plat, gState);
    gOs->registerApp(std::make_unique<eink::LauncherApp>());
    gOs->registerApp(std::make_unique<eink::ReaderApp>());
    gOs->registerApp(std::make_unique<eink::WriterApp>());
    gOs->registerApp(std::make_unique<eink::NotesApp>());
    gOs->registerApp(std::make_unique<eink::DeskApp>());
    gOs->registerApp(std::make_unique<eink::StatsApp>());
    gOs->registerApp(std::make_unique<eink::WifiDropApp>());
    gOs->registerApp(std::make_unique<eink::SettingsApp>());
    gOs->start(eink::AppId::Launcher);
}

void loop() {
    gNet.poll();
    auto btnEv = gButtons.poll();
    if (btnEv.type != eink::hal::EventType::None) {
        gOs->handleEvent(btnEv);
    }
    eink::hal::InputEvent keyEv;
    while (gNet.popKeyEvent(keyEv)) {
        gOs->handleEvent(keyEv);
    }
    gOs->tick();
    delay(gNet.isWifiActive() ? 2 : 15);
}

#endif  // ARDUINO
