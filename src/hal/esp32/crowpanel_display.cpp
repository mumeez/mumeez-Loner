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

    SPI.begin(CrowPanelPins::kSpiClk, CrowPanelPins::kSdMiso, CrowPanelPins::kSpiMosi, CrowPanelPins::kEpdCs);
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
    waitBusy();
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

void CrowPanelDisplay::present(const Framebuffer& fb, RefreshMode mode, const Rect&) {
    if (!initialized_) return;
    splitDualSsd1683Buffers(fb, leftBuf_, rightBuf_);

    // Write Master (left, 0x24) and Slave (right, 0xA4) RAM
    sendCmd(0x11); sendData(0x01);
    sendCmd(0x44); sendData(0x00); sendData(0x31);
    sendCmd(0x45); sendData(0x0F); sendData(0x01); sendData(0x00); sendData(0x00);
    sendCmd(0x4E); sendData(0x00);
    sendCmd(0x4F); sendData(0x0F); sendData(0x01);
    sendBuffer(0x24, leftBuf_);

    sendCmd(0x91); sendData(0x00);
    sendCmd(0xC4); sendData(0x00); sendData(0x31);
    sendCmd(0xC5); sendData(0x0F); sendData(0x01); sendData(0x00); sendData(0x00);
    sendCmd(0xCE); sendData(0x00);
    sendCmd(0xCF); sendData(0x0F); sendData(0x01);
    sendBuffer(0xA4, rightBuf_);

    // Trigger Full (0xF7) or Fast/Partial (0xFF) update sequence
    sendCmd(0x22);
    sendData(mode == RefreshMode::Full ? 0xF7 : 0xFF);
    sendCmd(0x20);
    waitBusy();
}

void CrowPanelDisplay::sleepPanel() {
    if (!initialized_) return;
    sendCmd(0x10);  // Deep sleep mode
    sendData(0x01);
}

}  // namespace eink::esp32

#endif  // ARDUINO
