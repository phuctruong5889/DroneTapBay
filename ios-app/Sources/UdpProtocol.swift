import Foundation

// =============================================================================
// UdpProtocol.swift — Giao thức nhị phân UDP (khớp 1:1 với udp_protocol.h trên ESP32)
// Little-Endian, CRC-8/SMBUS (poly 0x07, init 0x00)
// =============================================================================

enum UdpProto {
    static let host: String = "192.168.4.1"
    static let port: UInt16 = 4210

    static let magic0: UInt8 = 0x44 // 'D'
    static let magic1: UInt8 = 0x54 // 'T'

    static let pktCtrl: UInt8     = 0x01
    static let pktTelem: UInt8    = 0x02
    static let pktPing: UInt8     = 0x03
    static let pktPong: UInt8     = 0x04
    static let pktGetPid: UInt8   = 0x05
    static let pktPidData: UInt8  = 0x06
    static let pktSetPid: UInt8   = 0x07
    static let pktResetPid: UInt8 = 0x08

    static let ctrlFlagArm: UInt8      = 0x01
    static let ctrlFlagEStop: UInt8    = 0x02
    static let ctrlFlagModeAcro: UInt8 = 0x04

    static let telemFlagArmed: UInt8 = 0x01
    static let telemFlagImuOk: UInt8 = 0x02
    static let telemFlagHbOk: UInt8  = 0x04

    static func crc8(_ bytes: [UInt8], count: Int) -> UInt8 {
        var crc: UInt8 = 0x00
        for i in 0..<count {
            crc ^= bytes[i]
            for _ in 0..<8 {
                if (crc & 0x80) != 0 {
                    crc = (crc &<< 1) ^ 0x07
                } else {
                    crc = crc &<< 1
                }
            }
        }
        return crc
    }

    static func verifyPacket(_ data: Data, expectedType: UInt8? = nil) -> Bool {
        guard data.count >= 4 else { return false }
        let bytes = [UInt8](data)
        guard bytes[0] == magic0, bytes[1] == magic1 else { return false }
        if let t = expectedType, bytes[2] != t { return false }
        return bytes[bytes.count - 1] == crc8(bytes, count: bytes.count - 1)
    }

    // 14 bytes: App -> ESP32 (50Hz)
    static func encodeCtrl(
        seq: UInt8,
        throttle: UInt16,
        rollDeg: Float,
        pitchDeg: Float,
        yawDps: Float,
        armed: Bool,
        emergencyStop: Bool,
        acroMode: Bool
    ) -> Data {
        var buf = [UInt8](repeating: 0, count: 14)
        buf[0] = magic0
        buf[1] = magic1
        buf[2] = pktCtrl
        buf[3] = seq

        let th = min(max(throttle, 1000), 2000).littleEndian
        buf[4] = UInt8(th & 0xFF)
        buf[5] = UInt8((th >> 8) & 0xFF)

        let r = Int16(clamping: Int((rollDeg * 10.0).rounded())).littleEndian
        let p = Int16(clamping: Int((pitchDeg * 10.0).rounded())).littleEndian
        let y = Int16(clamping: Int((yawDps * 10.0).rounded())).littleEndian

        buf[6]  = UInt8(bitPattern: Int8(truncatingIfNeeded: r))
        buf[7]  = UInt8(bitPattern: Int8(truncatingIfNeeded: r >> 8))
        buf[8]  = UInt8(bitPattern: Int8(truncatingIfNeeded: p))
        buf[9]  = UInt8(bitPattern: Int8(truncatingIfNeeded: p >> 8))
        buf[10] = UInt8(bitPattern: Int8(truncatingIfNeeded: y))
        buf[11] = UInt8(bitPattern: Int8(truncatingIfNeeded: y >> 8))

        var flags: UInt8 = 0
        if armed { flags |= ctrlFlagArm }
        if emergencyStop { flags |= ctrlFlagEStop }
        if acroMode { flags |= ctrlFlagModeAcro }
        buf[12] = flags
        buf[13] = crc8(buf, count: 13)
        return Data(buf)
    }

    // 9 bytes: App -> ESP32 (1Hz Ping)
    static func encodePing(timestampMs: UInt32) -> Data {
        var buf = [UInt8](repeating: 0, count: 9)
        buf[0] = magic0
        buf[1] = magic1
        buf[2] = pktPing
        buf[3] = 0
        let ts = timestampMs.littleEndian
        buf[4] = UInt8(ts & 0xFF)
        buf[5] = UInt8((ts >> 8) & 0xFF)
        buf[6] = UInt8((ts >> 16) & 0xFF)
        buf[7] = UInt8((ts >> 24) & 0xFF)
        buf[8] = crc8(buf, count: 8)
        return Data(buf)
    }

    // 4 bytes: Simple command (PKT_GET_PID / PKT_RESET_PID)
    static func encodeSimple(type: UInt8) -> Data {
        var buf: [UInt8] = [magic0, magic1, type, 0]
        buf[3] = crc8(buf, count: 3)
        return Data(buf)
    }

