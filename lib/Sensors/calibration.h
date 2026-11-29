#pragma once
// =============================================================================
// calibration.h — Module Sensors: Hiệu chỉnh tĩnh MPU6050
//
// Trách nhiệm:
//   - Lấy N mẫu gyro khi drone đứng yên trên mặt phẳng
//   - Tính trung bình → Gyro Bias (offset cần trừ ra khi đọc)
//   - Lưu kết quả vào struct CalibData
//   - KHÔNG xử lý accel bias (Complementary Filter tự xử lý qua gravity ref)
//
// Phụ thuộc: hardware/mpu6050_hal.h
// =============================================================================

#include <Arduino.h>
#include "mpu6050_hal.h"

// Dữ liệu calibration — bias tính theo đơn vị LSB (raw)
// Lưu dạng float để tính trung bình chính xác
struct CalibData {
    float gyro_x_bias  = 0.0f;  // LSB — trừ vào gyro_x raw trước khi convert
    float gyro_y_bias  = 0.0f;  // LSB
    float gyro_z_bias  = 0.0f;  // LSB
    float accel_x_bias = 0.0f;  // LSB — bù độ lệch mặt phẳng lắp đặt trục X
    float accel_y_bias = 0.0f;  // LSB — bù độ lệch mặt phẳng lắp đặt trục Y
    bool  is_valid     = false; // true nếu đã calibrate thành công
};

class Calibration {
public:
    // Chạy quy trình calibration tĩnh.
    // Yêu cầu: drone ĐẶT PHẲNG, KHÔNG CHUYỂN ĐỘNG trong suốt quá trình.
    // numSamples: số mẫu lấy (khuyến nghị 500–1000)
    // intervalMs: khoảng thời gian giữa 2 mẫu (ms)
    // Trả về true nếu calibration hoàn tất và dữ liệu hợp lệ.
    bool run(MPU6050HAL& hal, CalibData& result,
             uint16_t numSamples = 500,
             uint16_t intervalMs = 2);

    // Kiểm tra nhanh: dữ liệu calibration có hợp lý không?
    // Bias quá lớn (>500 LSB ≈ 7.6°/s) → có thể drone bị rung trong lúc calibrate
    bool validate(const CalibData& data, float maxBiasLSB = 500.0f);

private:
    static const char* TAG;
};
