// Matter fan for the M5Stack Atom Lite, driving the real fan over IR.
//
// Data flow:
//
//   Controller ──Matter──► callbacks (Matter task)
//                               │ FanEvent
//                               ▼
//                        FreeRTOS queue
//                               │
//   loop(): drain queue → `desired` state
//           reconcile(): compare `desired` with `actual` (what we believe the
//           real fan is doing), pick the next remote button to press, send it
//           over IR, update `actual`. One press per kPressGapMs.
//
// The remote only has relative buttons (toggle / next), so `actual` is our
// own model of the fan. It assumes the fan starts OFF, speed LOW, swing OFF,
// and that Speed/Rotation presses only matter while the fan is running.
// IR codes live in commands.h (placeholders until captured: log only).
//
// Matter node layout:
//   Endpoint 0  Root node (created automatically by the library)
//   Endpoint 1  Fan        → MatterFan: OnOff + FanMode (Off/Low/Med/High)
//                            + PercentSetting (0–100)
//   Endpoint 2  Fan Swing  → MatterOnOffPlugin: rotation on/off
//
// Commissioning on the classic ESP32: The board joins Wi-Fi by
// itself and is commissioned "on-network":
// the controller finds it on the LAN via mDNS and pairs over IP.
//
// Status LED:
//   red    = connecting to Wi-Fi
//   blue   = on Wi-Fi, waiting to be commissioned (pairing code on serial)
//   green  = commissioned
//
// Button: hold 5 s = decommission (factory reset of the Matter pairing; the
// board reboots and can be paired again).

#include <Arduino.h>
#include <Matter.h>
#include <WiFi.h>
#include <IRsend.h>
#include <IRutils.h> 

#include "atom_lite_pins.h"
#include "commands.h"

// Define Wi-Fi credentials on the .env
#if !defined(ENV_WIFI_SSID) || !defined(ENV_WIFI_PASSWORD)
#error "Set WIFI_SSID and WIFI_PASSWORD in .env"
#endif
constexpr const char* kWifiSsid     = ENV_WIFI_SSID;
constexpr const char* kWifiPassword = ENV_WIFI_PASSWORD;

// ---- Settings ---------------------------------------------------------------
constexpr uint8_t  kBrightness          = 20;
constexpr uint32_t kStatusPrintPeriodMs = 10000;

// ---- Matter endpoints -------------------------------------------------------
// Each global object becomes one endpoint once begin() is called on it.
MatterFan         fan;
MatterOnOffPlugin swing;

MatterButton button;  // library helper: debounced long-hold detection

IRsend irsend(pins::kIrTx);

// ---- Fan state model --------------------------------------------------------
struct FanState {
    bool    on;
    uint8_t speed;  // 1 = low … ir::kSpeedCount = high
    bool    swing;
};

static FanState desired{false, 1, false};
static FanState actual{false, 1, false};
static uint32_t lastPressAt = 0;

// Message from the Matter callbacks.
struct FanEvent {
    enum class Kind : uint8_t { kFan, kSwing } kind;
    bool    on;     // kFan: fan running? / kSwing: swing on?
    uint8_t speed;  // kFan only
};
static QueueHandle_t eventQueue = nullptr;
constexpr UBaseType_t kEventQueueLength = 8;

// ---- Helpers ----------------------------------------------------------------
static void setLed(uint8_t r, uint8_t g, uint8_t b) {
    rgbLedWrite(pins::kRgbLed, r, g, b);
}

static void connectWifi() {
    setLed(kBrightness, 0, 0);  // red
    Serial.printf("Connecting to Wi-Fi \"%s\"", kWifiSsid);
    WiFi.mode(WIFI_STA);
    WiFi.enableIPv6(true);      // Matter runs over IPv6
    WiFi.begin(kWifiSsid, kWifiPassword);
    while (WiFi.status() != WL_CONNECTED) {
        Serial.print('.');
        delay(500);
    }
    Serial.printf("\nWi-Fi connected, IP %s\n", WiFi.localIP().toString().c_str());
}

// Matter percent (1–100) → fan speed (1–3): 1–33 low, 34–66 medium, 67–100 high.
static uint8_t percentToSpeed(uint8_t percent) {
    const uint8_t speed = (percent * ir::kSpeedCount + 99) / 100;
    return constrain(speed, 1, ir::kSpeedCount);
}

