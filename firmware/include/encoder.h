#pragma once
#include <stdint.h>

class Encoder {
public:
    static constexpr int16_t kCounterLimit = 30000;
    static constexpr uint32_t kMaxSampleGapMs = 250;

    bool begin();
    bool rebase();
    bool readDelta(int32_t& delta);

    // PCNT resets to zero at either limit. Use the nearest signed delta.
    // Polling every 250 ms or faster keeps this unambiguous below 60k edges/s.
    static int32_t countDelta(int16_t previous, int16_t current) {
        int32_t delta = (static_cast<int32_t>(current) - previous) % kCounterLimit;
        if (delta > kCounterLimit / 2) delta -= kCounterLimit;
        if (delta < -kCounterLimit / 2) delta += kCounterLimit;
        return delta;
    }

private:
    int16_t previous_ = 0;
};
