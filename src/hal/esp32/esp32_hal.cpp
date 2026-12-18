#ifdef ARDUINO

#include "hal/esp32/esp32_hal.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <esp_sleep.h>
#include <sys/time.h>

namespace eink::esp32 {

namespace {
SPIClass gSdSpi(HSPI);
}

bool Esp32Storage::init() {
    pinMode(CrowPanelPins::kSdPwr, OUTPUT);
    digitalWrite(CrowPanelPins::kSdPwr, HIGH);
    delay(20);
    gSdSpi.begin(CrowPanelPins::kSdClk, CrowPanelPins::kSdMiso, CrowPanelPins::kSdMosi, CrowPanelPins::kSdCs);
    return SD.begin(CrowPanelPins::kSdCs, gSdSpi);
}

bool Esp32Storage::exists(const std::string& path) const {
    return SD.exists(path.c_str());
}

bool Esp32Storage::mkdirs(const std::string& path) {
    if (path.empty() || path == "/") return true;
    if (SD.exists(path.c_str())) return true;
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) {
            std::string sub = cur.substr(0, cur.size() - 1);
            if (!SD.exists(sub.c_str())) SD.mkdir(sub.c_str());
        }
    }
    return SD.exists(path.c_str()) || SD.mkdir(path.c_str());
}

bool Esp32Storage::readFile(const std::string& path, std::string& out) const {
    File f = SD.open(path.c_str(), FILE_READ);
    if (!f) return false;
    out.resize(f.size());
    size_t count = f.readBytes(out.data(), out.size());
    f.close();
    return count == out.size();
}

bool Esp32Storage::writeFile(const std::string& path, std::string_view data) {
    size_t slash = path.rfind('/');
    if (slash != std::string::npos && slash > 0) {
        mkdirs(path.substr(0, slash));
    }
    File f = SD.open(path.c_str(), FILE_WRITE);
    if (!f) return false;
    size_t count = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    f.flush();
    bool ok = count == data.size() && !f.getWriteError();
    f.close();
    return ok;
}

bool Esp32Storage::removeFile(const std::string& path) {
    return SD.remove(path.c_str());
}

std::vector<hal::DirEntry> Esp32Storage::listDir(const std::string& path) const {
    std::vector<hal::DirEntry> out;
    File dir = SD.open(path.c_str());
    if (!dir || !dir.isDirectory()) return out;
    std::string prefix = path;
    if (prefix.empty() || prefix.back() != '/') prefix += '/';
    File entry = dir.openNextFile();
    while (entry) {
        std::string name = entry.name();
        size_t slash = name.rfind('/');
        if (slash != std::string::npos) name = name.substr(slash + 1);
        if (!name.empty() && name[0] != '.') {
            out.push_back(hal::DirEntry{
                name, prefix + name, entry.isDirectory(), entry.size(), entry.getLastWrite()});
        }
        entry.close();
        entry = dir.openNextFile();
    }
    dir.close();
    return out;
}

uint64_t Esp32Clock::millis() const { return ::millis(); }

bool Esp32Clock::isSynced() const {
    if (synced_) return true;
    time_t t = time(nullptr);
    return t > 1700000000;
}

hal::DateTime Esp32Clock::now() const {
    time_t t = time(nullptr);
    struct tm tm{};
    localtime_r(&t, &tm);
    return hal::DateTime{tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec};
}

void Esp32Clock::setManualTime(const hal::DateTime& dt) {
    struct tm tm{};
    tm.tm_year = dt.year - 1900;
    tm.tm_mon = dt.month - 1;
    tm.tm_mday = dt.day;
    tm.tm_hour = dt.hour;
    tm.tm_min = dt.minute;
    tm.tm_sec = dt.second;
    time_t t = mktime(&tm);
    struct timeval tv{t, 0};
    settimeofday(&tv, nullptr);
    synced_ = true;
}

int Esp32Power::batteryPercent() const {
    return 100;  // CrowPanel ADC divider can be wired here when calibrated on hardware
}

void Esp32Power::enterDeepSleep(uint32_t wakeAfterSeconds) {
    if (display_) display_->sleepPanel();
    // Wake on Menu or Exit button press (LOW)
    esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(CrowPanelPins::kBtnMenu), 0);
    if (wakeAfterSeconds > 0) {
        esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(wakeAfterSeconds) * 1000000ULL);
    }
    esp_deep_sleep_start();
}

void Esp32Buttons::init() {
    pinMode(CrowPanelPins::kBtnMenu, INPUT_PULLUP);
    pinMode(CrowPanelPins::kBtnExit, INPUT_PULLUP);
    pinMode(CrowPanelPins::kRotaryUp, INPUT_PULLUP);
    pinMode(CrowPanelPins::kRotaryDown, INPUT_PULLUP);
    pinMode(CrowPanelPins::kRotaryPush, INPUT_PULLUP);
}

hal::InputEvent Esp32Buttons::poll() {
    hal::InputEvent ev;
    bool up = digitalRead(CrowPanelPins::kRotaryUp);
    bool down = digitalRead(CrowPanelPins::kRotaryDown);
    bool push = digitalRead(CrowPanelPins::kRotaryPush);
    bool exitBtn = digitalRead(CrowPanelPins::kBtnExit);
    bool menu = digitalRead(CrowPanelPins::kBtnMenu);

    if (lastUp_ && !up) ev.type = hal::EventType::RockerUp;
    else if (lastDown_ && !down) ev.type = hal::EventType::RockerDown;
    else if (lastPush_ && !push) ev.type = hal::EventType::RockerPush;
    else if (lastExit_ && !exitBtn) ev.type = hal::EventType::Exit;
    else if (lastMenu_ && !menu) menuDownMs_ = ::millis();
    else if (!lastMenu_ && menu && menuDownMs_ != 0) {
        uint64_t held = ::millis() - menuDownMs_;
        menuDownMs_ = 0;
        ev.type = (held >= 700) ? hal::EventType::MenuLong : hal::EventType::MenuShort;
    }

    lastUp_ = up;
    lastDown_ = down;
    lastPush_ = push;
    lastExit_ = exitBtn;
    lastMenu_ = menu;
    return ev;
}

}  // namespace eink::esp32

#endif  // ARDUINO
