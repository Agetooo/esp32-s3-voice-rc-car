# Kế hoạch benchmark

| Chỉ số | Cách đo |
|---|---|
| Accuracy và confusion matrix | Tập file audio có nhãn, tách theo người nói, nhóm theo lệnh, khoảng cách, tiếng động cơ và SNR. Báo cáo đúng/tổng. |
| False acceptance và false rejection | Negative stream tiếng nền/hội thoại, báo false accepts/giờ và dương tính bị bỏ lỡ/tổng ca dương. Tách wake và command. |
| Latency inference | esp_timer_get_time trước/sau mỗi fetch/detect, thu p50/p95/max theo frame. |
| End-to-end / motor response | Timestamp audio/packet, quyết định và adapter. Khi có phần cứng đo GPIO marker và PWM trên logic analyzer. |
| RAM/PSRAM và stack | heap_caps_get_free_size, minimum_free_size, largest_free_block cho INTERNAL và SPIRAM, uxTaskGetStackHighWaterMark cho từng task. |
| Flash và model | idf.py size, kích thước bin và ảnh model thực. |
| CPU và tải đồng thời | FreeRTOS runtime stats theo task và đo jitter vòng 20 ms dưới tải Wi-Fi + AI. |
| Radio, ACK và reconnect | ACK RTT từ lúc gửi đến nhận status mang sequence trên cùng clock S3. Đo one-way với hai GPIO marker chung logic analyzer. Ghi số sequence được xác nhận bằng instrumentation kiểm thử, số frame gửi và số phiên reconnect. ACK định kỳ có thể bỏ qua sequence trung gian nên không suy packet loss trực tiếp từ khoảng trống trên log ACK. |
| Stability và dừng | Thử lặp mất nguồn tay, đo deadline link/voice và emergency, chạy soak với radio + motor mock rồi với I2S. Ghi heap thấp nhất, watchdog và reset reason. |

Lưu commit, cấu hình, module, model, số mẫu và điều kiện đo. Host và UART mock đo logic/time path, mẫu lab đo firmware trên board. Chưa có số đo inference, PSRAM, jitter hay độ trễ motor thực tế của xe.
