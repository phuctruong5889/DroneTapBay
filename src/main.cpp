// =============================================================================
// main.cpp — Kiến trúc Dual-Core FreeRTOS (2 Task chuyên biệt) cho DroneTapBay
//
// Phân bổ 2 nhân ESP32:
//   - CORE 1 — FlightControlTask (Priority 5, 250Hz / 4ms cứng bằng vTaskDelayUntil):
//       MPU6050 (I2C) -> ImuSensor -> ComplementaryFilter -> Failsafe -> FSM
//       -> CascadedPID -> MotorMixer -> ESC LEDC PWM
//       (Hoàn toàn tách biệt khỏi Wi-Fi, UDP, Telemetry, Serial, Flash NVS)
//
//   - CORE 0 — CommsTelemetryTask (Priority 1, 50Hz / 20ms) + AsyncUDP/Wi-Fi:
//       UDP timeout cleanup -> Telemetry Binary 10Hz (24B)
//       -> Lưu/Reset PID vào Flash NVS -> Đèn LED trạng thái -> Serial Monitor 4Hz
//
// Đồng bộ giữa 2 Core bằng FreeRTOS Spinlock (portMUX_TYPE), Zero-Heap Allocation.
// =============================================================================

#include <Arduino.h>
#include <string.h>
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
#include "udp_control_manager.h"
#include "flight_fsm.h"
#include "failsafe.h"

// =============================================================================
// CỜ KIỂM SOÁT AN TOÀN MOTOR VẬT LÝ (BENCH SAFETY LOCK)
// =============================================================================
// ĐẶT false: ESC luôn phát 1000µs an toàn (động cơ không quay, chỉ xem xung mô phỏng).
// ĐẶT true : ESC phát xung thật ra 4 motor BLDC (TUYỆT ĐỐI PHẢI THÁO CÁNH QUẠT KHI TEST BÀN!).
static const bool BENCH_SPIN_MOTORS = true;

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
UdpControlManager   udpMgr;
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
    uint8_t      msgCode;
    bool         armed;
    bool         heartbeatAlive;
    bool         imuHealthy;
    uint32_t     loopExecUs;

    FlightSnapshot()
        : state(FlightState::INIT),
          stateName("INIT"),
          statusMsg("SAN SANG"),
          msgCode(MSG_READY),
          armed(false),
          heartbeatAlive(false),
          imuHealthy(true),
          loopExecUs(0) {}
};

static portMUX_TYPE    stateMux             = portMUX_INITIALIZER_UNLOCKED;
static FlightSnapshot  sharedSnap;
static PidTuningParams pendingPidGains;
static bool            hasPendingPidApply   = false;
static const char*     commsStatusOverride  = nullptr;
static uint8_t         commsMsgCodeOverride = MSG_READY;
static bool            hasCommsOverride     = false;

static uint8_t mapArmErrorToCode(ArmError err) {
    switch (err) {
        case ArmError::THROTTLE_NOT_ZERO: return MSG_ERR_THROTTLE;
        case ArmError::TILTED_TOO_MUCH:   return MSG_ERR_TILT;
        case ArmError::NO_HEARTBEAT:      return MSG_ERR_NO_SIGNAL;
        default:                          return MSG_READY;
    }
}