// Called from the Matter task: never blocks (timeout 0). If the queue is
// full the event is dropped; the next change will carry the new state anyway.
static void postEvent(const FanEvent& ev) {
    if (xQueueSend(eventQueue, &ev, 0) != pdTRUE) {
        Serial.println(F("[Queue] Full, event dropped"));
    }
}

static void sendPress(ir::Button b) {
    const ir::Command& cmd = ir::command(b);
    if (!cmd.captured) {
        Serial.printf("[IR] %-8s (placeholder, not sent)\n", cmd.name);
    } else if (cmd.protocol == decode_type_t::UNKNOWN) {
        irsend.sendRaw(cmd.raw, cmd.rawLen, ir::kCarrierHz / 1000);
        Serial.printf("[IR] %-8s raw (%u timings)\n", cmd.name, cmd.rawLen);
    } else {
        irsend.send(cmd.protocol, cmd.code, cmd.bits);
        Serial.printf("[IR] %-8s %s 0x%llX\n", cmd.name,
                      typeToString(cmd.protocol).c_str(),
                      (unsigned long long)cmd.code);
    }
}

// Mirror what a press does to the real fan in our model.
static void applyPress(ir::Button b) {
    switch (b) {
        case ir::Button::kPower:    actual.on = !actual.on; break;
        case ir::Button::kSpeed:    actual.speed = actual.speed % ir::kSpeedCount + 1; break;
        case ir::Button::kRotation: actual.swing = !actual.swing; break;
        default: break;
    }
}

// Pick the next press that moves `actual` toward `desired`, if any.
static bool nextPress(ir::Button& out) {
    if (desired.on != actual.on)       { out = ir::Button::kPower;    return true; }
    if (!actual.on)                    return false;  // off: nothing else to do
    if (desired.speed != actual.speed) { out = ir::Button::kSpeed;    return true; }
    if (desired.swing != actual.swing) { out = ir::Button::kRotation; return true; }
    return false;
}

// Non-blocking: at most one press per call, spaced by kPressGapMs.
static void reconcile(uint32_t now) {
    if (now - lastPressAt < ir::kPressGapMs) return;
    ir::Button b;
    if (!nextPress(b)) return;
    sendPress(b);
    applyPress(b);
    lastPressAt = now;
    Serial.printf("     fan now: %s, speed %u, swing %s\n",
                  actual.on ? "ON" : "OFF", actual.speed, actual.swing ? "ON" : "OFF");
}

static void drainEvents() {
    FanEvent ev;
    while (xQueueReceive(eventQueue, &ev, 0) == pdTRUE) {
        if (ev.kind == FanEvent::Kind::kFan) {
            desired.on = ev.on;
            if (ev.on) desired.speed = ev.speed;  // keep last speed when off
        } else {
            desired.swing = ev.on;
        }
    }
}

static void printPairingInfo() {
    Serial.println(F("\n=== Not commissioned yet ==="));
    Serial.printf("Manual pairing code : %s\n", Matter.getManualPairingCode().c_str());
    Serial.printf("QR code (open URL)  : %s\n", Matter.getOnboardingQRCodeUrl().c_str());
    Serial.println(F("In your Matter app: Add device → Matter → enter the code."));
}

// ---- Matter callbacks -------------------------------------------------------
// IMPORTANT: these run inside the Matter (CHIP) task, not in loop().
// Keep them short: no delay(), no IR sending. They only post a FanEvent.
// Return true to accept the change, false to reject it.

