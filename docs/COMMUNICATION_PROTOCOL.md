# ESP-NOW v2

Unicast STA MAC cấu hình trên cả hai thiết bị, chung kênh 1–11 (mặc định 6). Không kết nối AP. Callback kiểm tra MAC nguồn/đích, kích thước, marker/version rồi sao chép vào queue với timeout 0. Codec kiểm tra payload trong task.

| Byte | Trường |
|---|---|
| 0–1 | ASCII R, version 2 |
| 2 | Type 1 command, 2 status |
| 3 | Command ID, 0 dừng, 1 tiến, 2 lùi, 3 trái, 4 phải, 5 tăng, 6 giảm, 7 manual, 8 voice, 9 emergency, 10 heartbeat |
| 4 | Nguồn, 0 manual, 1 voice, 2 system |
| 5 | Speed 0–255 |
| 6 | Steering dự trữ bằng 0, hướng hiện biểu diễn bằng command ID |
| 7 | Flags status: bit 0 ACK, bit 1 obstacle, bit 2 emergency, bit 3 motor command active, bit 4 voice, bit 5 obstacle front, bit 6 obstacle rear |
| 8–9 | Duration ms little-endian, manual tối đa 300 và voice tối đa 5000 |
| 10–13 | Session uint32 little-endian do xe cấp |
| 14–17 | Sequence uint32 little-endian; status trả sequence cuối nhận để ACK |

Xe cấp session ngẫu nhiên không-zero tại boot và xoay sau 300 ms link timeout hoặc reset emergency bench. Trong session, so sánh số hiệu modulo 32 bit bằng cửa sổ nửa miền. Packet cũ, trùng, sai session và frame sai không refresh lease. Sau session mới cần mẫu joystick neutral; tay purge voice queue và cần chọn lại voice mode. Tay gửi mẫu joystick hoặc heartbeat khoảng 50 ms; xe trả status khoảng 50 ms (lượng tử theo vòng 20 ms).

ACK biểu thị xe đã nhận frame hợp lệ và xét chính sách; có thể từ chối chuyển động do obstacle, mode hoặc neutral gate. Bit active cũng chỉ là trạng thái lệnh, chưa có phản hồi cơ khí. Trạng thái trả về không phụ thuộc ESP-NOW send callback. Stale dựa trên tuổi queue nội bộ, session và sequence; thời gian hai thiết bị không trừ trực tiếp.

MAC filter là đủ cho thử bàn cô lập. Link chưa có khóa LMK/PMK và không xác thực nguồn ở cấp ứng dụng; cần cấu hình ESP-NOW encryption trước khi dùng tích hợp thực tế ngoài bàn thử. [ESP-NOW ESP-IDF 5.4](https://docs.espressif.com/projects/esp-idf/en/v5.4/esp32s3/api-reference/network/esp_now.html)
