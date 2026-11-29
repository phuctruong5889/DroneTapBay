#pragma once
// =============================================================================
// wifi_manager.h — Module Communication: Quản lý Wi-Fi SoftAP độ trễ thấp
//
// Chức năng:
//   - Khởi tạo SoftAP độc lập tại IP tĩnh 192.168.4.1
//   - Tối ưu độ trễ cho UDP: WIFI_PS_NONE, băng thông HT20, công suất phát tối đa
//   - Không chạy DNS Captive Portal (không cần trình duyệt Web)
// =============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include "config.h"

class WifiManager {
public:
    WifiManager();

    bool      begin();
    void      stop();
    bool      hasClients() const;
    uint8_t   getClientCount() const;
    IPAddress getIp() const;

private:
    bool _initialized;
};
