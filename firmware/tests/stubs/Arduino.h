#pragma once
#include <stdint.h>
constexpr uint8_t OUTPUT = 1;
constexpr uint8_t LOW = 0;
void pinMode(uint8_t, uint8_t);
void digitalWrite(uint8_t, uint8_t);
double ledcSetup(uint8_t, double, uint8_t);
void ledcWrite(uint8_t, uint32_t);
void ledcAttachPin(uint8_t, uint8_t);
