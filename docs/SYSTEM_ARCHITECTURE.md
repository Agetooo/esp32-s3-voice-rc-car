# Kiến trúc hệ thống

```text
Remote ESP32-S3 N16R8
  Joystick ADC1 / mock -> normalizer --+
  Serial mock voice / ESP-SR (sau) ----+-> Mode + dispatcher -> Codec -> ESP-NOW
                                                                       |
Car ESP32                                                              |
  Original PWM <- Motor adapter <- Safety + lease <- Codec <- ESP-NOW ---+
                                                    |
                                                    +-> ACK / status
```

Hai firmware dùng chung rc_protocol để serialize và validate, rc_radio chỉ sao chép datagram vào queue. Safety là single writer bên xe. Remote xử lý joystick định kỳ và voice theo event độc lập với inferencer tương lai. Xe tự cấp session và dùng đồng hồ local monotonic để xét tuổi queue, link và command.

Manual giữ quan hệ giữa chênh lệch joystick và tốc độ. Voice dùng lệnh rời rạc. Joystick lệch có thể chuyển về manual, khi neutral gửi mẫu trung tính định kỳ. Emergency có đường đi từ nút hoặc console và latch tại xe. Timeout và emergency có thể dừng đầu ra mà không cần remote. Trạng thái boot/link được biểu diễn bởi session, neutral gate và flags.
