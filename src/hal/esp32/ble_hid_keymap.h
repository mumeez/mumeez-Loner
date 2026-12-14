#pragma once

#include <cstdint>

#include "hal/hal.h"

namespace eink::esp32 {

// Translates a standard USB/BLE HID keyboard usage code + modifier bitmask
// (bit 0/4 = Ctrl, bit 1/5 = Shift, bit 2/6 = Alt) into a US QWERTY hal::InputEvent.
hal::InputEvent hidUsageToEvent(uint8_t usage, uint8_t modifiers);

}  // namespace eink::esp32
