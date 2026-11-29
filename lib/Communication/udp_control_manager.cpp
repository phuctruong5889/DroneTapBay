// =============================================================================
// udp_control_manager.cpp — Hiện thực kênh điều khiển UDP Binary độ trễ thấp
// =============================================================================

#include "udp_control_manager.h"
#include "logger.h"
#include <string.h>

UdpControlManager::UdpControlManager()
    : _clientIp(0, 0, 0, 0),
      _clientPort(0),
      _hasClient(false),
      _lastCtrlSeq(0),
      _hasCtrlSeq(false),
      _activePid(CascadedPID::getDefaultGains()),
      _pendingPid(CascadedPID::getDefaultGains()),
      _hasPendingPidUpdate(false),
      _hasPendingPidReset(false),
      _mux(portMUX_INITIALIZER_UNLOCKED),
      _lastTelemSendMs(0) {}

bool UdpControlManager::begin() {
    LOG_INFOF("UdpCtrl", "Dang khoi tao AsyncUDP Binary tai cong %u...", UDP_CONTROL_PORT);

    if (!_udp.listen(UDP_CONTROL_PORT)) {
        LOG_ERROR("UdpCtrl", "Khong the mo cong UDP!");
        return false;
    }

    _udp.onPacket([this](AsyncUDPPacket packet) {
        this->onPacket(packet);
    });

    LOG_INFOF("UdpCtrl", "UDP Binary san sang tai %s:%u (CTRL=14B, TELEM=24B)",
              WIFI_AP_IP, UDP_CONTROL_PORT);
    return true;
}

void UdpControlManager::update() {
    // Nếu quá 2 giây không nhận được bất kỳ gói điều khiển nào, đánh dấu mất client
    uint32_t lastMs = 0;
    bool hasCli = false;
    portENTER_CRITICAL(&_mux);
    lastMs = _currentCmd.lastPacketMs;
    hasCli = _hasClient;
    portEXIT_CRITICAL(&_mux);

    if (hasCli && lastMs != 0 && (millis() - lastMs) > 2000) {
        portENTER_CRITICAL(&_mux);
        _hasClient   = false;
        _hasCtrlSeq  = false;
        _currentCmd.armed                 = false;
        _currentCmd.emergencyStop         = false;
        _currentCmd.setpoint.throttle     = (float)ESC_PULSE_MIN_US;
        _currentCmd.setpoint.roll_angle   = 0.0f;
        _currentCmd.setpoint.pitch_angle  = 0.0f;
        _currentCmd.setpoint.yaw_rate     = 0.0f;
        portEXIT_CRITICAL(&_mux);
    }
}

