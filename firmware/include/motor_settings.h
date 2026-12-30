#pragma once
#include <stdint.h>

namespace MotorSettings {
constexpr uint8_t kDutyMin = 32;
constexpr uint8_t kDutyMax = 255;
constexpr uint8_t kDutyStep = 16;

// Reject malformed input instead of silently truncating/wrapping a PWM value.
inline bool parseDuty(const char* text, uint8_t& duty) {
    if (!text || !*text) return false;
    unsigned value = 0;
    for (const char* p = text; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
        value = value * 10 + static_cast<unsigned>(*p - '0');
        if (value > kDutyMax) return false;
    }
    if (value < kDutyMin) return false;
    duty = static_cast<uint8_t>(value);
    return true;
}
}
