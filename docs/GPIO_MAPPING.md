# GPIO

| Chức năng | ESP32 xe | Tay ESP32-S3 N16R8 |
|---|---|---|
| Motor IN1/IN2/IN3/IN4 | 25/26/27/14 | — |
| HC-SR04 TRIG/ECHO | 5/18 | — |
| MPU6050 SDA/SCL | 21/22 | — |
| Horn | 32 | — |
| Joystick X/Y | — | Hai GPIO ADC1 qua Kconfig; mặc định -1 |
| Nút trái, phải, emergency | — | GPIO qua Kconfig; mặc định -1 |
| Mic BCLK/WS/SD | — | Chờ pinout dev board |
| Console | UART0 mặc định | UART0 mặc định |

Không tái dùng GPIO36/34 của joystick tay ESP32 cũ. board_inputs.c từ chối GPIO trùng, strap 0/3/45/46, GPIO26–37 của bus nhớ, 19/20 USB và 43/44 UART0. Chỉ bật nút/ADC thật sau khi xác nhận pinout, điện áp và khoảng đo. Điều chỉnh dead zone sau khi đo X/Y ở neutral và hai đầu hành trình. [Espressif GPIO S3](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32s3/api-reference/peripherals/gpio.html)
