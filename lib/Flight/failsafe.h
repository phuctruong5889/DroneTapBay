#pragma once
// =============================================================================
// failsafe.h — Module Flight: Giám sát an toàn Failsafe đa tầng
//
// Trách nhiệm:
//   - Giám sát nút dừng khẩn cấp (Emergency Stop)
//   - Giám sát cảm biến IMU / bus I2C (Mất dữ liệu liên tiếp -> Failsafe)
//   - Giám sát kết nối tín hiệu (Mất kết nối quá FAILSAFE_TIMEOUT_MS -> Failsafe)
//   - Giám sát góc lật máy bay (Nghiêng quá FAILSAFE_MAX_ANGLE -> Failsafe)
//   - Khóa trạng thái FAILSAFE cho đến khi phi công chủ động tắt ARM và điều kiện an toàn
// =============================================================================

#include <Arduino.h>
#include "config.h"
#include "complementary_filter.h"
#include "flight_fsm.h"

class FailsafeSupervisor {
public:
    FailsafeSupervisor();

    void begin();

    // Kiểm tra an toàn định kỳ trong vòng lặp điều khiển
    // Trả về true nếu vừa kích hoạt hoặc đang duy trì trạng thái FAILSAFE
    bool check(FlightFSM& fsm,
               const Attitude& att,
               bool heartbeatAlive,
               bool emergencyStop,
               bool pilotArmedRequest,
               bool imuHealthy);

    // Kiểm tra hệ thống có đang trong tình trạng Failsafe không
    bool isFailsafeActive() const;

private:
    bool     _failsafeTriggered;
    uint32_t _failsafeTriggerMs;

    // Thời gian giữ cảnh báo FAILSAFE tối thiểu để điện thoại/Serial kịp hiển thị
    static constexpr uint32_t FAILSAFE_MIN_LATCH_MS = 1500;
};
