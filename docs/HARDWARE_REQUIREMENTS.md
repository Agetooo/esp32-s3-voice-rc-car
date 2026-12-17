# Yêu cầu phần cứng

| Hạng mục | Yêu cầu |
|---|---|
| Tay điều khiển | ESP32-S3 N16R8 (đã xác nhận module), flash 16 MB, Octal PSRAM 8 MB, kiểm tra tên dev board và pinout. |
| Joystick và nút | Giữ joystick và các nút hiện tại, cấp 3,3 V, chọn hai ADC1 sau khi đối chiếu pinout. Cấu hình nút trái, phải và emergency; có thể gán nút horn cũ sang emergency. |
| Xe | ESP32, DC motors, driver, nguồn, cơ khí và dây gốc. Source dùng IN1/2/3/4 và LEDC, ghi chú gọi MX1508 trong khi README gọi L298N, vì vậy cần đối chiếu module thực tế và đường EN. |
| Cảm biến xe | HC-SR04 nếu đã lắp, ECHO về mức 3,3 V. MPU6050 và còi giữ dây hiện hành, tích hợp telemetry sau. |
| Bổ sung cho voice | INMP441 hoặc I2S mic 3,3 V, dây BCLK/WS/SD, nối L/R cố định, decoupling theo breakout. Chốt chân sau khi có sơ đồ dev board. |
| Dụng cụ thử | Hai cổng UART0 3,3 V hoặc bridge trên board, giá kê bánh, logic analyzer, phương án ngắt nguồn. Loa và amplifier có thể bổ sung sau. |

Mock mặc định cho phép hai board thử radio và telemetry mà không khởi tạo GPIO/PWM motor.
