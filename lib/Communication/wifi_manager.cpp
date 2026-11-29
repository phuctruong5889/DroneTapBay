// =============================================================================
// wifi_manager.cpp — Hiện thực Wi-Fi SoftAP tối ưu độ trễ cho UDP Binary
// =============================================================================

#include "wifi_manager.h"
#include "logger.h"
#include <esp_wifi.h>

WifiManager::WifiManager() : _initialized(false) {}

bool WifiManager::begin() {
    LOG_INFO("WifiManager", "Dang khoi tao Wi-Fi SoftAP (Low-Latency UDP)...");

    WiFi.disconnect(true);
    delay(100);

    WiFi.mode(WIFI_AP);

    IPAddress local_ip(192, 168, 4, 1);
    IPAddress gateway(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.softAPConfig(local_ip, gateway, subnet);

    bool ok = WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS, WIFI_AP_CHANNEL, 0, WIFI_AP_MAX_CONN);
    if (!ok) {
        LOG_ERROR("WifiManager", "Khong the phat song SoftAP!");
        return false;
    }

    // Tối ưu hóa độ trễ radio ở tầng Arduino & ESP-IDF:
    // 1. Tắt hoàn toàn Modem Sleep (WIFI_PS_NONE)
    // 2. Cố định băng thông 20MHz (HT20) giảm nhiễu & retransmit
    // 3. Công suất phát ổn định tối đa (19.5 dBm)
    WiFi.setSleep(false);
    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
    WiFi.setTxPower(WIFI_POWER_19_5dBm);

    _initialized = true;

    LOG_INFOF("WifiManager", "SoftAP san sang! SSID: %s | PASS: %s | IP: %s | UDP: %u",
              WIFI_AP_SSID, WIFI_AP_PASS, WiFi.softAPIP().toString().c_str(), UDP_CONTROL_PORT);
    return true;
}

void WifiManager::stop() {
    if (_initialized) {
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_OFF);
        _initialized = false;
        LOG_INFO("WifiManager", "Da tat Wi-Fi SoftAP.");
    }
}

bool WifiManager::hasClients() const {
    return WiFi.softAPgetStationNum() > 0;
}

uint8_t WifiManager::getClientCount() const {
    return WiFi.softAPgetStationNum();
}

IPAddress WifiManager::getIp() const {
    return WiFi.softAPIP();
}
