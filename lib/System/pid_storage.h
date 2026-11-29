#pragma once
// =============================================================================
// pid_storage.h — Module System: Lưu & Khôi phục tham số PID trong Flash (NVS)
//
// Sử dụng thư viện Preferences của ESP32 để giữ các hệ số PID đã tune
// qua các lần tắt/bật nguồn mà không cần biên dịch lại firmware.
// =============================================================================

#include <Arduino.h>
#include "cascaded_pid.h"

class PidStorage {
public:
    // Đọc bộ tham số PID đã lưu trong Flash.
    // Nếu chưa có dữ liệu hợp lệ, nạp mặc định từ config.h và trả về false.
    bool load(PidTuningParams& params);

    // Lưu bộ tham số PID vào Flash (chỉ lưu khi có giá trị hợp lệ).
    bool save(const PidTuningParams& params);

    // Xóa bộ tham số đã lưu trong Flash (khôi phục về mặc định config.h).
    bool resetToDefault(PidTuningParams& params);

private:
    static constexpr const char* NVS_NAMESPACE = "dronetap_pid";
    static constexpr uint32_t    PID_MAGIC     = 0x44544201; // "DTB\x01"
};
