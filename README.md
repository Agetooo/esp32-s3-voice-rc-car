# ESP32-S3 Offline Edge AI Voice-Controlled RC Car

Xe điều khiển từ xa sử dụng **2 board ESP32-S3 N16R8** (16 MB Flash, 8 MB Octal PSRAM) giao tiếp **ESP-NOW unicast** độ trễ thấp, tích hợp **nhận diện giọng nói offline (ESP-SR: WakeNet9 + MultiNet7)** trên tay điều khiển, **loa phản hồi giọng nói I2S** và **cảm biến tránh vật cản hồng ngoại MH-IR01 trước/sau** trên xe.

---

## 1. Tổng quan kiến trúc

```text
┌─────────────────────────────────────────────┐
│  Tay điều khiển · server_remote (ESP32-S3)  │
│  • Mic INMP441 (I2S) → WakeNet9 + MultiNet7 │
│  • 4 nút bấm vật lý (Tiến/Lùi/Trái/Phải)    │
│  • Console USB Serial/JTAG (bench test)     │
└──────────────────────┬──────────────────────┘
                       │ ESP-NOW Unicast (Wi-Fi Ch. 6)
                       │ Frame 18 byte · Session · Seq · ACK
┌──────────────────────▼──────────────────────┐
│  Xe điều khiển · client_car (ESP32-S3)      │
│  • Car Safety: timeout 300 ms, E-Stop,      │
│    chặn vật cản theo hướng                  │
│  • Motor driver (L298N / MX1508, LEDC PWM)  │
│  • 2× cảm biến hồng ngoại MH-IR01 Trước/Sau │
│  • Loa I2S (MAX98357A) phát cảnh báo WAV    │
└─────────────────────────────────────────────┘
```

### Cấu trúc thư mục
- `server_remote/` — Firmware tay điều khiển (ESP-SR giọng nói tiếng Anh / KWS tiếng Việt, nút bấm, ESP-NOW).
- `client_car/` — Firmware xe (an toàn chuyển động `car_safety`, điều khiển motor PWM, cảm biến MH-IR01, loa I2S `car_audio`).
- `shared_components/rc_radio/` — Giao thức đóng gói/giải mã frame (`rc_protocol`), tầng truyền nhận ESP-NOW (`rc_radio`) và console USB Serial/JTAG (`rc_console`).
- `tests/` — Host unit test cho codec giao thức, pipeline điều khiển và logic an toàn (`car_safety`).
- `tools/` — Script giám sát song song 2 cổng serial (`dual_serial_monitor.py`) và huấn luyện KWS tiếng Việt (`train_voice_kws.py`).
- `docs/` — Tài liệu kiến trúc, giao thức, thiết kế an toàn, bộ nhớ và giọng nói.

---

## 2. Sơ đồ nối dây phần cứng

> **Lưu ý chung cho ESP32-S3 N16R8:** Tránh sử dụng `GPIO 26–37` (bus Flash & Octal PSRAM), `GPIO 19–20` (USB Serial/JTAG), `GPIO 0 / 3 / 45 / 46` (strapping) và `GPIO 43–44` (UART0).

### 2.1. Board xe — `client_car` (ESP32-S3 N16R8)

| Module | Chân module | GPIO ESP32-S3 | Ghi chú |
|---|---|---|---|
| **Motor Driver** (L298N / MX1508) | `IN1` | `GPIO 4` | PWM bánh trái (LEDC 5 kHz, 8-bit) |
| | `IN2` | `GPIO 5` | Chiều bánh trái |
| | `IN3` | `GPIO 6` | PWM bánh phải |
| | `IN4` | `GPIO 7` | Chiều bánh phải |
| **Loa I2S** (MAX98357A) | `BCLK` | `GPIO 8` | I2S bit clock (16 kHz, 16-bit) |
| | `LRC` / `WS` | `GPIO 9` | I2S word select |
| | `DIN` | `GPIO 10` | I2S data out |
| **MH-IR01 Trước (Front)** | `OUT` | `GPIO 39` | Active-LOW (`0` = có vật cản), bật pull-up nội |
| **MH-IR01 Sau (Rear)** | `OUT` | `GPIO 38` | Active-LOW (`0` = có vật cản), bật pull-up nội |

