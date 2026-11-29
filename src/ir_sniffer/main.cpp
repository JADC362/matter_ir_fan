// IR sniffer for the M5Stack Atom Lite + VS1838B receiver.
//
// Press the Atom's button → for 2 seconds, every IR frame received is decoded
// and printed to the serial monitor.
//
// Wiring (see include/atom_lite_pins.h):
//   VS1838B OUT → G33   GND → G   VCC → 3V3
//
// How IRremoteESP8266 receives (it's interrupt-driven):
//   - A GPIO interrupt fires on every edge of the signal and stores the time
//     since the previous edge in a buffer (the "raw timings", in µs).
//   - A hardware timer fires when no edge has arrived for kFrameGapMs: that
//     marks the end of a frame.
//   - Our loop() polls irrecv.decode(): when a frame is complete it tries all
//     known protocols on the raw timings and fills a decode_results struct.

#include <Arduino.h>
#include <IRrecv.h>
#include <IRutils.h>
#include "atom_lite_pins.h"

// ---- Settings ---------------------------------------------------------------
constexpr uint32_t kListenMs   = 2000;  // listening window after a button press
constexpr uint32_t kDebounceMs = 30;
constexpr uint8_t  kBrightness  = 20;

// Max number of edges in one frame. 1024 is plenty, even for long A/C frames.
constexpr uint16_t kCaptureBufferSize = 1024;
// Silence (ms) that ends a frame. 15 is the library default and fits most
// remotes. If one press shows up split in several partial frames, raise it.
// If separate repeat frames get glued together, lower it.
constexpr uint8_t kFrameGapMs = 15;
// Ignore "UNKNOWN" frames with fewer edges than this. Filters out light noise.
constexpr uint16_t kMinUnknownSize = 12;

// ---- Globals ----------------------------------------------------------------
// save_buffer = true: decode() copies the frame into a second buffer, so the
// interrupt can keep capturing the next frame while we print this one.
IRrecv irrecv(pins::kIrRx, kCaptureBufferSize, kFrameGapMs, true);
decode_results results;

static bool     listening       = false;
static uint32_t listenStartedAt = 0;
static uint16_t frameCount      = 0;

static bool     lastButtonReading = HIGH;  // active LOW
static uint32_t lastButtonChange  = 0;
static bool     buttonState       = HIGH;

// ---- Helpers ----------------------------------------------------------------
static void setLed(uint8_t r, uint8_t g, uint8_t b) {
    rgbLedWrite(pins::kRgbLed, r, g, b);
}

// Debounced "was the button just pressed?". True once per press.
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
    irrecv.resume();           // re-enable the GPIO interrupt, clear buffer
    setLed(0, kBrightness, 0);  // green = listening
    Serial.println(F("\n>>> Listening for 2 s… press a remote button now."));
}

static void stopListening() {
    listening = false;
    irrecv.pause();            // disable the GPIO interrupt, drop partial data
    setLed(0, 0, 0);
    Serial.printf("<<< Done. %u frame(s) captured.\n", frameCount);
}

static void printFrame(const decode_results& r) {
    frameCount++;
    Serial.printf("\n--- Frame #%u ---\n", frameCount);

    // Protocol, bit count and value, e.g. "Protocol : NEC\nCode : 0x...".
    Serial.print(resultToHumanReadableBasic(&r));

    if (r.overflow) {
        Serial.println(F("WARNING: buffer overflow, frame truncated. "
                         "Increase kCaptureBufferSize."));
    }

    // Raw timings.
    Serial.println(resultToSourceCode(&r));
}

// ---- Arduino entry points ---------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(200);

    pinMode(pins::kButton, INPUT);
    setLed(0, 0, 0);

    irrecv.setUnknownThreshold(kMinUnknownSize);
    irrecv.enableIRIn();  // set up the timer + GPIO interrupt once…
    irrecv.pause();       // …but stay deaf until the button is pressed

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

    // decode() returns true when a complete frame is waiting.
    if (irrecv.decode(&results)) {
        printFrame(results);
        setLed(0, 0, kBrightness);  // blue = got a frame (stays blue until done)
    }

    if (now - listenStartedAt >= kListenMs) {
        stopListening();
    }
}
