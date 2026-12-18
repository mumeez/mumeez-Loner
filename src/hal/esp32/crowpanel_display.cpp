#ifdef ARDUINO

#include "hal/esp32/crowpanel_display.h"

#include <Arduino.h>
#include <SPI.h>

namespace eink::esp32 {

bool CrowPanelDisplay::init() {
    pinMode(CrowPanelPins::kEpdPwr, OUTPUT);
    digitalWrite(CrowPanelPins::kEpdPwr, HIGH);
    pinMode(CrowPanelPins::kEpdCs, OUTPUT);
    pinMode(CrowPanelPins::kEpdDc, OUTPUT);
    pinMode(CrowPanelPins::kEpdRst, OUTPUT);
    pinMode(CrowPanelPins::kEpdBusy, INPUT);
    digitalWrite(CrowPanelPins::kEpdCs, HIGH);

    SPI.begin(CrowPanelPins::kSpiClk, -1, CrowPanelPins::kSpiMosi, CrowPanelPins::kEpdCs);
    resetPanel();
    initialized_ = true;
    return true;
}

void CrowPanelDisplay::resetPanel() {
    digitalWrite(CrowPanelPins::kEpdRst, LOW);
    delay(20);
    digitalWrite(CrowPanelPins::kEpdRst, HIGH);
    delay(20);
    waitBusy();
    sendCmd(0x12);  // SWRESET
    delay(10);
    waitBusy();

    // Official GDEY0579T93 dual-SSD1683 LUT & temperature initialization
    sendCmd(0x18); sendData(0x80);  // Internal temperature sensor
    sendCmd(0x22); sendData(0xB1);  // Load temperature & B/W LUT
    sendCmd(0x20);
    waitBusy();
    sendCmd(0x1A); sendData(0x64); sendData(0x00);
    sendCmd(0x22); sendData(0x91);
    sendCmd(0x20);
    waitBusy();
    hasBaseFrame_ = false;
}

void CrowPanelDisplay::waitBusy() {
    uint32_t start = millis();
    while (digitalRead(CrowPanelPins::kEpdBusy) == HIGH && (millis() - start) < 5000) {
        delay(2);
    }
}

void CrowPanelDisplay::sendCmd(uint8_t cmd) {
    digitalWrite(CrowPanelPins::kEpdDc, LOW);
    digitalWrite(CrowPanelPins::kEpdCs, LOW);
    SPI.transfer(cmd);
    digitalWrite(CrowPanelPins::kEpdCs, HIGH);
}

void CrowPanelDisplay::sendData(uint8_t data) {
    digitalWrite(CrowPanelPins::kEpdDc, HIGH);
    digitalWrite(CrowPanelPins::kEpdCs, LOW);
    SPI.transfer(data);
    digitalWrite(CrowPanelPins::kEpdCs, HIGH);
}

void CrowPanelDisplay::sendBuffer(uint8_t ramCmd, const std::vector<uint8_t>& buf) {
    sendCmd(ramCmd);
    digitalWrite(CrowPanelPins::kEpdDc, HIGH);
    digitalWrite(CrowPanelPins::kEpdCs, LOW);
    SPI.writeBytes(buf.data(), buf.size());
    digitalWrite(CrowPanelPins::kEpdCs, HIGH);
}

void CrowPanelDisplay::setRamArea(uint8_t target, uint8_t mode) {
    // Full 400x272 (50 bytes x 272 rows) window on either Master (0x00) or Slave (0x80)
    // Y = 0..271 (0x0000..0x010F), X = 0..49 (0x00..0x31)
    sendCmd(static_cast<uint8_t>(0x11 | target));
    sendData(mode);
    if (mode == 0x02) {
        // X decrement, Y increment (Master = right half)
        sendCmd(static_cast<uint8_t>(0x44 | target));
        sendData(0x31);
        sendData(0x00);
        sendCmd(static_cast<uint8_t>(0x45 | target));
        sendData(0x00); sendData(0x00);
        sendData(0x0F); sendData(0x01);
        sendCmd(static_cast<uint8_t>(0x4E | target));
        sendData(0x31);
        sendCmd(static_cast<uint8_t>(0x4F | target));
        sendData(0x00); sendData(0x00);
    } else {
        // X increment, Y increment (Slave = left half, mode 0x03)
        sendCmd(static_cast<uint8_t>(0x44 | target));
        sendData(0x00);
        sendData(0x31);
        sendCmd(static_cast<uint8_t>(0x45 | target));
        sendData(0x00); sendData(0x00);
        sendData(0x0F); sendData(0x01);
        sendCmd(static_cast<uint8_t>(0x4E | target));
        sendData(0x00);
        sendCmd(static_cast<uint8_t>(0x4F | target));
        sendData(0x00); sendData(0x00);
    }
    delay(2);
}

void CrowPanelDisplay::writeBothHalves(uint8_t baseCmd) {
    // Left half (x=0..395) -> Slave (0x80), mode 0x03 (X inc, Y inc)
    setRamArea(0x80, 0x03);
    sendBuffer(static_cast<uint8_t>(baseCmd | 0x80), leftBuf_);

    // Right half (x=396..791) -> Master (0x00), mode 0x02 (X dec, Y inc)
    setRamArea(0x00, 0x02);
    sendBuffer(baseCmd, rightBuf_);
}

void CrowPanelDisplay::present(const Framebuffer& fb, RefreshMode mode, const Rect&) {
    if (!initialized_) return;
    splitDualSsd1683Buffers(fb, leftBuf_, rightBuf_);

    bool doFull = (mode == RefreshMode::Full) || !hasBaseFrame_;

    // Write NEW RAM (0x24 Master / 0xA4 Slave)
    writeBothHalves(0x24);

    if (doFull) {
        // Also seed OLD RAM (0x26 / 0xA6) so subsequent partial refreshes have a clean baseline
        writeBothHalves(0x26);
        setRamArea(0x80, 0x03);
        setRamArea(0x00, 0x02);

        sendCmd(0x21);  // Display Update Control 1
        sendData(0x40); // Bypass RED as 0
        sendData(0x10); // Cascade master + slave
        sendCmd(0x22);  // Display Update Control 2
        sendData(0xF7); // Full OTP refresh
        sendCmd(0x20);
        waitBusy();
        hasBaseFrame_ = true;
    } else {
        setRamArea(0x80, 0x03);
        setRamArea(0x00, 0x02);

        sendCmd(0x3C);  // Border Waveform Control
        sendData(0x80); // VCOM (prevents border flicker)
        sendCmd(0x21);  // Display Update Control 1
        sendData(0x00); // Normal differential RED compare
        sendData(0x10); // Cascade master + slave
        sendCmd(0x22);  // Display Update Control 2
        sendData(0xFF); // Partial/fast OTP refresh
        sendCmd(0x20);
        waitBusy();

        // Sync OLD RAM (0x26 / 0xA6) to the newly displayed frame so text never fades
        writeBothHalves(0x26);
    }
}

void CrowPanelDisplay::sleepPanel() {
    if (!initialized_) return;
    sendCmd(0x10);  // Deep sleep mode
    sendData(0x01);
}

}  // namespace eink::esp32

#endif  // ARDUINO
