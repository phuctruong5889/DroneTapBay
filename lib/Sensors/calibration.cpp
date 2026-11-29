// =============================================================================
// calibration.cpp — Hiện thực Calibration
// =============================================================================

#include "calibration.h"
#include "imu_sensor.h"
#include "logger.h"

const char* Calibration::TAG = "Calibration";

// =============================================================================
bool Calibration::run(MPU6050HAL& hal, CalibData& result,
                      uint16_t numSamples, uint16_t intervalMs) {
    result.is_valid     = false;
    result.gyro_x_bias  = 0.0f;
    result.gyro_y_bias  = 0.0f;
    result.gyro_z_bias  = 0.0f;
    result.accel_x_bias = 0.0f;
    result.accel_y_bias = 0.0f;

    LOG_INFOF(TAG, "Bat dau calibration (Gyro + Accel Level) voi %d mau...", numSamples);
    LOG_INFO(TAG, "QUAN TRONG: Dat drone PHANG va KHONG DONG trong qua trinh nay!");

    // Countdown 3 giây để người dùng sẵn sàng
    for (int i = 3; i > 0; i--) {
        LOG_INFOF(TAG, "  %d...", i);
        delay(1000);
    }

    LOG_INFO(TAG, "Dang lay mau...");

    // Tích lũy tổng các giá trị raw
    double sumGx = 0, sumGy = 0, sumGz = 0;
    double sumAx = 0, sumAy = 0;
    uint16_t validCount = 0;

    for (uint16_t i = 0; i < numSamples; i++) {
        RawImuData raw;

        if (!hal.readRaw(raw)) {
            LOG_WARN(TAG, "Bo qua mau bi loi doc I2C");
            delay(intervalMs);
            continue;
        }

        sumGx += raw.gyro_x;
        sumGy += raw.gyro_y;
        sumGz += raw.gyro_z;
        sumAx += raw.accel_x;
        sumAy += raw.accel_y;
        validCount++;

        // In tiến độ mỗi 100 mẫu
        if ((i + 1) % 100 == 0) {
            LOG_INFOF(TAG, "  [%3d/%d] Gx_sum=%.0f Gy_sum=%.0f Gz_sum=%.0f",
                    i + 1, numSamples, sumGx, sumGy, sumGz);
        }

        delay(intervalMs);
    }

    // Phải có đủ mẫu hợp lệ (ít nhất 90%)
    if (validCount < (numSamples * 9 / 10)) {
        LOG_ERRORF(TAG,
            "Qua nhieu mau loi (%d/%d) — Kiem tra ket noi I2C!",
            numSamples - validCount, numSamples);
        return false;
    }

    // Tính trung bình → đây là bias của Gyro và độ lệch mặt phẳng của Accel X/Y
    result.gyro_x_bias  = (float)(sumGx / validCount);
    result.gyro_y_bias  = (float)(sumGy / validCount);
    result.gyro_z_bias  = (float)(sumGz / validCount);
    result.accel_x_bias = (float)(sumAx / validCount);
    result.accel_y_bias = (float)(sumAy / validCount);
    result.is_valid     = true;

    LOG_INFO(TAG, "--- KET QUA CALIBRATION ---");
    LOG_INFOF(TAG, "  So mau hop le : %d / %d", validCount, numSamples);
    LOG_INFOF(TAG, "  Gyro X bias  : %+.2f LSB  (%+.4f deg/s)",
            result.gyro_x_bias, result.gyro_x_bias * ImuSensor::GYRO_SENS);
    LOG_INFOF(TAG, "  Gyro Y bias  : %+.2f LSB  (%+.4f deg/s)",
            result.gyro_y_bias, result.gyro_y_bias * ImuSensor::GYRO_SENS);
    LOG_INFOF(TAG, "  Gyro Z bias  : %+.2f LSB  (%+.4f deg/s)",
            result.gyro_z_bias, result.gyro_z_bias * ImuSensor::GYRO_SENS);
    LOG_INFOF(TAG, "  Accel X/Y trim: X=%+.1f LSB (%+.3fg) | Y=%+.1f LSB (%+.3fg)",
            result.accel_x_bias, result.accel_x_bias * ImuSensor::ACCEL_SENS,
            result.accel_y_bias, result.accel_y_bias * ImuSensor::ACCEL_SENS);

    // Kiểm tra hợp lệ
    if (!validate(result)) {
        LOG_WARN(TAG, "Bias qua lon — co the drone bi rung trong luc calibrate.");
        LOG_WARN(TAG, "Ket qua van duoc giu lai nhung hay chay lai neu can.");
    } else {
        LOG_INFO(TAG, "Calibration THANH CONG! Bias nam trong nguong hop ly.");
    }

    return true;
}

// =============================================================================
bool Calibration::validate(const CalibData& data, float maxBiasLSB) {
    if (!data.is_valid) return false;

    bool ok = (fabsf(data.gyro_x_bias) < maxBiasLSB) &&
              (fabsf(data.gyro_y_bias) < maxBiasLSB) &&
              (fabsf(data.gyro_z_bias) < maxBiasLSB);
    return ok;
}
