#pragma once

#include "hal/esp32/crowpanel_display.h"
#include "hal/hal.h"

namespace eink::esp32 {

class Esp32Storage : public hal::Storage {
public:
    bool init();
    bool exists(const std::string& path) const override;
    bool mkdirs(const std::string& path) override;
    bool readFile(const std::string& path, std::string& out) const override;
    bool writeFile(const std::string& path, std::string_view data) override;
    bool removeFile(const std::string& path) override;
    std::vector<hal::DirEntry> listDir(const std::string& path) const override;
};

class Esp32Clock : public hal::Clock {
public:
    uint64_t millis() const override;
    bool isSynced() const override;
    hal::DateTime now() const override;
    void setManualTime(const hal::DateTime& dt) override;
    void markSynced() { synced_ = true; }

private:
    bool synced_ = false;
};

class Esp32Power : public hal::Power {
public:
    explicit Esp32Power(CrowPanelDisplay* disp) : display_(disp) {}
    int batteryPercent() const override;
    bool isCharging() const override { return false; }
    void enterDeepSleep(uint32_t wakeAfterSeconds) override;

private:
    CrowPanelDisplay* display_ = nullptr;
};

class Esp32Buttons {
public:
    void init();
    hal::InputEvent poll();

private:
    uint64_t menuDownMs_ = 0;
    bool lastUp_ = true;
    bool lastDown_ = true;
    bool lastPush_ = true;
    bool lastExit_ = true;
    bool lastMenu_ = true;
};

}  // namespace eink::esp32