void UdpControlManager::onPacket(AsyncUDPPacket& packet) {
    const uint8_t* data = packet.data();
    const size_t   len  = packet.length();

    // Kiểm tra tối thiểu 4 bytes + Magic "DT" + CRC-8
    if (len < 4 || data[0] != UDP_MAGIC_0 || data[1] != UDP_MAGIC_1) {
        return;
    }
    const uint8_t expectedCrc = udpCalcCrc8(data, len - 1);
    if (data[len - 1] != expectedCrc) {
        return;
    }

    const IPAddress remoteIp   = packet.remoteIP();
    const uint16_t  remotePort = packet.remotePort();
    const uint8_t   type       = data[2];

    // Ghi nhận endpoint của App iOS để gửi Telemetry / Pong / PID về đúng cổng
    portENTER_CRITICAL(&_mux);
    _clientIp   = remoteIp;
    _clientPort = remotePort;
    _hasClient  = true;
    portEXIT_CRITICAL(&_mux);

    switch (type) {
        // ---------------------------------------------------------------------
        // 1. Gói điều khiển bay 50Hz (14 bytes)
        // ---------------------------------------------------------------------
        case PKT_CTRL: {
            if (len != sizeof(UdpCtrlPacket)) return;
            UdpCtrlPacket pkt;
            memcpy(&pkt, data, sizeof(UdpCtrlPacket));

            const uint32_t nowMs = millis();

            // Kiểm tra thứ tự gói (bỏ qua gói đến muộn nếu cách nhau < 300ms)
            bool accept = true;
            portENTER_CRITICAL(&_mux);
            if (_hasCtrlSeq && (nowMs - _currentCmd.lastPacketMs) < 300) {
                const int8_t diff = (int8_t)(pkt.seq - _lastCtrlSeq);
                if (diff <= 0) {
                    accept = false;
                }
            }
            if (accept) {
                float th = (float)pkt.throttle;
                float ro = (float)pkt.roll_x10  * 0.1f;
                float pi = (float)pkt.pitch_x10 * 0.1f;
                float ya = (float)pkt.yaw_x10   * 0.1f;

                if (th < 1000.0f) th = 1000.0f;
                if (th > 2000.0f) th = 2000.0f;
                if (ro < -35.0f)  ro = -35.0f;
                if (ro >  35.0f)  ro =  35.0f;
                if (pi < -35.0f)  pi = -35.0f;
                if (pi >  35.0f)  pi =  35.0f;
                if (ya < -200.0f) ya = -200.0f;
                if (ya >  200.0f) ya =  200.0f;

                _lastCtrlSeq                     = pkt.seq;
                _hasCtrlSeq                      = true;
                _currentCmd.setpoint.throttle    = th;
                _currentCmd.setpoint.roll_angle  = ro;
                _currentCmd.setpoint.pitch_angle = pi;
                _currentCmd.setpoint.yaw_rate    = ya;
                _currentCmd.armed                = (pkt.flags & CTRL_FLAG_ARM) != 0;
                _currentCmd.emergencyStop        = (pkt.flags & CTRL_FLAG_ESTOP) != 0;
                _currentCmd.mode                 = (pkt.flags & CTRL_FLAG_MODE_ACRO)
                                                       ? ControlMode::ACRO
                                                       : ControlMode::STABILIZE;
                _currentCmd.lastPacketMs         = nowMs;
            }
            portEXIT_CRITICAL(&_mux);
            break;
        }

        // ---------------------------------------------------------------------
        // 2. Ping đo độ trễ RTT -> trả Pong ngay lập tức
        // ---------------------------------------------------------------------
        case PKT_PING: {
            if (len != sizeof(UdpPingPacket)) return;
            UdpPingPacket pong;
            memcpy(&pong, data, sizeof(UdpPingPacket));
            pong.type = PKT_PONG;
            pong.crc8 = udpCalcCrc8(reinterpret_cast<const uint8_t*>(&pong), sizeof(UdpPingPacket) - 1);
            _udp.writeTo(reinterpret_cast<const uint8_t*>(&pong), sizeof(UdpPingPacket), remoteIp, remotePort);
            break;
        }

        // ---------------------------------------------------------------------
        // 3. Yêu cầu đọc bộ tham số PID hiện tại
        // ---------------------------------------------------------------------
        case PKT_GET_PID: {
            PidTuningParams snap;
            portENTER_CRITICAL(&_mux);
            snap = _activePid;
            portEXIT_CRITICAL(&_mux);
            sendPidPacketTo(remoteIp, remotePort, snap);
            break;
        }

        // ---------------------------------------------------------------------
        // 4. Yêu cầu lưu bộ PID mới (main.cpp chỉ áp dụng khi DISARMED)
        // ---------------------------------------------------------------------
        case PKT_SET_PID: {
            if (len != sizeof(UdpPidPacket)) return;
            UdpPidPacket pkt;
            memcpy(&pkt, data, sizeof(UdpPidPacket));

            PidTuningParams next;
            next.angleKpRoll  = pkt.angleKpRoll;
            next.angleKpPitch = pkt.angleKpPitch;
            next.rateKpRoll   = pkt.rateKpRoll;
            next.rateKiRoll   = pkt.rateKiRoll;
            next.rateKdRoll   = pkt.rateKdRoll;
            next.rateKpPitch  = pkt.rateKpPitch;
            next.rateKiPitch  = pkt.rateKiPitch;
            next.rateKdPitch  = pkt.rateKdPitch;
            next.rateKpYaw    = pkt.rateKpYaw;
            next.rateKiYaw    = pkt.rateKiYaw;
            CascadedPID::clampGains(next);

            portENTER_CRITICAL(&_mux);
            _pendingPid          = next;
            _hasPendingPidUpdate = true;
            portEXIT_CRITICAL(&_mux);
            break;
        }

        // ---------------------------------------------------------------------
        // 5. Yêu cầu khôi phục PID mặc định
        // ---------------------------------------------------------------------
        case PKT_RESET_PID: {
            portENTER_CRITICAL(&_mux);
            _hasPendingPidReset = true;
            portEXIT_CRITICAL(&_mux);
            break;
        }

        default:
            break;
    }
}

void UdpControlManager::getCommand(PilotCommand& cmd) {
    portENTER_CRITICAL(&_mux);
    cmd = _currentCmd;
    portEXIT_CRITICAL(&_mux);
}

