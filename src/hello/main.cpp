// Toolchain smoke test: the RGB LED cycles red → green → blue every 500 ms;
// pressing the button pauses/resumes it.

#include <Arduino.h>
#include "atom_lite_pins.h"

constexpr uint32_t kLedStepMs  = 500;
constexpr uint8_t  kBrightness = 20;
constexpr uint32_t kDebounceMs = 30;

static uint32_t lastLedStep = 0;
static uint8_t  colorIndex  = 0;
static bool     paused      = false;

static bool     lastButtonReading = HIGH;
static uint32_t lastButtonChange  = 0;
static bool     buttonState       = HIGH;

static void showColor(uint8_t index) {
    switch (index) {
        case 0: rgbLedWrite(pins::kRgbLed, kBrightness, 0, 0); break;
        case 1: rgbLedWrite(pins::kRgbLed, 0, kBrightness, 0); break;
        case 2: rgbLedWrite(pins::kRgbLed, 0, 0, kBrightness); break;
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
    Serial.printf("Running in    : task \"%s\" on core %d\n",
                  pcTaskGetName(nullptr), xPortGetCoreID());
    Serial.printf("RTOS tick     : %d Hz\n", configTICK_RATE_HZ);
    Serial.println(F("Press the button to pause/resume the LED."));
    Serial.println();
}

void setup() {
    Serial.begin(115200);
    delay(200);

    pinMode(pins::kButton, INPUT);
    showColor(colorIndex);
    printEnvironment();
}

void loop() {
    const uint32_t now = millis();

    if (!paused && now - lastLedStep >= kLedStepMs) {
        lastLedStep = now;
        colorIndex  = (colorIndex + 1) % 3;
        showColor(colorIndex);
    }

    const bool reading = digitalRead(pins::kButton);
    if (reading != lastButtonReading) {
        lastButtonChange  = now;
        lastButtonReading = reading;
    }
    if (now - lastButtonChange >= kDebounceMs && reading != buttonState) {
        buttonState = reading;
        if (buttonState == LOW) {
            paused = !paused;
            Serial.printf("[%lu ms] Button pressed → LED %s\n",
                          (unsigned long)now, paused ? "paused" : "running");
        }
    }
}
