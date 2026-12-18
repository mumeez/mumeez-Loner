#pragma once

#include <string>
#include <vector>

#include "hal/hal.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

namespace eink::sim {

class SimDisplay : public hal::Display {
public:
    // scale <= 0 renders at 1:1 physical CrowPanel 5.79" size (5.47" x 1.88") using display DPI.
    explicit SimDisplay(bool headless = false, int scale = 0);
    ~SimDisplay() override;

    bool init();
    void present(const Framebuffer& fb, RefreshMode mode, const Rect& dirty) override;
    bool savePgm(const Framebuffer& fb, const std::string& path) const;
    void setTextInputMode(bool enabled);
    hal::InputEvent pollEvent();

private:
    bool headless_ = false;
    int scale_ = 2;
    bool textInputMode_ = false;
    uint64_t f1DownMs_ = 0;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    std::vector<uint32_t> argb_;
};

class SimStorage : public hal::Storage {
public:
    explicit SimStorage(std::string rootDir);

    bool exists(const std::string& path) const override;
    bool mkdirs(const std::string& path) override;
    bool readFile(const std::string& path, std::string& out) const override;
    bool writeFile(const std::string& path, std::string_view data) override;
    bool removeFile(const std::string& path) override;
    std::vector<hal::DirEntry> listDir(const std::string& path) const override;

private:
    std::string resolve(const std::string& virtualPath) const;
    std::string rootDir_;
};

class SimClock : public hal::Clock {
public:
    uint64_t millis() const override;
    bool isSynced() const override { return synced_; }
    hal::DateTime now() const override;
    void setManualTime(const hal::DateTime& dt) override;
    void setSynced(bool s) { synced_ = s; }

private:
    bool synced_ = true;
    bool hasManual_ = false;
    hal::DateTime manual_{};
};

class SimPower : public hal::Power {
public:
    int batteryPercent() const override { return 86; }
    bool isCharging() const override { return false; }
    void enterDeepSleep(uint32_t wakeAfterSeconds) override { lastSleepSec_ = wakeAfterSeconds; }
    uint32_t lastSleepSec() const { return lastSleepSec_; }

private:
    uint32_t lastSleepSec_ = 0;
};

class SimNet : public hal::Net {
public:
    bool isWifiActive() const override { return wifiActive_; }
    bool startWifiDrop(const std::string& ssid, const std::string&, std::string& outUrl) override {
        wifiActive_ = true;
        outUrl = ssid.empty() ? "http://192.168.4.1" : "http://192.168.1.42";
        return true;
    }
    void stopWifiDrop() override { wifiActive_ = false; }
    bool isBleKeyboardConnected() const override { return bleConnected_; }
    std::string bleKeyboardName() const override { return bleConnected_ ? "Mac Simulator Keyboard" : ""; }
    void startBleScan() override { bleConnected_ = true; }
    void stopBle() override { bleConnected_ = false; }

private:
    bool wifiActive_ = false;
    bool bleConnected_ = true;
};

}  // namespace eink::sim
