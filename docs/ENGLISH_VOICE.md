# Điều khiển bằng giọng nói tiếng Anh

Firmware tay điều khiển dùng ESP-SR 2.6.2, WakeNet9 và MultiNet7 tiếng Anh. Model có sẵn, không cần tự thu dữ liệu huấn luyện. Khi tay báo sẵn sàng, nói **“Hi ESP”**, rồi nói một lệnh trong khoảng 3,5 giây.

| Lệnh | Hành động |
|---|---|
| move forward | Tiến |
| move backward | Lùi |
| turn left | Rẽ trái |
| turn right | Rẽ phải |
| stop | Dừng |

Mỗi lần đánh thức chỉ nhận tối đa một lệnh. Điểm tối thiểu là 0,15 cho cả năm lệnh. Lệnh tiến và lùi có thời hạn 5 giây; lệnh rẽ trái và rẽ phải có thời hạn 2 giây. Tiến và lùi mặc định dùng 80% (204/255). Rẽ trái và phải giữ các cặp PWM gốc 100/255 và 255/80. STOP và mất liên lạc dừng xe sớm hơn. Cần đánh giá ngưỡng với mic và môi trường thật.

## Kết nối và build

Nối INMP441 vào 3V3 và GND, kéo L/R xuống GND để chọn kênh trái. Chọn chân SCK/BCLK, WS và SD theo sơ đồ board tay điều khiển. Từ `server_remote`, chạy `idf.py -B build-phase1 menuconfig` rồi khai báo ba GPIO trong **Voice commands**. Các chân mặc định để trống, firmware sẽ bỏ qua nhận diện cho tới khi được cấu hình đúng.

Giữ lựa chọn **WakeNet9 Hi ESP** và **MultiNet7 English** trong menu ESP Speech Recognition. Trong PowerShell, đặt `$env:PYTHONUTF8 = "1"` để script đóng gói ESP-SR có thể in ký tự Unicode, rồi chạy `idf.py -B build-phase1 build`. Khi nạp tay điều khiển bằng `idf.py -B build-phase1 -p COMx flash monitor`, lệnh flash nạp cả firmware lẫn phân vùng `model`. Đối chiếu COM với MAC của tay trước khi nạp. Thử log nhận lệnh khi motor chưa cấp nguồn.

Model chạy offline trên tay. Mã thử nghiệm tự huấn luyện tiếng Việt vẫn có thể chọn bằng cách tắt English trong **Voice commands**. [Tài liệu MultiNet](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/speech_command_recognition/README.html)

Phân vùng app của tay là 3 MiB. Phân vùng `model` là 6 MiB, bắt đầu tại `0x310000`. Dùng lệnh `idf.py flash` của bản build này để nạp cùng bảng phân vùng và model tương ứng.
