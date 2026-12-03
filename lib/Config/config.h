#pragma once
// =============================================================================
// config.h — Hằng số toàn cục, cấu hình phần cứng & tham số điều khiển
// Chỉnh sửa file này để thay đổi pin assignment hoặc tham số hệ thống.
// KHÔNG đặt logic nghiệp vụ ở đây.
// =============================================================================

// -----------------------------------------------------------------------------
// I2C — MPU6050
// -----------------------------------------------------------------------------
#define PIN_I2C_SDA 21        // SDA → GPIO 21
#define PIN_I2C_SCL 22        // SCL → GPIO 22
#define I2C_FREQ_HZ 400000    // 400kHz Fast Mode
#define I2C_TIMEOUT_MS 2      // Timeout ngắn 2ms chống treo vòng lặp 250Hz
#define MPU6050_I2C_ADDR 0x68 // AD0=GND → 0x68 | AD0=VCC → 0x69

// MPU6050 Gyroscope range: 0=±250, 1=±500, 2=±1000, 3=±2000 (°/s)
#define MPU6050_GYRO_RANGE 1 // ±500°/s
// MPU6050 Accelerometer range: 0=±2g, 1=±4g, 2=±8g, 3=±16g
#define MPU6050_ACCEL_RANGE 1 // ±4g
// Digital Low Pass Filter: 0=260Hz, 1=184Hz, 2=94Hz, 3=42Hz, 4=21Hz, 5=10Hz
#define MPU6050_DLPF_CFG                                                       \
  3 // 42Hz — lọc rung động motor (có thể hạ xuống 4=21Hz nếu khung rung mạnh)

// -----------------------------------------------------------------------------
// Định hướng trục cảm biến IMU (Sensor Frame → UAV Body Frame)
// Quy ước chuẩn UAV (thống nhất từ đầu ra ImuSensor trở đi):
//   Roll:  Nghiêng Phải (+) / Nghiêng Trái (-)  [Quanh trục X - Mũi/Đuôi]
//   Pitch: Ngửa Mũi     (+) / Chúi Mũi     (-)  [Quanh trục Y - Trái/Phải]
//   Yaw:   Xoay Trái    (+) / Xoay Phải    (-)  [Quanh trục Z - Lên/Xuống]
//
// Cấu hình lắp đặt thực tế trên DroneTapBay (ĐÃ XÁC NHẬN 100%):
//   - ESP32 USB Type-C quay về NAM (Đuôi), đối diện là BẮC (Mũi)
//   - MPU6050 đặt phẳng, hàng chân cắm quay sang TÂY (Bên trái) → xoay 90°
// -----------------------------------------------------------------------------
#define IMU_MOUNT_PINS_WEST 1 // 1 = Hàng chân MPU6050 ở phía Tây (Trái)

// -----------------------------------------------------------------------------
// ESC / PWM (LEDC)
// Cấu hình chân thực tế theo sơ đồ nối dây phần cứng (Props Out):
//   M1 (FL): GPIO 16 (Quay CCW)
//   M2 (FR): GPIO 19 (Quay CW)
//   M3 (RL): GPIO 17 (Quay CW)
//   M4 (RR): GPIO 18 (Quay CCW)
// -----------------------------------------------------------------------------
#define PIN_ESC_FL 16 // Front-Left  Motor #1 (CCW)
#define PIN_ESC_FR 19 // Front-Right Motor #2 (CW)
#define PIN_ESC_RL 17 // Rear-Left   Motor #3 (CW)
#define PIN_ESC_RR 18 // Rear-Right  Motor #4 (CCW)

#define ESC_PWM_FREQ_HZ                                                        \
  250 // 250Hz Fast PWM đồng bộ 1:1 với vòng lặp PID 250Hz (hạ về 50 nếu ESC đời
      // cũ không hỗ trợ)
#define ESC_PWM_RESOLUTION 16 // 16-bit resolution (0–65535)
#define ESC_PULSE_MIN_US 1000 // Throttle min / khóa an toàn: 1000µs
#define ESC_PULSE_MAX_US 2000 // Throttle max: 2000µs

// LEDC channels
#define ESC_LEDC_CH_FL 0
#define ESC_LEDC_CH_FR 1
#define ESC_LEDC_CH_RL 2
#define ESC_LEDC_CH_RR 3

// -----------------------------------------------------------------------------
// GPIO — Đèn trạng thái
// -----------------------------------------------------------------------------
#define PIN_LED_STATUS 2 // LED tích hợp trên board ESP32

