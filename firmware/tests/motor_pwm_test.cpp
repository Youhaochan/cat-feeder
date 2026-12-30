#include "motor.h"
#include "pins.h"
#include <assert.h>
#include <stdio.h>
#include <initializer_list>

static uint32_t pwm[4];
static uint8_t attachedPins[4];
static bool pinsLow[2];
static int failChannel = -1;
void pinMode(uint8_t pin, uint8_t mode) {
    assert(mode == OUTPUT && (pin == MOTOR_FORWARD_PWM || pin == MOTOR_REVERSE_PWM));
}
void digitalWrite(uint8_t pin, uint8_t value) {
    assert(value == LOW);
    pinsLow[pin == MOTOR_REVERSE_PWM] = true;
}
double ledcSetup(uint8_t channel, double frequency, uint8_t) {
    assert((channel == 2 || channel == 3) && pinsLow[0] && pinsLow[1]);
    return channel == failChannel ? 0 : frequency;
}
void ledcWrite(uint8_t channel, uint32_t value) {
    assert(channel == 2 || channel == 3);
    pwm[channel] = value;
    assert(!pwm[2] || !pwm[3]);
}
void ledcAttachPin(uint8_t pin, uint8_t channel) {
    attachedPins[channel] = pin;
}

int main() {
    Motor motor;
    assert(!motor.start(false, 180));
    assert(motor.begin());
    assert(attachedPins[2] == MOTOR_FORWARD_PWM && attachedPins[3] == MOTOR_REVERSE_PWM);
    assert(!motor.isActive() && !pwm[2] && !pwm[3]);
    motor.setDuty(200);
    assert(!motor.isActive() && !pwm[2] && !pwm[3]);
    assert(motor.start(false, 180));
    assert(motor.isActive() && !pwm[2] && pwm[3] == 180);
    assert(!motor.start(true, 220) && !pwm[2] && pwm[3] == 180);
    for (uint8_t value : {255, 32, 220}) {
        motor.setDuty(value);
        assert(motor.isActive() && !pwm[2] && pwm[3] == value);
    }
    motor.stop();
    motor.setDuty(220);
    assert(!motor.isActive() && !pwm[2] && !pwm[3]);
    assert(motor.start(true, 180) && pwm[2] == 180 && !pwm[3]);
    motor.setDuty(0);
    assert(!motor.isActive() && !pwm[2] && !pwm[3]);
    assert(!motor.start(true, 0));
    failChannel = 3;
    Motor unavailable;
    assert(!unavailable.begin());
    assert(!unavailable.start(true, 180) && !pwm[2] && !pwm[3]);
    puts("PASS: bidirectional PWM exclusive drive, stop-before-reverse and initialization failure");
}
