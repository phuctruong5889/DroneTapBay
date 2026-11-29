// =============================================================================
// pid_controller.cpp — Hiện thực PID Controller tối ưu thời gian thực
// =============================================================================

#include "pid_controller.h"
#include <math.h>

PIDController::PIDController() {
    reset();
}

PIDController::PIDController(float kp, float ki, float kd, float outMin, float outMax, float iLimit)
    : _kp(kp), _ki(ki), _kd(kd), _outMin(outMin), _outMax(outMax), _iLimit(iLimit) {
    reset();
}

void PIDController::setGains(float kp, float ki, float kd) {
    _kp = kp;
    _ki = ki;
    _kd = kd;
}

void PIDController::setOutputLimits(float minVal, float maxVal) {
    _outMin = minVal;
    _outMax = maxVal;
}

void PIDController::setIntegralLimit(float limit) {
    _iLimit = fabsf(limit);
}

void PIDController::setDTermFilterCutoff(float cutoffHz) {
    if (cutoffHz <= 0.0f) {
        _dFilterRc = 0.0f;
        return;
    }
    _dFilterRc = 1.0f / (2.0f * 3.14159265f * cutoffHz);
}

void PIDController::reset() {
    _integrator      = 0.0f;
    _lastMeasurement = 0.0f;
    _dFiltered       = 0.0f;
    _firstUpdate     = true;
    _pTerm           = 0.0f;
    _iTerm           = 0.0f;
    _dTerm           = 0.0f;
}

float PIDController::update(float setpoint, float measurement, float dt) {
    if (dt <= 0.0001f || dt > 0.1f) {
        return _pTerm + _iTerm + _dTerm;
    }

    // 1. Sai số & Khâu tỉ lệ (P)
    const float error = setpoint - measurement;
    _pTerm = _kp * error;

    // 2. Khâu tích phân (I) kèm Anti-windup (bỏ qua nếu Ki == 0)
    if (_ki > 0.0f) {
        _integrator += _ki * error * dt;
        if (_integrator >  _iLimit) _integrator =  _iLimit;
        if (_integrator < -_iLimit) _integrator = -_iLimit;
        _iTerm = _integrator;
    } else {
        _integrator = 0.0f;
        _iTerm      = 0.0f;
    }

    // 3. Khâu vi phân trên giá trị đo (D-on-Measurement) kèm lọc RC theo dt thực (bỏ qua nếu Kd == 0)
    if (_kd > 0.0f) {
        float dRaw = 0.0f;
        if (_firstUpdate) {
            _lastMeasurement = measurement;
            _firstUpdate     = false;
        } else {
            dRaw = -_kd * ((measurement - _lastMeasurement) / dt);
            _lastMeasurement = measurement;
        }

        if (_dFilterRc > 0.0f) {
            const float alpha = dt / (_dFilterRc + dt);
            _dFiltered += alpha * (dRaw - _dFiltered);
        } else {
            _dFiltered = dRaw;
        }
        _dTerm = _dFiltered;
    } else {
        _lastMeasurement = measurement;
        _firstUpdate     = false;
        _dFiltered       = 0.0f;
        _dTerm           = 0.0f;
    }

    // 4. Tổng hợp đầu ra & kẹp biên
    float output = _pTerm + _iTerm + _dTerm;
    if (output > _outMax) output = _outMax;
    if (output < _outMin) output = _outMin;
    return output;
}
