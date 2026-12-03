// =============================================================================
// main.cpp — Kiến trúc Dual-Core FreeRTOS (2 Task chuyên biệt) cho DroneTapBay
//
// Phân bổ 2 nhân ESP32:
//   - CORE 1 — FlightControlTask (Priority 5, 250Hz / 4ms cứng bằng vTaskDelayUntil):
//       MPU6050 (I2C) -> ImuSensor -> ComplementaryFilter -> Failsafe -> FSM
//       -> CascadedPID -> MotorMixer -> ESC LEDC PWM
//       (Hoàn toàn tách biệt khỏi Wi-Fi, Telemetry, Serial, Flash NVS)
//
//   - CORE 0 — CommsTelemetryTask (Priority 1, 50Hz / 20ms) + AsyncTCP/Wi-Fi:
//       DNS Captive Portal (khi DISARMED) -> WebSocket Binary 12B (TCP_NODELAY)
//       -> Telemetry 10Hz -> Lưu/Reset PID vào Flash NVS -> LED -> Serial 4Hz
//
// Đồng bộ giữa 2 Core bằng FreeRTOS Spinlock (portMUX_TYPE), Zero-Heap Allocation.
// =============================================================================

#include <Arduino.h>
#include "config.h"
#include "logger.h"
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

// =============================================================================
// CỜ KIỂM SOÁT AN TOÀN MOTOR VẬT LÝ (BENCH SAFETY LOCK)
// =============================================================================
static const bool BENCH_SPIN_MOTORS = true;
// Tắt log Blackbox CSV khi bay tự do không dây (đặt true nếu muốn ghi log qua USB)
static constexpr bool ENABLE_BLACKBOX_CSV = false;

// --- Cấu hình FreeRTOS Dual-Core ---------------------------------------------
static constexpr BaseType_t  CORE_FLIGHT      = 1;
static constexpr BaseType_t  CORE_COMMS       = 0;
static constexpr UBaseType_t PRIO_FLIGHT      = 5;
static constexpr UBaseType_t PRIO_COMMS       = 1;
static constexpr uint32_t    STACK_FLIGHT_B   = 4096;
static constexpr uint32_t    STACK_COMMS_B    = 4096;
static constexpr uint32_t    FLIGHT_PERIOD_MS = 4;    // 250Hz
static constexpr uint32_t    COMMS_PERIOD_MS  = 20;   // 50Hz
static constexpr uint32_t    PRINT_PERIOD_MS  = 250;  // 4Hz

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
    Attitude     att;
    MotorPwm     motors;
    PilotCommand pilotCmd;
    FlightState  state;
    const char*  stateName;
    const char*  statusMsg;
    bool         armed;
    bool         heartbeatAlive;
    bool         imuHealthy;
    uint32_t     loopExecUs;

    FlightSnapshot()
        : state(FlightState::INIT),
          stateName("INIT"),
          statusMsg("SAN SANG"),
          armed(false),
          heartbeatAlive(false),
          imuHealthy(true),
          loopExecUs(0) {}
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
        const float dt = (float)(iterStartUs - lastControlUs) / 1e6f;
        lastControlUs = iterStartUs;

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

        RawImuData raw;
        if (imuHal.readRaw(raw)) {
            i2cErrorCount = 0;
            ImuData imu;
            imuSensor.process(raw, calibData, imu);
            cf.update(imu, att);
        } else {
            if (i2cErrorCount < 65535) i2cErrorCount++;
        }
        const bool imuHealthy = (i2cErrorCount < FAILSAFE_I2C_MAX_ERRORS);

        PilotCommand pilotCmd;
        serverMgr.getCommand(pilotCmd);
        const bool heartbeatAlive = serverMgr.isHeartbeatAlive(FAILSAFE_TIMEOUT_MS);

        const bool inFailsafe = failsafe.check(fsm, att, heartbeatAlive,
                                               pilotCmd.emergencyStop,
                                               pilotCmd.armed, imuHealthy);
        if (inFailsafe) {
            statusMsg = fsm.getFailsafeReason();
        } else {
            if (pilotCmd.armed && !fsm.isArmed()) {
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
        }

        ControlOutput pidOut;
        MotorPwm      motors;

        if (fsm.isArmed()) {
            if (pilotCmd.setpoint.throttle < THROTTLE_MIN_ACTIVE) {
                cascadedPID.reset();
            } else {
                cascadedPID.update(att, pilotCmd.setpoint, dt, pidOut, pilotCmd.mode);
                mixer.mix(pilotCmd.setpoint.throttle, pidOut, motors);
            }

            if (BENCH_SPIN_MOTORS) {
                esc.writeMotors(motors);
            } else {
                esc.stopAll();
            }
        } else {
            cascadedPID.reset();
            esc.stopAll();
        }

        const uint32_t execUs = micros() - iterStartUs;

        portENTER_CRITICAL(&stateMux);
        sharedSnap.att            = att;
        sharedSnap.motors         = motors;
        sharedSnap.pilotCmd       = pilotCmd;
        sharedSnap.state          = fsm.getState();
        sharedSnap.stateName      = fsm.getStateName();
        sharedSnap.statusMsg      = statusMsg;
        sharedSnap.armed          = fsm.isArmed();
        sharedSnap.heartbeatAlive = heartbeatAlive;
        sharedSnap.imuHealthy     = imuHealthy;
        sharedSnap.loopExecUs     = execUs;
        portEXIT_CRITICAL(&stateMux);
    }
}

