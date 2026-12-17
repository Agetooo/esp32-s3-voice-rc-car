# Điều khiển giọng nói tiếng Việt offline

Tính năng tùy chọn chỉ chạy trên ESP32-S3 của tay điều khiển. Một lần bấm nút thu một giây từ INMP441, lấy đặc trưng phổ log và chạy bộ phân loại MLP nhỏ bằng C. Kết quả đi qua queue lệnh hiện có rồi qua ESP-NOW. Lớp lời nói khác, tiếng nền và kết quả dưới ngưỡng bị bỏ qua. Nhấn một lần chỉ tạo tối đa một lệnh chuyển động.

| Câu nói | Thư mục |
|---|---|
| Tiến lên | tien_len |
| Lùi lại | lui_lai |
| Rẽ trái | re_trai |
| Rẽ phải | re_phai |
| Dừng xe | dung_xe |
| Lời nói ngoài bộ lệnh | loi_khac |
| Im lặng hoặc tiếng môi trường, kể cả motor | tieng_nen |

## Huấn luyện

- Tạo `dataset/train/<nhãn>/` và `dataset/test/<nhãn>/`. Mỗi file WAV phải là PCM signed 16-bit, mono, 16 kHz, đúng một giây. Thu cùng cách bắt đầu nói ngay sau khi bấm. Tách người nói giữa tập train và test.
- Chạy `python -m pip install numpy scikit-learn` rồi `python tools/train_voice_kws.py dataset` từ gốc repo. Script tạo `server_remote/main/voice_model.generated.h` và báo kết quả trên tập test riêng. Số mẫu tối thiểu để script chạy chỉ dùng để kiểm tra pipeline.
- Kiểm tra nhiều người nói, tiếng motor, lời ngoài bộ lệnh và nút STOP trước khi thử chuyển động thật. Ngưỡng 0,85 và khoảng cách 0,25 với hạng nhì là giá trị khởi đầu, cần đánh giá bằng dữ liệu thực.

## Kết nối và build

Nối INMP441 với 3V3 và GND, kéo L/R xuống GND để thu slot trái. Nối SCK với BCLK, WS với WS, SD với SD theo pinout của tay điều khiển. Nút thoại active high nối vào 3V3 khi bấm. Chọn GPIO trong `idf.py menuconfig` → **Vietnamese voice commands**, bật `RC_VOICE_KWS` rồi build lại `server_remote`. Chân mặc định chưa gán. Firmware kiểm tra chân trùng, chân dành riêng và xung đột với joystick thật. Nếu thiếu model, firmware ghi log vô hiệu voice và tiếp tục điều khiển hiện có.

Nhấn nút rồi nói ngay một cụm lệnh. Khi nhận một lệnh di chuyển hợp lệ, tay yêu cầu voice mode rồi gửi lệnh. Joystick vẫn có thể lấy lại quyền điều khiển và xe vẫn áp dụng thời hạn lệnh. Log kết quả chưa phải phép đo độ chính xác hoặc xác nhận motor chạy.
