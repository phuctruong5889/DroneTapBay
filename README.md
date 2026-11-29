# 🚁 DroneTapBay — ESP32 Quadcopter Flight Controller

> **Tài liệu bàn giao dự án (Project State & Handoff Context)**  
> Dành cho Kỹ sư và AI Agent tiếp quản dự án. Cập nhật liên tục theo từng bước.

---

## 📌 1. Tổng Quan Dự Án & Mục Tiêu
Xây dựng một Flight Controller cho drone Quadcopter 4 động cơ sử dụng **ESP32 DevKit** và cảm biến **MPU6050**, điều khiển độ trễ thấp qua **UDP Binary 50Hz** bằng ứng dụng **iOS SwiftUI Native**.

* **Vi điều khiển**: ESP32 DevKit V1 (Dual-Core 240MHz)
* **Cảm biến IMU**: MPU6050 (Giao tiếp I2C Fast Mode 400kHz)
* **Động cơ & ESC**: 4 động cơ BLDC + 4 ESC điều khiển qua Standard PWM (50Hz, 1000–2000µs)
* **Nguồn điện**: Pin LiPo 2S 7.4V
* **Framework**: Arduino Framework trên PlatformIO (C++17)

---

## 🧭 2. Quy Ước Hệ Trục Tọa Độ & Phần Cứng (ĐÃ XÁC NHẬN)
* **ESP32**: Cổng cắm Type-C hướng về phía **NAM (Đuôi drone)**, đối diện là **BẮC (Mũi drone)**.
* **MPU6050**: Hàng chân cắm nằm ở phía **TÂY (Bên tay trái)**.
  * Do cảm biến xoay ngang 90° so với khung drone, toàn bộ phép biến đổi **Sensor Frame → UAV Body Frame** được gom tập trung tại `ImuSensor::process()` (`IMU_MOUNT_PINS_WEST = 1`):
    * `accel_x = -raw_ay`, `accel_y = -raw_ax`, `accel_z = +raw_az`
    * `gyro_x (RollRate) = +raw_gy`, `gyro_y (PitchRate) = +raw_gx`, `gyro_z (YawRate) = +raw_gz`
  * Từ sau `ImuSensor` trở đi (`ComplementaryFilter`, `CascadedPID`, `FlightFSM`), toàn bộ trục `X/Y/Z` tuân theo đúng quy ước chuẩn UAV, kèm **Accel Gating** (chỉ trộn gia tốc kế khi $0.85g \le |a| \le 1.15g$).
* **Sơ đồ bố trí động cơ thực tế (Cấu hình Props Out)**:
  * **Motor 1 (Front-Left)**: `GPIO 16` — Quay **CCW** (Ngược chiều kim đồng hồ)
  * **Motor 2 (Front-Right)**: `GPIO 19` — Quay **CW** (Thuận chiều kim đồng hồ)
  * **Motor 3 (Rear-Left)**: `GPIO 17` — Quay **CW** (Thuận chiều kim đồng hồ)
  * **Motor 4 (Rear-Right)**: `GPIO 18` — Quay **CCW** (Ngược chiều kim đồng hồ)
```
                 BẮC (Mũi)
                    ▲
        M1 (FL)     │     M2 (FR)
        (CCW) \     │     / (CW)
        [G16]  \    │    /  [G19]
    ────────────┼───┼───┼────────────► ĐÔNG (Cánh Phải)
        [G17]  /    │    \  [G18]
         (CW) /     │     \ (CCW)
        M3 (RL)     │     M4 (RR)
                    ▼
            NAM (Đuôi - Type C)
```
* **Quy ước góc UAV**:
  * **Roll**: Nghiêng PHẢI = Dương (+), Nghiêng TRÁI = Âm (-)
  * **Pitch**: Ngửa MŨI = Dương (+), Chúi MŨI = Âm (-)
  * **Yaw**: Xoay TRÁI = Dương (+), Xoay PHẢI = Âm (-)
* **Phản hồi âm PID & Phối trộn động cơ (Negative Feedback X-Mixer)**:
  * Khi $Roll > 0$ (nghiêng phải) $\to$ `PID_Roll` xuất giá trị **Âm (-)** $\to$ Tăng Motor Phải (M2, M4), giảm Motor Trái (M1, M3) để đẩy cánh phải lên thăng bằng.
  * Khi $Pitch > 0$ (ngửa mũi) $\to$ `PID_Pitch` xuất giá trị **Âm (-)** $\to$ Tăng Motor Sau (M3, M4), giảm Motor Trước (M1, M2) để ấn mũi drone xuống bằng trở lại.
  * Khi $Yaw > 0$ (quay trái) $\to$ Tăng motor CW (M2, M3), giảm motor CCW (M1, M4) để tạo phản mô-men xoay trái.
  * Công thức Mixer:
    * $M_1\text{ (G16)} = \text{Throttle} + \text{Roll} + \text{Pitch} - \text{Yaw}$
    * $M_2\text{ (G19)} = \text{Throttle} - \text{Roll} + \text{Pitch} + \text{Yaw}$
    * $M_3\text{ (G17)} = \text{Throttle} + \text{Roll} - \text{Pitch} + \text{Yaw}$
    * $M_4\text{ (G18)} = \text{Throttle} - \text{Roll} - \text{Pitch} - \text{Yaw}$

