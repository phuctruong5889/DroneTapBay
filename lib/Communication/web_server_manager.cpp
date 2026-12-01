// =============================================================================
// web_server_manager.cpp — WebServer & WebSocket Binary 12B + TCP_NODELAY
// =============================================================================

#include "web_server_manager.h"
#include "web_ui.h"
#include "logger.h"
#include <string.h>

WebServerManager::WebServerManager()
    : _server(WEB_SERVER_PORT),
      _ws(WS_PATH),
      _activePid(CascadedPID::getDefaultGains()),
      _pendingPid(CascadedPID::getDefaultGains()),
      _hasPendingPidUpdate(false),
      _hasPendingPidReset(false),
      _mux(portMUX_INITIALIZER_UNLOCKED),
      _lastTelemSendMs(0) {}

bool WebServerManager::begin() {
    LOG_INFO("WebServer", "Dang khoi tao Web Server & WebSocket Binary (12B + TCP_NODELAY)...");

    auto captiveHandler = [](AsyncWebServerRequest* request) {
        request->redirect("http://192.168.4.1/");
    };
    _server.on("/generate_204",        HTTP_GET, captiveHandler);
    _server.on("/gen_204",             HTTP_GET, captiveHandler);
    _server.on("/hotspot-detect.html", HTTP_GET, captiveHandler);
    _server.on("/connecttest.txt",     HTTP_GET, captiveHandler);
    _server.on("/ncsi.txt",            HTTP_GET, captiveHandler);
    _server.on("/success.txt",         HTTP_GET, captiveHandler);

    _server.on("/ping", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(200, "text/plain", "OK — DroneTapBay ESP32 WS-Binary!");
    });

    _server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        AsyncWebServerResponse* response =
            request->beginResponse_P(200, "text/html", WEB_UI_HTML);
        response->addHeader("Cache-Control", "no-cache, no-store, must-revalidate");
        response->addHeader("Pragma", "no-cache");
        response->addHeader("Expires", "0");
        request->send(response);
    });

    _server.onNotFound([](AsyncWebServerRequest* request) {
        request->redirect("http://192.168.4.1/");
    });

    _ws.onEvent([this](AsyncWebSocket* server, AsyncWebSocketClient* client,
                       AwsEventType type, void* arg, uint8_t* data, size_t len) {
        this->onWsEvent(server, client, type, arg, data, len);
    });
    _server.addHandler(&_ws);
    _server.begin();

    LOG_INFOF("WebServer", "WebServer & WS Binary san sang tai http://%s (ws://%s%s)",
              WIFI_AP_IP, WIFI_AP_IP, WS_PATH);
    return true;
}

void WebServerManager::update() {
    static uint32_t lastCleanup = 0;
    const uint32_t now = millis();
    if (now - lastCleanup >= 1000) {
        lastCleanup = now;
        _ws.cleanupClients();
    }
}

void WebServerManager::onWsEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client,
                                 AwsEventType type, void* arg, uint8_t* data, size_t len) {
    switch (type) {
        case WS_EVT_CONNECT:
            // BẬT TCP_NODELAY (tắt thuật toán Nagle) để đẩy gói 12B & Telemetry đi tức thì
            if (client && client->client()) {
                client->client()->setNoDelay(true);
            }
            LOG_INFOF("WebServer", "Client WS [%u] ket noi tu %s (TCP_NODELAY=ON)",
                      client->id(), client->remoteIP().toString().c_str());
            break;

        case WS_EVT_DISCONNECT:
            LOG_INFOF("WebServer", "Client WS [%u] da ngat ket noi", client->id());
            if (_ws.count() == 0) {
                portENTER_CRITICAL(&_mux);
                _currentCmd.armed                 = false;
                _currentCmd.emergencyStop         = false;
                _currentCmd.setpoint.throttle     = (float)ESC_PULSE_MIN_US;
                _currentCmd.setpoint.roll_angle   = 0.0f;
                _currentCmd.setpoint.pitch_angle  = 0.0f;
                _currentCmd.setpoint.yaw_rate     = 0.0f;
                _currentCmd.lastPacketMs          = 0;
                portEXIT_CRITICAL(&_mux);
            }
            break;

        case WS_EVT_ERROR:
            LOG_WARNF("WebServer", "Client WS [%u] gap loi!", client->id());
            break;

        case WS_EVT_DATA: {
            AwsFrameInfo* info = (AwsFrameInfo*)arg;
            if (info->final && info->index == 0 && info->len == len) {
                if (info->opcode == WS_BINARY) {
                    handleBinaryControl(data, len);
                } else if (info->opcode == WS_TEXT) {
                    handleTextMessage(client, data, len);
                }
            }
            break;
        }

        default:
            break;
    }
}