- **Cấp nguồn MH-IR01:** khuyên dùng `VCC → 3V3`, `GND → GND` (mức logic `OUT` đúng 3.3V, an toàn trực tiếp cho ESP32-S3). Nếu cấp `5V` để tăng tầm quét, nên nối tiếp thêm điện trở `10 kΩ` trên dây `OUT → GPIO`. Chỉnh tầm phát hiện bằng biến trở xanh trên module.
- **Cấp nguồn Motor:** dùng nguồn pin riêng cho mạch động lực và **nối chung `GND`** với ESP32-S3.

### 2.2. Board tay điều khiển — `server_remote` (ESP32-S3 N16R8)

| Module | Chân module | GPIO ESP32-S3 | Ghi chú |
|---|---|---|---|
| **Microphone I2S** (INMP441) | `SCK` / `BCLK` | `GPIO 4` | `VCC → 3V3`, `GND → GND`, `L/R → GND` (kênh trái) |
| | `WS` | `GPIO 5` | 16 kHz, slot 32-bit → PCM 16-bit |
| | `SD` | `GPIO 6` | Dữ liệu I2S RX |
| **4 nút bấm điều khiển** | Tiến (`FORWARD`) | `GPIO 7` | Active-LOW (pull-up nội, bấm nối `GND`) |
| | Lùi (`BACKWARD`) | `GPIO 8` | Active-LOW |
| | Rẽ trái (`LEFT`) | `GPIO 9` | Active-LOW |
| | Rẽ phải (`RIGHT`) | `GPIO 10` | Active-LOW |

---

## 3. Tính năng điều khiển & an toàn

### 3.1. Điều khiển giọng nói tiếng Anh (Offline ESP-SR 2.6.2)
Nói từ khóa đánh thức **`"Hi ESP"`** → xe phát âm thanh `"listening"` → nói 1 lệnh trong cửa sổ 5 giây:

| Câu lệnh | Hành động | Thời lượng tự chạy | Tốc độ mặc định |
|---|---|---|---|
| `move forward` | Tiến | 5 giây | 204 / 255 (80%) |
| `move backward` / `reverse` | Lùi | 5 giây | 204 / 255 (80%) |
| `turn left` | Rẽ trái | **2 giây** | PWM vi sai (255 / 80) |
| `turn right` | Rẽ phải | **2 giây** | PWM vi sai (100 / 255) |
| `stop` | Dừng ngay | — | 0 |

Xem chi tiết tại [docs/ENGLISH_VOICE.md](docs/ENGLISH_VOICE.md) (và hướng dẫn tự huấn luyện tiếng Việt tại [docs/VIETNAMESE_VOICE.md](docs/VIETNAMESE_VOICE.md)).

### 3.2. Tránh vật cản & cơ chế an toàn trên xe
- **Chặn vật cản theo hướng (MH-IR01, chống nhiễu 3 mẫu = 60 ms):**
  - **Vật cản phía trước (`GPIO 39`):** lập tức dừng và chặn lệnh `FORWARD / LEFT / RIGHT`, **vẫn cho phép `BACKWARD`** để lùi thoát, đồng thời phát loa `obstacle_front.wav` (cooldown 3 giây).
  - **Vật cản phía sau (`GPIO 38`):** lập tức dừng và chặn lệnh `BACKWARD`, **vẫn cho phép `FORWARD`**, đồng thời phát loa `obstacle_rear.wav` (cooldown 3 giây).
  - Bật sẵn pull-up nội nên nếu chỉ gắn 1 cảm biến, kênh còn lại tự giữ trạng thái thông thoáng.
