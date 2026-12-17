# Safety trên xe ESP32

Xe boot ở trạng thái dừng, chờ neutral. Kconfig mặc định chỉ xuất mock motor. Kích hoạt driver cần vô hiệu console mock và xác nhận đúng driver/dây. Luồng điều khiển hiện tại đã gỡ đầu vào HC-SR04 và các lệnh cảm biến giả lập.

Frame sai hoặc cũ bị bỏ. Link timeout 300 ms dừng xe, đổi session, chờ neutral mới. Command manual tối đa 300 ms và cần cập nhật liên tục; voice tối đa 5 giây từ lúc nhận (đồng hồ xe) và heartbeat không gia hạn. Duty mục tiêu giới hạn 255/255, kể cả tỷ lệ rẽ. Tăng/giảm speed không gia hạn lệnh. Khi có emergency, xe latch và giữ PWM ở trạng thái dừng. Bench reset chỉ chạy ở console xe khi obstacle đã clear và xoay session; profile thật dùng xác nhận tại xe bằng power cycle với điều kiện dây/driver an toàn và neutral mới.

Car task đăng ký TWDT có panic. Dừng phần mềm cần được kiểm tra bằng logic analyzer với motor kê bánh khi có phê duyệt. Cần xác minh hành vi enable lúc reset, đảo chiều dưới tải và đo gia tốc trước khi quyết định ramp.
