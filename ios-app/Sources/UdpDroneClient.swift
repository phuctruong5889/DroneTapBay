import Foundation
import Combine
import Network
import UIKit

// =============================================================================
// UdpDroneClient.swift — Kênh UDP độ trễ thấp dùng Network.framework (NWConnection)
//   - Gửi PKT_CTRL (14 bytes) đúng chu kỳ 50Hz (20ms) trên hàng đợi .userInteractive
//   - Đo độ trễ RTT thực tế (ms) mỗi 1 giây qua PKT_PING/PKT_PONG
//   - Nhận Telemetry (24 bytes) & đồng bộ tham số PID
// =============================================================================

final class UdpDroneClient: ObservableObject {
    // Trạng thái điều khiển hiện tại (do UI cập nhật)
    @Published var throttle: Float = 1000.0   // 1000..2000 us
    @Published var rollDeg: Float = 0.0       // -30..+30 deg
    @Published var pitchDeg: Float = 0.0      // -30..+30 deg
    @Published var yawDps: Float = 0.0        // -180..+180 deg/s
    @Published var armRequested: Bool = false
    @Published var emergencyStop: Bool = false
    @Published var acroMode: Bool = false

    // Dữ liệu phản hồi từ ESP32
    @Published var telemetry = DroneTelemetry()
    @Published var pidParams = PidParams()
    @Published var isConnected: Bool = false
    @Published var rttMs: Int? = nil

    private let queue = DispatchQueue(label: "com.dronetapbay.udp", qos: .userInteractive)
    private var connection: NWConnection?
    private var ctrlTimer: DispatchSourceTimer?
    private var pingTimer: DispatchSourceTimer?

    // Bản sao thread-safe dùng trên `queue` (tránh trùng tên backing storage `_` của @Published)
    private let lock = NSLock()
    private var txThrottle: Float = 1000.0
    private var txRollDeg: Float = 0.0
    private var txPitchDeg: Float = 0.0
    private var txYawDps: Float = 0.0
    private var txArmRequested: Bool = false
    private var txEmergencyStop: Bool = false
    private var txAcroMode: Bool = false

    private var seq: UInt8 = 0
    private var lastRxTime: Date = .distantPast
    private let bootTime = Date()

    init() {
        start()
    }

    deinit {
        stop()
    }

    func start() {
        stop()

        let params = NWParameters.udp
        params.requiredInterfaceType = .wifi
        params.serviceClass = .interactiveVoice // Ưu tiên QoS Wi-Fi WMM độ trễ thấp nhất

        let host = NWEndpoint.Host(UdpProto.host)
        let port = NWEndpoint.Port(rawValue: UdpProto.port)!
        let conn = NWConnection(host: host, port: port, using: params)
        self.connection = conn

        conn.stateUpdateHandler = { [weak self] state in
            if case .failed = state {
                DispatchQueue.main.async { self?.isConnected = false }
            }
        }
        conn.start(queue: queue)
        receiveLoop(conn)

        // 50Hz Control Loop (20ms)
        let cTimer = DispatchSource.makeTimerSource(queue: queue)
        cTimer.schedule(deadline: .now(), repeating: .milliseconds(20), leeway: .milliseconds(2))
        cTimer.setEventHandler { [weak self] in
            self?.sendControlPacket()
        }
        cTimer.resume()
        self.ctrlTimer = cTimer

        // 1Hz Ping & Connection Watchdog
        let pTimer = DispatchSource.makeTimerSource(queue: queue)
        pTimer.schedule(deadline: .now() + .milliseconds(300), repeating: .seconds(1))
        pTimer.setEventHandler { [weak self] in
            self?.sendPingAndCheckLink()
        }
        pTimer.resume()
        self.pingTimer = pTimer
    }

    func stop() {
        ctrlTimer?.cancel()
        ctrlTimer = nil
        pingTimer?.cancel()
        pingTimer = nil
        connection?.cancel()
        connection = nil
    }

    // Cập nhật từ Joystick (gọi ở tốc độ cảm ứng 60-120Hz, an toàn lock)
    func updateLeftStick(throttleUs: Float, yawRate: Float) {
        lock.lock()
        txThrottle = throttleUs
        txYawDps = yawRate
        lock.unlock()
        DispatchQueue.main.async {
            self.throttle = throttleUs
            self.yawDps = yawRate
        }
    }

    func updateRightStick(roll: Float, pitch: Float) {
        lock.lock()
        txRollDeg = roll
        txPitchDeg = pitch
        lock.unlock()
        DispatchQueue.main.async {
            self.rollDeg = roll
            self.pitchDeg = pitch
        }
    }

