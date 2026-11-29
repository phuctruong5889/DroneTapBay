// =============================================================================
// failsafe.cpp — Hiện thực Failsafe Supervisor (Có khóa chống tự RE-ARM)
// =============================================================================

#include "failsafe.h"
#include "logger.h"
#include <math.h>

FailsafeSupervisor::FailsafeSupervisor()
    : _failsafeTriggered(false),
      _failsafeTriggerMs(0) {}

void FailsafeSupervisor::begin() {
    _failsafeTriggered = false;
    _failsafeTriggerMs = 0;
    LOG_INFOF("Failsafe",
              "Failsafe Supervisor san sang (Timeout: %dms, Max Angle: %.0f deg, I2C Err: %d)",
              FAILSAFE_TIMEOUT_MS, FAILSAFE_MAX_ANGLE, FAILSAFE_I2C_MAX_ERRORS);
}

bool FailsafeSupervisor::check(FlightFSM& fsm,
                               const Attitude& att,
                               bool heartbeatAlive,
                               bool emergencyStop,
                               bool pilotArmedRequest,
                               bool imuHealthy) {
    // ---- 1. Nút dừng khẩn cấp (Emergency Stop) ------------------------------
    if (emergencyStop && fsm.isArmed()) {
        fsm.triggerFailsafe("NUT DUNG KHAN CAP (EMERGENCY STOP)");
        _failsafeTriggered = true;
        _failsafeTriggerMs = millis();
        return true;
    }

    // ---- 2. Xử lý khi đang ở trạng thái FAILSAFE hoặc DISARMED --------------
    if (!fsm.isArmed()) {
        if (fsm.getState() == FlightState::FAILSAFE) {
            // CHỈ phục hồi về DISARMED khi thỏa ĐỒNG THỜI 4 điều kiện an toàn:
            //   (a) Đã hiển thị cảnh báo đủ tối thiểu 1.5s để phi công & UI nhận biết
            //   (b) Phi công đã chủ động tắt lệnh ARM (pilotArmedRequest == false)
            //   (c) Không còn nhấn Emergency Stop
            //   (d) Đường truyền (heartbeat) và cảm biến IMU đã hoạt động lại bình thường
            bool latchElapsed = (millis() - _failsafeTriggerMs) >= FAILSAFE_MIN_LATCH_MS;
            if (latchElapsed && !pilotArmedRequest && !emergencyStop &&
                heartbeatAlive && imuHealthy) {
                _failsafeTriggered = false;
                fsm.resetFailsafe();
                return false;
            }
            return true; // Vẫn giữ nguyên trạng thái FAILSAFE
        }

        _failsafeTriggered = false;
        return false;
    }

    // ---- 3. Khi đang ARMED: Giám sát sự cố thời gian thực -------------------

    // 3a. Lỗi cảm biến IMU / đứt dây I2C
    if (!imuHealthy) {
        fsm.triggerFailsafe("MAT KET NOI CAM BIEN IMU (LOI I2C)");
        _failsafeTriggered = true;
        _failsafeTriggerMs = millis();
        return true;
    }

    // 3b. Mất sóng điều khiển từ điện thoại > 500ms
    if (!heartbeatAlive) {
        fsm.triggerFailsafe("MAT TIN HIEU DIEU KHIEN (TIMEOUT > 500ms)");
        _failsafeTriggered = true;
        _failsafeTriggerMs = millis();
        return true;
    }

    // 3c. Lật nghiêng quá 45° (Crash / Tumble Detection)
    if (fabsf(att.roll) > FAILSAFE_MAX_ANGLE || fabsf(att.pitch) > FAILSAFE_MAX_ANGLE) {
        fsm.triggerFailsafe("GOC NGHIENG NGUY HIEM > 45 DO (LAT DRONE)");
        _failsafeTriggered = true;
        _failsafeTriggerMs = millis();
        return true;
    }

    _failsafeTriggered = false;
    return false;
}

bool FailsafeSupervisor::isFailsafeActive() const {
    return _failsafeTriggered;
}
