#pragma once
// =============================================================================
// mpu6050_hal.h — Module Hardware: MPU6050 Hardware Abstraction Layer
//
// Trách nhiệm:
//   - Khởi tạo giao tiếp I2C Fast Mode 400kHz với MPU6050 (có timeout chống treo)
//   - Cấu hình thanh ghi: sample rate 1kHz, gyro range, accel range, DLPF
//   - Đọc burst 14 byte dữ liệu thô 6 trục (raw int16_t)
// =============================================================================

#include <Arduino.h>
#include <Wire.h>
#include "config.h"

// Dữ liệu thô 6 trục từ MPU6050 (đơn vị LSB, chưa chuyển đổi)
struct RawImuData {
    int16_t accel_x;    // Gia tốc theo trục X (LSB)
    int16_t accel_y;    // Gia tốc theo trục Y (LSB)
    int16_t accel_z;    // Gia tốc theo trục Z (LSB)
    int16_t gyro_x;     // Vận tốc góc trục X (LSB)
    int16_t gyro_y;     // Vận tốc góc trục Y (LSB)
    int16_t gyro_z;     // Vận tốc góc trục Z (LSB)
};

class MPU6050HAL {
public:
    bool begin();
    bool readRaw(RawImuData& data);
    bool isAlive();

private:
    void writeRegister(uint8_t reg, uint8_t value);
    uint8_t readRegister(uint8_t reg);
    bool readRegisters(uint8_t startReg, uint8_t* buffer, uint8_t length);

    uint8_t _address = MPU6050_I2C_ADDR;
};
