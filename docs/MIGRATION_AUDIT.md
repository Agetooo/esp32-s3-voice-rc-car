# Audit firmware ESP32 gốc

| Module | Phân loại | Kết quả audit |
|---|---|---|
| client_car Bluetooth | REPLACE | Bluedroid BTDM và Classic SPP master, MAC ghi cứng, discovery rồi connect. Callback sao chép vào queue 10 phần tử, có thể chờ 10 tick quy đổi. CLOSE chỉ xoá handle. ESP32-S3 cần transport khác. |
| Protocol | MODIFY | Hai bản header packed. Control ID 0x01 dài 3 byte direction 0–4 và speed 0–255. Shock 0x04 và horn 0x05 dài 2 byte. Text 0x02 dài 64 byte, nhánh nhận của xe thiếu kiểm tra kích thước. SPP là stream nhưng code coi mỗi callback là một frame. |
| Motor DC | KEEP / MODIFY | LEDC low-speed 5 kHz, 8 bit, hai kênh; tiến duty trực tiếp, lùi duty 255 − speed với chân hướng mức cao. Rẽ dùng cả hai bánh tiến, duty trái/phải 100/255 và 255/80. Thứ tự vật lý trái/phải cần kiểm chứng. Giữ driver gốc. Driver mới gọi cùng mapping GPIO/PWM đồng bộ. Rẽ của ESP-NOW giữ tỷ lệ và áp dụng giới hạn biên độ. |
| HC-SR04 | MODIFY | TRIG GPIO5, ECHO GPIO18. Đo bằng esp_timer và busy wait trong critical section. Task gọi API theo mét với hằng MAX_DISTANCE_CM=500, cần sửa đơn vị và giới hạn thời gian. GPIO error có đường return trước khi nhả critical section. |
| Tránh vật cản | REPLACE | Ngưỡng dưới 0,25 m tăng cờ stop_now không đồng bộ. Motor chỉ kiểm tra cờ khi nhận gói tiến tiếp theo. Lỗi đo giữ nguyên giá trị cũ. Chưa có thuật toán lái tự động. |
| MPU6050 | MODIFY | I2C0, SDA21/SCL22, địa chỉ 0x68, polling 20 ms, ngưỡng chênh lệch Z 0,5 g, nghỉ 500 ms khi có shock. Queue shock gửi giá trị 111. Task Bluetooth của xe chỉ lấy shock sau khi có dữ liệu SPP tới. Dùng lại driver sau khi xác nhận bus và chân. |
| Joystick ESP32 | KEEP | ADC1 CH0/CH6 (GPIO36/34), 50 ms, scale 0–100. So sánh X với Y, vùng chết ±2, PWM chuẩn hóa theo trục thấp hơn. Tay S3 chọn hai GPIO ADC1 phù hợp, giữ công thức tốc độ và bỏ mẫu lỗi; GPIO các nút được cấu hình theo board. |
| Nút/còi remote | MODIFY | ISR nút gửi queue GPIO, timer giữ nút phát lặp lệnh rẽ. ISR horn GPIO22 gửi SPP trực tiếp. Task shock dùng notification và GPIO5. Bản ESP-NOW đọc hai nút mỗi mẫu ADC, telemetry horn/shock chờ port. |
| Điều phối / watchdog | NEW | Task gốc BT và motor chạy core 1, ưu tiên 5, queue điều khiển 10, motor chờ vô hạn. MPU task ưu tiên 6, không ghim core. Remote có queue ADC, GPIO, SPP, timer và task notification. Đồng bộ chủ yếu qua queue, driver I2C có mutex; logic ứng dụng không có mutex/semaphore bảo vệ stop_now hoặc spp_handle. |
| Speech / mock | NEW | Gốc chưa có audio hoặc voice. S3 nhận ID lệnh mô phỏng qua UART0 rồi dispatch qua ESP-NOW. Xe chạy ESP32 và không có model. |

## Build và phụ thuộc gốc

- Root CMake đặt project sever_remote nhưng main và component của tay nằm dưới server_remote, thiếu CMake project riêng theo hướng dẫn README. Hai include remote trỏ vào components/adc/adc_module.h trong khi file nằm trực tiếp dưới components. Giữ SPP làm tham chiếu và thêm project ESP-NOW riêng.
- sdkconfig gốc của root và xe chọn ESP32, flash 2 MB, Bluedroid + Classic + SPP, tick 100 Hz. Lock xe ghi IDF 5.5.3, i2cdev 2.1.2, mpu6050 2.1.9 và helpers 1.4.0, cả ba khai báo hỗ trợ S3. i2cdev chọn I2C master trên IDF ≥5.3 theo CMake. Cần build/bench riêng cho đường cảm biến thật.
- Cả hai build mới dùng sdkconfig riêng. Cấu hình SPP cũ của xe nằm trong client_car/legacy. LEDC low-speed, GPIO, UART, I2C và esp_timer đều có API trên S3. Chân vật lý, đơn vị đo và cách đợi echo là những điểm cần sửa trước khi nối phần cứng.
- README ghi L298N nhưng mã driver từng nhắc MX1508. Kiểm tra module và cách nối EN trước khi dùng truth table PWM. README cũng ghi GPIO34 là VN và GPIO22 là horn chung; source thực tế dùng ADC1 CH6 và GPIO22 làm đầu vào nút horn.
