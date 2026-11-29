// =============================================================================
// mpu6050_hal.cpp — Hiện thực MPU6050 Hardware Abstraction Layer
// =============================================================================

#include "mpu6050_hal.h"
#include "config.h"
#include "logger.h"

namespace MPU6050_REG {
    constexpr uint8_t SMPLRT_DIV   = 0x19;
    constexpr uint8_t CONFIG       = 0x1A;
    constexpr uint8_t GYRO_CONFIG  = 0x1B;
    constexpr uint8_t ACCEL_CONFIG = 0x1C;
    constexpr uint8_t ACCEL_XOUT_H = 0x3B;
    constexpr uint8_t PWR_MGMT_1   = 0x6B;
    constexpr uint8_t WHO_AM_I     = 0x75;
    constexpr uint8_t EXPECTED_ID  = 0x68;
}

bool MPU6050HAL::begin() {
    _address = MPU6050_I2C_ADDR;

    // 1. Khởi tạo I2C Fast Mode 400kHz & đặt timeout ngắn 2ms chống treo bus
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, (uint32_t)I2C_FREQ_HZ);
    Wire.setClock(I2C_FREQ_HZ);
    Wire.setTimeOut(I2C_TIMEOUT_MS);
    delay(10);

    // 2. Kiểm tra WHO_AM_I (0x68)
    if (!isAlive()) {
        LOG_ERROR("HW/MPU", "WHO_AM_I failed — Kiem tra day I2C SDA/SCL");
        return false;
    }

    // 3. Đánh thức chip và chọn PLL với trục X Gyro làm tham chiếu xung nhịp
    writeRegister(MPU6050_REG::PWR_MGMT_1, 0x01);
    delay(10);

    // 4. Cấu hình DLPF (42Hz) và Sample Rate = 1kHz / (1 + 0) = 1000Hz
    writeRegister(MPU6050_REG::CONFIG, MPU6050_DLPF_CFG);
    writeRegister(MPU6050_REG::SMPLRT_DIV, 0x00);

    // 5. Cấu hình dải đo Gyro & Accel
    writeRegister(MPU6050_REG::GYRO_CONFIG,  (uint8_t)(MPU6050_GYRO_RANGE  << 3));
    writeRegister(MPU6050_REG::ACCEL_CONFIG, (uint8_t)(MPU6050_ACCEL_RANGE << 3));

    static const int GYRO_RANGE_DPS[] = {250, 500, 1000, 2000};
    static const int ACCEL_RANGE_G[]  = {2, 4, 8, 16};
    LOG_INFOF("HW/MPU", "MPU6050 OK | Gyro: +/-%ddps | Accel: +/-%dg | DLPF_CFG: %d",
              GYRO_RANGE_DPS[MPU6050_GYRO_RANGE],
              ACCEL_RANGE_G[MPU6050_ACCEL_RANGE],
              MPU6050_DLPF_CFG);
    return true;
}

bool MPU6050HAL::isAlive() {
    return readRegister(MPU6050_REG::WHO_AM_I) == MPU6050_REG::EXPECTED_ID;
}

bool MPU6050HAL::readRaw(RawImuData& data) {
    // Đọc burst 14 byte (6 byte Accel + 2 byte Temp bỏ qua + 6 byte Gyro)
    // Không in Serial log khi lỗi để tránh làm khựng vòng lặp thời gian thực 250Hz
    uint8_t buf[14];
    if (!readRegisters(MPU6050_REG::ACCEL_XOUT_H, buf, 14)) {
        return false;
    }

    data.accel_x = (int16_t)((buf[0]  << 8) | buf[1]);
    data.accel_y = (int16_t)((buf[2]  << 8) | buf[3]);
    data.accel_z = (int16_t)((buf[4]  << 8) | buf[5]);
    // buf[6], buf[7] là TEMP_OUT — bỏ qua để tiết kiệm xử lý
    data.gyro_x  = (int16_t)((buf[8]  << 8) | buf[9]);
    data.gyro_y  = (int16_t)((buf[10] << 8) | buf[11]);
    data.gyro_z  = (int16_t)((buf[12] << 8) | buf[13]);
    return true;
}

void MPU6050HAL::writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(_address);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
}

uint8_t MPU6050HAL::readRegister(uint8_t reg) {
    Wire.beginTransmission(_address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return 0xFF;

    if (Wire.requestFrom(_address, (uint8_t)1) == 1) {
        return Wire.read();
    }
    return 0xFF;
}

bool MPU6050HAL::readRegisters(uint8_t startReg, uint8_t* buffer, uint8_t length) {
    Wire.beginTransmission(_address);
    Wire.write(startReg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }

    if (Wire.requestFrom(_address, length) != length) {
        return false;
    }

    for (uint8_t i = 0; i < length; i++) {
        buffer[i] = Wire.read();
    }
    return true;
}