---

## 🏛️ 3. Cấu Trúc Mã Nguồn (Chuẩn PlatformIO `lib/`)

```
DroneTapBay/
├── README.md                       ← Tệp này (Tài liệu bàn giao cho AI/Kỹ sư)
├── platformio.ini                  ← Cấu hình dự án (lib_ldf_mode = deep+)
│
├── lib/                            ← Các module độc lập (Private Libraries)
│   ├── Config/
│   │   └── config.h                ← Hằng số toàn cục, chân GPIO, hệ số PID, Failsafe
│   │
│   ├── Hardware/
│   │   ├── mpu6050_hal.h/.cpp      ← Giao tiếp I2C thuần túy, đọc burst 14 bytes
│   │   └── esc_driver.h/.cpp       ← Điều khiển xung LEDC PWM 50Hz (1000–2000µs)
│   │
│   ├── Sensors/
│   │   ├── calibration.h/.cpp      ← Hiệu chuẩn tĩnh Gyro (lấy 500 mẫu tính bias)
│   │   └── imu_sensor.h/.cpp       ← Trừ bias, chuyển đổi sang g và deg/s
│   │
│   ├── Control/
│   │   ├── complementary_filter.h/.cpp ← Hợp nhất góc Roll, Pitch, Yaw (alpha = 0.98)
│   │   ├── pid_controller.h/.cpp   ← Class PID tổng quát (Anti-windup, D on measurement)
│   │   ├── cascaded_pid.h/.cpp     ← PID 2 tầng (Outer: Angle, Inner: Rate)
│   │   └── motor_mixer.h/.cpp      ← Phối trộn động cơ khung chữ X + Chống bão hòa
│   │
│   ├── Flight/                     ← [BƯỚC 7] Máy trạng thái FSM, Pre-arm checks & Failsafe
│   │   ├── flight_fsm.h/.cpp       ← FSM: INIT -> DISARMED -> ARMED -> FAILSAFE
│   │   └── failsafe.h/.cpp         ← Giám sát mất sóng > 500ms, lật góc > 45°, nút khẩn cấp
│   ├── Communication/              ← [BƯỚC 6] Wi-Fi SoftAP (HT20, WIFI_PS_NONE) & UDP Binary
│   │   ├── wifi_manager.h/.cpp     ← Khởi tạo SoftAP DroneTapBay tối ưu độ trễ radio
│   │   ├── udp_protocol.h          ← Định nghĩa gói nhị phân UDP (CTRL 14B, TELEM 24B, CRC-8)
│   │   └── udp_control_manager.h/.cpp ← Kênh AsyncUDP 2 chiều cổng 4210 (Zero-Heap)
├── ios-app/                        ← Ứng dụng iOS SwiftUI Native (NWConnection UDP 50Hz)
└── .github/workflows/build-ios-ipa.yml ← GitHub Actions tự build file .ipa cho Sideloadly/AltStore
│   └── System/
│       ├── logger.h/.cpp           ← Hệ thống in log có timestamp
│       └── pid_storage.h/.cpp      ← [BƯỚC 8] Lưu & nạp tham số PID trong Flash (NVS Preferences)
│
├── src/
│   └── main.cpp                    ← Kiến trúc Dual-Core FreeRTOS (Core 1: Flight 250Hz, Core 0: Comms/Telemetry)
```

---

## 📊 4. Tiến Độ Dự Án

