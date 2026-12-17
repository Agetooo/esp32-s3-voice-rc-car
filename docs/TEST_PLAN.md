# Kế hoạch kiểm thử

| Kiểm tra | Môi trường |
|---|---|
| Wire bytes, endian, round-trip, version/length/source sai, rollover, trùng/đảo thứ tự | Host protocol unit test |
| Boot neutral, stale, timeout, session restart, obstacle và emergency reset | Host safety unit test |
| Parser → remote dispatcher → wire → safety → ACK, joystick continuity, mode, manual override, voice timeout khi heartbeat đều | Host integration test |
| Dòng console quá dài, command lạ, ngắt và kết nối lại; đo khoảng cách giữa lệnh stop và log/PWM | Hai board mock rồi profile phần cứng khi được phép |
| Tắt nguồn tay lúc xe chạy, bấm emergency, giữ lệch joystick khi reconnect, stale sensor, mất echo, reboot xe | Hai board và xe kê bánh |
| PSRAM boot fail, cấp phát thất bại, watchdog và radio queue đầy | Fault injection trên dev board |
| Audio overflow/underflow, inference không có kết quả, false accept, wake/command sai | Chờ I2S và ESP-SR |

Kết quả đã chạy ghi trong BUILD_REPORT. ACK và status của test host đi qua codec nhưng chưa dùng radio thật.
