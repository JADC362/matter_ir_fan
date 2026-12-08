#pragma once

#include <Arduino.h>

namespace pins {

constexpr uint8_t kRgbLed = 27;

constexpr uint8_t kButton = 39;

constexpr uint8_t kIrTx = 12;

constexpr uint8_t kGroveA = 26;
constexpr uint8_t kGroveB = 32;

constexpr uint8_t kHeaderG22 = 22;
constexpr uint8_t kHeaderG19 = 19;
constexpr uint8_t kHeaderG23 = 23;
constexpr uint8_t kHeaderG33 = 33;
constexpr uint8_t kHeaderG21 = 21;
constexpr uint8_t kHeaderG25 = 25;

// VS1838B receiver: VCC → 3V3, GND → G, OUT → G33.
constexpr uint8_t kIrRx = kHeaderG33;

}  // namespace pins
