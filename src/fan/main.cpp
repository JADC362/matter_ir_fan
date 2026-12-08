// Matter fan for the M5Stack Atom Lite, driving the fan over IR.
//
// The remote only has relative buttons (toggle / next), so the firmware tracks
// the fan state itself, assuming it starts OFF, speed LOW, swing OFF.
// Using the original remote desynchronizes that state.
//
// Endpoint 1: Fan (On/Off, Mode Off/Low/Med/High, Speed %)
// Endpoint 2: Fan Swing (On/Off)
//
// LED: red = connecting to Wi-Fi, blue = waiting to be commissioned,
//      green = commissioned.
// Button: hold 5 s to decommission (the board reboots and can be paired again).

#include <Arduino.h>
#include <Matter.h>
#include <WiFi.h>
#include <IRsend.h>
#include <IRutils.h>

#include "atom_lite_pins.h"
#include "commands.h"

#if !defined(ENV_WIFI_SSID) || !defined(ENV_WIFI_PASSWORD)
#error "Set WIFI_SSID and WIFI_PASSWORD in .env"
#endif
constexpr const char* kWifiSsid     = ENV_WIFI_SSID;
constexpr const char* kWifiPassword = ENV_WIFI_PASSWORD;

constexpr uint8_t  kBrightness          = 20;
constexpr uint32_t kStatusPrintPeriodMs = 10000;

MatterFan         fan;
MatterOnOffPlugin swing;

MatterButton button;

IRsend irsend(pins::kIrTx);

struct FanState {
    bool    on;
    uint8_t speed;
    bool    swing;
};

static FanState desired{false, 1, false};
static FanState actual{false, 1, false};
static uint32_t lastPressAt = 0;

struct FanEvent {
    enum class Kind : uint8_t { kFan, kSwing } kind;
    bool    on;
    uint8_t speed;
};
static QueueHandle_t eventQueue = nullptr;
constexpr UBaseType_t kEventQueueLength = 8;

static void setLed(uint8_t r, uint8_t g, uint8_t b) {
    rgbLedWrite(pins::kRgbLed, r, g, b);
}

static void connectWifi() {
    setLed(kBrightness, 0, 0);
    Serial.printf("Connecting to Wi-Fi \"%s\"", kWifiSsid);
    WiFi.mode(WIFI_STA);
    WiFi.enableIPv6(true);
    WiFi.begin(kWifiSsid, kWifiPassword);
    while (WiFi.status() != WL_CONNECTED) {
        Serial.print('.');
        delay(500);
    }
    Serial.printf("\nWi-Fi connected, IP %s\n", WiFi.localIP().toString().c_str());
}

// 1–33% low, 34–66% medium, 67–100% high.
static uint8_t percentToSpeed(uint8_t percent) {
    const uint8_t speed = (percent * ir::kSpeedCount + 99) / 100;
    return constrain(speed, 1, ir::kSpeedCount);
}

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

static void applyPress(ir::Button b) {
    switch (b) {
        case ir::Button::kPower:    actual.on = !actual.on; break;
        case ir::Button::kSpeed:    actual.speed = actual.speed % ir::kSpeedCount + 1; break;
        case ir::Button::kRotation: actual.swing = !actual.swing; break;
        default: break;
    }
}

static bool nextPress(ir::Button& out) {
    if (desired.on != actual.on)       { out = ir::Button::kPower;    return true; }
    if (!actual.on)                    return false;
    if (desired.speed != actual.speed) { out = ir::Button::kSpeed;    return true; }
    if (desired.swing != actual.swing) { out = ir::Button::kRotation; return true; }
    return false;
}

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
            if (ev.on) desired.speed = ev.speed;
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

static void setupFanCallbacks() {
    fan.onChangeMode([](MatterFan::FanMode_t mode) {
        Serial.printf("[Matter] Fan mode  → %s\n", MatterFan::getFanModeString(mode));
        if (mode != MatterFan::FAN_MODE_OFF &&
            fan.getSpeedPercent() == MatterFan::OFF_SPEED) {
            return fan.setSpeedPercent(33, fan.ATTR_UPDATE);
        }
        return true;
    });

    fan.onChangeSpeedPercent([](uint8_t percent) {
        Serial.printf("[Matter] Fan speed → %u%%\n", percent);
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

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println(F("\n=== matter_ir_fan: Matter fan ==="));

    button.begin(pins::kButton, INPUT);
    irsend.begin();
    eventQueue = xQueueCreate(kEventQueueLength, sizeof(FanEvent));

    if (!Matter.selectNetwork(MATTER_NETWORK_WIFI, true)) {
        Serial.println(F("selectNetwork(Wi-Fi) failed. Halting."));
        while (true) delay(1000);
    }
    connectWifi();

    fan.begin(0, MatterFan::FAN_MODE_OFF, MatterFan::FAN_MODE_SEQ_OFF_LOW_MED_HIGH);
    swing.begin(false);
    setupFanCallbacks();

    Matter.setVendorName("A&A");
    Matter.setProductName("Atom IR Fan");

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

    matterButtonEvent_t ev;
    while ((ev = button.poll()) != MATTER_BUTTON_NONE) {
        if (ev == MATTER_BUTTON_LONG_HOLD) {
            Serial.println(F("[Button] Decommissioning… the board will reboot."));
            Matter.decommission();
        }
    }

    drainEvents();
    reconcile(now);

    static uint32_t lastStatus = 0;
    static int8_t   lastLed    = -1;
    const bool commissioned = Matter.isDeviceCommissioned();
    if (lastLed != commissioned) {
        lastLed = commissioned;
        if (commissioned) setLed(0, kBrightness, 0);
        else              setLed(0, 0, kBrightness);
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
