# Nhận diện offline trên tay ESP32-S3 N16R8

Pipeline dự kiến: INMP441 I2S RX 16 kHz, lấy slot theo dây L/R → chuyển signed PCM16 mono đúng gain → AFE NS/VAD → WakeNet → MultiNet tiếng Anh → mapping command ID → car_submit. Dùng buffer giới hạn giữa capture và inference và ghi nhận frame drop. UART hiện inject ID nhận diện bằng văn bản tại ingress; PCM capture, WakeNet, MultiNet và confidence chưa có trong mock.

Thử WakeNet9 và MultiNet7 tiếng Anh sau khi khóa phiên bản ESP-SR tương thích. Bảng Espressif đo WakeNet9 2 kênh khoảng 16 KB RAM nội + 324 KB PSRAM; MultiNet7 khoảng 18 KB RAM nội + 2920 KB PSRAM. Đây là số liệu của hãng từ cấu hình benchmark, cần đo lại cho mono, cộng AFE/buffer/Wi-Fi và kiểm tra kích thước model sau đóng gói. N16R8 có 8 MiB Octal PSRAM theo cấu hình phần cứng; đo heap trong lúc Wi-Fi và audio hoạt động để xác nhận ngân sách. [Benchmark Espressif](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/benchmark/README.html)

Đặt tên partition model theo loader. Thêm model bin vào quy trình flash khi tích hợp và kiểm tra dung lượng ảnh thực tế so với partition. [Model loading](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/flash_model/README.html) · [ESP-SR](https://github.com/espressif/esp-sr) · [ESP-Skainet](https://github.com/espressif/esp-skainet)

Backend sau có thể dùng ESP-DL hoặc TFLite Micro và truyền cùng command ID. [Xiaozhi](https://github.com/78/xiaozhi-esp32) sẽ dùng interface lệnh có cấu trúc, giới hạn nguồn, thời hạn và validate tại xe trước khi chấp nhận từng bước.
