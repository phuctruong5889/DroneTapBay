#pragma once
// =============================================================================
// flight_fsm.h — Module Flight: Máy trạng thái chuyến bay (Flight State Machine)
//
// Trách nhiệm:
//   - Quản lý các trạng thái hoạt động: INIT, DISARMED, ARMED, FAILSAFE
//   - Thực hiện quy trình kiểm tra an toàn trước khi ARM (Pre-arm Safety Checks):
//       1. Cần ga phải ở mức thấp nhất (Throttle <= 1050 µs)
//       2. Drone phải nằm phẳng (Góc nghiêng Roll/Pitch < 15°)
//       3. Đường truyền điều khiển Wi-Fi/WebSocket còn sống (Heartbeat alive)
// =============================================================================

#include <Arduino.h>

// Các trạng thái của máy bay
enum class FlightState : uint8_t {
    INIT = 0,           // Đang khởi động & hiệu chuẩn cảm biến
    DISARMED = 1,       // Động cơ khóa an toàn (1000 µs), chờ lệnh ARM
    ARMED = 2,          // Đã mở khóa động cơ, sẵn sàng bay
    FAILSAFE = 3        // Sự cố khẩn cấp (Mất sóng, lật góc), ngắt toàn bộ động cơ
};

// Lý do từ chối lệnh ARM
enum class ArmError : uint8_t {
    NONE = 0,
    THROTTLE_NOT_ZERO,  // Cần ga chưa hạ về 0
    TILTED_TOO_MUCH,    // Drone đang bị nghiêng quá 15 độ
    NO_HEARTBEAT        // Mất tín hiệu điều khiển từ điện thoại
};

class FlightFSM {
public:
    FlightFSM();

    void begin();

    // Yêu cầu ARM máy bay kèm kiểm tra điều kiện an toàn
    bool requestArm(float throttleUs, float rollAngle, float pitchAngle, bool heartbeatAlive, ArmError& error);

    // Lệnh DISARM máy bay
    void disarm();

    // Kích hoạt trạng thái FAILSAFE khẩn cấp
    void triggerFailsafe(const char* reason);

    // Xóa cờ Failsafe và quay về trạng thái DISARMED
    void resetFailsafe();

    // Lấy trạng thái hiện tại
    FlightState getState() const;
    bool isArmed() const;
    const char* getStateName() const;
    const char* getFailsafeReason() const;
    static const char* getArmErrorReason(ArmError err);

private:
    FlightState _state;
    char _failsafeReason[64];
    static constexpr float MAX_PREARM_TILT_DEG = 15.0f; // Góc nghiêng tối đa cho phép ARM
    static constexpr float MAX_PREARM_THROTTLE = 1060.0f; // Ngưỡng ga an toàn
};
