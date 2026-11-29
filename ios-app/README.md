# DroneTapBay iOS App (SwiftUI + UDP Binary 50Hz)

Ứng dụng iOS Native viết bằng **SwiftUI + `Network.framework` (`NWConnection` UDP)** để điều khiển `DroneTapBay` ở độ trễ cực thấp (không qua trình duyệt/TCP).

## Cách lấy file `.ipa` và cài lên iPhone từ Windows (không cần máy Mac)

### Bước 1: Build tự động file `.ipa` bằng GitHub Actions (miễn phí)
1. Push thư mục dự án lên một repository GitHub của bạn.
2. Vào tab **Actions** trên GitHub → chọn workflow **Build iOS IPA (DroneTapBay)** → bấm **Run workflow**.
3. Chờ ~2–3 phút, tải artifact **`DroneTapBay-iOS-IPA`** về máy Windows rồi giải nén để lấy file **`DroneTapBay.ipa`**.

### Bước 2: Cài `DroneTapBay.ipa` lên iPhone bằng Sideloadly (Windows)
1. Cài **Sideloadly** trên Windows (và iTunes bản tải từ Apple, không phải Microsoft Store).
2. Cắm iPhone vào máy tính qua cáp USB → bấm **Tin cậy máy tính này**.
3. Mở Sideloadly, kéo thả file `DroneTapBay.ipa` vào, nhập Apple ID của bạn và bấm **Start**.
4. Trên iPhone:
   - Vào **Cài đặt → Cài đặt chung → Quản lý VPN & Thiết bị** → bấm **Tin cậy** chứng chỉ Apple ID.
   - Bật **Chế độ nhà phát triển (Developer Mode)** tại **Cài đặt → Quyền riêng tư & Bảo mật → Chế độ nhà phát triển** (nếu iOS 16+ yêu cầu).

### Bước 3: Kết nối bay
1. Cấp nguồn cho ESP32 `DroneTapBay` (chờ ~2 giây hiệu chuẩn MPU6050 xong).
2. Trên iPhone, kết nối Wi-Fi **`DroneTapBay`** (mật khẩu: `drone1234`).
3. Mở app **DroneTapBay** → bấm **Cho phép (Allow)** khi iOS hỏi quyền **Mạng cục bộ (Local Network)**.
4. Khi góc trên bên trái hiện **`UDP 50Hz` + `XXms`** (xanh lá) là đã sẵn sàng điều khiển!

## Nếu bạn có máy Mac (Xcode)
```bash
cd ios-app
brew install xcodegen
xcodegen generate
open DroneTapBay.xcodeproj
```
Chọn Team Apple ID của bạn trong *Signing & Capabilities* rồi bấm `Cmd + R` để chạy thẳng lên iPhone.