| Bước | Tên bước | Trạng thái | Nội dung đã hoàn thành |
| :---: | :--- | :---: | :--- |
| **1** | Khởi tạo ESP32 & Kiểm tra MPU6050 | ✅ **HOÀN THÀNH** | I2C 400kHz, `WHO_AM_I = 0x68`, DLPF 42Hz, đọc raw 6 trục. |
| **2** | Đọc & Hiệu chỉnh cảm biến (Calibration) | ✅ **HOÀN THÀNH** | Lấy 500 mẫu tĩnh, triệt tiêu Gyro Bias + Accel Level Trim (đưa `Roll/Pitch` về đúng `0.0°` khi đặt phẳng), quy đổi ra $g$ và $^\circ/\text{s}$. |
| **3** | Complementary Filter & Tính góc nghiêng | ✅ **HOÀN THÀNH** | Filter $\alpha=0.98$, đồng bộ trục UAV không bị ngược dấu. |
| **4** | Bộ điều khiển Cascaded PID (2 tầng) | ✅ **HOÀN THÀNH** | Vòng ngoài Angle $\to$ Vòng trong Rate. Test đúng chiều Negative Feedback. |
| **5** | Điều khiển ESC & Motor Mixer (X-Frame) | ✅ **HOÀN THÀNH** | Đã viết `esc_driver`, `motor_mixer`, đối chiếu 4 hướng nghiêng chuẩn 100%. |
| **6** | Giao diện Wi-Fi Web Controller | ✅ **HOÀN THÀNH** | SoftAP `DroneTapBay` + WebSocket Dual Joystick Mode 2 nhúng Flash PROGMEM. |
| **7** | Tích hợp Flight Controller & Failsafe | ✅ **HOÀN THÀNH** | Pass 100% 5 bài test logic (Pre-arm, ARM+Mixer, Failsafe > 45° & Emergency Stop, khóa chống tự RE-ARM, chống bão hòa I-term, I2C Failsafe) + test quay thật 4 động cơ BLDC không cánh ổn định (`BENCH_SPIN_MOTORS = true`). |
| **8** | **Kiểm tra & Hiệu chỉnh bay (Tuning)** | ⏳ **ĐANG THỰC HIỆN** | Chuẩn bị tinh chỉnh PID 2 tầng thực tế (Rate → Angle), nâng cấp công cụ PID Tuning qua Web/NVS, và bay thử có dây ràng bảo vệ (Tethered flight test). |

---

## 🎯 5. Hướng Dẫn Bàn Giao Kỹ Thuật Cho Bước 7 & Bước 8

### Bước 7 hiện tại (Flight FSM & Failsafe đa tầng):
* **Cơ chế Pre-arm Checks (Kiểm tra an toàn trước khi mở khóa motor)**:
  * Cần ga phải ở mức 0 ($\le 1050\mu\text{s}$). Nếu ga $> 1060\mu\text{s}$ mà bấm ARM $\to$ Từ chối, báo lỗi lên điện thoại.
  * Drone phải nằm phẳng trên mặt đất ($\text{Roll, Pitch} < 15^\circ$). Nếu đang cầm nghiêng hoặc lật ngược $\to$ Từ chối ARM.
  * Tín hiệu Wi-Fi và nhịp tim WebSocket phải sống ổn định.
* **Cơ chế Failsafe đa tầng (Có khóa chống tự RE-ARM)**:
  * **Lỗi cảm biến IMU (I2C)**: Đọc MPU6050 thất bại quá 15 chu kỳ liên tiếp (~60ms) → Ngắt motor & kích hoạt Failsafe.
  * **Mất sóng quá 500ms**: Tự động ngắt ga và kích hoạt Failsafe.
  * **Lật góc $> 45^\circ$ (Crash Angle)**: Khi drone bị va đập hoặc lật nghiêng quá $45^\circ$, tự động cắt motor tức thì để chống cháy cuộn dây BLDC và bảo vệ ESC.
  * **Nút dừng khẩn cấp**: Bấm "KHẨN CẤP STOP" trên Web → Cắt động cơ lập tức.
  * **Khóa phục hồi an toàn**: Trạng thái `FAILSAFE` được giữ tối thiểu 1.5s và **chỉ tự reset về `DISARMED` khi phi công đã đưa ARM về OFF (`0`), hết lỗi I2C, có sóng và không nhấn Emergency Stop** (chống tự ARM lại ngoài ý muốn).
* **Chống bão hòa I-term trên mặt đất**: Khi đang `ARMED` nhưng cần ga `< 1050µs`, hệ thống tự động `reset()` bộ PID để tránh tích phân I-term gây lật drone khi vừa nhích ga.
* **Cờ an toàn motor vật lý (`BENCH_SPIN_MOTORS`) trong `src/main.cpp`**:
  * Mặc định là `false`: ESC luôn khóa ở 1000µs (an toàn tuyệt đối để test logic FSM & Failsafe).
  * Chuyển thành `true`: ESC phát xung điều khiển thật ra 4 motor BLDC (**BẮT BUỘC THÁO HẾT CÁNH QUẠT!**).
