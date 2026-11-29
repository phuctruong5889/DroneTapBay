#pragma once
// =============================================================================
// udp_control_manager.h — Module Communication: Kênh điều khiển UDP Binary
//
// Thay thế hoàn toàn WebServer/WebSocket/JSON bằng AsyncUDP Binary:
//   - Không Head-of-Line Blocking của TCP, không phân mảnh Heap
//   - Nhận lệnh bay 14 bytes @ 50Hz (kèm kiểm tra CRC-8 & chống gói đến muộn)
//   - Gửi Telemetry 24 bytes @ 10Hz trực tiếp về IP:Port của App iOS
//   - Hỗ trợ Ping/Pong đo độ trễ RTT thực tế & đọc/lưu/reset PID qua UDP
//   - Đồng bộ an toàn Core 0 (AsyncUDP) <-> Core 1 (FlightControl) bằng Spinlock
// =============================================================================

#include <Arduino.h>
#include <AsyncUDP.h>
#include "config.h"
#include "cascaded_pid.h"
#include "udp_protocol.h"

// Dữ liệu đo đạc gửi về App iOS (Telemetry)
struct TelemetryData {
    float       roll;
    float       pitch;
    float       yaw;
    uint16_t    m1;
    uint16_t    m2;
    uint16_t    m3;
    uint16_t    m4;
    uint16_t    loopUs;
    uint8_t     stateCode;
    bool        armed;
    bool        imuHealthy;
    bool        heartbeatAlive;
    uint8_t     msgCode;

    TelemetryData()
        : roll(0), pitch(0), yaw(0),
          m1(1000), m2(1000), m3(1000), m4(1000),
          loopUs(0), stateCode(1),
          armed(false), imuHealthy(true), heartbeatAlive(false),
          msgCode(MSG_READY) {}
};

// Lệnh điều khiển từ phi công (App iOS UDP)
struct PilotCommand {
    FlightSetpoint setpoint;
    bool           armed;
    bool           emergencyStop;
    ControlMode    mode;
    uint32_t       lastPacketMs;

    PilotCommand()
        : setpoint(0.0f, 0.0f, 0.0f, 1000.0f),
          armed(false),
          emergencyStop(false),
          mode(ControlMode::STABILIZE),
          lastPacketMs(0) {}
};

class UdpControlManager {
public:
    UdpControlManager();

    // Khởi tạo listener AsyncUDP tại cổng UDP_CONTROL_PORT (4210)
    bool begin();

    // Kiểm tra timeout client định kỳ (gọi trong CommsTask Core 0)
    void update();

    // Lấy lệnh điều khiển mới nhất (Thread-safe)
    void getCommand(PilotCommand& cmd);

    // Gửi Telemetry nhị phân 24 bytes về App iOS (10Hz, Non-blocking)
    void sendTelemetry(const TelemetryData& telem);

    // Đồng bộ & trao đổi tham số PID qua UDP (Thread-safe)
    void setActivePidParams(const PidTuningParams& params);
    void sendPidParams(const PidTuningParams& params);
    bool consumePidUpdate(PidTuningParams& outParams);
    bool consumePidReset();

    // Kiểm tra có App iOS đang hoạt động không
    bool isClientConnected() const;

    // Kiểm tra nhịp tim điều khiển có còn sống không (Thread-safe)
    bool isHeartbeatAlive(uint32_t timeoutMs = FAILSAFE_TIMEOUT_MS) const;

private:
    void onPacket(AsyncUDPPacket& packet);
    void sendPidPacketTo(const IPAddress& ip, uint16_t port, const PidTuningParams& params);

    AsyncUDP             _udp;
    IPAddress            _clientIp;
    uint16_t             _clientPort;
    bool                 _hasClient;
    uint8_t              _lastCtrlSeq;
    bool                 _hasCtrlSeq;

    PilotCommand         _currentCmd;
    PidTuningParams      _activePid;
    PidTuningParams      _pendingPid;
    bool                 _hasPendingPidUpdate;
    bool                 _hasPendingPidReset;
    mutable portMUX_TYPE _mux;

    uint32_t             _lastTelemSendMs;
};