    func toggleArm() {
        let next = !armRequested
        lock.lock()
        txArmRequested = next
        if next { txEmergencyStop = false }
        lock.unlock()
        armRequested = next
        if next { emergencyStop = false }
        UIImpactFeedbackGenerator(style: .medium).impactOccurred()
        queue.async { [weak self] in self?.sendControlPacket() }
    }

    func triggerEmergencyStop() {
        lock.lock()
        txEmergencyStop = true
        txArmRequested = false
        txThrottle = 1000.0
        txRollDeg = 0.0
        txPitchDeg = 0.0
        txYawDps = 0.0
        lock.unlock()

        emergencyStop = true
        armRequested = false
        throttle = 1000.0
        rollDeg = 0.0
        pitchDeg = 0.0
        yawDps = 0.0

        UINotificationFeedbackGenerator().notificationOccurred(.error)
        // Gửi 3 lần liên tiếp để chắc chắn gói E-STOP tới ESP32 ngay lập tức
        queue.async { [weak self] in
            self?.sendControlPacket()
            self?.sendControlPacket()
            self?.sendControlPacket()
        }
    }

    func clearEmergencyStop() {
        lock.lock()
        txEmergencyStop = false
        lock.unlock()
        emergencyStop = false
    }

    func toggleMode() {
        let next = !acroMode
        lock.lock()
        txAcroMode = next
        lock.unlock()
        acroMode = next
        UIImpactFeedbackGenerator(style: .light).impactOccurred()
    }

    func requestPid() {
        let pkt = UdpProto.encodeSimple(type: UdpProto.pktGetPid)
        sendRaw(pkt)
    }

    func savePid(_ params: PidParams) {
        let pkt = UdpProto.encodeSetPid(params)
        sendRaw(pkt)
    }

    func resetPid() {
        let pkt = UdpProto.encodeSimple(type: UdpProto.pktResetPid)
        sendRaw(pkt)
    }

    // MARK: - Private Network I/O

    private func sendControlPacket() {
        lock.lock()
        let th = txThrottle
        let ro = txRollDeg
        let pi = txPitchDeg
        let ya = txYawDps
        let ar = txArmRequested
        let em = txEmergencyStop
        let ac = txAcroMode
        lock.unlock()

        seq &+= 1
        let data = UdpProto.encodeCtrl(
            seq: seq,
            throttle: UInt16(clamping: Int(th.rounded())),
            rollDeg: ro,
            pitchDeg: pi,
            yawDps: ya,
            armed: ar,
            emergencyStop: em,
            acroMode: ac
        )
        sendRaw(data)
    }

    private func sendPingAndCheckLink() {
        let nowMs = UInt32(Date().timeIntervalSince(bootTime) * 1000.0)
        sendRaw(UdpProto.encodePing(timestampMs: nowMs))

        let alive = Date().timeIntervalSince(lastRxTime) < 1.5
        DispatchQueue.main.async { [weak self] in
            self?.isConnected = alive
            if !alive { self?.rttMs = nil }
        }
    }

    private func sendRaw(_ data: Data) {
        connection?.send(content: data, completion: .idempotent)
    }

    private func receiveLoop(_ conn: NWConnection) {
        conn.receiveMessage { [weak self] content, _, _, error in
            guard let self = self else { return }
            if let data = content, !data.isEmpty {
                self.handleIncoming(data)
            }
            if error == nil {
                self.receiveLoop(conn)
            }
        }
    }

    private func handleIncoming(_ data: Data) {
        guard data.count >= 4 else { return }
        lastRxTime = Date()
        let type = data[2]

        switch type {
        case UdpProto.pktTelem:
            if let telem = UdpProto.decodeTelem(data) {
                DispatchQueue.main.async { [weak self] in
                    self?.telemetry = telem
                    self?.isConnected = true
                }
            }

        case UdpProto.pktPong:
            if let echoedMs = UdpProto.decodePong(data) {
                let nowMs = UInt32(Date().timeIntervalSince(bootTime) * 1000.0)
                let rtt = nowMs >= echoedMs ? Int(nowMs - echoedMs) : 0
                DispatchQueue.main.async { [weak self] in
                    self?.rttMs = rtt
                    self?.isConnected = true
                }
            }

        case UdpProto.pktPidData:
            if let pid = UdpProto.decodePid(data) {
                DispatchQueue.main.async { [weak self] in
                    self?.pidParams = pid
                }
            }

        default:
            break
        }
    }
}