static void setupFanCallbacks() {
    // Called when a controller changes FanMode (e.g. "set the fan to high").
    fan.onChangeMode([](MatterFan::FanMode_t mode) {
        Serial.printf("[Matter] Fan mode  → %s\n", MatterFan::getFanModeString(mode));
        // Turning the fan on via a mode while speed is 0 → give it a speed.
        if (mode != MatterFan::FAN_MODE_OFF &&
            fan.getSpeedPercent() == MatterFan::OFF_SPEED) {
            return fan.setSpeedPercent(33, fan.ATTR_UPDATE);
        }
        return true;
    });

    // Called when a controller changes PercentSetting (e.g. "set the fan to 50%").
    fan.onChangeSpeedPercent([](uint8_t percent) {
        Serial.printf("[Matter] Fan speed → %u%%\n", percent);
        // 0% while on → off. >0% while off → on.
        if (percent == MatterFan::OFF_SPEED &&
            fan.getMode() != MatterFan::FAN_MODE_OFF) {
            return fan.setOnOff(false, fan.ATTR_UPDATE);
        }
        if (percent > MatterFan::OFF_SPEED &&
            fan.getMode() == MatterFan::FAN_MODE_OFF) {
            return fan.setOnOff(true, fan.ATTR_UPDATE);
        }
        return true;
    });

    // Called after the specific callbacks above, with the resulting state.
    fan.onChange([](MatterFan::FanMode_t mode, uint8_t percent) {
        Serial.printf("[Matter] Fan state = %s, %u%%\n",
                      MatterFan::getFanModeString(mode), percent);
        const bool running = mode != MatterFan::FAN_MODE_OFF && percent > 0;
        postEvent({FanEvent::Kind::kFan, running,
                   running ? percentToSpeed(percent) : uint8_t{1}});
        return true;
    });

    swing.onChange([](bool on) {
        Serial.printf("[Matter] Swing     → %s\n", on ? "ON" : "OFF");
        postEvent({FanEvent::Kind::kSwing, on, 0});
        return true;
    });
}

// ---- Arduino entry points ---------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println(F("\n=== alexa_fan: Matter fan spike ==="));

    button.begin(pins::kButton, INPUT);
    irsend.begin();
    eventQueue = xQueueCreate(kEventQueueLength, sizeof(FanEvent));

    // 1) Network path: Wi-Fi, BLE commissioning off. Must come before any
    //    endpoint begin().
    if (!Matter.selectNetwork(MATTER_NETWORK_WIFI, true)) {
        Serial.println(F("selectNetwork(Wi-Fi) failed. Halting."));
        while (true) delay(1000);
    }
    connectWifi();

    // 2) Endpoints. Fan: start Off at 0%, modes Off/Low/Medium/High.
    fan.begin(0, MatterFan::FAN_MODE_OFF, MatterFan::FAN_MODE_SEQ_OFF_LOW_MED_HIGH);
    swing.begin(false);
    setupFanCallbacks();

    // 3) Identity shown by controllers (Basic Information cluster).
    Matter.setVendorName("A&A");
    Matter.setProductName("Atom IR Fan");

    // 4) Start the Matter stack. It runs in its own FreeRTOS task from now on.
    Matter.begin();
    if (!Matter.isStackStarted()) {
        Serial.println(F("Matter.begin() failed. Halting."));
        setLed(kBrightness, 0, 0);
        while (true) delay(1000);
    }
    Serial.printf("Free heap after Matter.begin(): %lu bytes\n",
                  (unsigned long)ESP.getFreeHeap());

    if (!Matter.isDeviceCommissioned()) printPairingInfo();
}

void loop() {
    const uint32_t now = millis();

    // Button events
    matterButtonEvent_t ev;
    while ((ev = button.poll()) != MATTER_BUTTON_NONE) {
        if (ev == MATTER_BUTTON_LONG_HOLD) {
            Serial.println(F("[Button] Decommissioning… the board will reboot."));
            Matter.decommission();
        }
    }

    // Matter → desired state → IR presses.
    drainEvents();
    reconcile(now);

    // Status LED + periodic status line.
    static uint32_t lastStatus = 0;
    static int8_t   lastLed    = -1;  // -1 = not set yet; only rewrite on change
    const bool commissioned = Matter.isDeviceCommissioned();
    if (lastLed != commissioned) {
        lastLed = commissioned;
        if (commissioned) setLed(0, kBrightness, 0);  // green
        else              setLed(0, 0, kBrightness);  // blue
    }

    if (now - lastStatus >= kStatusPrintPeriodMs) {
        lastStatus = now;
        Serial.printf("[Status] Wi-Fi %s | commissioned %s | online %s | heap %lu\n",
                      WiFi.isConnected() ? "up" : "DOWN",
                      commissioned ? "yes" : "no",
                      Matter.isOnline() ? "yes" : "no",
                      (unsigned long)ESP.getFreeHeap());
        if (!commissioned) printPairingInfo();
    }
}