// =============================================================================
// TASK CORE 0: TRUYỀN THÔNG WS BINARY, TELEMETRY 10Hz, FLASH NVS, LED & SERIAL
// =============================================================================
static void commsTelemetryTask(void* /*param*/) {
    TickType_t lastWakeTick = xTaskGetTickCount();
    const TickType_t periodTicks = pdMS_TO_TICKS(COMMS_PERIOD_MS);

    uint32_t lastBlinkMs = 0;
    uint32_t lastPrintMs = 0;
    bool     wasArmed    = false;

    for (;;) {
        vTaskDelayUntil(&lastWakeTick, periodTicks);

        FlightSnapshot snap;
        portENTER_CRITICAL(&stateMux);
        snap = sharedSnap;
        portEXIT_CRITICAL(&stateMux);

        if (!snap.armed) {
            wifiMgr.update();
        }
        serverMgr.update();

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

        // 6. Blackbox CSV 50Hz khi ARMED (trên Core 0) & Serial Monitor 4Hz khi DISARMED
        if (ENABLE_BLACKBOX_CSV && snap.armed) {
            if (!wasArmed) {
                PidTuningParams g;
                cascadedPID.getGains(g);
                Serial.printf("PID_CFG,%.3f,%.3f,%.3f,%.3f,%.4f,%.3f,%.3f,%.4f,%.3f,%.3f\n",
                              g.angleKpRoll, g.angleKpPitch,
                              g.rateKpRoll,  g.rateKiRoll,  g.rateKdRoll,
                              g.rateKpPitch, g.rateKiPitch, g.rateKdPitch,
                              g.rateKpYaw,   g.rateKiYaw);
                Serial.println("CSV_HDR,ms,thr,r_sp,p_sp,roll,pitch,r_rate,p_rate,y_rate,m1,m2,m3,m4,loopUs");
            }
            char csvBuf[112];
            snprintf(csvBuf, sizeof(csvBuf),
                     "CSV,%lu,%.0f,%.1f,%.1f,%.2f,%.2f,%.1f,%.1f,%.1f,%u,%u,%u,%u,%lu\n",
                     (unsigned long)nowMs,
                     snap.pilotCmd.setpoint.throttle,
                     snap.pilotCmd.setpoint.roll_angle,
                     snap.pilotCmd.setpoint.pitch_angle,
                     snap.att.roll, snap.att.pitch,
                     snap.att.roll_rate, snap.att.pitch_rate, snap.att.yaw_rate,
                     snap.motors.m1, snap.motors.m2, snap.motors.m3, snap.motors.m4,
                     (unsigned long)snap.loopExecUs);
            Serial.print(csvBuf);
        } else if (!snap.armed && (nowMs - lastPrintMs >= PRINT_PERIOD_MS)) {
            lastPrintMs = nowMs;
            Serial.println("--------------------------------------------------------------------------------");
            Serial.printf("[FSM TRANG THAI] : >> %s << | Thong bao: %s\n",
                          snap.stateName, snap.statusMsg);
            Serial.printf("[KET NOI WI-FI]  : %s | Clients: %d | WS-BIN: %s | Heartbeat: %s\n",
                          wifiMgr.hasClients() ? "CO THIET BI" : "CHO KET NOI",
                          wifiMgr.getClientCount(),
                          serverMgr.isClientConnected() ? "CONNECTED" : "OFF",
                          snap.heartbeatAlive ? "OK (500ms)" : "TIMEOUT / MAT SONG");
            Serial.printf("[LENH DIEU KHIEN]: Ga: %4.0fus | Roll_SP: %+4.1f | Pitch_SP: %+4.1f | Yaw_SP: %+4.1f\n",
                          snap.pilotCmd.setpoint.throttle,
                          snap.pilotCmd.setpoint.roll_angle,
                          snap.pilotCmd.setpoint.pitch_angle,
                          snap.pilotCmd.setpoint.yaw_rate);
            Serial.printf("[GOC HIEN TAI]   : Roll: %+5.1f | Pitch: %+5.1f | Yaw: %+5.1f | IMU: %s | Loop: %luus\n",
                          snap.att.roll, snap.att.pitch, snap.att.yaw,
                          snap.imuHealthy ? "OK" : "LOI I2C!",
                          (unsigned long)snap.loopExecUs);
            Serial.printf("[XUNG DONG CO]   : M1(FL): %4dus | M2(FR): %4dus | M3(RL): %4dus | M4(RR): %4dus [%s]\n",
                          snap.motors.m1, snap.motors.m2, snap.motors.m3, snap.motors.m4,
                          BENCH_SPIN_MOTORS ? "QUAY THAT" : "KHOA AN TOAN 1000us");
        }
        wasArmed = snap.armed;
    }
}

