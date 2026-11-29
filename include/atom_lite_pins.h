// Pin map for the M5Stack Atom Lite (ESP32-PICO-D4).
#pragma once

#include <Arduino.h>

namespace pins {

// Built-in SK6812 RGB LED.
constexpr uint8_t kRgbLed = 27;

// Front button.
constexpr uint8_t kButton = 39;

// Built-in IR transmitter LED.
constexpr uint8_t kIrTx = 12;

// Grove port (HY2.0-4P): G, 5V, G26, G32.
constexpr uint8_t kGroveA = 26;
constexpr uint8_t kGroveB = 32;

// Side headers, as printed on the label:
//   left : 3V3, G22, G19, G23, G33
//   right: G21, G25, 5V,  G
constexpr uint8_t kHeaderG22 = 22;
constexpr uint8_t kHeaderG19 = 19;
constexpr uint8_t kHeaderG23 = 23;
constexpr uint8_t kHeaderG33 = 33;
constexpr uint8_t kHeaderG21 = 21;
constexpr uint8_t kHeaderG25 = 25;

// VS1838B receiver: powered from the 3V3 header pin, OUT on G33.
constexpr uint8_t kIrRx = kHeaderG33;

}  // namespace pins
