#pragma once
// =============================================================================
// cascaded_pid.h — Module Control: Bộ điều khiển PID 2 tầng (Cascaded PID)
//
// Kiến trúc:
//   - Roll & Pitch:
//       [Mục tiêu góc] ──> [Outer: Angle PID] ──> (Tốc độ mong muốn)
//                                                       │
//       [Gyro Rate]    ────────────────────────> [Inner: Rate PID] ──> (Lực bù Roll/Pitch)
//
//   - Yaw:
//       [Mục tiêu tốc độ Yaw] ──> [Inner: Rate PID] ──> (Lực bù Yaw)
// =============================================================================

#include <Arduino.h>
#include "pid_controller.h"
#include "complementary_filter.h"
#include "config.h"

// Chế độ bay điều khiển
enum class ControlMode : uint8_t {
    STABILIZE = 0,  // Tự cân bằng (Angle Loop + Rate Loop)
    ACRO      = 1   // Thể thao / FPV (Chỉ dùng Rate Loop)
};

// Mục tiêu điều khiển từ người lái
struct FlightSetpoint {
    float roll_angle;   // Độ (chế độ STABILIZE)
    float pitch_angle;  // Độ (chế độ STABILIZE)
    float yaw_rate;     // Độ/giây (Tốc độ quay mũi)
    float throttle;     // 0.0 (0%) đến 1.0 (100%) hoặc 1000 - 2000 us

    FlightSetpoint(float r = 0.0f, float p = 0.0f, float y = 0.0f, float t = 0.0f)
        : roll_angle(r), pitch_angle(p), yaw_rate(y), throttle(t) {}
};

// Đầu ra hiệu chỉnh từ bộ PID (đơn vị: microsecond chênh lệch PWM)
struct ControlOutput {
    float roll;   // Delta xung điều khiển trục Roll (-350 đến +350 µs)
    float pitch;  // Delta xung điều khiển trục Pitch (-350 đến +350 µs)
    float yaw;    // Delta xung điều khiển trục Yaw (-350 đến +350 µs)

    ControlOutput(float r = 0.0f, float p = 0.0f, float y = 0.0f)
        : roll(r), pitch(p), yaw(y) {}
};

// Bộ tham số PID có thể tinh chỉnh trực tuyến (Web UI) và lưu Flash (NVS)
struct PidTuningParams {
    float angleKpRoll;
    float angleKpPitch;

    float rateKpRoll;
    float rateKiRoll;
    float rateKdRoll;

    float rateKpPitch;
    float rateKiPitch;
    float rateKdPitch;

    float rateKpYaw;
    float rateKiYaw;
};

class CascadedPID {
public:
    CascadedPID();

    // Khởi tạo các tham số PID ban đầu từ config.h
    void begin();

    // Reset toàn bộ bộ tích phân và vi phân (gọi khi DISARM hoặc hạ cánh)
    void reset();

    // Cập nhật tính toán bộ điều khiển
    // att: dữ liệu đo đạc từ Complementary Filter (góc + tốc độ góc)
    // sp: mục tiêu điều khiển từ tay cầm / web UI
    // dt: chu kỳ điều khiển (giây)
    // mode: STABILIZE hoặc ACRO
    void update(const Attitude& att, const FlightSetpoint& sp, float dt,
                ControlOutput& out, ControlMode mode = ControlMode::STABILIZE);

    // Áp dụng & đọc bộ tham số PID (có giới hạn an toàn, phục vụ Bước 8 Tuning)
    static PidTuningParams getDefaultGains();
    static void clampGains(PidTuningParams& params);
    void applyGains(const PidTuningParams& params);
    void getGains(PidTuningParams& params) const;

private:
    // Vòng ngoài: Angle Controllers
    PIDController _angleRollPID;
    PIDController _anglePitchPID;

    // Vòng trong: Rate Controllers
    PIDController _rateRollPID;
    PIDController _ratePitchPID;
    PIDController _rateYawPID;

    PidTuningParams _currentGains;
};
