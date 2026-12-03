// =============================================================================
// main.cpp — Firmware Bay Thật Dual-Core FreeRTOS (250Hz) cho DroneTapBay
//
// Tối ưu Production (Zero Serial Print, Zero-Heap, Dual-Core Spinlock):
//   - CORE 1 — FlightControlTask (Priority 5, 250Hz / 4ms cứng):
//       MPU6050 -> ImuSensor -> ComplementaryFilter -> Failsafe -> FSM
//       -> CascadedPID -> MotorMixer -> ESC LEDC PWM
//   - CORE 0 — CommsTelemetryTask (Priority 1, 50Hz / 20ms) + AsyncTCP/Wi-Fi:
//       DNS Captive Portal (khi DISARMED) -> WebSocket Binary 12B (TCP_NODELAY)
//       -> Telemetry 10Hz -> Lưu/Reset PID Flash NVS -> LED trạng thái
// =============================================================================

#include <Arduino.h>
#include "config.h"
#include "pid_storage.h"
#include "mpu6050_hal.h"
#include "calibration.h"
#include "imu_sensor.h"
#include "complementary_filter.h"
#include "cascaded_pid.h"
#include "esc_driver.h"
#include "motor_mixer.h"
#include "wifi_manager.h"
#include "web_server_manager.h"
#include "flight_fsm.h"
#include "failsafe.h"

// --- Cấu hình FreeRTOS Dual-Core ---------------------------------------------
static constexpr BaseType_t  CORE_FLIGHT      = 1;
static constexpr BaseType_t  CORE_COMMS       = 0;
static constexpr UBaseType_t PRIO_FLIGHT      = 5;
static constexpr UBaseType_t PRIO_COMMS       = 1;
static constexpr uint32_t    STACK_FLIGHT_B   = 4096;
static constexpr uint32_t    STACK_COMMS_B    = 4096;
static constexpr uint32_t    FLIGHT_PERIOD_MS = 4;   // 250Hz
static constexpr uint32_t    COMMS_PERIOD_MS  = 20;  // 50Hz

// --- Các đối tượng hệ thống --------------------------------------------------
MPU6050HAL          imuHal;
Calibration         calibRunner;
CalibData           calibData;
ImuSensor           imuSensor;
ComplementaryFilter cf;
CascadedPID         cascadedPID;
EscDriver           esc;
MotorMixer          mixer;
WifiManager         wifiMgr;
WebServerManager    serverMgr;
FlightFSM           fsm;
FailsafeSupervisor  failsafe;
PidStorage          pidStorage;

// --- Dữ liệu chia sẻ giữa Core 1 (Flight) và Core 0 (Comms) ------------------
struct FlightSnapshot {
    Attitude    att;
    MotorPwm    motors;
    FlightState state;
    const char* stateName;
    const char* statusMsg;
    bool        armed;

    FlightSnapshot()
        : state(FlightState::INIT),
          stateName("INIT"),
          statusMsg("SAN SANG"),
          armed(false) {}
};

static portMUX_TYPE    stateMux            = portMUX_INITIALIZER_UNLOCKED;
static FlightSnapshot  sharedSnap;
static PidTuningParams pendingPidGains;
static bool            hasPendingPidApply  = false;
static const char*     commsStatusOverride = nullptr;

