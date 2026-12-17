# Offline Edge AI Voice-Controlled RC Car

Firmware tay hỗ trợ [WakeNet9 và MultiNet7 tiếng Anh](docs/ENGLISH_VOICE.md) với INMP441.

Hướng tự huấn luyện lệnh tiếng Việt trên tay điều khiển đã có mã thu I2S, phân loại và gửi lệnh ESP-NOW. [Chuẩn bị dữ liệu và bật tính năng](docs/VIETNAMESE_VOICE.md)

## Phase 1 · Hai ESP32-S3

Firmware xe hiện tại dùng motor thật. Nối IN1/IN2/IN3/IN4 lần lượt vào GPIO4/GPIO5/GPIO6/GPIO7 và nối chung GND. Firmware này chạy với HC-SR04 và MPU6050 đều tắt. Phần MPU6050 bên dưới là sơ đồ của bản ESP32 cũ. Các kết quả Phase 1 bên dưới được ghi với bản mock trước thay đổi này.

Tay điều khiển và xe đều dùng ESP32-S3 với flash 16 MB và Octal PSRAM 8 MiB. Bản kiểm thử dùng USB Serial/JTAG, ESP-NOW unicast và mock motor. Trong mỗi project, chạy `idf.py set-target esp32s3`, cấu hình STA MAC của board bên kia trong **RC radio** và dùng cùng kênh, rồi chạy `idf.py build`. Nạp từ đúng thư mục project bằng `idf.py -p COMx flash` sau khi xác nhận board.

Chạy `python tools/dual_serial_monitor.py --remote COMx --vehicle COMy --log dual-serial.log` với Python có pyserial. Thử `ping 100` trước, rồi dùng `speed 30`, `forward`, `backward`, `left`, `right` và `stop`. Tay in PONG kèm RTT hoặc ACK kèm sequence. Xe chỉ in trạng thái motor. Để thử timeout, gửi `joystick 75 50` rồi `system disconnect`. Gửi `system reconnect`, sau đó `joystick 50 50` để trở về neutral.

[Báo cáo Phase 1](docs/DUAL_ESP32S3_PHASE1.md)

## Thiết kế trước Phase 1

`server_remote` chạy trên ESP32-S3 N16R8 và `client_car` chạy trên ESP32 nguyên bản. Cả hai project dùng ESP-IDF v5.4.3, ESP-NOW unicast và một giao thức lệnh chung. Bản mặc định nhận joystick/voice mô phỏng trên tay và xuất mock motor trên xe. Có thể chạy radio giữa hai board mà động cơ không được khởi tạo.

## Build riêng cho từng board

Trong terminal đã kích hoạt ESP-IDF:

~~~powershell
cd server_remote
idf.py set-target esp32s3
idf.py build
cd ../client_car
idf.py set-target esp32
idf.py build
~~~

Cấu hình `RC_PEER_MAC` trong menu **RC radio** của mỗi project bằng STA MAC của board còn lại. Hai board dùng cùng `RC_WIFI_CHANNEL` (mặc định 6). Để lấy STA MAC có thể đối chiếu MAC Wi-Fi của thiết bị hoặc đọc dòng `rc_radio: STA MAC` sau khi được phép nạp ảnh đầu tiên. Khi peer để trống ứng dụng in MAC và tắt truyền điều khiển. [Giao thức và ACK](docs/COMMUNICATION_PROTOCOL.md)

## Flash và thử bàn sau khi được xác nhận

| Board | Thư mục | Lệnh |
|---|---|---|
| Tay S3 | server_remote | `idf.py -p COMx flash monitor` |
| Xe ESP32 | client_car | `idf.py -p COMy flash monitor` |

Dùng bridge UART0 của từng board, 115200 baud. Gửi từng dòng và kết thúc bằng Enter. Bắt đầu bằng hai ảnh mock và thiết lập peer trước khi thử lệnh.

| Nhập trên tay S3 | Kết quả mong đợi |
|---|---|
| `joystick 75 50`, rồi `joystick 50 50` | Tiến theo giá trị analog mô phỏng rồi neutral |
| `mode voice`, rồi `voice forward` | Chấp nhận voice khi joystick neutral, motor mock về 0 sau 800 ms |
| `voice backward`, `voice left`, `voice right` | Các chuyển động voice hữu hạn |
| `voice speed_up`, `voice slow_down`, `voice stop` | Điều chỉnh tốc độ hoặc dừng |
| `system disconnect`, đợi 300 ms, `system reconnect` | Xe tự dừng, cấp session mới và đợi neutral |
| `system emergency_stop` | Xe latch dừng, tay nhận cờ emergency |

Trên xe mock, `system reset` xóa trạng thái dừng khẩn tại xe. Xem `mock_motor` trên xe và status flags trên tay. `mode manual` trở về điều khiển joystick.

