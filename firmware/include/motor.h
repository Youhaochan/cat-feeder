#pragma once

#include <Arduino.h>

// DRV8871 双向驱动。所有方法由 Arduino loop 任务调用。
class Motor {
public:
    bool begin();
    // 必须先停机再启动另一个方向。
    bool start(bool forward, uint8_t duty);
    void stop();
    void setDuty(uint8_t duty);
    bool isActive() const { return running_; }

private:
    bool ready_ = false;
    bool running_ = false;
    bool forward_ = false;
};
