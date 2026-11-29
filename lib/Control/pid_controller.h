#pragma once
// =============================================================================
// pid_controller.h — Module Control: Bộ điều khiển PID tiêu chuẩn cho UAV
//
// Tính năng:
//   - P, I, D với thời gian dt thực tế (micros)
//   - Chống bão hòa tích phân (Anti-windup clamping cho I-term)
//   - Chống giật vi phân (Derivative on Measurement + bỏ qua gai nhịp đầu)
//   - Bộ lọc thông thấp bậc 1 (RC Low-pass filter) tính động theo dt cho D-term
//   - Bỏ qua nhánh tính toán khi Ki = 0 hoặc Kd = 0 để tối ưu tốc độ
// =============================================================================

#include <Arduino.h>

class PIDController {
public:
    PIDController();
    PIDController(float kp, float ki, float kd, float outMin, float outMax, float iLimit);

    void setGains(float kp, float ki, float kd);
    void setOutputLimits(float minVal, float maxVal);
    void setIntegralLimit(float limit);
    void setDTermFilterCutoff(float cutoffHz);

    float update(float setpoint, float measurement, float dt);
    void reset();

    float getPTerm() const { return _pTerm; }
    float getITerm() const { return _iTerm; }
    float getDTerm() const { return _dTerm; }

private:
    float _kp = 0.0f;
    float _ki = 0.0f;
    float _kd = 0.0f;

    float _outMin = -400.0f;
    float _outMax =  400.0f;
    float _iLimit =  150.0f;

    float _integrator      = 0.0f;
    float _lastMeasurement = 0.0f;
    float _dFiltered       = 0.0f;
    float _dFilterRc       = 0.0f; // Hằng số thời gian RC = 1 / (2*pi*f_c)
    bool  _firstUpdate     = true;

    float _pTerm = 0.0f;
    float _iTerm = 0.0f;
    float _dTerm = 0.0f;
};
