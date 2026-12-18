#pragma once

#include "hal/esp32/crowpanel_protocol.h"
#include "hal/hal.h"

namespace eink::esp32 {

class CrowPanelDisplay : public hal::Display {
public:
    bool init();
    void present(const Framebuffer& fb, RefreshMode mode, const Rect& dirty) override;
    void sleepPanel();

private:
    void resetPanel();
    void waitBusy();
    void sendCmd(uint8_t cmd);
    void sendData(uint8_t data);
    void setRamArea(uint8_t target, uint8_t mode);
    void writeBothHalves(uint8_t baseCmd);
    void sendBuffer(uint8_t ramCmd, const std::vector<uint8_t>& buf);

    std::vector<uint8_t> leftBuf_;
    std::vector<uint8_t> rightBuf_;
    bool initialized_ = false;
    bool hasBaseFrame_ = false;
};

}  // namespace eink::esp32