    // 45 bytes: App -> ESP32 (PKT_SET_PID)
    static func encodeSetPid(_ pid: PidParams) -> Data {
        var buf = [UInt8](repeating: 0, count: 45)
        buf[0] = magic0
        buf[1] = magic1
        buf[2] = pktSetPid
        buf[3] = 0

        let floats: [Float] = [
            pid.angleKpRoll, pid.angleKpPitch,
            pid.rateKpRoll,  pid.rateKiRoll,  pid.rateKdRoll,
            pid.rateKpPitch, pid.rateKiPitch, pid.rateKdPitch,
            pid.rateKpYaw,   pid.rateKiYaw
        ]
        var offset = 4
        for f in floats {
            let bits = f.bitPattern.littleEndian
            buf[offset]     = UInt8(bits & 0xFF)
            buf[offset + 1] = UInt8((bits >> 8) & 0xFF)
            buf[offset + 2] = UInt8((bits >> 16) & 0xFF)
            buf[offset + 3] = UInt8((bits >> 24) & 0xFF)
            offset += 4
        }
        buf[44] = crc8(buf, count: 44)
        return Data(buf)
    }

    static func decodeTelem(_ data: Data) -> DroneTelemetry? {
        guard data.count == 24, verifyPacket(data, expectedType: pktTelem) else { return nil }
        let b = [UInt8](data)

        func readI16(_ idx: Int) -> Int16 {
            Int16(bitPattern: UInt16(b[idx]) | (UInt16(b[idx + 1]) << 8))
        }
        func readU16(_ idx: Int) -> UInt16 {
            UInt16(b[idx]) | (UInt16(b[idx + 1]) << 8)
        }

        let flags = b[20]
        return DroneTelemetry(
            stateCode: b[3],
            roll: Float(readI16(4)) * 0.1,
            pitch: Float(readI16(6)) * 0.1,
            yaw: Float(readI16(8)) * 0.1,
            m1: readU16(10),
            m2: readU16(12),
            m3: readU16(14),
            m4: readU16(16),
            loopUs: readU16(18),
            armed: (flags & telemFlagArmed) != 0,
            imuHealthy: (flags & telemFlagImuOk) != 0,
            heartbeatAlive: (flags & telemFlagHbOk) != 0,
            msgCode: b[21],
            lastCtrlSeq: b[22]
        )
    }

    static func decodePong(_ data: Data) -> UInt32? {
        guard data.count == 9, verifyPacket(data, expectedType: pktPong) else { return nil }
        let b = [UInt8](data)
        return UInt32(b[4])
            | (UInt32(b[5]) << 8)
            | (UInt32(b[6]) << 16)
            | (UInt32(b[7]) << 24)
    }

    static func decodePid(_ data: Data) -> PidParams? {
        guard data.count == 45, verifyPacket(data, expectedType: pktPidData) else { return nil }
        let b = [UInt8](data)

        func readFloat(_ idx: Int) -> Float {
            let bits = UInt32(b[idx])
                | (UInt32(b[idx + 1]) << 8)
                | (UInt32(b[idx + 2]) << 16)
                | (UInt32(b[idx + 3]) << 24)
            return Float(bitPattern: bits)
        }

        return PidParams(
            angleKpRoll:  readFloat(4),
            angleKpPitch: readFloat(8),
            rateKpRoll:   readFloat(12),
            rateKiRoll:   readFloat(16),
            rateKdRoll:   readFloat(20),
            rateKpPitch:  readFloat(24),
            rateKiPitch:  readFloat(28),
            rateKdPitch:  readFloat(32),
            rateKpYaw:    readFloat(36),
            rateKiYaw:    readFloat(40)
        )
    }
}

struct DroneTelemetry {
    var stateCode: UInt8 = 1
    var roll: Float = 0
    var pitch: Float = 0
    var yaw: Float = 0
    var m1: UInt16 = 1000
    var m2: UInt16 = 1000
    var m3: UInt16 = 1000
    var m4: UInt16 = 1000
    var loopUs: UInt16 = 0
    var armed: Bool = false
    var imuHealthy: Bool = true
    var heartbeatAlive: Bool = false
    var msgCode: UInt8 = 0
    var lastCtrlSeq: UInt8 = 0

    var stateName: String {
        switch stateCode {
        case 0: return "INIT"
        case 1: return "DISARMED"
        case 2: return "ARMED"
        case 3: return "FAILSAFE"
        default: return "UNKNOWN"
        }
    }

    var statusMessage: String {
        switch msgCode {
        case 0:  return "Sẵn sàng"
        case 1:  return "ARMED — Động cơ sẵn sàng"
        case 2:  return "Đã DISARM an toàn"
        case 3:  return "Đã lưu PID mới vào Flash"
        case 4:  return "Đã khôi phục PID mặc định"
        case 5:  return "Hãy DISARM trước khi chỉnh PID!"
        case 6:  return "Từ chối ARM: Cần ga chưa về 0!"
        case 7:  return "Từ chối ARM: Drone nghiêng quá 15°!"
        case 8:  return "Từ chối ARM: Mất tín hiệu điều khiển!"
        case 9:  return "Lỗi cảm biến IMU (kiểm tra dây I2C)!"
        case 10: return "FAILSAFE: Mất sóng điều khiển!"
        case 11: return "FAILSAFE: Drone lật nghiêng > 45°!"
        case 12: return "FAILSAFE: Dừng khẩn cấp (E-STOP)!"
        case 13: return "FAILSAFE: Lỗi cảm biến MPU6050!"
        default: return "Trạng thái #\(msgCode)"
        }
    }
}

struct PidParams: Equatable {
    var angleKpRoll: Float  = 2.5
    var angleKpPitch: Float = 2.5
    var rateKpRoll: Float   = 0.45
    var rateKiRoll: Float   = 0.0
    var rateKdRoll: Float   = 0.012
    var rateKpPitch: Float  = 0.45
    var rateKiPitch: Float  = 0.0
    var rateKdPitch: Float  = 0.012
    var rateKpYaw: Float    = 1.2
    var rateKiYaw: Float    = 0.10
}
