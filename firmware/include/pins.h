#pragma once

// DRV8871：一次只有一个输入输出 PWM，另一个保持低电平。
#define MOTOR_FORWARD_PWM 1
#define MOTOR_REVERSE_PWM 42

// 常开按钮接 GPIO14 和 GND，使用 ESP32 内部上拉，按下为低电平。
#define BUTTON_PIN 14

// 双相霍尔编码器，3.3V 供电并与开发板共地。
#define ENCODER_A 21
#define ENCODER_B 47

// 按芯路城资料包ESP32S3_CAM.ino的ESP32S3-EYE接法；联网配置启用时初始化。
#define CAM_D0 11
#define CAM_D1 9
#define CAM_D2 8
#define CAM_D3 10
#define CAM_D4 12
#define CAM_D5 18
#define CAM_D6 17
#define CAM_D7 16
#define CAM_XCLK 15
#define CAM_PCLK 13
#define CAM_VSYNC 6
#define CAM_HREF 7
#define CAM_SIOD 4
#define CAM_SIOC 5
// -1 表示不使用 GPIO 控制，最终须确认摄像头模块硬件已处理这些信号。
#define CAM_PWDN -1
#define CAM_RESET -1