// -----------------------------------------------------------------------------
// Wi-Fi (SoftAP Mode) & WebSocket Binary (12B + TCP_NODELAY)
// -----------------------------------------------------------------------------
#define WIFI_AP_SSID "DroneTapBay"
#define WIFI_AP_PASS "drone1234" // Tối thiểu 8 ký tự
#define WIFI_AP_CHANNEL 1
#define WIFI_AP_MAX_CONN                                                       \
  2 // Giới hạn tối đa 2 thiết bị để tối ưu băng thông & độ trễ
#define WIFI_AP_IP "192.168.4.1"
#define WEB_SERVER_PORT 80
#define WS_PATH "/ws"

// -----------------------------------------------------------------------------
// Control — Complementary Filter
// -----------------------------------------------------------------------------
#define CF_ALPHA 0.98f       // 0.98 * gyro + 0.02 * accel
#define CF_ACCEL_MIN_G 0.85f // Ngưỡng dưới |a| tin cậy cho Accel (g)
#define CF_ACCEL_MAX_G 1.15f // Ngưỡng trên |a| tin cậy cho Accel (g)

// -----------------------------------------------------------------------------
// Control — Cascaded PID (Vòng ngoài: Angle, Vòng trong: Rate)
// Bộ thông số khởi điểm AN TOÀN (Conservative Baseline) cho lần dò PID đầu tiên
// -----------------------------------------------------------------------------
// Vòng ngoài: Góc (Angle Loop) -> Ra tốc độ góc mong muốn (°/s)
// Đã hiệu chuẩn thực tế qua Blackbox Test #4 (Pin 2S 7.4V, Pitch ±1.9°, Roll ±1.1°)
#define PID_ANGLE_KP_ROLL 4.0f
#define PID_ANGLE_KI_ROLL 0.0f
#define PID_ANGLE_KD_ROLL 0.0f
#define PID_ANGLE_MAX_RATE 150.0f // Tốc độ góc cực đại ở STABILIZE (deg/s)
#define PID_ACRO_MAX_RATE 180.0f  // Tốc độ góc cực đại ở ACRO (deg/s)

#define PID_ANGLE_KP_PITCH 4.0f
#define PID_ANGLE_KI_PITCH 0.0f
#define PID_ANGLE_KD_PITCH 0.0f

// Vòng trong: Tốc độ góc (Rate Loop) -> Ra lực hiệu chỉnh động cơ (PWM delta µs)
#define PID_RATE_KP_ROLL 1.65f
#define PID_RATE_KI_ROLL 0.20f
#define PID_RATE_KD_ROLL 0.022f
#define PID_RATE_I_MAX_ROLL 100.0f // Chống bão hòa tích phân

#define PID_RATE_KP_PITCH 1.65f
#define PID_RATE_KI_PITCH 0.20f
#define PID_RATE_KD_PITCH 0.022f
#define PID_RATE_I_MAX_PITCH 100.0f

#define PID_RATE_KP_YAW 1.80f
#define PID_RATE_KI_YAW 0.25f
#define PID_RATE_KD_YAW 0.0f
#define PID_RATE_I_MAX_YAW 80.0f

#define PID_RATE_OUTPUT_MAX 350.0f // Giới hạn can thiệp tối đa vào PWM (µs)
#define PID_D_FILTER_CUTOFF                                                    \
  30.0f // Tần số cắt lọc nhiễu D-term (30Hz êm hơn cho khung tự lắp)
#define THROTTLE_MIN_ACTIVE                                                    \
  1050.0f // Ngưỡng ga bắt đầu kích hoạt PID & Motor Mixer

// -----------------------------------------------------------------------------
// Failsafe
// -----------------------------------------------------------------------------
#define FAILSAFE_TIMEOUT_MS 500  // Mất kết nối 500ms → FAILSAFE
#define FAILSAFE_MAX_ANGLE 45.0f // Góc nghiêng tối đa (độ) → FAILSAFE
#define FAILSAFE_I2C_MAX_ERRORS                                                \
  15 // Số lần đọc MPU6050 lỗi liên tiếp (~60ms) → FAILSAFE

// -----------------------------------------------------------------------------
// Debug / Serial Logging (0 = Tắt hoàn toàn để tối ưu tốc độ & Flash cho bay thật)
// -----------------------------------------------------------------------------
#define ENABLE_SERIAL_LOG 0
#define SERIAL_BAUD 115200