static uint8_t mapFailsafeReasonToCode(const char* reason) {
    if (!reason) return MSG_FS_SIGNAL_LOST;
    if (strstr(reason, "KHAN CAP") || strstr(reason, "STOP")) return MSG_FS_ESTOP;
    if (strstr(reason, "IMU") || strstr(reason, "I2C"))       return MSG_FS_IMU_FAIL;
    if (strstr(reason, "LAT") || strstr(reason, "45"))        return MSG_FS_CRASH_ANGLE;
    return MSG_FS_SIGNAL_LOST;
}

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
    uint8_t     msgCode       = MSG_READY;

    for (;;) {
        vTaskDelayUntil(&lastWakeTick, periodTicks);

        const uint32_t iterStartUs = micros();
        const float dt = (float)(iterStartUs - lastControlUs) / 1e6f;
        lastControlUs = iterStartUs;

        // 0. Áp dụng bộ PID mới từ Core 0 gửi sang (chỉ khi đang DISARMED)
        bool            applyPid    = false;
        PidTuningParams pidToApply;
        bool            hasOverride = false;
        const char*     overrideMsg = nullptr;
        uint8_t         overrideCode = MSG_READY;

        portENTER_CRITICAL(&stateMux);
        if (hasPendingPidApply) {
            pidToApply         = pendingPidGains;
            hasPendingPidApply = false;
            applyPid           = true;
        }
        if (hasCommsOverride) {
            overrideMsg      = commsStatusOverride;
            overrideCode     = commsMsgCodeOverride;
            hasCommsOverride = false;
            hasOverride      = true;
        }
        portEXIT_CRITICAL(&stateMux);

        if (applyPid && !fsm.isArmed()) {
            cascadedPID.applyGains(pidToApply);
        }
        if (hasOverride && overrideMsg != nullptr) {
            statusMsg = overrideMsg;
            msgCode   = overrideCode;
        }

        // 1. Đọc IMU & tính góc thăng bằng (kèm giám sát lỗi I2C liên tiếp)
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

        // 2. Lấy lệnh điều khiển mới nhất từ UDP Binary & kiểm tra Heartbeat
        PilotCommand pilotCmd;
        udpMgr.getCommand(pilotCmd);
        const bool heartbeatAlive = udpMgr.isHeartbeatAlive(FAILSAFE_TIMEOUT_MS);

        // 3. Giám sát an toàn Failsafe đa tầng (luôn chạy TRƯỚC ARM/DISARM)
        const bool inFailsafe = failsafe.check(fsm, att, heartbeatAlive,
                                               pilotCmd.emergencyStop,
                                               pilotCmd.armed, imuHealthy);
        if (inFailsafe) {
            statusMsg = fsm.getFailsafeReason();
            msgCode   = mapFailsafeReasonToCode(statusMsg);
        } else {
            // 4. Quản lý trạng thái bay (Flight FSM) & Pre-arm checks
            if (pilotCmd.armed && !fsm.isArmed()) {
                if (!imuHealthy) {
                    statusMsg = "LOI CAM BIEN IMU (KIEM TRA DAY I2C)!";
                    msgCode   = MSG_ERR_IMU;
                } else {
                    ArmError armErr;
                    if (fsm.requestArm(pilotCmd.setpoint.throttle, att.roll, att.pitch,
                                       heartbeatAlive, armErr)) {
                        statusMsg = "ARMED - DONG CO SAN SANG";
                        msgCode   = MSG_ARMED_OK;
                    } else {
                        statusMsg = FlightFSM::getArmErrorReason(armErr);
                        msgCode   = mapArmErrorToCode(armErr);
                    }
                }
            } else if (!pilotCmd.armed && fsm.isArmed()) {
                fsm.disarm();
                statusMsg = "DISARMED";
                msgCode   = MSG_DISARMED;
            }
        }

        // 5. Tính toán điều khiển PID + Motor Mixer + Xuất xung ESC
        ControlOutput pidOut;
        MotorPwm      motors;

        if (fsm.isArmed()) {
            // Chống bão hòa I-term khi ga ở mức sàn (< 1050us)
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

        // 6. Xuất bản Snapshot sang Core 0 (không chạm vào Wi-Fi/Serial ở Core 1)
        portENTER_CRITICAL(&stateMux);
        sharedSnap.att            = att;
        sharedSnap.motors         = motors;
        sharedSnap.pilotCmd       = pilotCmd;
        sharedSnap.state          = fsm.getState();
        sharedSnap.stateName      = fsm.getStateName();
        sharedSnap.statusMsg      = statusMsg;
        sharedSnap.msgCode        = msgCode;
        sharedSnap.armed          = fsm.isArmed();
        sharedSnap.heartbeatAlive = heartbeatAlive;
        sharedSnap.imuHealthy     = imuHealthy;
        sharedSnap.loopExecUs     = execUs;
        portEXIT_CRITICAL(&stateMux);
    }
}

