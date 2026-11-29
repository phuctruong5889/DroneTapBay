// =============================================================================
// pid_storage.cpp — Hiện thực lưu/đọc PID trong bộ nhớ Flash NVS của ESP32
// =============================================================================

#include "pid_storage.h"
#include "logger.h"
#include <Preferences.h>

bool PidStorage::load(PidTuningParams& params) {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) { // true = read-only
        params = CascadedPID::getDefaultGains();
        LOG_WARN("PidStorage", "Chua mo duoc NVS, dung PID mac dinh tu config.h");
        return false;
    }

    uint32_t magic = prefs.getUInt("magic", 0);
    if (magic != PID_MAGIC) {
        prefs.end();
        params = CascadedPID::getDefaultGains();
        LOG_INFO("PidStorage", "Chua co PID trong Flash -> Nap mac dinh tu config.h");
        return false;
    }

    PidTuningParams loaded = CascadedPID::getDefaultGains();
    loaded.angleKpRoll  = prefs.getFloat("akp_r", loaded.angleKpRoll);
    loaded.angleKpPitch = prefs.getFloat("akp_p", loaded.angleKpPitch);
    loaded.rateKpRoll   = prefs.getFloat("rkp_r", loaded.rateKpRoll);
    loaded.rateKiRoll   = prefs.getFloat("rki_r", loaded.rateKiRoll);
    loaded.rateKdRoll   = prefs.getFloat("rkd_r", loaded.rateKdRoll);
    loaded.rateKpPitch  = prefs.getFloat("rkp_p", loaded.rateKpPitch);
    loaded.rateKiPitch  = prefs.getFloat("rki_p", loaded.rateKiPitch);
    loaded.rateKdPitch  = prefs.getFloat("rkd_p", loaded.rateKdPitch);
    loaded.rateKpYaw    = prefs.getFloat("rkp_y", loaded.rateKpYaw);
    loaded.rateKiYaw    = prefs.getFloat("rki_y", loaded.rateKiYaw);
    prefs.end();

    CascadedPID::clampGains(loaded);
    params = loaded;
    LOG_INFO("PidStorage", "Da nap tham so PID da luu tu Flash (NVS)!");
    return true;
}

bool PidStorage::save(const PidTuningParams& params) {
    PidTuningParams safe = params;
    CascadedPID::clampGains(safe);

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) { // false = read-write
        LOG_ERROR("PidStorage", "Loi mo NVS de ghi PID!");
        return false;
    }

    prefs.putUInt ("magic", PID_MAGIC);
    prefs.putFloat("akp_r", safe.angleKpRoll);
    prefs.putFloat("akp_p", safe.angleKpPitch);
    prefs.putFloat("rkp_r", safe.rateKpRoll);
    prefs.putFloat("rki_r", safe.rateKiRoll);
    prefs.putFloat("rkd_r", safe.rateKdRoll);
    prefs.putFloat("rkp_p", safe.rateKpPitch);
    prefs.putFloat("rki_p", safe.rateKiPitch);
    prefs.putFloat("rkd_p", safe.rateKdPitch);
    prefs.putFloat("rkp_y", safe.rateKpYaw);
    prefs.putFloat("rki_y", safe.rateKiYaw);
    prefs.end();

    LOG_INFO("PidStorage", "Da luu tham so PID moi vao Flash (NVS)!");
    return true;
}

bool PidStorage::resetToDefault(PidTuningParams& params) {
    params = CascadedPID::getDefaultGains();
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false)) {
        prefs.clear();
        prefs.end();
    }
    LOG_INFO("PidStorage", "Da xoa PID trong Flash va khoi phuc mac dinh config.h");
    return true;
}
