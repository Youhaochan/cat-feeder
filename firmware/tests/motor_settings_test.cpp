#include "motor_settings.h"
#include <assert.h>
#include <stdio.h>

int main() {
    uint8_t duty = 180;
    for (unsigned value = 32; value <= 255; ++value) {
        char text[8];
        snprintf(text, sizeof(text), "%u", value);
        assert(MotorSettings::parseDuty(text, duty));
        assert(duty == value);
    }
    const char* invalid[] = {nullptr, "", "0", "31", "256", "99999999999999999",
                             "-1", "+100", "100.5", " 100", "100 ", "1e2", "100x", "100%"};
    for (const char* text : invalid) {
        duty = 180;
        assert(!MotorSettings::parseDuty(text, duty));
        assert(duty == 180); // Never partially apply a malformed value.
    }
    assert(MotorSettings::parseDuty("032", duty) && duty == 32);
    puts("PASS: all PWM values 32..255; malformed/out-of-range values rejected without mutation");
}