Khi có pinout tay S3, cấu hình GPIO ADC1, hai nút rẽ và nút emergency trong **RC remote hardware**, rồi tắt `RC_REMOTE_MOCK`. Với motor thật, xác minh driver, tắt `RC_CAR_CONSOLE` và bật `RC_PHYSICAL_MOTOR`. Luồng điều khiển hiện tại đã gỡ HC-SR04 và bảo vệ vật cản theo khoảng cách. [GPIO và yêu cầu phần cứng](docs/GPIO_MAPPING.md)

## Microphone và kiểm thử

INMP441 dùng 3,3 V, chung GND, BCLK/WS từ S3 và SD tới I2S RX S3. Cố định L/R theo slot capture và chọn chân còn trống sau khi có pinout. I2S 16 kHz, slot 32 bit dự kiến, chuyển PCM 24 bit trong slot về PCM signed 16-bit. Firmware hiện tại mô phỏng kết quả nhận diện qua UART. [Thiết kế ESP-SR](docs/AI_INFERENCE.md)

~~~sh
cmake -S tests -B tests/build -G Ninja
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
~~~

[Audit](docs/MIGRATION_AUDIT.md) · [Kế hoạch](docs/MIGRATION_PLAN.md) · [Kết quả build](docs/BUILD_REPORT.md) · [Vấn đề còn mở](docs/KNOWN_ISSUES.md)

## Tham chiếu thiết kế Bluetooth Classic ban đầu

Dự án này gồm 2 board ESP32:
- ESP32 Client: gắn trên xe, nhận lệnh điều khiển từ ESP32 Server và điều khiển động cơ, cảm biến, còi.
- ESP32 Server: làm bộ điều khiển từ xa, đọc joystick/ADC và nút bấm rồi gửi dữ liệu qua Bluetooth Classic SPP.

Project này đang dùng ESP-IDF và có thể build/flash trực tiếp từ Visual Studio Code bằng extension ESP-IDF.

---

## 1. Yêu cầu phần mềm

### Cài đặt trước
- VS Code
- Git
- Python 3.10 hoặc 3.11 (khuyến nghị 3.11)
- USB driver cho ESP32 (nếu máy chưa có, cài driver CH340/CP210x tuỳ board)

### Cài đặt ESP-IDF 5.5
Khuyến nghị cài đúng phiên bản ESP-IDF 5.5.x.

Các bước:
1. Mở VS Code.
2. Cài extension: Espressif IDF.
3. Mở Command Palette (Ctrl+Shift+P).
4. Chạy lệnh:
   - "ESP-IDF: Configure ESP-IDF extension"
5. Chọn:
   - ESP-IDF version: 5.5.x
   - Python version: 3.11 (nếu có)
   - Toolchain: tự động download
6. Đợi extension tải toolchain và các package cần thiết.

> Nếu bạn chưa từng cài ESP-IDF, quá trình này có thể mất vài phút và cần kết nối internet.

---

## 2. Mở project đúng thư mục
Dự án có 2 project riêng biệt:
- Thư mục client_car: firmware cho xe
- Thư mục server_remote: firmware cho bộ điều khiển từ xa

Bạn nên mở từng thư mục riêng trong VS Code để build/flash riêng.

Ví dụ:
- Mở thư mục: client_car
- Sau đó mở lại VS Code khác cho: server_remote

---

## 3. Sơ đồ nối dây cho ESP32 Client (xe)
Board này chạy firmware trong thư mục client_car.

### 3.1. Module động cơ L298N
| Chân ESP32 | Chân module L298N | Chú thích |
|---|---|---|
| GPIO25 | IN1 | PWM bánh trái |
| GPIO26 | IN2 | Hướng bánh trái |
| GPIO27 | IN3 | PWM bánh phải |
| GPIO14 | IN4 | Hướng bánh phải |

### 3.2. Cảm biến siêu âm HC-SR04
| Chân ESP32 | Chân HC-SR04 | Chú thích |
|---|---|---|
| GPIO5 | TRIG | Tín hiệu phát xung |
| GPIO18 | ECHO | Tín hiệu nhận xung |

### 3.3. MPU6050
| Chân ESP32 | Chân MPU6050 | Chú thích |
|---|---|---|
| GPIO21 | SDA | I2C Data |
| GPIO22 | SCL | I2C Clock |
| 3V3 | VCC | Cấp nguồn |
| GND | GND | Mass |

### 3.4. Các chân phụ khác
| Chân ESP32 | Chú thích |
|---|---|
| GPIO32 | Còi / relay (được code dùng cho horn) |

### 3.5. Cấp nguồn
- L298N: dùng nguồn 5V riêng cho động cơ nếu cần, đảm bảo nối chung GND với ESP32.
- ESP32: cấp 5V qua USB hoặc bộ nguồn 5V ổn định.

> Nếu động cơ mạnh, nên dùng nguồn riêng cho motor và giữ chung GND với ESP32 để tránh nhiễu.

---

