#pragma once
// =============================================================================
// esc_driver.h — Module Hardware: Điều khiển tín hiệu PWM cho 4 ESC
//
// Trách nhiệm:
//   - Cấu hình Timer LEDC của ESP32 phát PWM theo tần số ESC_PWM_FREQ_HZ
//   - Chuyển đổi độ rộng xung microsecond (1000–2000 µs) sang duty cycle 16-bit
//   - Ghi xung đồng thời cho 4 động cơ M1, M2, M3, M4
// =============================================================================

#include <Arduino.h>
#include "config.h"

struct MotorPwm {
    uint16_t m1; // Front-Left  (GPIO 16, CCW)
    uint16_t m2; // Front-Right (GPIO 19, CW)
    uint16_t m3; // Rear-Left   (GPIO 17, CW)
    uint16_t m4; // Rear-Right  (GPIO 18, CCW)

    MotorPwm(uint16_t pwm1 = ESC_PULSE_MIN_US,
             uint16_t pwm2 = ESC_PULSE_MIN_US,
             uint16_t pwm3 = ESC_PULSE_MIN_US,
             uint16_t pwm4 = ESC_PULSE_MIN_US)
        : m1(pwm1), m2(pwm2), m3(pwm3), m4(pwm4) {}
};

class EscDriver {
public:
    bool begin();
    void writeMotors(const MotorPwm& pwm);
    void stopAll();

private:
    uint32_t usToDuty(uint16_t pulseUs) const;

    static const uint8_t PINS[4];
    static const uint8_t CHANNELS[4];
};
