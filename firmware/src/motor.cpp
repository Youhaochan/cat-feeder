#include "motor.h"
#include "pins.h"

namespace {
constexpr uint32_t kPwmHz = 20000;
constexpr uint8_t kPwmBits = 8;
// Arduino-ESP32 2.x 中，通道 2、3 共用定时器 1。
// 为摄像头 XCLK 留出通道 0 / 定时器 0，加入摄像头时须显式配置。
constexpr uint8_t kForwardChannel = 2;
constexpr uint8_t kReverseChannel = 3;
}

bool Motor::begin() {
    pinMode(MOTOR_FORWARD_PWM, OUTPUT);
    digitalWrite(MOTOR_FORWARD_PWM, LOW);
    pinMode(MOTOR_REVERSE_PWM, OUTPUT);
    digitalWrite(MOTOR_REVERSE_PWM, LOW);

    if (ledcSetup(kForwardChannel, kPwmHz, kPwmBits) == 0 ||
        ledcSetup(kReverseChannel, kPwmHz, kPwmBits) == 0) {
        return false;
    }
    ledcWrite(kForwardChannel, 0);
    ledcWrite(kReverseChannel, 0);
    ledcAttachPin(MOTOR_FORWARD_PWM, kForwardChannel);
    ledcAttachPin(MOTOR_REVERSE_PWM, kReverseChannel);
    ready_ = true;
    stop();
    return true;
}

bool Motor::start(bool forward, uint8_t duty) {
    if (!ready_ || duty == 0 || running_) {
        return false;
    }
    forward_ = forward;
    running_ = true;
    setDuty(duty);
    return true;
}

void Motor::stop() {
    if (ready_) {
        ledcWrite(kForwardChannel, 0);
        ledcWrite(kReverseChannel, 0);
    }
    running_ = false;
}

void Motor::setDuty(uint8_t duty) {
    if (duty == 0) {
        stop();
    } else if (running_) {
        ledcWrite(forward_ ? kForwardChannel : kReverseChannel, duty);
    }
}