## 4. Sơ đồ nối dây cho ESP32 Server (bộ điều khiển từ xa)
Board này chạy firmware trong thư mục server_remote.

### 4.1. Joystick analog / ADC
Code đang đọc 2 giá trị ADC từ các chân sau:
| Chân ESP32 | Chú thích |
|---|---|
| GPIO36 | ADC đầu vào X (VP) |
| GPIO34 | ADC đầu vào Y (VN) |

### 4.2. Nút bấm và còi
| Chân ESP32 | Chú thích |
|---|---|
| GPIO32 | Nút bấm 1 |
| GPIO33 | Nút bấm 2 |
| GPIO22 | Còi / tín hiệu horn |

### 4.3. Cấp nguồn
- Joystick và nút bấm có thể dùng 3.3V từ ESP32.
- Nếu dùng module nối ngoài, nối GND chung.

---

## 5. Build và flash bằng extension ESP-IDF trên VS Code

### Bước 1: Mở project
- Mở thư mục client_car để build firmware xe.
- Mở thư mục server_remote để build firmware bộ điều khiển từ xa.

### Bước 2: Chọn target
Trong VS Code, chạy lệnh:
- "ESP-IDF: Set Espressif device target"
- Chọn: esp32

### Bước 3: Build project
Bạn có thể dùng một trong các cách sau:
- Nhấn biểu tượng Build trong thanh công cụ ESP-IDF
- Hoặc chạy lệnh: "ESP-IDF: Build your project"

### Bước 4: Chọn cổng COM/tty
- Kết nối ESP32 bằng cáp USB.
- Chạy lệnh:
  - "ESP-IDF: Select Port"
- Chọn cổng COM tương ứng (ví dụ COM3, COM4, /dev/ttyUSB0)

### Bước 5: Flash firmware
- Chạy lệnh:
  - "ESP-IDF: Flash your project"
- Extension sẽ tự động build lại nếu cần rồi nạp code vào board.

### Bước 6: Mở Serial Monitor
- Chạy lệnh:
  - "ESP-IDF: Monitor your device"
- Tốc độ baud: 115200

---

## 6. Cách nạp code cho từng board

### 6.1. Nạp firmware cho xe (client_car)
1. Mở thư mục client_car trong VS Code.
2. Đảm bảo ESP-IDF đã cấu hình xong.
3. Build.
4. Flash.
5. Mở monitor để xem log.

### 6.2. Nạp firmware cho bộ điều khiển (server_remote)
1. Mở thư mục server_remote trong VS Code.
2. Build.
3. Flash.
4. Mở monitor.

> Hai firmware là hai project riêng. Không dùng chung một build output.

---

## 7. Khởi động và kiểm tra
Sau khi flash xong:
- ESP32 Server: nên hiện log Bluetooth Server và chờ client kết nối.
- ESP32 Client: sẽ kết nối tới server qua Bluetooth Classic SPP.
- Nếu kết nối thành công, xe sẽ nhận lệnh điều khiển từ bộ điều khiển.

### Kiểm tra nhanh
- Nhấn nút trên server, xem log có xuất hiện thông tin không.
- Nếu xe không chạy, kiểm tra lại:
  - Cáp nối động cơ và GND
  - Cổng USB đã được nhận đúng
  - Board đã chọn đúng target esp32
  - Firmware đã flash đúng project

---

## 8. Gỡ lỗi thường gặp

### Lỗi không thấy cổng COM
- Kiểm tra cáp USB
- Cài driver phù hợp cho chip USB của board
- Thử cắm lại board

### Build lỗi thiếu ESP-IDF
- Chạy lại "ESP-IDF: Configure ESP-IDF extension"
- Đảm bảo đã chọn ESP-IDF 5.5.x

### Bluetooth không kết nối
- Đảm bảo cả 2 board đều đang chạy firmware đúng
- Kiểm tra board ESP32 có hỗ trợ Bluetooth Classic
- Nếu dùng board không chuẩn, có thể bị lỗi về module hoặc pin

### Động cơ không chạy
- Kiểm tra nguồn 5V cho motor driver
- Kiểm tra GND chung giữa ESP32 và driver
- Kiểm tra chân GPIO nối đúng với code

---

## 9. Ghi chú quan trọng
- Dự án này dùng ESP-IDF 5.5.x, không nên dùng phiên bản cũ hơn.
- Mỗi thư mục client_car và server_remote là một project riêng.
- Nếu bạn muốn sửa code, hãy mở đúng thư mục project trước khi build.

---

## 10. Tóm tắt nhanh
- Cài VS Code + ESP-IDF 5.5.x
- Cài extension Espressif IDF
- Mở đúng thư mục project
- Build và Flash qua extension
- Theo đúng bảng chân GPIO ở trên

Nếu bạn cần, mình có thể tiếp tục viết thêm một phiên bản README có hình ảnh sơ đồ nối dây rõ hơn hoặc tạo file PDF/PNG sơ đồ cho từng board.