// =============================================================================
// TASK CORE 0: TRUYỀN THÔNG UDP, TELEMETRY 10Hz, LƯU FLASH NVS, LED & SERIAL
// =============================================================================
static void commsTelemetryTask(void* /*param*/) {
    TickType_t lastWakeTick = xTaskGetTickCount();
    const TickType_t periodTicks = pdMS_TO_TICKS(COMMS_PERIOD_MS);

    uint32_t lastBlinkMs = 0;
    uint32_t lastPrintMs = 0;

    for (;;) {
        vTaskDelayUntil(&lastWakeTick, periodTicks);

        // 1. Lấy bản sao trạng thái mới nhất từ Core 1
        FlightSnapshot snap;
        portENTER_CRITICAL(&stateMux);
        snap = sharedSnap;
        portEXIT_CRITICAL(&stateMux);

        // 2. Giám sát timeout UDP client
        udpMgr.update();

        // 3. Xử lý lưu / reset PID vào Flash NVS (chỉ cho phép khi DISARMED)
        PidTuningParams newPid;
        if (udpMgr.consumePidUpdate(newPid)) {
            if (!snap.armed) {
                pidStorage.save(newPid);
                udpMgr.sendPidParams(newPid);
                portENTER_CRITICAL(&stateMux);
                pendingPidGains      = newPid;
                hasPendingPidApply   = true;
                commsStatusOverride  = "DA LUU PID MOI VAO FLASH";
                commsMsgCodeOverride = MSG_PID_SAVED;
                hasCommsOverride     = true;
                portEXIT_CRITICAL(&stateMux);
            } else {
                portENTER_CRITICAL(&stateMux);
                commsStatusOverride  = "HAY DISARM TRUOC KHI CHINH PID!";
                commsMsgCodeOverride = MSG_ERR_DISARM_FIRST;
                hasCommsOverride     = true;
                portEXIT_CRITICAL(&stateMux);
            }
        }
        if (udpMgr.consumePidReset()) {
            if (!snap.armed) {
                PidTuningParams defPid;
                pidStorage.resetToDefault(defPid);
                udpMgr.sendPidParams(defPid);
                portENTER_CRITICAL(&stateMux);
                pendingPidGains      = defPid;
                hasPendingPidApply   = true;
                commsStatusOverride  = "DA KHOI PHUC PID MAC DINH";
                commsMsgCodeOverride = MSG_PID_RESET;
                hasCommsOverride     = true;
                portEXIT_CRITICAL(&stateMux);
            } else {
                portENTER_CRITICAL(&stateMux);
                commsStatusOverride  = "HAY DISARM TRUOC KHI RESET PID!";
                commsMsgCodeOverride = MSG_ERR_DISARM_FIRST;
                hasCommsOverride     = true;
                portEXIT_CRITICAL(&stateMux);
            }
        }

        // 4. Gửi Telemetry nhị phân 24 bytes về App iOS (tự giới hạn 10Hz)
        TelemetryData telem;
        telem.roll           = snap.att.roll;
        telem.pitch          = snap.att.pitch;
        telem.yaw            = snap.att.yaw;
        telem.m1             = snap.motors.m1;
        telem.m2             = snap.motors.m2;
        telem.m3             = snap.motors.m3;
        telem.m4             = snap.motors.m4;
        telem.loopUs         = (snap.loopExecUs > 65535) ? 65535 : (uint16_t)snap.loopExecUs;
        telem.stateCode      = static_cast<uint8_t>(snap.state);
        telem.armed          = snap.armed;
        telem.imuHealthy     = snap.imuHealthy;
        telem.heartbeatAlive = snap.heartbeatAlive;
        telem.msgCode        = snap.msgCode;
        udpMgr.sendTelemetry(telem);

        // 5. Điều khiển đèn LED trạng thái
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

        // 6. In Serial Monitor (4Hz) — chỉ in khi DISARMED
        if (!snap.armed && (nowMs - lastPrintMs >= PRINT_PERIOD_MS)) {
            lastPrintMs = nowMs;
            Serial.println("--------------------------------------------------------------------------------");
            Serial.printf("[FSM TRANG THAI] : >> %s << | Thong bao: %s\n",
                          snap.stateName, snap.statusMsg);
            Serial.printf("[KET NOI WI-FI]  : %s | Clients: %d | UDP:%u %s | Heartbeat: %s\n",
                          wifiMgr.hasClients() ? "CO THIET BI" : "CHO KET NOI",
                          wifiMgr.getClientCount(),
                          UDP_CONTROL_PORT,
                          udpMgr.isClientConnected() ? "ACTIVE" : "IDLE",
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
    }
}

// =============================================================================
void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(500);

    Serial.println("\n================================================================");
    Serial.println("  DroneTapBay — DUAL-CORE FreeRTOS FLIGHT CONTROLLER (UDP 250Hz)");
    Serial.println("================================================================\n");

    Logger::setLevel(LogLevel::INFO);
    pinMode(PIN_LED_STATUS, OUTPUT);
    digitalWrite(PIN_LED_STATUS, LOW);

    // 1. Khởi tạo Wi-Fi SoftAP & kênh điều khiển UDP Binary (Port 4210)
    wifiMgr.begin();
    udpMgr.begin();

    // 2. Khởi tạo ESC Driver & khóa an toàn 1000us
    esc.begin();
    esc.stopAll();

    // 3. Khởi tạo MPU6050
    if (!imuHal.begin()) {
        LOG_ERROR("Main", "Khong the ket noi MPU6050 qua I2C!");
        while (true) {
            digitalWrite(PIN_LED_STATUS, HIGH); delay(100);
            digitalWrite(PIN_LED_STATUS, LOW);  delay(100);
        }
    }

    // 4. Tự động Calibrate MPU6050 (Gyro Bias + Accel Level Trim) sau 2 giây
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

    // 5. Khởi tạo bộ lọc, Cascaded PID (nạp từ Flash NVS), FSM & Failsafe
    cf.begin();
    cascadedPID.begin();
    PidTuningParams savedPid;
    pidStorage.load(savedPid);
    cascadedPID.applyGains(savedPid);
    udpMgr.setActivePidParams(savedPid);
    fsm.begin();
    failsafe.begin();

    // 6. Khởi chạy 2 Task FreeRTOS chuyên biệt trên 2 nhân ESP32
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

    Serial.println("\n>>> HE THONG DUAL-CORE FreeRTOS (UDP BINARY) DA SAN SANG! <<<");
    Serial.println("  Core 1: FlightControlTask  (Priority 5, 250Hz / 4ms)");
    Serial.println("  Core 0: CommsTelemetryTask (Priority 1, 50Hz) + AsyncUDP :4210");
    Serial.printf (">>> CHE DO MOTOR THAT (BENCH_SPIN_MOTORS): %s <<<\n\n",
                  BENCH_SPIN_MOTORS ? "BAT (QUAY THAT)" : "TAT (KHOA AN TOAN 1000us)");
}

// =============================================================================
void loop() {
    // Giải phóng loopTask mặc định của Arduino (tiết kiệm 8KB RAM stack)
    vTaskDelete(nullptr);
}
