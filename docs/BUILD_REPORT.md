# Báo cáo build và test

Ngày 09/12/2026, trên workspace Windows. Base `e1023b9`, nhánh `feature/esp32s3-edge-ai-remote`. ESP-IDF v5.4.3, Xtensa GCC toolchain esp-14.2.0_20250730, Python 3.11. Đã chạy `idf.py set-target esp32s3` trong server_remote và `idf.py set-target esp32` trong client_car, sau đó `idf.py build` và `idf.py size` riêng cho mỗi project.

## Kết quả build

| Project | Target | Ảnh ứng dụng | Dung lượng file | Partition app | Trống theo check_sizes |
|---|---|---|---:|---:|---:|
| server_remote | esp32s3 | build/rc_edge_remote.bin | 763.152 byte | 2 MiB | 64% |
| client_car | esp32 | build/rc_car.bin | 754.032 byte | 1 MiB | 28% |

Cả hai build trả exit code 0 và sinh bootloader, partition table và ảnh ứng dụng. Ảnh tay cấu hình flash 16 MB, ESP32-S3 CPU 240 MHz, Octal PSRAM 80 MHz. Xe cấu hình flash 2 MB theo baseline. Remote model ở 0x210000, kích thước 6 MiB, để trống trong ảnh mock. Xem [cấu hình bộ nhớ](MEMORY_ARCHITECTURE.md).

Trong lần build đầu từ thư mục chính đã sửa thứ tự include FreeRTOS trên remote, sửa đoạn chèn driver bị trùng với khối comment cũ và bổ sung ESP ROM ELFs vào môi trường build. Build cuối dùng đúng hai target nói trên.

## Kết quả test

| Kiểm tra | Kết quả |
|---|---|
| GCC C99 WSL, -Wall -Wextra -Werror, test_control | PASS |
| GCC C99 WSL, -Wall -Wextra -Werror, test_console_pipeline | PASS |
| Cross-compile riêng translation unit espnow_main.c với motor thật, console tắt | PASS, kiểm tra biên dịch |
| Cross-compile riêng translation unit edge_main.c với joystick thật, mock tắt | PASS, kiểm tra biên dịch |

Hai test host dùng code parser/dispatcher/codec/safety thật. Kết quả cross-compile tùy chọn không thay thế build toàn ảnh profile phần cứng. Chưa nạp board, kích hoạt động cơ, chạy inference, đo RAM/PSRAM runtime hoặc truyền gói ESP-NOW thật.

## Tệp thay đổi

- **Tay điều khiển** · `server_remote/.gitignore`, `CMakeLists.txt`, `sdkconfig.defaults`, `partitions.csv`. Trong `server_remote/main/` thêm `CMakeLists.txt`, `Kconfig.projbuild`, `board_inputs.c/.h`, `edge_main.c`, `remote_commands.c/.h`.
- **Xe** · `client_car/.gitignore`, `CMakeLists.txt`, `sdkconfig.defaults`. Trong `client_car/main/` thay cấu hình CMake và thêm `Kconfig.projbuild`, `espnow_main.c`, `car_safety.c/.h`. Chỉnh `components/motor_driver/l298n_driver.c/.h` và `components/ultrasonic/ultrasonic.c`. Đổi vị trí ba tệp cấu hình/lock cũ sang `client_car/legacy/`.
- **Dùng chung** · Thêm `shared_components/rc_radio/` với `CMakeLists.txt`, `Kconfig`, `rc_radio.c/.h`, `rc_console.c/.h`, `rc_protocol.c/.h`.
- **Kiểm thử** · `tests/.gitignore`, `tests/CMakeLists.txt`, `tests/test_control.c`, `tests/test_console_pipeline.c`.
- **Tài liệu** · Cập nhật `README.md` và tạo các tài liệu trong `docs/`.
