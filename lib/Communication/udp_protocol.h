#pragma once
// =============================================================================
// udp_protocol.h — Giao thức nhị phân UDP (Binary Protocol v1) cho DroneTapBay
//
// Tối ưu độ trễ cho App iOS ↔ ESP32 (Little-Endian, Zero-Heap, CRC-8/SMBUS):
//   - PKT_CTRL      (0x01, 14 bytes): App -> ESP32 (50Hz)
//   - PKT_TELEM     (0x02, 24 bytes): ESP32 -> App (10Hz)
//   - PKT_PING      (0x03,  9 bytes): App -> ESP32 (đo RTT ms)
//   - PKT_PONG      (0x04,  9 bytes): ESP32 -> App (phản hồi RTT)
//   - PKT_GET_PID   (0x05,  4 bytes): App -> ESP32 (đọc PID từ ESP32)
//   - PKT_PID_DATA  (0x06, 45 bytes): ESP32 -> App (trả về bộ PID hiện tại)
//   - PKT_SET_PID   (0x07, 45 bytes): App -> ESP32 (lưu PID mới vào Flash)
//   - PKT_RESET_PID (0x08,  4 bytes): App -> ESP32 (khôi phục PID mặc định)
// =============================================================================

#include <stdint.h>
#include <stddef.h>

static constexpr uint8_t UDP_MAGIC_0 = 0x44; // 'D'
static constexpr uint8_t UDP_MAGIC_1 = 0x54; // 'T'

enum UdpPacketType : uint8_t {
    PKT_CTRL      = 0x01,
    PKT_TELEM     = 0x02,
    PKT_PING      = 0x03,
    PKT_PONG      = 0x04,
    PKT_GET_PID   = 0x05,
    PKT_PID_DATA  = 0x06,
    PKT_SET_PID   = 0x07,
    PKT_RESET_PID = 0x08
};

// Bitmask cho flags trong PKT_CTRL
static constexpr uint8_t CTRL_FLAG_ARM       = 0x01;
static constexpr uint8_t CTRL_FLAG_ESTOP     = 0x02;
static constexpr uint8_t CTRL_FLAG_MODE_ACRO = 0x04;

// Bitmask cho flags trong PKT_TELEM
static constexpr uint8_t TELEM_FLAG_ARMED    = 0x01;
static constexpr uint8_t TELEM_FLAG_IMU_OK   = 0x02;
static constexpr uint8_t TELEM_FLAG_HB_OK    = 0x04;

// Mã trạng thái thông báo gọn (1 byte) gửi trong Telemetry
enum TelemMsgCode : uint8_t {
    MSG_READY            = 0,
    MSG_ARMED_OK         = 1,
    MSG_DISARMED         = 2,
    MSG_PID_SAVED        = 3,
    MSG_PID_RESET        = 4,
    MSG_ERR_DISARM_FIRST = 5,
    MSG_ERR_THROTTLE     = 6,
    MSG_ERR_TILT         = 7,
    MSG_ERR_NO_SIGNAL    = 8,
    MSG_ERR_IMU          = 9,
    MSG_FS_SIGNAL_LOST   = 10,
    MSG_FS_CRASH_ANGLE   = 11,
    MSG_FS_ESTOP         = 12,
    MSG_FS_IMU_FAIL      = 13
};

#pragma pack(push, 1)

// 14 bytes: App -> ESP32 (50Hz)
struct UdpCtrlPacket {
    uint8_t  magic0;
    uint8_t  magic1;
    uint8_t  type;       // PKT_CTRL
    uint8_t  seq;        // 0..255 rolling sequence
    uint16_t throttle;   // 1000..2000 us
    int16_t  roll_x10;   // -350..+350 (-35.0..+35.0 deg)
    int16_t  pitch_x10;  // -350..+350 (-35.0..+35.0 deg)
    int16_t  yaw_x10;    // -2000..+2000 (-200.0..+200.0 deg/s)
    uint8_t  flags;      // CTRL_FLAG_*
    uint8_t  crc8;
};

// 24 bytes: ESP32 -> App (10Hz)
struct UdpTelemPacket {
    uint8_t  magic0;
    uint8_t  magic1;
    uint8_t  type;       // PKT_TELEM
    uint8_t  stateCode;  // 0=INIT, 1=DISARMED, 2=ARMED, 3=FAILSAFE
    int16_t  roll_x10;
    int16_t  pitch_x10;
    int16_t  yaw_x10;
    uint16_t m1;
    uint16_t m2;
    uint16_t m3;
    uint16_t m4;
    uint16_t loopUs;
    uint8_t  flags;      // TELEM_FLAG_*
    uint8_t  msgCode;    // TelemMsgCode
    uint8_t  lastCtrlSeq;
    uint8_t  crc8;
};

// 9 bytes: Ping / Pong đo độ trễ RTT (ms)
struct UdpPingPacket {
    uint8_t  magic0;
    uint8_t  magic1;
    uint8_t  type;       // PKT_PING or PKT_PONG
    uint8_t  reserved;
    uint32_t timestampMs;
    uint8_t  crc8;
};

// 4 bytes: Lệnh ngắn không payload (PKT_GET_PID / PKT_RESET_PID)
struct UdpSimplePacket {
    uint8_t magic0;
    uint8_t magic1;
    uint8_t type;
    uint8_t crc8;
};

// 45 bytes: Đồng bộ 10 tham số PID (PKT_PID_DATA / PKT_SET_PID)
struct UdpPidPacket {
    uint8_t magic0;
    uint8_t magic1;
    uint8_t type;        // PKT_PID_DATA (0x06) or PKT_SET_PID (0x07)
    uint8_t reserved;
    float   angleKpRoll;
    float   angleKpPitch;
    float   rateKpRoll;
    float   rateKiRoll;
    float   rateKdRoll;
    float   rateKpPitch;
    float   rateKiPitch;
    float   rateKdPitch;
    float   rateKpYaw;
    float   rateKiYaw;
    uint8_t crc8;
};

#pragma pack(pop)

static_assert(sizeof(UdpCtrlPacket)   == 14, "UdpCtrlPacket must be 14 bytes");
static_assert(sizeof(UdpTelemPacket)  == 24, "UdpTelemPacket must be 24 bytes");
static_assert(sizeof(UdpPingPacket)   ==  9, "UdpPingPacket must be 9 bytes");
static_assert(sizeof(UdpSimplePacket) ==  4, "UdpSimplePacket must be 4 bytes");
static_assert(sizeof(UdpPidPacket)    == 45, "UdpPidPacket must be 45 bytes");

// CRC-8/SMBUS (poly 0x07, init 0x00) — đồng nhất giữa C++ (ESP32) và Swift (iOS)
inline uint8_t udpCalcCrc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0x00;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}
