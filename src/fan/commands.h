#pragma once

#include <Arduino.h>
#include <IRremoteESP8266.h>

namespace ir {

enum class Button : uint8_t {
    kPower,
    kSpeed,
    kRotation,
    kCount
};

struct Command {
    const char*     name;
    decode_type_t   protocol;
    uint64_t        code;
    uint16_t        bits;
    const uint16_t* raw;
    uint16_t        rawLen;
    bool            captured;
};

constexpr Command kCommands[] = {
    {"Power",    decode_type_t::MIDEA24, 0x80C0C0, 24, nullptr, 0, true},
    {"Speed",    decode_type_t::MIDEA24, 0x80E0E0, 24, nullptr, 0, true},
    {"Rotation", decode_type_t::MIDEA24, 0x80C8C8, 24, nullptr, 0, true},
};
static_assert(sizeof(kCommands) / sizeof(kCommands[0]) ==
                  static_cast<size_t>(Button::kCount),
              "kCommands must have one entry per Button");

inline const Command& command(Button b) {
    return kCommands[static_cast<uint8_t>(b)];
}

constexpr uint16_t kCarrierHz  = 38000;
constexpr uint32_t kPressGapMs = 400;
constexpr uint8_t  kSpeedCount = 3;

}  // namespace ir
