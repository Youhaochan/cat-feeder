#pragma once
#include <stdint.h>

struct FeedSchedule {
    static constexpr uint16_t kMinutesPerDay = 24 * 60;
    static constexpr uint8_t kMaxTimes = 8;
    static constexpr uint16_t kDefaultMinute = 8 * 60;

    struct Settings {
        uint8_t enabled = 0;
        uint8_t count = 0;
        uint16_t minutes[kMaxTimes]{};

        bool addMinute(uint16_t minute) {
            if (minute >= kMinutesPerDay || count >= kMaxTimes) return false;
            uint8_t index = 0;
            while (index < count && minutes[index] < minute) ++index;
            if (index < count && minutes[index] == minute) return false;
            for (uint8_t i = count; i > index; --i) minutes[i] = minutes[i - 1];
            minutes[index] = minute;
            ++count;
            return true;
        }

        bool valid() const {
            if (count > kMaxTimes || enabled > 1 || (enabled && !count)) return false;
            for (uint8_t i = 0; i < count; ++i) {
                if (minutes[i] >= kMinutesPerDay || (i && minutes[i - 1] >= minutes[i])) return false;
            }
            return true;
        }
    };

    Settings settings;
    uint64_t lastHandledSlot = 0;

    static Settings fromLegacy(uint32_t value) {
        Settings result;
        if (value >= 2 * kMinutesPerDay) value = kDefaultMinute;
        result.addMinute(value % kMinutesPerDay);
        result.enabled = value >= kMinutesPerDay;
        return result;
    }

    // Form field format: minute numbers separated by dashes. An empty list pauses the schedule.
    static bool parseMinutes(const char* text, Settings& settings) {
        if (!*text) return true;
        for (;;) {
            if (*text < '0' || *text > '9') return false;
            uint16_t minute = 0;
            do {
                minute = minute * 10 + (*text++ - '0');
                if (minute >= kMinutesPerDay) return false;
            } while (*text >= '0' && *text <= '9');
            if (!settings.addMinute(minute)) return false;
            if (!*text) return true;
            if (*text++ != '-') return false;
        }
    }

    // A local date (YYYYMMDD) and minute ordered together, even after a clock rollback.
    static uint64_t slot(uint32_t day, uint16_t minute) {
        return static_cast<uint64_t>(day) * kMinutesPerDay + minute;
    }

    bool takeDue(uint32_t day, uint16_t currentMinute) {
        const uint64_t currentSlot = slot(day, currentMinute);
        if (!settings.enabled || !day || currentSlot <= lastHandledSlot) return false;
        for (uint8_t i = 0; i < settings.count; ++i) {
            if (settings.minutes[i] == currentMinute) {
                lastHandledSlot = currentSlot;
                return true;
            }
        }
        return false;
    }
};