// =============================================================================
// TASK CORE 1: VÒNG LẶP ĐIỀU KHIỂN THỜI GIAN THỰC 250Hz (4ms)
// =============================================================================
static void flightControlTask(void* /*param*/) {
    TickType_t lastWakeTick = xTaskGetTickCount();
    const TickType_t periodTicks = pdMS_TO_TICKS(FLIGHT_PERIOD_MS);

    uint32_t    lastControlUs = micros();
    uint16_t    i2cErrorCount = 0;
    Attitude    att;
    const char* statusMsg     = "SAN SANG";

    for (;;) {
        vTaskDelayUntil(&lastWakeTick, periodTicks);

        const uint32_t iterStartUs = micros();
        const float dt = (float)(iterStartUs - lastControlUs) * 1e-6f;
        lastControlUs = iterStartUs;

        // 0. Áp dụng bộ PID mới từ Core 0 (chỉ khi đang DISARMED)
        bool            applyPid    = false;
        PidTuningParams pidToApply;
        const char*     overrideMsg = nullptr;

        portENTER_CRITICAL(&stateMux);
        if (hasPendingPidApply) {
            pidToApply         = pendingPidGains;
            hasPendingPidApply = false;
            applyPid           = true;
        }
        if (commsStatusOverride != nullptr) {
            overrideMsg         = commsStatusOverride;
            commsStatusOverride = nullptr;
        }
        portEXIT_CRITICAL(&stateMux);

        if (applyPid && !fsm.isArmed()) {
            cascadedPID.applyGains(pidToApply);
        }
        if (overrideMsg != nullptr) {
            statusMsg = overrideMsg;
        }

        // 1. Đọc IMU & cập nhật góc nghiêng (giám sát lỗi I2C liên tiếp)
        RawImuData raw;
        if (imuHal.readRaw(raw)) {
            i2cErrorCount = 0;
            ImuData imu;
            imuSensor.process(raw, calibData, imu);
            cf.update(imu, att);
        } else if (i2cErrorCount < 65535) {
            i2cErrorCount++;
        }
        const bool imuHealthy = (i2cErrorCount < FAILSAFE_I2C_MAX_ERRORS);

        // 2. Lấy lệnh điều khiển mới nhất từ WebSocket Binary 12B
        PilotCommand pilotCmd;
        serverMgr.getCommand(pilotCmd);
        const bool heartbeatAlive = serverMgr.isHeartbeatAlive(FAILSAFE_TIMEOUT_MS);

        // 3. Giám sát Failsafe đa tầng & Flight FSM
        const bool inFailsafe = failsafe.check(fsm, att, heartbeatAlive,
                                               pilotCmd.emergencyStop,
                                               pilotCmd.armed, imuHealthy);
        if (inFailsafe) {
            statusMsg = fsm.getFailsafeReason();
        } else if (pilotCmd.armed && !fsm.isArmed()) {
            if (!imuHealthy) {
                statusMsg = "LOI CAM BIEN IMU (KIEM TRA DAY I2C)!";
            } else {
                ArmError armErr;
                if (fsm.requestArm(pilotCmd.setpoint.throttle, att.roll, att.pitch,
                                   heartbeatAlive, armErr)) {
                    statusMsg = "ARMED - DONG CO SAN SANG";
                } else {
                    statusMsg = FlightFSM::getArmErrorReason(armErr);
                }
            }
        } else if (!pilotCmd.armed && fsm.isArmed()) {
            fsm.disarm();
            statusMsg = "DISARMED";
        }

        // 4. Tính Cascaded PID + X-Mixer + Xuất xung ESC
        ControlOutput pidOut;
        MotorPwm      motors;

        if (fsm.isArmed()) {
            if (pilotCmd.setpoint.throttle < THROTTLE_MIN_ACTIVE) {
                cascadedPID.reset();
            } else {
                cascadedPID.update(att, pilotCmd.setpoint, dt, pidOut, pilotCmd.mode);
                mixer.mix(pilotCmd.setpoint.throttle, pidOut, motors);
            }
            esc.writeMotors(motors);
        } else {
            cascadedPID.reset();
            esc.stopAll();
        }

        // 5. Xuất bản Snapshot sang Core 0
        portENTER_CRITICAL(&stateMux);
        sharedSnap.att       = att;
        sharedSnap.motors    = motors;
        sharedSnap.state     = fsm.getState();
        sharedSnap.stateName = fsm.getStateName();
        sharedSnap.statusMsg = statusMsg;
        sharedSnap.armed     = fsm.isArmed();
        portEXIT_CRITICAL(&stateMux);
    }
}

