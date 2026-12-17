# Vấn đề còn mở

- Chưa đo boot PSRAM, ESP-NOW hai chiều, độ trễ hoặc PWM trên thiết bị vì lượt này chỉ build/test host.
- Cần pinout dev board S3, xác định nút emergency và hiệu chuẩn neutral joystick. Logic ADC/cấu hình GPIO có sẵn với mặc định chưa gán.
- Cần xác minh driver L298N hay MX1508, trạng thái enable khi reset và bảo vệ đảo chiều. Đọc HC-SR04 đã được gỡ khỏi firmware xe hiện tại. Nếu tích hợp lại, cần xác minh dây và mức điện áp ECHO.
- Chưa migrate MPU6050, còi và shock telemetry. Firmware mới telemetry trạng thái an toàn, chuyển động yêu cầu và ACK, không dùng IMU làm đầu vào.
- Link thử bàn chưa mã hóa. Cần đo packet loss, ACK RTT và nhiều lần reconnect trước khi sử dụng xe trên sàn.
- Serial mock chèn command nhận diện tại đầu vào dispatcher; PCM, WAV replay, microphone, confidence, ESP-SR, Xiaozhi và TinyML là giai đoạn sau.
