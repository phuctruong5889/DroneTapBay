#pragma once
// =============================================================================
// motor_mixer.h — Module Control: Phối trộn lực động cơ khung chữ X (X-Frame)
//
// Trách nhiệm:
//   - Nhận tín hiệu ga Throttle (1000–2000 µs) và các thành phần bù PID (Roll/Pitch/Yaw)
//   - Phối trộn ma trận X-Frame thành giá trị xung PWM cho 4 động cơ M1, M2, M3, M4
//   - Tích hợp cơ chế ngắt ga an toàn ở mức sàn (Cutoff when Throttle < 1050 µs)
//   - Tích hợp thuật toán chống bão hòa động cơ (Anti-saturation) để ưu tiên ổn định góc
// =============================================================================

#include <Arduino.h>
#include "config.h"
#include "cascaded_pid.h"
#include "esc_driver.h"

class MotorMixer {
public:
    MotorMixer();

    // Tính toán phân phối lực động cơ
    // throttleUs: Ga từ người điều khiển (1000–2000 µs)
    // pidOut: Lực bù góc từ Cascaded PID
    // pwmOut: Xung đầu ra cho 4 motor M1, M2, M3, M4
    void mix(float throttleUs, const ControlOutput& pidOut, MotorPwm& pwmOut);

private:
    // Ngưỡng ga kích hoạt PID dùng chung THROTTLE_MIN_ACTIVE từ config.h
};
