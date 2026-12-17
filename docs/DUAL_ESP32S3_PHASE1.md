# Phase 1 · Hai ESP32-S3

Nhánh `feature/dual-esp32s3-migration` được tạo từ workspace đã import repository. Giữ các thay đổi sẵn có, mã SPP và cấu hình ESP32 cũ làm tham chiếu. Môi trường build dùng Windows 11 Pro, Git 2.56.1, Python 3.11.9, ESP-IDF 5.4.3, esptool 4.14.0, CMake và Ninja.

## Nhận diện phần cứng

| Board | Vai trò | Cổng khi vào ROM bootloader | MAC | Flash | PSRAM do esptool báo |
|---|---|---|---|---|---|
| A | Tay điều khiển | COM10 | 8C:45:98:90:B8:EC | 16 MB | Embedded 8 MB, 3,3 V |
| B | Xe | COM11 | 8C:45:98:8A:34:28 | 16 MB | Embedded 8 MB, 3,3 V |

Hai chip ESP32-S3 revision v0.2, USB Serial/JTAG, flash quad ID 68:4018. Cổng COM8/COM9 ban đầu không trả lời esptool. Sau khi vào BOOT, Windows cấp COM10/COM11. MAC phân biệt hai chip. COM6 thuộc modem Samsung.

## Audit và migration

- Mã SPP cũ nhận joystick/nút, truyền hướng và duty, và dùng task motor với LEDC. Hai project Phase 1 dùng ESP-NOW unicast, kênh 6, queue ở callback và safety/timeout ở task xe. [Audit mã gốc](MIGRATION_AUDIT.md)
- Các lệnh tiến, lùi, rẽ, dừng và điều tốc đi qua bộ xử lý hướng/tốc độ hiện có và in mock motor. ADC1 và nút tay dùng mapping cấu hình được. Firmware thử bàn không cấu hình chân motor, ADC joystick hay cảm biến. Driver LEDC, đường I2C/MPU6050 và còi cũ còn trong source, chờ pinout và kiểm chứng phần cứng. HC-SR04 đã được gỡ khỏi firmware chạy.
- Các GPIO flash/PSRAM, USB và strap cần kiểm tra trước khi gán chân vật lý. GPIO motor ESP32 cũ không được dùng cho S3. Chưa triển khai nhận diện giọng nói hoặc thư viện AI.
- PING/PONG mang cùng session và sequence. Remote tính RTT bằng đồng hồ monotonic của chính nó. ACK command là frame riêng trả về sequence khi xe đã xử lý frame hợp lệ. Mock motor log xác nhận đầu ra; ACK không phải phản hồi cơ khí. Heartbeat/status và lệnh định kỳ duy trì session; lệnh console hết hạn độc lập.

## Tệp Phase 1

`client_car` và `server_remote` cập nhật cấu hình ESP32-S3, flash, PSRAM và USB console. `client_car/main/espnow_main.c` xử lý PING và ACK trong task, `server_remote/main/edge_main.c` nhận lệnh bench qua serial, và `shared_components/rc_radio` định nghĩa frame và USB Serial/JTAG. `tools/dual_serial_monitor.py` đọc hai cổng và lưu log. Cấu hình peer của hai board nằm trong `sdkconfig` cục bộ.

## Kết quả build, nạp và kiểm thử ngày 11/12/2026

| Project | Target | App binary | Phân vùng app | Flash |
|---|---|---:|---:|---|
| server_remote | esp32s3 | 746.688 byte | 2 MiB, còn 64% | COM10, hash đã xác minh |
| client_car | esp32s3 | 743.984 byte | 1 MiB, còn 29% | COM11, hash đã xác minh |

Hai ảnh dùng flash DIO 16 MB, Octal PSRAM 80 MHz và USB Serial/JTAG. Sau khi nạp, dùng watchdog reset để khởi động ứng dụng khi reset RTS chưa đưa hai board vào trạng thái phản hồi serial. Cả hai firmware đã báo PSRAM runtime 8.388.608 byte. Không dùng `erase_flash`.

| Kiểm tra | Kết quả trên hai board |
|---|---|
| PING/PONG ở kênh 6 | 100/100 PONG hợp lệ, không mất lượt trong đợt đo |
| RTT của đợt 100 gói | Trung bình 15 ms, nhỏ nhất 14 ms, lớn nhất 35 ms, đo trên tay điều khiển |
| ACK lệnh | 7/7 ACK đúng sequence, gồm lần gửi lại sau reconnect và reboot |
| Lệnh qua USB console | Tiến, lùi, trái, phải và STOP đều khớp trạng thái mock. `speed 30` cho giá trị 76/255 |
| Timeout | Ngừng gửi trên tay, xe ghi link timeout và đầu ra mock về 0 |
| Reconnect | Joystick giữ lệch không làm lệnh cũ chạy lại. Sau khi đưa về neutral, PING và lệnh mới thành công |
| Reset xe | Xe reboot, tạo session mới, nhận PING và lệnh mới trở lại |
| Dual monitor | Đã thử script trực tiếp trên COM10/COM11 với `status` và `ping` |

Hai test host về codec/safety và pipeline cũng pass. Kiểm thử xe dùng mock motor. Joystick, PWM, còi và cảm biến vật lý cần kiểm tra ở giai đoạn có dây và pinout xác nhận. [Log serial thực tế](DUAL_ESP32S3_TEST.log)
