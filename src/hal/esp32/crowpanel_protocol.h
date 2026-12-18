#pragma once

#include <cstdint>
#include <vector>

#include "gfx/framebuffer.h"

namespace eink::esp32 {

// Verified Elecrow CrowPanel 5.79" E-Paper HMI GPIO pinout (ESP32-S3-WROOM-1-N8R8)
struct CrowPanelPins {
    static constexpr int kSpiClk = 12;
    static constexpr int kSpiMosi = 11;
    static constexpr int kEpdCs = 45;
    static constexpr int kEpdDc = 46;
    static constexpr int kEpdRst = 47;
    static constexpr int kEpdBusy = 48;
    static constexpr int kEpdPwr = 7;

    static constexpr int kBtnMenu = 2;
    static constexpr int kBtnExit = 1;
    static constexpr int kRotaryUp = 6;
    static constexpr int kRotaryDown = 4;
    static constexpr int kRotaryPush = 5;

    static constexpr int kSdCs = 10;
    static constexpr int kSdClk = 39;
    static constexpr int kSdMosi = 40;
    static constexpr int kSdMiso = 13;
    static constexpr int kSdPwr = 42;
};

// CrowPanel 5.79" uses dual side-by-side SSD1683 controllers (each 400 x 272 -> 50 bytes/row)
// overlapping 8px in the center to cover 792 x 272.
// SSD1683 polarity: 1 = white paper, 0 = black ink (inverted from Framebuffer's 1 = ink).
constexpr int kHalfWidth = 400;
constexpr int kHalfRowBytes = kHalfWidth / 8;  // 50 bytes
constexpr size_t kHalfBufferBytes = static_cast<size_t>(kHalfRowBytes * kScreenHeight);

void splitDualSsd1683Buffers(
    const Framebuffer& fb,
    std::vector<uint8_t>& leftMaster,
    std::vector<uint8_t>& rightSlave);

}  // namespace eink::esp32
