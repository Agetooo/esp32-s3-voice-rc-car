# Kế hoạch migration

1. Giữ Git history và mã SPP làm tham chiếu. Build server_remote cho ESP32-S3 N16R8 và client_car cho ESP32 gốc với adapter ESP-NOW chung.
2. Xác minh bằng host rằng joystick/voice dùng cùng wire format, xe tự dừng khi timeout, và session mới cần neutral. Build hai ảnh mock. Thử hai board trên bàn sau khi được phép nạp.
3. Xác nhận pinout board S3, lắp lại joystick/nút, đo điểm giữa và biên ADC, kiểm tra thao tác emergency. Xác minh driver và mức ECHO trên xe trước khi bật Kconfig motor thật.
4. Xác nhận PSRAM boot, thêm INMP441 và capture I2S. Đóng gói ESP-SR với model tiếng Anh, kiểm tra kích thước từng ảnh và đo bộ nhớ/jitter trước khi tối ưu.
5. Đo ESP-NOW, cơ cấu an toàn và pipeline AI theo kế hoạch benchmark. Sau khi voice offline ổn định mới đánh giá model tiếng Việt hoặc Xiaozhi.
