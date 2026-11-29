// =============================================================================
// cascaded_pid.cpp — Hiện thực Cascaded PID
// =============================================================================

#include "cascaded_pid.h"
#include "logger.h"
#include "config.h"
#include <math.h>

namespace {
float clampGain(float val, float minVal, float maxVal, float fallback) {
    if (!isfinite(val)) return fallback;
    if (val < minVal) return minVal;
    if (val > maxVal) return maxVal;
    return val;
}
} // namespace

CascadedPID::CascadedPID() : _currentGains(getDefaultGains()) {}

PidTuningParams CascadedPID::getDefaultGains() {
    PidTuningParams p;
    p.angleKpRoll  = PID_ANGLE_KP_ROLL;
    p.angleKpPitch = PID_ANGLE_KP_PITCH;
    p.rateKpRoll   = PID_RATE_KP_ROLL;
    p.rateKiRoll   = PID_RATE_KI_ROLL;
    p.rateKdRoll   = PID_RATE_KD_ROLL;
    p.rateKpPitch  = PID_RATE_KP_PITCH;
    p.rateKiPitch  = PID_RATE_KI_PITCH;
    p.rateKdPitch  = PID_RATE_KD_PITCH;
    p.rateKpYaw    = PID_RATE_KP_YAW;
    p.rateKiYaw    = PID_RATE_KI_YAW;
    return p;
}

void CascadedPID::clampGains(PidTuningParams& params) {
    params.angleKpRoll  = clampGain(params.angleKpRoll,  0.0f, 15.0f, PID_ANGLE_KP_ROLL);
    params.angleKpPitch = clampGain(params.angleKpPitch, 0.0f, 15.0f, PID_ANGLE_KP_PITCH);

    params.rateKpRoll   = clampGain(params.rateKpRoll,   0.0f, 10.0f, PID_RATE_KP_ROLL);
    params.rateKiRoll   = clampGain(params.rateKiRoll,   0.0f,  5.0f, PID_RATE_KI_ROLL);
    params.rateKdRoll   = clampGain(params.rateKdRoll,   0.0f,  0.5f, PID_RATE_KD_ROLL);

    params.rateKpPitch  = clampGain(params.rateKpPitch,  0.0f, 10.0f, PID_RATE_KP_PITCH);
    params.rateKiPitch  = clampGain(params.rateKiPitch,  0.0f,  5.0f, PID_RATE_KI_PITCH);
    params.rateKdPitch  = clampGain(params.rateKdPitch,  0.0f,  0.5f, PID_RATE_KD_PITCH);

    params.rateKpYaw    = clampGain(params.rateKpYaw,    0.0f, 10.0f, PID_RATE_KP_YAW);
    params.rateKiYaw    = clampGain(params.rateKiYaw,    0.0f,  5.0f, PID_RATE_KI_YAW);
}

void CascadedPID::begin() {
    // 1. Cấu hình giới hạn vòng ngoài (Angle Loop)
    _angleRollPID.setOutputLimits(-PID_ANGLE_MAX_RATE, PID_ANGLE_MAX_RATE);
    _angleRollPID.setIntegralLimit(0.0f);

    _anglePitchPID.setOutputLimits(-PID_ANGLE_MAX_RATE, PID_ANGLE_MAX_RATE);
    _anglePitchPID.setIntegralLimit(0.0f);

    // 2. Cấu hình giới hạn vòng trong (Rate Loop)
    _rateRollPID.setOutputLimits(-PID_RATE_OUTPUT_MAX, PID_RATE_OUTPUT_MAX);
    _rateRollPID.setIntegralLimit(PID_RATE_I_MAX_ROLL);
    _rateRollPID.setDTermFilterCutoff(PID_D_FILTER_CUTOFF);

    _ratePitchPID.setOutputLimits(-PID_RATE_OUTPUT_MAX, PID_RATE_OUTPUT_MAX);
    _ratePitchPID.setIntegralLimit(PID_RATE_I_MAX_PITCH);
    _ratePitchPID.setDTermFilterCutoff(PID_D_FILTER_CUTOFF);

    _rateYawPID.setOutputLimits(-PID_RATE_OUTPUT_MAX, PID_RATE_OUTPUT_MAX);
    _rateYawPID.setIntegralLimit(PID_RATE_I_MAX_YAW);
    _rateYawPID.setDTermFilterCutoff(PID_D_FILTER_CUTOFF);

    applyGains(getDefaultGains());
    LOG_INFO("CascadedPID", "Khoi tao bo dieu khien PID 2 tang hoan tat");
}

void CascadedPID::applyGains(const PidTuningParams& params) {
    PidTuningParams safe = params;
    clampGains(safe);
    _currentGains = safe;

    _angleRollPID.setGains(safe.angleKpRoll, PID_ANGLE_KI_ROLL, PID_ANGLE_KD_ROLL);
    _anglePitchPID.setGains(safe.angleKpPitch, PID_ANGLE_KI_PITCH, PID_ANGLE_KD_PITCH);

    _rateRollPID.setGains(safe.rateKpRoll, safe.rateKiRoll, safe.rateKdRoll);
    _ratePitchPID.setGains(safe.rateKpPitch, safe.rateKiPitch, safe.rateKdPitch);
    _rateYawPID.setGains(safe.rateKpYaw, safe.rateKiYaw, PID_RATE_KD_YAW);

    reset();
}

void CascadedPID::getGains(PidTuningParams& params) const {
    params = _currentGains;
}

void CascadedPID::reset() {
    _angleRollPID.reset();
    _anglePitchPID.reset();
    _rateRollPID.reset();
    _ratePitchPID.reset();
    _rateYawPID.reset();
}

void CascadedPID::update(const Attitude& att, const FlightSetpoint& sp, float dt,
                         ControlOutput& out, ControlMode mode) {
    float desiredRollRate  = 0.0f;
    float desiredPitchRate = 0.0f;
    float desiredYawRate   = sp.yaw_rate;

    if (mode == ControlMode::STABILIZE) {
        // --- 1. VÒNG NGOÀI (ANGLE LOOP) ---
        // Input: Góc setpoint vs Góc thực tế từ Complementary Filter
        // Output: Tốc độ góc mong muốn (°/s)
        desiredRollRate  = _angleRollPID.update(sp.roll_angle, att.roll, dt);
        desiredPitchRate = _anglePitchPID.update(sp.pitch_angle, att.pitch, dt);
    } else {
        // --- CHẾ ĐỘ ACRO: Bỏ qua vòng ngoài ---
        // Tay gạt gửi dải [-30, +30] → quy đổi tuyến tính sang [-PID_ACRO_MAX_RATE, +PID_ACRO_MAX_RATE] (°/s)
        constexpr float ACRO_SCALE = PID_ACRO_MAX_RATE / 30.0f;
        desiredRollRate  = sp.roll_angle  * ACRO_SCALE;
        desiredPitchRate = sp.pitch_angle * ACRO_SCALE;
    }

    // --- 2. VÒNG TRONG (RATE LOOP) ---
    // Input: Tốc độ góc mong muốn vs Tốc độ góc tức thời từ Gyroscope (att.roll_rate, ...)
    // Output: Giá trị hiệu chỉnh xung động cơ (delta PWM µs)
    out.roll  = _rateRollPID.update(desiredRollRate, att.roll_rate, dt);
    out.pitch = _ratePitchPID.update(desiredPitchRate, att.pitch_rate, dt);
    out.yaw   = _rateYawPID.update(desiredYawRate, att.yaw_rate, dt);
}
