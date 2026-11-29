#pragma once
// =============================================================================
// imu_sensor.h — Module Sensors: Chuyển đổi raw → đơn vị vật lý (UAV Body Frame)
// =============================================================================

#include <Arduino.h>
#include "config.h"
#include "mpu6050_hal.h"
#include "calibration.h"

// Dữ liệu IMU đã xử lý — ĐÃ QUY VỀ HỆ TRỤC CHUẨN THÂN MÁY BAY (UAV Body Frame)
struct ImuData {
    float accel_x;          // Trục dọc (Mũi/Đuôi, đơn vị: g)
    float accel_y;          // Trục ngang (Trái/Phải, đơn vị: g)
    float accel_z;          // Trục thẳng đứng (Lên = +1g)

    float gyro_x;           // Roll rate:  Nghiêng Phải (+) / Nghiêng Trái (-) (°/s)
    float gyro_y;           // Pitch rate: Ngửa Mũi     (+) / Chúi Mũi     (-) (°/s)
    float gyro_z;           // Yaw rate:   Xoay Trái    (+) / Xoay Phải    (-) (°/s)

    float accel_magnitude;  // Độ lớn vector gia tốc |a| (g)
};

class ImuSensor {
public:
    static constexpr float GYRO_LSB_PER_DPS = 131.072f / (float)(1 << MPU6050_GYRO_RANGE);
    static constexpr float ACCEL_LSB_PER_G  = 16384.0f / (float)(1 << MPU6050_ACCEL_RANGE);
    static constexpr float GYRO_SENS        = 1.0f / GYRO_LSB_PER_DPS;
    static constexpr float ACCEL_SENS       = 1.0f / ACCEL_LSB_PER_G;

    bool process(const RawImuData& raw, const CalibData& calib, ImuData& out);
};