// =============================================================================
void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(500);

    Serial.println("\n================================================================");
    Serial.println("  DroneTapBay — DUAL-CORE FreeRTOS (WS BINARY 12B + TCP_NODELAY)");
    Serial.println("================================================================\n");

    Logger::setLevel(LogLevel::INFO);
    pinMode(PIN_LED_STATUS, OUTPUT);
    digitalWrite(PIN_LED_STATUS, LOW);

    wifiMgr.begin();
    serverMgr.begin();

    esc.begin();
    esc.stopAll();

    if (!imuHal.begin()) {
        LOG_ERROR("Main", "Khong the ket noi MPU6050 qua I2C!");
        while (true) {
            digitalWrite(PIN_LED_STATUS, HIGH); delay(100);
            digitalWrite(PIN_LED_STATUS, LOW);  delay(100);
        }
    }

    Serial.println("┌────────────────────────────────────────────────────────┐");
    Serial.println("│  DAT DRONE THAT PHANG TREN BAN                         │");
    Serial.println("│  Tu dong Calibrate sau 2 giay (hoac bam ENTER)...      │");
    Serial.println("└────────────────────────────────────────────────────────┘");

    for (int i = 0; i < 20; i++) {
        digitalWrite(PIN_LED_STATUS, (i % 2 == 0) ? HIGH : LOW);
        delay(100);
        if (Serial.available()) {
            while (Serial.available()) Serial.read();
            break;
        }
    }

    digitalWrite(PIN_LED_STATUS, HIGH);
    calibRunner.run(imuHal, calibData, 500, 2);

    cf.begin();
    cascadedPID.begin();
    PidTuningParams savedPid;
    pidStorage.load(savedPid);
    cascadedPID.applyGains(savedPid);
    serverMgr.setActivePidParams(savedPid);
    fsm.begin();
    failsafe.begin();

    xTaskCreatePinnedToCore(
        flightControlTask,
        "FlightControl",
        STACK_FLIGHT_B,
        nullptr,
        PRIO_FLIGHT,
        nullptr,
        CORE_FLIGHT
    );

    xTaskCreatePinnedToCore(
        commsTelemetryTask,
        "CommsTelemetry",
        STACK_COMMS_B,
        nullptr,
        PRIO_COMMS,
        nullptr,
        CORE_COMMS
    );

    Serial.println("\n>>> HE THONG DUAL-CORE FreeRTOS (WS BINARY 12B) DA SAN SANG! <<<");
    Serial.println("  Core 1: FlightControlTask  (Priority 5, 250Hz / 4ms)");
    Serial.println("  Core 0: CommsTelemetryTask (Priority 1, 50Hz) + WS Binary 12B (TCP_NODELAY)");
    Serial.printf (">>> CHE DO MOTOR THAT (BENCH_SPIN_MOTORS): %s <<<\n\n",
                  BENCH_SPIN_MOTORS ? "BAT (QUAY THAT)" : "TAT (KHOA AN TOAN 1000us)");
}

// =============================================================================
void loop() {
    vTaskDelete(nullptr);
}
