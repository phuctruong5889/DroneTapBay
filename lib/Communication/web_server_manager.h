#pragma once
// =============================================================================
// web_server_manager.h — Module Communication: WebServer & WebSocket Binary
//
// Tối ưu độ trễ cho trình duyệt điện thoại (iOS Safari PWA / Android Chrome):
//   - Bật TCP_NODELAY (tắt Nagle) ngay khi client WebSocket kết nối
//   - Nhận lệnh bay dạng WebSocket Binary ArrayBuffer cố định 12 bytes @ 50Hz
//     (không parse JSON, Zero-Heap, có kiểm tra XOR checksum & seq)
//   - Giữ kênh JSON nhẹ cho các lệnh tần suất thấp (Ping RTT, Đọc/Lưu/Reset PID)
//   - Phát Telemetry 10Hz bằng buffer tĩnh Zero-Heap
//   - Đồng bộ an toàn Core 0 (AsyncTCP) <-> Core 1 (FlightControl) bằng Spinlock
// =============================================================================

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <ArduinoJson.h>
#include "config.h"
#include "cascaded_pid.h"

// Gói điều khiển nhị phân cố định 12 bytes (Web UI -> ESP32 @ 50Hz)
static constexpr uint8_t WS_BIN_MAGIC      = 0xA5;
static constexpr uint8_t WS_FLAG_ARM       = 0x01;
static constexpr uint8_t WS_FLAG_ESTOP     = 0x02;
static constexpr uint8_t WS_FLAG_MODE_ACRO = 0x04;

#pragma pack(push, 1)
struct WsBinaryCtrlPacket {
    uint8_t  magic;      // 0xA5
    uint8_t  seq;        // 0..255 rolling sequence
    uint16_t throttle;   // 1000..2000 us (Little-Endian)
    int16_t  roll_x10;   // -350..+350 (-35.0..+35.0 deg)
    int16_t  pitch_x10;  // -350..+350 (-35.0..+35.0 deg)
    int16_t  yaw_x10;    // -2000..+2000 (-200.0..+200.0 deg/s)
    uint8_t  flags;      // WS_FLAG_*
    uint8_t  checksum;   // XOR của 11 byte đầu (0..10)
};
#pragma pack(pop)
static_assert(sizeof(WsBinaryCtrlPacket) == 12, "WsBinaryCtrlPacket must be 12 bytes");

// Dữ liệu đo đạc gửi về điện thoại (Telemetry)
struct TelemetryData {
    float       roll;
    float       pitch;
    float       yaw;
    uint16_t    m1;
    uint16_t    m2;
    uint16_t    m3;
    uint16_t    m4;
    bool        armed;
    const char* state;
    const char* message;

    TelemetryData()
        : roll(0), pitch(0), yaw(0),
          m1(1000), m2(1000), m3(1000), m4(1000),
          armed(false), state("DISARMED"), message("") {}
};

// Lệnh điều khiển từ phi công (Web UI)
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

class WebServerManager {
public:
    WebServerManager();

    bool begin();
    void update();

    void getCommand(PilotCommand& cmd);
    void sendTelemetry(const TelemetryData& telem);

    void setActivePidParams(const PidTuningParams& params);
    void sendPidParams(const PidTuningParams& params);
    bool consumePidUpdate(PidTuningParams& outParams);
    bool consumePidReset();

    bool isClientConnected() const;
    bool isHeartbeatAlive(uint32_t timeoutMs = FAILSAFE_TIMEOUT_MS) const;

private:
    void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                   AwsEventType type, void* arg, uint8_t* data, size_t len);
    void handleBinaryControl(const uint8_t* data, size_t len);
    void handleTextMessage(AsyncWebSocketClient* client, uint8_t* data, size_t len);
    static void formatPidJson(const PidTuningParams& params, char* buf, size_t bufSize);

    AsyncWebServer       _server;
    AsyncWebSocket       _ws;

    PilotCommand         _currentCmd;
    PidTuningParams      _activePid;
    PidTuningParams      _pendingPid;
    bool                 _hasPendingPidUpdate;
    bool                 _hasPendingPidReset;
    mutable portMUX_TYPE _mux;

    uint32_t             _lastTelemSendMs;
};