- **Mất kết nối (Link Timeout 300 ms):** tự động dừng motor, xoay session mới và yêu cầu tín hiệu neutral trước khi nhận lệnh chạy lại.
- **Emergency Stop & Watchdog:** hỗ trợ dừng khẩn chốt trạng thái (`estop`) và giám sát Task Watchdog (TWDT) cho vòng lặp `car_safety`.

---

## 4. Build và Flash (ESP-IDF v5.4.3)

Yêu cầu cài **ESP-IDF v5.4.3** (cùng Python 3.11 và Ninja). Hai thư mục `client_car` và `server_remote` là **2 project độc lập**.

### 4.1. Cấu hình ghép đôi MAC (ESP-NOW)
Trong từng project, mở `idf.py -B build-phase1 menuconfig` → **RC radio**:
- Đặt `RC_PEER_MAC` = STA MAC của board còn lại.
- Đặt cùng `RC_WIFI_CHANNEL` (mặc định kênh `6`).

*(Có thể xem STA MAC của mỗi board trong log khởi động: `rc_radio: STA MAC xx:xx:xx:xx:xx:xx`).*

### 4.2. Build & Flash cho xe (`client_car`)
```powershell
cd client_car
idf.py -B build-phase1 set-target esp32s3
idf.py -B build-phase1 build
idf.py -B build-phase1 -p COMx flash monitor
```

### 4.3. Build & Flash cho tay điều khiển (`server_remote`)
```powershell
cd server_remote
$env:PYTHONUTF8 = "1"
idf.py -B build-phase1 set-target esp32s3
idf.py -B build-phase1 build
# Lần đầu nạp cả firmware + phân vùng model (6 MiB):
idf.py -B build-phase1 -p COMy flash monitor
# Các lần sau chỉ sửa code C (không đổi model ESP-SR), dùng app-flash cho nhanh:
idf.py -B build-phase1 -p COMy app-flash
```

---

## 5. Lệnh kiểm tra qua USB Serial/JTAG (115200 baud)

### Trên xe (`client_car`)
- `ir` hoặc `sensor` — In trạng thái cảm biến MH-IR01 trước (`GPIO39`) và sau (`GPIO38`).
- `audio ready` / `audio listening` / `audio front` / `audio rear` / `audio tone` — Test loa I2S.
- `system emergency_stop` / `system reset` / `system reboot` — Test dừng khẩn và khởi động lại.

### Trên tay điều khiển (`server_remote`)
- `help`, `status`, `ping [count]` — Kiểm tra trạng thái & độ trễ RTT ESP-NOW.
- `speed 1..100`, `forward`, `backward`, `left`, `right`, `stop` — Gửi lệnh test trực tiếp.
- `mode voice`, `voice forward`, `voice left`, `voice right`, `voice stop` — Giả lập lệnh giọng nói.
- `system disconnect` / `system reconnect` / `system emergency_stop` — Test mất kết nối và dừng khẩn.

### Theo dõi song song 2 board
```powershell
python tools/dual_serial_monitor.py --remote COMy --vehicle COMx --log dual-serial.log
```

---

## 6. Chạy Unit Test trên Host

```powershell
cmake -S tests -B tests/build -G Ninja
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
```

---

## 7. Tài liệu tham khảo thêm
- [Kiến trúc hệ thống](docs/SYSTEM_ARCHITECTURE.md)
- [Giao thức ESP-NOW & ACK](docs/COMMUNICATION_PROTOCOL.md)
- [Thiết kế an toàn](docs/SAFETY_DESIGN.md)
- [Gửi dữ liệu tay cầm lên MQTT](docs/MQTT_TELEMETRY.md)
- [Giọng nói tiếng Anh (ESP-SR)](docs/ENGLISH_VOICE.md) · [Giọng nói tiếng Việt (KWS)](docs/VIETNAMESE_VOICE.md)
- [Kiến trúc bộ nhớ & phân vùng](docs/MEMORY_ARCHITECTURE.md) · [Thiết kế FreeRTOS](docs/FREERTOS_DESIGN.md)