// =============================================================================
// TASK CORE 0: TRUYỀN THÔNG WS BINARY, TELEMETRY 10Hz, FLASH NVS & LED
// =============================================================================
static void commsTelemetryTask(void* /*param*/) {
    TickType_t lastWakeTick = xTaskGetTickCount();
    const TickType_t periodTicks = pdMS_TO_TICKS(COMMS_PERIOD_MS);

    uint32_t lastBlinkMs = 0;

    for (;;) {
        vTaskDelayUntil(&lastWakeTick, periodTicks);

        FlightSnapshot snap;
        portENTER_CRITICAL(&stateMux);
        snap = sharedSnap;
        portEXIT_CRITICAL(&stateMux);

        // 1. DNS Captive Portal (chỉ khi DISARMED) & dọn dẹp WebSocket
        if (!snap.armed) {
            wifiMgr.update();
        }
        serverMgr.update();

        // 2. Lưu / khôi phục PID trong Flash NVS (chỉ cho phép khi DISARMED)
        PidTuningParams newPid;
        if (serverMgr.consumePidUpdate(newPid)) {
            if (!snap.armed) {
                pidStorage.save(newPid);
                serverMgr.sendPidParams(newPid);
                portENTER_CRITICAL(&stateMux);
                pendingPidGains     = newPid;
                hasPendingPidApply  = true;
                commsStatusOverride = "DA LUU PID MOI VAO FLASH";
                portEXIT_CRITICAL(&stateMux);
            } else {
                portENTER_CRITICAL(&stateMux);
                commsStatusOverride = "HAY DISARM TRUOC KHI CHINH PID!";
                portEXIT_CRITICAL(&stateMux);
            }
        }
        if (serverMgr.consumePidReset()) {
            if (!snap.armed) {
                PidTuningParams defPid;
                pidStorage.resetToDefault(defPid);
                serverMgr.sendPidParams(defPid);
                portENTER_CRITICAL(&stateMux);
                pendingPidGains     = defPid;
                hasPendingPidApply  = true;
                commsStatusOverride = "DA KHOI PHUC PID MAC DINH";
                portEXIT_CRITICAL(&stateMux);
            } else {
                portENTER_CRITICAL(&stateMux);
                commsStatusOverride = "HAY DISARM TRUOC KHI RESET PID!";
                portEXIT_CRITICAL(&stateMux);
            }
        }

        // 3. Gửi Telemetry 10Hz về điện thoại
        TelemetryData telem;
        telem.roll    = snap.att.roll;
        telem.pitch   = snap.att.pitch;
        telem.yaw     = snap.att.yaw;
        telem.m1      = snap.motors.m1;
        telem.m2      = snap.motors.m2;
        telem.m3      = snap.motors.m3;
        telem.m4      = snap.motors.m4;
        telem.armed   = snap.armed;
        telem.state   = snap.stateName;
        telem.message = snap.statusMsg;
        serverMgr.sendTelemetry(telem);

        // 4. Đèn LED trạng thái (Sáng liên tục = ARMED, Nháy nhanh = FAILSAFE, Nháy chậm = DISARMED)
        const uint32_t nowMs = millis();
        if (snap.armed) {
            digitalWrite(PIN_LED_STATUS, HIGH);
        } else {
            const uint32_t blinkInterval = (snap.state == FlightState::FAILSAFE) ? 100 : 500;
            if (nowMs - lastBlinkMs >= blinkInterval) {
                lastBlinkMs = nowMs;
                digitalWrite(PIN_LED_STATUS, !digitalRead(PIN_LED_STATUS));
            }
        }
    }
}

// =============================================================================
void setup() {
    pinMode(PIN_LED_STATUS, OUTPUT);
    digitalWrite(PIN_LED_STATUS, LOW);

    // 1. Khởi tạo Wi-Fi SoftAP & WebServer/WebSocket Binary
    wifiMgr.begin();
    serverMgr.begin();

    // 2. Khởi tạo ESC Driver & khóa an toàn 1000us
    esc.begin();
    esc.stopAll();

    // 3. Khởi tạo MPU6050 (nếu lỗi I2C -> nháy LED báo lỗi liên tục)
    if (!imuHal.begin()) {
        while (true) {
            digitalWrite(PIN_LED_STATUS, HIGH); delay(100);
            digitalWrite(PIN_LED_STATUS, LOW);  delay(100);
        }
    }

    // 4. Chờ 2 giây ổn định rồi tự động hiệu chuẩn MPU6050 (Gyro Bias + Accel Level)
    for (int i = 0; i < 20; ++i) {
        digitalWrite(PIN_LED_STATUS, (i & 1) ? LOW : HIGH);
        delay(100);
    }
    digitalWrite(PIN_LED_STATUS, HIGH);
    calibRunner.run(imuHal, calibData, 500, 2);

    // 5. Khởi tạo bộ lọc, Cascaded PID (nạp từ Flash NVS), FSM & Failsafe
    cf.begin();
    cascadedPID.begin();
    PidTuningParams savedPid;
    pidStorage.load(savedPid);
    cascadedPID.applyGains(savedPid);
    serverMgr.setActivePidParams(savedPid);
    fsm.begin();
    failsafe.begin();

    // 6. Khởi chạy 2 Task FreeRTOS chuyên biệt trên 2 nhân ESP32
    xTaskCreatePinnedToCore(flightControlTask,  "FlightControl",  STACK_FLIGHT_B, nullptr, PRIO_FLIGHT, nullptr, CORE_FLIGHT);
    xTaskCreatePinnedToCore(commsTelemetryTask, "CommsTelemetry", STACK_COMMS_B,  nullptr, PRIO_COMMS,  nullptr, CORE_COMMS);
}

// =============================================================================
void loop() {
    vTaskDelete(nullptr);
}