* **Quy trình kiểm thử an toàn Bước 7**:
  1. Nạp code vào ESP32, mở Serial Monitor 115200, bấm ENTER để calibrate.
  2. Kết nối điện thoại vào `DroneTapBay`, truy cập `http://192.168.4.1`.
  3. **Test 1 - Pre-arm check nghiêng**: Nhấc drone nghiêng khoảng $20^\circ - 30^\circ$ rồi bấm nút ARM trên điện thoại $\to$ Màn hình và Serial phải từ chối ARM (`Drone dang bi nghieng qua 15 do!`).
  4. **Test 2 - Pre-arm check ga**: Để drone nằm phẳng, đẩy nhẹ cần ga lên rồi bấm ARM $\to$ Màn hình từ chối (`Can ga chua ve 0!`).
  5. **Test 3 - ARM thành công**: Đặt phẳng, ga ở đáy, bấm ARM $\to$ Trạng thái chuyển sang `>> ARMED <<`, đèn LED sáng liên tục.
  6. **Test 4 - Crash Failsafe**: Khi đang ARMED và đẩy nhẹ ga, nghiêng drone quá $45^\circ$ $\to$ Hệ thống lập tức ngắt động cơ về 1000µs, kích hoạt `FAILSAFE` và đèn LED chớp nháy cảnh báo.
  7. **Test 5 - Quay motor thật**: Khi toàn bộ logic trên đã chuẩn xác, chuyển `BENCH_SPIN_MOTORS = true` trong `main.cpp`, nạp lại (ĐÃ THÁO CÁNH) để thấy 4 động cơ BLDC phản ứng thật trên bàn!

### Bước 8 hiện tại (PID Tuning qua Web UI/Flash & Bay thử có dây ràng):
* **Bảng hiệu chỉnh PID trực tuyến (Nút `PID` trên góc phải Web UI)**:
  * Cho phép chỉnh trực tiếp `Angle Kp`, `Rate Kp/Ki/Kd` (Roll/Pitch), `Yaw Kp/Ki` ngay trên điện thoại và lưu vào Flash NVS (`Preferences`) qua `PidStorage`.
  * **Khóa an toàn**: Chỉ cho phép lưu/reset PID khi drone đang `DISARMED`.
  * Có tùy chọn **"Đồng bộ Roll ↔ Pitch"** cho khung chữ X đối xứng.
* **Kiến trúc Dual-Core FreeRTOS & Tối ưu thời gian thực (250Hz / 4ms)**:
  * **Core 1 (`FlightControlTask`, Priority 5, `vTaskDelayUntil` 4ms)**: Chạy độc quyền chuỗi `MPU6050 -> ImuSensor -> ComplementaryFilter -> Failsafe -> FSM -> CascadedPID -> MotorMixer -> ESC`, không bị chen ngang bởi Wi-Fi, Telemetry, Serial hay Flash NVS.
  * **Core 0 (`CommsTelemetryTask`, Priority 1, 50Hz + AsyncTCP)**: Xử lý Wi-Fi SoftAP, DNS Captive Portal (khi DISARMED), gửi Telemetry 10Hz, lưu/reset PID vào Flash NVS, LED và Serial Monitor 4Hz (hiển thị kèm thời gian thực thi `Loop: XXXus`).
  * **Zero-Heap Telemetry & Spinlock**: Giao tiếp 2 nhân qua `FlightSnapshot` bảo vệ bằng `portMUX_TYPE`, đóng gói JSON bằng buffer tĩnh `snprintf()` triệt tiêu phân mảnh RAM.
  * **Chống treo Bus I2C**: Đặt `Wire.setTimeOut(2ms)` và bỏ in UART log trong `readRaw()` khi nhiễu I2C.
  * **Tối ưu Wi-Fi & WebSocket**: Tắt modem sleep ở tầng ESP-IDF (`WIFI_PS_NONE`); Web UI gửi điều khiển `40Hz` kèm phản hồi tức thì (`16ms`) khi kéo cần gạt và kiểm soát nghẽn hàng đợi (`bufferedAmount <= 256`).
  * **Bộ PID mặc định an toàn (Conservative Baseline)**: `Angle Kp = 2.5`, `Rate Kp = 0.45`, `Rate Ki = 0.0`, `Rate Kd = 0.012`, `Yaw Kp = 1.2`, `Yaw Ki = 0.10`, lọc D-term `30Hz`.
* **Quy trình hiệu chỉnh PID (Thứ tự bắt buộc)**:
  1. **Gắn cánh đúng chiều Props Out** (M1/M4 CCW, M2/M3 CW) và **cố định dây ràng bảo vệ / giá test** trước khi test nâng ga.
  2. Giữ `Angle Kp` vừa phải (`2.5–3.5`), chỉnh **Vòng trong (Rate)** trước: tăng `Rate Kp` đến khi vừa chớm rung nhanh thì lùi về `70–80%`, thêm `Rate Kd` để dập rung, thêm `Rate Ki` vừa đủ giữ thăng bằng.
  3. Tăng dần **Vòng ngoài (`Angle Kp`)** để máy bay tự cân bằng nhanh mà không nảy qua lại.
  4. Chỉnh `Yaw Kp / Ki` sau cùng.