void WebServerManager::handleBinaryControl(const uint8_t* data, size_t len) {
    // Fast-path Zero-Heap: đúng 12 bytes, Magic 0xA5, kiểm tra XOR checksum
    if (len != sizeof(WsBinaryCtrlPacket) || data[0] != WS_BIN_MAGIC) {
        return;
    }

    uint8_t xsum = 0;
    for (size_t i = 0; i < sizeof(WsBinaryCtrlPacket) - 1; ++i) {
        xsum ^= data[i];
    }
    if (xsum != data[sizeof(WsBinaryCtrlPacket) - 1]) {
        return;
    }

    WsBinaryCtrlPacket pkt;
    memcpy(&pkt, data, sizeof(WsBinaryCtrlPacket));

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

    portENTER_CRITICAL(&_mux);
    _currentCmd.setpoint.throttle    = th;
    _currentCmd.setpoint.roll_angle  = ro;
    _currentCmd.setpoint.pitch_angle = pi;
    _currentCmd.setpoint.yaw_rate    = ya;
    _currentCmd.armed                = (pkt.flags & WS_FLAG_ARM) != 0;
    _currentCmd.emergencyStop        = (pkt.flags & WS_FLAG_ESTOP) != 0;
    _currentCmd.mode                 = (pkt.flags & WS_FLAG_MODE_ACRO)
                                           ? ControlMode::ACRO
                                           : ControlMode::STABILIZE;
    _currentCmd.lastPacketMs         = millis();
    portEXIT_CRITICAL(&_mux);
}

void WebServerManager::handleTextMessage(AsyncWebSocketClient* client, uint8_t* data, size_t len) {
    JsonDocument doc;
    if (deserializeJson(doc, data, len)) return;

    const char* cmd = doc["cmd"] | "";

    if (strcmp(cmd, "ping") == 0) {
        const uint64_t ts = doc["ts"] | 0ULL;
        char pongBuf[64];
        snprintf(pongBuf, sizeof(pongBuf), "{\"type\":\"pong\",\"ts\":%llu}",
                 (unsigned long long)ts);
        client->text(pongBuf);
        return;
    }

    if (strcmp(cmd, "get_pid") == 0) {
        PidTuningParams snapshot;
        portENTER_CRITICAL(&_mux);
        snapshot = _activePid;
        portEXIT_CRITICAL(&_mux);

        char pidBuf[256];
        formatPidJson(snapshot, pidBuf, sizeof(pidBuf));
        client->text(pidBuf);
        return;
    }

    if (strcmp(cmd, "set_pid") == 0) {
        PidTuningParams next;
        portENTER_CRITICAL(&_mux);
        next = _activePid;
        portEXIT_CRITICAL(&_mux);

        next.angleKpRoll  = doc["akp_r"] | next.angleKpRoll;
        next.angleKpPitch = doc["akp_p"] | next.angleKpPitch;
        next.rateKpRoll   = doc["rkp_r"] | next.rateKpRoll;
        next.rateKiRoll   = doc["rki_r"] | next.rateKiRoll;
        next.rateKdRoll   = doc["rkd_r"] | next.rateKdRoll;
        next.rateKpPitch  = doc["rkp_p"] | next.rateKpPitch;
        next.rateKiPitch  = doc["rki_p"] | next.rateKiPitch;
        next.rateKdPitch  = doc["rkd_p"] | next.rateKdPitch;
        next.rateKpYaw    = doc["rkp_y"] | next.rateKpYaw;
        next.rateKiYaw    = doc["rki_y"] | next.rateKiYaw;
        CascadedPID::clampGains(next);

        portENTER_CRITICAL(&_mux);
        _pendingPid          = next;
        _hasPendingPidUpdate = true;
        portEXIT_CRITICAL(&_mux);
        return;
    }

    if (strcmp(cmd, "reset_pid") == 0) {
        portENTER_CRITICAL(&_mux);
        _hasPendingPidReset = true;
        portEXIT_CRITICAL(&_mux);
        return;
    }
}