void UdpControlManager::sendTelemetry(const TelemetryData& telem) {
    IPAddress ip;
    uint16_t  port = 0;
    bool      hasCli = false;
    uint8_t   lastSeq = 0;

    portENTER_CRITICAL(&_mux);
    hasCli  = _hasClient;
    ip      = _clientIp;
    port    = _clientPort;
    lastSeq = _lastCtrlSeq;
    portEXIT_CRITICAL(&_mux);

    if (!hasCli || port == 0) return;

    const uint32_t nowMs = millis();
    if (nowMs - _lastTelemSendMs < 100) return; // 10Hz
    _lastTelemSendMs = nowMs;

    UdpTelemPacket pkt;
    pkt.magic0      = UDP_MAGIC_0;
    pkt.magic1      = UDP_MAGIC_1;
    pkt.type        = PKT_TELEM;
    pkt.stateCode   = telem.stateCode;
    pkt.roll_x10    = (int16_t)(telem.roll  * 10.0f);
    pkt.pitch_x10   = (int16_t)(telem.pitch * 10.0f);
    pkt.yaw_x10     = (int16_t)(telem.yaw   * 10.0f);
    pkt.m1          = telem.m1;
    pkt.m2          = telem.m2;
    pkt.m3          = telem.m3;
    pkt.m4          = telem.m4;
    pkt.loopUs      = telem.loopUs;
    pkt.flags       = (telem.armed          ? TELEM_FLAG_ARMED  : 0)
                    | (telem.imuHealthy     ? TELEM_FLAG_IMU_OK : 0)
                    | (telem.heartbeatAlive ? TELEM_FLAG_HB_OK  : 0);
    pkt.msgCode     = telem.msgCode;
    pkt.lastCtrlSeq = lastSeq;
    pkt.crc8        = udpCalcCrc8(reinterpret_cast<const uint8_t*>(&pkt), sizeof(UdpTelemPacket) - 1);

    _udp.writeTo(reinterpret_cast<const uint8_t*>(&pkt), sizeof(UdpTelemPacket), ip, port);
}

void UdpControlManager::sendPidPacketTo(const IPAddress& ip, uint16_t port,
                                        const PidTuningParams& params) {
    UdpPidPacket pkt;
    pkt.magic0       = UDP_MAGIC_0;
    pkt.magic1       = UDP_MAGIC_1;
    pkt.type         = PKT_PID_DATA;
    pkt.reserved     = 0;
    pkt.angleKpRoll  = params.angleKpRoll;
    pkt.angleKpPitch = params.angleKpPitch;
    pkt.rateKpRoll   = params.rateKpRoll;
    pkt.rateKiRoll   = params.rateKiRoll;
    pkt.rateKdRoll   = params.rateKdRoll;
    pkt.rateKpPitch  = params.rateKpPitch;
    pkt.rateKiPitch  = params.rateKiPitch;
    pkt.rateKdPitch  = params.rateKdPitch;
    pkt.rateKpYaw    = params.rateKpYaw;
    pkt.rateKiYaw    = params.rateKiYaw;
    pkt.crc8         = udpCalcCrc8(reinterpret_cast<const uint8_t*>(&pkt), sizeof(UdpPidPacket) - 1);

    _udp.writeTo(reinterpret_cast<const uint8_t*>(&pkt), sizeof(UdpPidPacket), ip, port);
}

void UdpControlManager::setActivePidParams(const PidTuningParams& params) {
    portENTER_CRITICAL(&_mux);
    _activePid = params;
    portEXIT_CRITICAL(&_mux);
}

void UdpControlManager::sendPidParams(const PidTuningParams& params) {
    setActivePidParams(params);

    IPAddress ip;
    uint16_t  port = 0;
    bool      hasCli = false;
    portENTER_CRITICAL(&_mux);
    hasCli = _hasClient;
    ip     = _clientIp;
    port   = _clientPort;
    portEXIT_CRITICAL(&_mux);

    if (hasCli && port != 0) {
        sendPidPacketTo(ip, port, params);
    }
}

bool UdpControlManager::consumePidUpdate(PidTuningParams& outParams) {
    bool has = false;
    portENTER_CRITICAL(&_mux);
    if (_hasPendingPidUpdate) {
        outParams            = _pendingPid;
        _hasPendingPidUpdate = false;
        has                  = true;
    }
    portEXIT_CRITICAL(&_mux);
    return has;
}

bool UdpControlManager::consumePidReset() {
    bool has = false;
    portENTER_CRITICAL(&_mux);
    if (_hasPendingPidReset) {
        _hasPendingPidReset = false;
        has                 = true;
    }
    portEXIT_CRITICAL(&_mux);
    return has;
}

bool UdpControlManager::isClientConnected() const {
    bool has = false;
    portENTER_CRITICAL(&_mux);
    has = _hasClient;
    portEXIT_CRITICAL(&_mux);
    return has;
}

bool UdpControlManager::isHeartbeatAlive(uint32_t timeoutMs) const {
    uint32_t lastMs = 0;
    bool     hasCli = false;
    portENTER_CRITICAL(&_mux);
    lastMs = _currentCmd.lastPacketMs;
    hasCli = _hasClient;
    portEXIT_CRITICAL(&_mux);

    if (!hasCli || lastMs == 0) return false;
    return (millis() - lastMs) <= timeoutMs;
}
