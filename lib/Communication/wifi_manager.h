#pragma once
// =============================================================================
// wifi_manager.h — Module Communication: Quản lý Wi-Fi SoftAP độ trễ thấp
//
// Chức năng:
//   - Khởi tạo SoftAP tại IP tĩnh 192.168.4.1
//   - Tối ưu độ trễ radio: WIFI_PS_NONE, băng thông HT20, TX Power 19.5dBm
//   - DNS Captive Portal (chỉ chạy khi DISARMED) giúp iOS/Android giữ Wi-Fi
// =============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include "config.h"

class WifiManager {
public:
    WifiManager();

    bool      begin();
    void      stop();
    bool      hasClients() const;
    uint8_t   getClientCount() const;
    IPAddress getIp() const;
    void      update();

private:
    bool      _initialized;
    DNSServer _dnsServer;
};
