// Hello world for the M5Stack Atom Lite.
//
// Goals:
//   1. Prove the toolchain works: build, flash, serial monitor.
//   2. Print some facts about the environment (chip, cores, RTOS, memory).
//   3. Show the non-blocking loop pattern we'll use everywhere:
//      never delay(), check timestamps with millis() instead.
//
// Behavior:
//   - The RGB LED cycles red → green → blue every 500 ms.
//   - Pressing the button prints a message and pauses/resumes the cycle.

#include <Arduino.h>
#include "atom_lite_pins.h"

// ---- Settings ---------------------------------------------------------------
constexpr uint32_t kLedStepMs = 500;  // time between color changes
constexpr uint8_t  kBrightness  = 20;   // 0–255. The SK6812 is VERY bright.
constexpr uint32_t kDebounceMs = 30;   // ignore button bounces shorter than this

// ---- State ------------------------------------------------------------------
static uint32_t lastLedStep = 0;
static uint8_t  colorIndex  = 0;
static bool     paused      = false;

static bool     lastButtonReading = HIGH;  // HIGH = released (active LOW)
static uint32_t lastButtonChange  = 0;
static bool     buttonState       = HIGH;

// ---- Helpers ----------------------------------------------------------------
static void showColor(uint8_t index) {
    // rgbLedWrite() is built into Arduino-ESP32 3.x: it drives a single
    // WS2812/SK6812 pixel using the RMT peripheral, no library needed.
    switch (index) {
        case 0: rgbLedWrite(pins::kRgbLed, kBrightness, 0, 0); break;  // red
        case 1: rgbLedWrite(pins::kRgbLed, 0, kBrightness, 0); break;  // green
        case 2: rgbLedWrite(pins::kRgbLed, 0, 0, kBrightness); break;  // blue
    }
}

static void printEnvironment() {
    Serial.println();
    Serial.println(F("==================================="));
    Serial.println(F("  matter_ir_fan — hello world"));
    Serial.println(F("==================================="));
    Serial.printf("Chip          : %s rev %d, %d cores @ %lu MHz\n",
                  ESP.getChipModel(), ESP.getChipRevision(),
                  ESP.getChipCores(), (unsigned long)ESP.getCpuFreqMHz());
    Serial.printf("Flash         : %lu KB\n",
                  (unsigned long)(ESP.getFlashChipSize() / 1024));
    Serial.printf("Free heap     : %lu bytes (of %lu)\n",
                  (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getHeapSize());
    Serial.printf("SDK (ESP-IDF) : %s\n", ESP.getSdkVersion());
    Serial.printf("Arduino core  : %d.%d.%d\n", ESP_ARDUINO_VERSION_MAJOR,
                  ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH);
    // setup()/loop() run inside a FreeRTOS task.
    Serial.printf("Running in    : task \"%s\" on core %d\n",
                  pcTaskGetName(nullptr), xPortGetCoreID());
    Serial.printf("RTOS tick     : %d Hz\n", configTICK_RATE_HZ);
    Serial.println(F("Press the button to pause/resume the LED."));
    Serial.println();
}

// ---- Arduino entry points ---------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(200);  // give the USB-serial a moment to settle

    pinMode(pins::kButton, INPUT);  // INPUT only: GPIO39 has no internal pull-up
    showColor(colorIndex);
    printEnvironment();
}

void loop() {
    const uint32_t now = millis();

    // 1) LED: advance the color when enough time has passed.
    //    Unsigned subtraction keeps working even when millis() wraps (~49 days).
    if (!paused && now - lastLedStep >= kLedStepMs) {
        lastLedStep = now;
        colorIndex  = (colorIndex + 1) % 3;
        showColor(colorIndex);
    }

    // 2) Button: simple debounce. The reading must stay stable for
    //    kDebounceMs before we accept it as a real change.
    const bool reading = digitalRead(pins::kButton);
    if (reading != lastButtonReading) {
        lastButtonChange  = now;
        lastButtonReading = reading;
    }
    if (now - lastButtonChange >= kDebounceMs && reading != buttonState) {
        buttonState = reading;
        if (buttonState == LOW) {  // just pressed
            paused = !paused;
            Serial.printf("[%lu ms] Button pressed → LED %s\n",
                          (unsigned long)now, paused ? "paused" : "running");
        }
    }
}
