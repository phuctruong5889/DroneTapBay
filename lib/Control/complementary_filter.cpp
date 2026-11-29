// =============================================================================
// complementary_filter.cpp — Hiện thực Complementary Filter
// =============================================================================

#include "complementary_filter.h"
#include "logger.h"
#include "config.h"
#include <math.h>

// =============================================================================
void ComplementaryFilter::begin() {
    reset();
    LOG_INFOF("CompFilter", "Complementary Filter khoi tao, alpha=%.2f", CF_ALPHA);
}

// =============================================================================
void ComplementaryFilter::reset() {
    _roll        = 0.0f;
    _pitch       = 0.0f;
    _yaw         = 0.0f;
    _lastUs      = 0;
    _initialized = false;
}

// =============================================================================
// Tính Roll từ accelerometer (đã ở chuẩn UAV Body Frame từ ImuSensor)
// Công thức: roll = atan2(ay, sqrt(ax² + az²))
// Điều kiện: drone nằm phẳng → az ≈ +1g, ay ≈ 0 → roll = 0°
// Nghiêng phải → ay > 0 → Roll > 0°
// =============================================================================
float ComplementaryFilter::calcRollAccel(const ImuData& imu) {
    float xz_magnitude = sqrtf(imu.accel_x * imu.accel_x +
                               imu.accel_z * imu.accel_z);
    return atan2f(imu.accel_y, xz_magnitude) * RAD_TO_DEG;
}

// =============================================================================
// Tính Pitch từ accelerometer (đã ở chuẩn UAV Body Frame từ ImuSensor)
// Công thức: pitch = atan2(-ax, sqrt(ay² + az²))
// Điều kiện: drone nằm phẳng → ax ≈ 0 → pitch = 0°
// Ngửa mũi → ax < 0 → Pitch > 0°
// =============================================================================
float ComplementaryFilter::calcPitchAccel(const ImuData& imu) {
    float yz_magnitude = sqrtf(imu.accel_y * imu.accel_y +
                               imu.accel_z * imu.accel_z);
    return atan2f(-imu.accel_x, yz_magnitude) * RAD_TO_DEG;
}

// =============================================================================
void ComplementaryFilter::update(const ImuData& imu, Attitude& attitude) {
    uint32_t nowUs = micros();

    // --- Lần đầu tiên: khởi tạo trực tiếp từ accelerometer -------------------
    if (!_initialized) {
        _roll        = calcRollAccel(imu);
        _pitch       = calcPitchAccel(imu);
        _yaw         = 0.0f;
        _lastUs      = nowUs;
        _initialized = true;

        LOG_INFOF("CompFilter",
            "Khoi tao goc: Roll=%.2f deg | Pitch=%.2f deg",
            _roll, _pitch);
    }

    // --- Tính dt (giây) -------------------------------------------------------
    float dt = (float)(nowUs - _lastUs) / 1e6f;
    _lastUs = nowUs;

    // --- Tốc độ góc đã ở chuẩn UAV Body Frame từ ImuSensor -------------------
    float roll_rate  = imu.gyro_x;
    float pitch_rate = imu.gyro_y;
    float yaw_rate   = imu.gyro_z;

    // Bỏ qua nếu dt bất thường (vd: overflow micros, task delay bất thường)
    if (dt < DT_MIN || dt > DT_MAX) {
        attitude.roll       = _roll;
        attitude.pitch      = _pitch;
        attitude.yaw        = _yaw;
        attitude.roll_rate  = roll_rate;
        attitude.pitch_rate = pitch_rate;
        attitude.yaw_rate   = yaw_rate;
        attitude.timestamp  = nowUs;
        return;
    }

    // --- Bước 1: Dự đoán góc bằng gyro (gyro integration) -------------------
    float roll_gyro  = _roll  + roll_rate * dt;
    float pitch_gyro = _pitch + pitch_rate * dt;

    // --- Bước 2: Complementary Filter có lọc gia tốc động (Accel Gating) -----
    // Chỉ tin cậy Accelerometer khi tổng gia tốc |a| gần trọng lực (0.85g - 1.15g).
    // Khi drone tăng tốc mạnh hoặc rung động lớn, tạm tin 100% Gyro để không lệch góc.
    bool accelTrusted = (imu.accel_magnitude >= CF_ACCEL_MIN_G) &&
                        (imu.accel_magnitude <= CF_ACCEL_MAX_G);

    if (accelTrusted) {
        float roll_accel  = calcRollAccel(imu);
        float pitch_accel = calcPitchAccel(imu);
        _roll  = CF_ALPHA * roll_gyro  + (1.0f - CF_ALPHA) * roll_accel;
        _pitch = CF_ALPHA * pitch_gyro + (1.0f - CF_ALPHA) * pitch_accel;
    } else {
        _roll  = roll_gyro;
        _pitch = pitch_gyro;
    }

    // --- Bước 4: Yaw — chỉ dùng gyro (không có accel reference) -------------
    _yaw += yaw_rate * dt;

    // Giữ Yaw trong khoảng [-180°, +180°]
    if (_yaw >  180.0f) _yaw -= 360.0f;
    if (_yaw < -180.0f) _yaw += 360.0f;

    // --- Điền kết quả ---------------------------------------------------------
    attitude.roll       = _roll;
    attitude.pitch      = _pitch;
    attitude.yaw        = _yaw;
    attitude.roll_rate  = roll_rate;   // °/s — đã chuyển trục
    attitude.pitch_rate = pitch_rate;
    attitude.yaw_rate   = yaw_rate;
    attitude.timestamp  = nowUs;
}