void WebServerManager::getCommand(PilotCommand& cmd) {
    portENTER_CRITICAL(&_mux);
    cmd = _currentCmd;
    portEXIT_CRITICAL(&_mux);
}

void WebServerManager::sendTelemetry(const TelemetryData& telem) {
    if (_ws.count() == 0) return;

    const uint32_t nowMs = millis();
    if (nowMs - _lastTelemSendMs < 100) return; // 10Hz
    _lastTelemSendMs = nowMs;

    char telemBuf[220];
    snprintf(telemBuf, sizeof(telemBuf),
             "{\"type\":\"telem\",\"roll\":%.1f,\"pitch\":%.1f,\"yaw\":%.1f,"
             "\"m1\":%u,\"m2\":%u,\"m3\":%u,\"m4\":%u,\"arm\":%d,\"st\":\"%s\",\"msg\":\"%s\"}",
             telem.roll, telem.pitch, telem.yaw,
             telem.m1, telem.m2, telem.m3, telem.m4,
             telem.armed ? 1 : 0,
             telem.state ? telem.state : "",
             telem.message ? telem.message : "");
    _ws.textAll(telemBuf);
}

bool WebServerManager::isClientConnected() const {
    return _ws.count() > 0;
}

bool WebServerManager::isHeartbeatAlive(uint32_t timeoutMs) const {
    if (_ws.count() == 0) return false;

    uint32_t lastMs = 0;
    portENTER_CRITICAL(&_mux);
    lastMs = _currentCmd.lastPacketMs;
    portEXIT_CRITICAL(&_mux);

    if (lastMs == 0) return false;
    return (millis() - lastMs) <= timeoutMs;
}

void WebServerManager::formatPidJson(const PidTuningParams& params, char* buf, size_t bufSize) {
    snprintf(buf, bufSize,
             "{\"type\":\"pid\",\"akp_r\":%.3f,\"akp_p\":%.3f,"
             "\"rkp_r\":%.3f,\"rki_r\":%.3f,\"rkd_r\":%.4f,"
             "\"rkp_p\":%.3f,\"rki_p\":%.3f,\"rkd_p\":%.4f,"
             "\"rkp_y\":%.3f,\"rki_y\":%.3f}",
             params.angleKpRoll, params.angleKpPitch,
             params.rateKpRoll,  params.rateKiRoll,  params.rateKdRoll,
             params.rateKpPitch, params.rateKiPitch, params.rateKdPitch,
             params.rateKpYaw,   params.rateKiYaw);
}

void WebServerManager::setActivePidParams(const PidTuningParams& params) {
    portENTER_CRITICAL(&_mux);
    _activePid = params;
    portEXIT_CRITICAL(&_mux);
}

void WebServerManager::sendPidParams(const PidTuningParams& params) {
    setActivePidParams(params);
    if (_ws.count() == 0) return;

    char pidBuf[256];
    formatPidJson(params, pidBuf, sizeof(pidBuf));
    _ws.textAll(pidBuf);
}

bool WebServerManager::consumePidUpdate(PidTuningParams& outParams) {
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

bool WebServerManager::consumePidReset() {
    bool has = false;
    portENTER_CRITICAL(&_mux);
    if (_hasPendingPidReset) {
        _hasPendingPidReset = false;
        has                 = true;
    }
    portEXIT_CRITICAL(&_mux);
    return has;
}
