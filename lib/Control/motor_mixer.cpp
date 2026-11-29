// =============================================================================
// motor_mixer.cpp — Hiện thực Motor Mixer cho Quadcopter chữ X
// =============================================================================

#include "motor_mixer.h"

MotorMixer::MotorMixer() {}

void MotorMixer::mix(float throttleUs, const ControlOutput& pidOut, MotorPwm& pwmOut) {
    // 1. Tính năng an toàn: Nếu ga dưới ngưỡng sàn (Throttle < 1050 µs)
    // Tắt hoàn toàn can thiệp PID, giữ cả 4 motor ở mức tối thiểu 1000 µs
    if (throttleUs < THROTTLE_MIN_ACTIVE) {
        pwmOut.m1 = ESC_PULSE_MIN_US;
        pwmOut.m2 = ESC_PULSE_MIN_US;
        pwmOut.m3 = ESC_PULSE_MIN_US;
        pwmOut.m4 = ESC_PULSE_MIN_US;
        return;
    }

    // 2. Ma trận phối trộn chữ X (Cấu hình Props Out theo sơ đồ phần cứng):
    //   - M1 (Front-Left,  CCW): Sinh phản lực CW (quay phải)  -> - Yaw
    //   - M2 (Front-Right, CW):  Sinh phản lực CCW (quay trái) -> + Yaw
    //   - M3 (Rear-Left,   CW):  Sinh phản lực CCW (quay trái) -> + Yaw
    //   - M4 (Rear-Right,  CCW): Sinh phản lực CW (quay phải)  -> - Yaw
    float m1 = throttleUs + pidOut.roll + pidOut.pitch - pidOut.yaw;
    float m2 = throttleUs - pidOut.roll + pidOut.pitch + pidOut.yaw;
    float m3 = throttleUs + pidOut.roll - pidOut.pitch + pidOut.yaw;
    float m4 = throttleUs - pidOut.roll - pidOut.pitch - pidOut.yaw;

    // 3. Thuật toán chống bão hòa (Anti-saturation):
    // Nếu một motor vượt ngưỡng trần 2000 µs, hạ đều cả 4 motor xuống để giữ nguyên tỉ lệ bù góc
    float maxMotor = m1;
    if (m2 > maxMotor) maxMotor = m2;
    if (m3 > maxMotor) maxMotor = m3;
    if (m4 > maxMotor) maxMotor = m4;

    if (maxMotor > (float)ESC_PULSE_MAX_US) {
        float excess = maxMotor - (float)ESC_PULSE_MAX_US;
        m1 -= excess;
        m2 -= excess;
        m3 -= excess;
        m4 -= excess;
    }

    // Nếu một motor tụt dưới mức sàn 1000 µs, nâng đều cả 4 motor lên
    float minMotor = m1;
    if (m2 < minMotor) minMotor = m2;
    if (m3 < minMotor) minMotor = m3;
    if (m4 < minMotor) minMotor = m4;

    if (minMotor < (float)ESC_PULSE_MIN_US) {
        float deficit = (float)ESC_PULSE_MIN_US - minMotor;
        m1 += deficit;
        m2 += deficit;
        m3 += deficit;
        m4 += deficit;
    }

    // 4. Kẹp biên an toàn tuyệt đối và gán vào đầu ra
    auto clampPwm = [](float val) -> uint16_t {
        if (val < (float)ESC_PULSE_MIN_US) return ESC_PULSE_MIN_US;
        if (val > (float)ESC_PULSE_MAX_US) return ESC_PULSE_MAX_US;
        return (uint16_t)(val + 0.5f); // Làm tròn số nguyên
    };

    pwmOut.m1 = clampPwm(m1);
    pwmOut.m2 = clampPwm(m2);
    pwmOut.m3 = clampPwm(m3);
    pwmOut.m4 = clampPwm(m4);
}
