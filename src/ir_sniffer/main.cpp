// IR sniffer for the M5Stack Atom Lite + VS1838B receiver (OUT → G33).
// Press the Atom button, then press a remote button within 2 s. Each frame is
// printed to the serial monitor with its protocol, code and raw timings.

#include <Arduino.h>
#include <IRrecv.h>
#include <IRutils.h>
#include "atom_lite_pins.h"

constexpr uint32_t kListenMs   = 2000;
constexpr uint32_t kDebounceMs = 30;
constexpr uint8_t  kBrightness  = 20;

constexpr uint16_t kCaptureBufferSize = 1024;
// Silence (ms) that ends a frame. Raise it if one press shows up split in
// several frames; lower it if separate repeat frames get glued together.
constexpr uint8_t kFrameGapMs = 15;
constexpr uint16_t kMinUnknownSize = 12;

IRrecv irrecv(pins::kIrRx, kCaptureBufferSize, kFrameGapMs, true);
decode_results results;

static bool     listening       = false;
static uint32_t listenStartedAt = 0;
static uint16_t frameCount      = 0;

static bool     lastButtonReading = HIGH;
static uint32_t lastButtonChange  = 0;
static bool     buttonState       = HIGH;

static void setLed(uint8_t r, uint8_t g, uint8_t b) {
    rgbLedWrite(pins::kRgbLed, r, g, b);
}

static bool buttonPressed(uint32_t now) {
    const bool reading = digitalRead(pins::kButton);
    if (reading != lastButtonReading) {
        lastButtonChange  = now;
        lastButtonReading = reading;
    }
    if (now - lastButtonChange >= kDebounceMs && reading != buttonState) {
        buttonState = reading;
        return buttonState == LOW;
    }
    return false;
}

static void startListening(uint32_t now) {
    listening       = true;
    listenStartedAt = now;
    frameCount      = 0;
    irrecv.resume();
    setLed(0, kBrightness, 0);
    Serial.println(F("\n>>> Listening for 2 s… press a remote button now."));
}

static void stopListening() {
    listening = false;
    irrecv.pause();
    setLed(0, 0, 0);
    Serial.printf("<<< Done. %u frame(s) captured.\n", frameCount);
}

static void printFrame(const decode_results& r) {
    frameCount++;
    Serial.printf("\n--- Frame #%u ---\n", frameCount);

    Serial.print(resultToHumanReadableBasic(&r));

    if (r.overflow) {
        Serial.println(F("WARNING: buffer overflow, frame truncated. "
                         "Increase kCaptureBufferSize."));
    }

    Serial.println(resultToSourceCode(&r));
}

void setup() {
    Serial.begin(115200);
    delay(200);

    pinMode(pins::kButton, INPUT);
    setLed(0, 0, 0);

    irrecv.setUnknownThreshold(kMinUnknownSize);
    irrecv.enableIRIn();
    irrecv.pause();

    Serial.println(F("\n=== IR sniffer ==="));
    Serial.printf("Receiver on GPIO%u. Press the Atom button to listen for "
                  "%lu ms.\n", pins::kIrRx, (unsigned long)kListenMs);
}

void loop() {
    const uint32_t now = millis();

    if (buttonPressed(now) && !listening) {
        startListening(now);
    }

    if (!listening) return;

    if (irrecv.decode(&results)) {
        printFrame(results);
        setLed(0, 0, kBrightness);
    }

    if (now - listenStartedAt >= kListenMs) {
        stopListening();
    }
}
