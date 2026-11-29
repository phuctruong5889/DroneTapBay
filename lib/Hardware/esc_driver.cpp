// =============================================================================
// esc_driver.cpp — Hiện thực ESC Driver bằng ESP32 LEDC PWM
// =============================================================================

#include "esc_driver.h"
#include "logger.h"

const uint8_t EscDriver::PINS[4] = {
    PIN_ESC_FL, // GPIO 16 - Motor 1 (Front-Left, CCW)
    PIN_ESC_FR, // GPIO 19 - Motor 2 (Front-Right, CW)
    PIN_ESC_RL, // GPIO 17 - Motor 3 (Rear-Left, CW)
    PIN_ESC_RR  // GPIO 18 - Motor 4 (Rear-Right, CCW)
};

const uint8_t EscDriver::CHANNELS[4] = {
    ESC_LEDC_CH_FL,
    ESC_LEDC_CH_FR,
    ESC_LEDC_CH_RL,
    ESC_LEDC_CH_RR
};

bool EscDriver::begin() {
    for (int i = 0; i < 4; i++) {
        ledcSetup(CHANNELS[i], ESC_PWM_FREQ_HZ, ESC_PWM_RESOLUTION);
        ledcAttachPin(PINS[i], CHANNELS[i]);
        ledcWrite(CHANNELS[i], usToDuty(ESC_PULSE_MIN_US));
    }

    LOG_INFOF("EscDriver", "PWM %dHz san sang (1000us) | M1=%d, M2=%d, M3=%d, M4=%d",
              ESC_PWM_FREQ_HZ, PINS[0], PINS[1], PINS[2], PINS[3]);
    return true;
}

uint32_t EscDriver::usToDuty(uint16_t pulseUs) const {
    if (pulseUs < ESC_PULSE_MIN_US) pulseUs = ESC_PULSE_MIN_US;
    if (pulseUs > ESC_PULSE_MAX_US) pulseUs = ESC_PULSE_MAX_US;

    constexpr uint64_t periodUs = 1000000ULL / (uint64_t)ESC_PWM_FREQ_HZ;
    constexpr uint64_t maxDuty  = (1ULL << ESC_PWM_RESOLUTION) - 1ULL;
    return (uint32_t)(((uint64_t)pulseUs * maxDuty) / periodUs);
}

void EscDriver::writeMotors(const MotorPwm& pwm) {
    ledcWrite(CHANNELS[0], usToDuty(pwm.m1));
    ledcWrite(CHANNELS[1], usToDuty(pwm.m2));
    ledcWrite(CHANNELS[2], usToDuty(pwm.m3));
    ledcWrite(CHANNELS[3], usToDuty(pwm.m4));
}

void EscDriver::stopAll() {
    const uint32_t minDuty = usToDuty(ESC_PULSE_MIN_US);
    for (int i = 0; i < 4; i++) {
        ledcWrite(CHANNELS[i], minDuty);
    }
}
