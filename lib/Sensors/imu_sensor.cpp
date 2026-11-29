// =============================================================================
// imu_sensor.cpp — Hiện thực ImuSensor
// =============================================================================

#include "imu_sensor.h"
#include <math.h>

bool ImuSensor::process(const RawImuData& raw, const CalibData& calib, ImuData& out) {
    // 1. Đổi Raw Sensor sang đơn vị vật lý (Sensor Frame), trừ cả Accel X/Y level trim & Gyro bias
    const float raw_ax = ((float)raw.accel_x - calib.accel_x_bias) * ACCEL_SENS;
    const float raw_ay = ((float)raw.accel_y - calib.accel_y_bias) * ACCEL_SENS;
    const float raw_az = (float)raw.accel_z * ACCEL_SENS;

    const float raw_gx = ((float)raw.gyro_x - calib.gyro_x_bias) * GYRO_SENS;
    const float raw_gy = ((float)raw.gyro_y - calib.gyro_y_bias) * GYRO_SENS;
    const float raw_gz = ((float)raw.gyro_z - calib.gyro_z_bias) * GYRO_SENS;

    // 2. Biến đổi hệ trục tập trung: Sensor Frame → UAV Body Frame
#if IMU_MOUNT_PINS_WEST
    out.accel_x = -raw_ay;
    out.accel_y = -raw_ax;
    out.accel_z =  raw_az;

    out.gyro_x  =  raw_gy;  // Roll rate  (°/s)
    out.gyro_y  =  raw_gx;  // Pitch rate (°/s)
    out.gyro_z  =  raw_gz;  // Yaw rate   (°/s)
#else
    out.accel_x =  raw_ax;
    out.accel_y =  raw_ay;
    out.accel_z =  raw_az;

    out.gyro_x  =  raw_gx;
    out.gyro_y  =  raw_gy;
    out.gyro_z  =  raw_gz;
#endif

    // 3. Tính độ lớn vector gia tốc |a| phục vụ Accel Gating trong Complementary Filter
    out.accel_magnitude = sqrtf(out.accel_x * out.accel_x +
                                out.accel_y * out.accel_y +
                                out.accel_z * out.accel_z);
    return true;
}
