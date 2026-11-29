// IR commands of the fan's original remote.
//
// While a command has `captured = false`, the firmware only logs 
// the press instead of sending IR, so the whole
// Matter → state → IR pipeline can be tested without the fan.
//
// How to fill in an entry from a sniffer frame:
//   - Protocol recognized (e.g. "Protocol : NEC", "Code : 0x...  (32 Bits)"):
//       {"Power", decode_type_t::NEC, 0x..., 32, nullptr, 0, true}
//   - Protocol UNKNOWN: paste the frame's rawData[] array below as a
//     constexpr array and point to it:
//       {"Power", decode_type_t::UNKNOWN, 0, 0, kPowerRaw, 67, true}
#pragma once

#include <Arduino.h>
#include <IRremoteESP8266.h>  // decode_type_t

namespace ir {

// The remote's buttons. Each one is a relative command ("toggle", "next").
enum class Button : uint8_t {
    kPower,     // toggles on / off
    kSpeed,     // cycles low → medium → high → low
    kRotation,  // toggles oscillation on / off
    kMode,      // cycles normal → night → calm (optional, not wired)
    kTimer,     // adds N minutes to the auto-off timer (dropped, not wired)
    kCount      // number of buttons
};

struct Command {
    const char*     name;
    decode_type_t   protocol;  // UNKNOWN → send `raw` instead of `code`
    uint64_t        code;      // protocol value from the sniffer ("Code")
    uint16_t        bits;      // bit count from the sniffer
    const uint16_t* raw;       // raw timings (µs) for UNKNOWN protocols
    uint16_t        rawLen;
    bool            captured;  // false = placeholder, log only
};

// Raw timings for UNKNOWN protocols go here, e.g.:
// constexpr uint16_t kPowerRaw[] = {9024, 4512, 562, 568, /* … */ 562};

// Order MUST match the Button enum above.
constexpr Command kCommands[] = {
    {"Power",    decode_type_t::NEC, 0x0, 32, nullptr, 0, false},
    {"Speed",    decode_type_t::NEC, 0x0, 32, nullptr, 0, false},
    {"Rotation", decode_type_t::NEC, 0x0, 32, nullptr, 0, false},
    {"Mode",     decode_type_t::NEC, 0x0, 32, nullptr, 0, false},
    {"Timer",    decode_type_t::NEC, 0x0, 32, nullptr, 0, false},
};
static_assert(sizeof(kCommands) / sizeof(kCommands[0]) ==
                  static_cast<size_t>(Button::kCount),
              "kCommands must have one entry per Button");

inline const Command& command(Button b) {
    return kCommands[static_cast<uint8_t>(b)];
}

// ---- Fan behavior ------------------------------
constexpr uint16_t kCarrierHz  = 38000;  // carrier frequency
constexpr uint32_t kPressGapMs = 400;    // pause between consecutive presses
constexpr uint8_t  kSpeedCount = 3;      // low, medium, high

}  // namespace ir
