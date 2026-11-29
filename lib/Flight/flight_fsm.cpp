// =============================================================================
// flight_fsm.cpp — Hiện thực Flight State Machine
// =============================================================================

#include "flight_fsm.h"
#include "logger.h"
#include <string.h>
#include <math.h>

FlightFSM::FlightFSM() : _state(FlightState::INIT) {
    _failsafeReason[0] = '\0';
}

void FlightFSM::begin() {
    _state = FlightState::DISARMED;
    LOG_INFO("FlightFSM", "Flight FSM khoi tao: Trang thai DISARMED");
}

bool FlightFSM::requestArm(float throttleUs, float rollAngle, float pitchAngle,
                           bool heartbeatAlive, ArmError& error) {
    if (_state == FlightState::FAILSAFE) {
        error = ArmError::NO_HEARTBEAT;
        return false;
    }

    if (_state == FlightState::ARMED) {
        error = ArmError::NONE;
        return true;
    }

    // --- PRE-ARM SAFETY CHECKS ---
    // 1. Kiểm tra kết nối điều khiển
    if (!heartbeatAlive) {
        error = ArmError::NO_HEARTBEAT;
        LOG_WARN("FlightFSM", "Tu choi ARM: Mat tin hieu dieu khien tu dien thoai!");
        return false;
    }

    // 2. Kiểm tra cần ga ở vị trí 0
    if (throttleUs > MAX_PREARM_THROTTLE) {
        error = ArmError::THROTTLE_NOT_ZERO;
        LOG_WARNF("FlightFSM", "Tu choi ARM: Can ga chua ve 0 (Hien tai: %.0f us)!", throttleUs);
        return false;
    }

    // 3. Kiểm tra drone nằm phẳng
    if (fabsf(rollAngle) > MAX_PREARM_TILT_DEG || fabsf(pitchAngle) > MAX_PREARM_TILT_DEG) {
        error = ArmError::TILTED_TOO_MUCH;
        LOG_WARNF("FlightFSM", "Tu choi ARM: Drone dang nghieng qua muc (Roll: %.1f, Pitch: %.1f)!",
                  rollAngle, pitchAngle);
        return false;
    }

    // Vượt qua toàn bộ kiểm tra an toàn -> Chuyển sang ARMED
    _state = FlightState::ARMED;
    error = ArmError::NONE;
    LOG_INFO("FlightFSM", ">>> PRE-ARM CHECKS PASSED: MAY BAY DA DUOC ARM! <<<");
    return true;
}

void FlightFSM::disarm() {
    if (_state == FlightState::ARMED) {
        _state = FlightState::DISARMED;
        LOG_INFO("FlightFSM", "May bay da DISARM.");
    }
}

void FlightFSM::triggerFailsafe(const char* reason) {
    _state = FlightState::FAILSAFE;
    strncpy(_failsafeReason, reason ? reason : "Unknown Failsafe", sizeof(_failsafeReason) - 1);
    _failsafeReason[sizeof(_failsafeReason) - 1] = '\0';
    LOG_ERRORF("FlightFSM", "!!! KICH HOAT FAILSAFE KHAN CAP: %s !!!", _failsafeReason);
}

void FlightFSM::resetFailsafe() {
    if (_state == FlightState::FAILSAFE) {
        _state = FlightState::DISARMED;
        _failsafeReason[0] = '\0';
        LOG_INFO("FlightFSM", "Da reset Failsafe ve DISARMED.");
    }
}

FlightState FlightFSM::getState() const {
    return _state;
}

bool FlightFSM::isArmed() const {
    return _state == FlightState::ARMED;
}

const char* FlightFSM::getStateName() const {
    switch (_state) {
        case FlightState::INIT:     return "INIT";
        case FlightState::DISARMED: return "DISARMED";
        case FlightState::ARMED:    return "ARMED";
        case FlightState::FAILSAFE: return "FAILSAFE";
        default:                    return "UNKNOWN";
    }
}

const char* FlightFSM::getFailsafeReason() const {
    return _failsafeReason;
}

const char* FlightFSM::getArmErrorReason(ArmError err) {
    switch (err) {
        case ArmError::NONE:              return "Hop le";
        case ArmError::THROTTLE_NOT_ZERO: return "Can ga chua ha ve muc 0!";
        case ArmError::TILTED_TOO_MUCH:   return "Drone dang bi nghieng qua 15 do tren mat dat!";
        case ArmError::NO_HEARTBEAT:      return "Chua co ket noi Wi-Fi voi dien thoai!";
        default:                          return "Loi khong xac dinh";
    }
}
