#pragma once
// =============================================================================
// complementary_filter.h — Module Control: Bộ lọc tổng hợp góc nghiêng
//
// Trách nhiệm:
//   - Nhận ImuData (g, °/s) đã calibrate từ module Sensors
//   - Tính Roll và Pitch từ accelerometer (tham chiếu trọng lực)
//   - Tích phân gyro để ước tính góc tức thời
//   - Kết hợp bằng Complementary Filter: α×gyro + (1-α)×accel
//   - Tích phân gyro_z → Yaw (drift theo thời gian, không có accel reference)
//   - Cung cấp struct Attitude cho module Control (PID)
//
// Quy ước trục (khi drone nằm phẳng, MPU6050 Z trục hướng lên):
//   Roll  > 0 → nghiêng phải (right wing down)
//   Pitch > 0 → ngửa mũi (nose up)
//   Yaw   > 0 → quay trái theo chiều nhìn từ trên xuống
//
// Phụ thuộc: sensors/imu_sensor.h, config.h
// =============================================================================

#include <Arduino.h>
#include "imu_sensor.h"
#include "config.h"

// Kết quả đầu ra của Complementary Filter
struct Attitude {
    float roll;      // Góc lăn (°) — xoay quanh trục X
    float pitch;     // Góc ngẩng (°) — xoay quanh trục Y
    float yaw;       // Góc phương vị (°) — tích phân gyro, có drift!

    // Tốc độ góc tức thời (°/s) — dùng trực tiếp cho Rate PID (vòng trong)
    float roll_rate;    // = imu.gyro_x sau calibration
    float pitch_rate;   // = imu.gyro_y sau calibration
    float yaw_rate;     // = imu.gyro_z sau calibration

    uint32_t timestamp; // micros() lúc tính
};

class ComplementaryFilter {
public:
    // Khởi tạo filter — reset về trạng thái ban đầu
    void begin();

    // Cập nhật filter với dữ liệu IMU mới.
    // Gọi với tần suất cố định (khuyến nghị 250Hz / 4ms).
    // Lần đầu tiên gọi: khởi tạo góc từ accelerometer (không dùng gyro).
    void update(const ImuData& imu, Attitude& attitude);

    // Reset toàn bộ trạng thái về 0 (ví dụ khi DISARM)
    void reset();

private:
    float _roll       = 0.0f;
    float _pitch      = 0.0f;
    float _yaw        = 0.0f;
    uint32_t _lastUs  = 0;         // Thời điểm cập nhật trước (micros)
    bool  _initialized = false;    // false = chưa có lần update đầu tiên

    // Giới hạn dt hợp lệ (giây) để tránh giá trị bất thường khi restart
    static constexpr float DT_MIN = 0.0005f;  // 0.5ms
    static constexpr float DT_MAX = 0.05f;    // 50ms (nếu > 50ms thì bỏ qua)

    // Tính Roll từ accelerometer (°)
    static float calcRollAccel(const ImuData& imu);
    // Tính Pitch từ accelerometer (°)
    static float calcPitchAccel(const ImuData& imu);
};
