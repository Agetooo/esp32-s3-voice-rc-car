# Bộ nhớ firmware

Remote chọn QSPI flash 16 MB theo cấu hình flash DIO, CPU 240 MHz, Octal PSRAM 80 MHz và boot init. SDK coi PSRAM mất là lỗi boot; ứng dụng kiểm tra lại chip báo 8 MiB và log free internal / SPIRAM heap tại startup. Số đo board còn chờ nạp được phê duyệt.

Partition remote gồm NVS, PHY, factory 2 MiB và model 6 MiB. App hiện dùng khoảng 36% factory. Chọn vùng model tạm theo ví dụ 6000 KiB của Espressif, làm tròn lên 6 MiB; điều chỉnh theo kích thước srmodels.bin khi chọn model thực. Vùng còn lại chưa phân bổ. Xe dùng bảng single factory của IDF với baseline flash 2 MB như sdkconfig gốc. [ESP-SR model loading](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/flash_model/README.html)

Dùng heap có capabilities phù hợp: DMA và queue/tác vụ tới hạn ở SRAM nội; SPIRAM ưu tiên ring buffer và tensor/model allocation khi backend hỗ trợ. Log boot heap là snapshot; benchmark sẽ đo high-water, largest block và fragmentation khi Wi-Fi chạy đồng thời với inference.
