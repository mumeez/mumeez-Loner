#pragma once

#include <queue>
#include <string>

#include "hal/esp32/esp32_hal.h"
#include "hal/hal.h"

namespace eink::esp32 {

class Esp32Net : public hal::Net {
public:
    Esp32Net(hal::Storage* storage, Esp32Clock* clock)
        : storage_(storage), clock_(clock) {}

    bool isWifiActive() const override { return wifiActive_; }
    bool startWifiDrop(const std::string& ssid, const std::string& pass, std::string& outUrl) override;
    void stopWifiDrop() override;

    bool isBleKeyboardConnected() const override { return bleConnected_; }
    std::string bleKeyboardName() const override { return bleName_; }
    void startBleScan() override;
    void stopBle() override;

    void poll();
    bool popKeyEvent(hal::InputEvent& out);

private:
    hal::Storage* storage_ = nullptr;
    Esp32Clock* clock_ = nullptr;
    bool wifiActive_ = false;
    bool bleConnected_ = false;
    std::string bleName_;
    std::queue<hal::InputEvent> keyQueue_;
};

}  // namespace eink::esp32
