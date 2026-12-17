# FreeRTOS

| Board / task | Priority | Stack | Nhịp |
|---|---:|---:|---|
| S3 joystick | 5 | 3072 B | 50 ms, queue ghi đè mẫu mới |
| S3 dispatcher | 6 | 4096 B | 20 ms, tối đa 8 status mỗi lượt |
| ESP32 car_safety | 8 | 4096 B | 20 ms, tối đa 8 frame mỗi lượt, reset TWDT |
| UART0 mock | 4 | 3072 B | Block chờ byte UART |
| ESP-NOW RX | IDF Wi-Fi | IDF | Không chờ queue |

Queue status/voice/joystick của tay dài 12/8/1; xe có queue radio 16. Emergency và cờ mô phỏng mất kết nối dùng atomic; một task sở hữu các trạng thái còn lại. Không cấu hình core affinity cho các task mới. Sau khi thêm audio, dùng ring buffer có giới hạn giữa capture và inference và kiểm tra high-water trước khi thay đổi priority.
