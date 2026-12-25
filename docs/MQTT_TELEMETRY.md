# Gửi dữ liệu tay cầm lên MQTT

```text
xe ── ESP-NOW ── tay cầm ── Wi-Fi ── Mosquitto trên Mac ── Terminal (sau này là web)
```

Chỉ firmware tay cầm (`server_remote`) thay đổi. **Xe đang chạy được thì không cần nạp lại.** MQTT chỉ gửi đi, không nhận lệnh lái. Mất Wi-Fi hoặc tắt broker thì tay cầm vẫn lái xe qua ESP-NOW. Để trống tên Wi-Fi hoặc địa chỉ broker thì phần MQTT tắt hẳn.

## 1. Router

ESP-NOW và Wi-Fi dùng chung một bộ thu phát, nên router phải phát **2.4 GHz, cố định kênh 6**, độ rộng kênh 20 MHz. Không để kênh "Auto". Khác kênh thì tay cầm không vào Wi-Fi, chỉ lái xe như cũ.

Hotspot điện thoại thường không chọn được kênh nên không nên dùng. Mac và tay cầm phải ở cùng một mạng (Mac dùng băng 5 GHz của cùng router vẫn được).

## 2. Broker trên Mac

Cài [Homebrew](https://brew.sh) nếu chưa có, rồi chạy từ thư mục gốc của project:

```sh
cd "/Users/nguyenquangminh/Downloads/esp32-s3-voice-rc-car-feature-web-development"
brew install mosquitto
# Đặt mật khẩu cho tài khoản rccar (gõ hai lần, chữ không hiện ra)
"$(brew --prefix mosquitto)/bin/mosquitto_passwd" -c tools/mosquitto/passwd rccar
# Chạy broker và để nguyên cửa sổ này
"$(brew --prefix mosquitto)/sbin/mosquitto" -c tools/mosquitto/rccar.conf -v
```

Nếu macOS hỏi có cho phép nhận kết nối đến không thì chọn **Allow**. Không chạy `brew services start mosquitto` cùng lúc vì sẽ trùng cổng 1883.

Mở cửa sổ Terminal thứ hai để xem dữ liệu, thay `MAT_KHAU`:

```sh
mosquitto_sub -h localhost -u rccar -P 'MAT_KHAU' -t 'rccar/#' -v
```

Lấy IP của Mac trong mạng Wi-Fi: `ipconfig getifaddr en0`. IP này có thể đổi khi vào lại mạng. Khi đó phải sửa lại địa chỉ broker và nạp lại, hoặc đặt IP cố định cho Mac trên router.

## 3. Cài ESP-IDF v5.4.3 trong VS Code

1. Cài extension **ESP-IDF** của Espressif.
2. `Shift+Cmd+P` → **ESP-IDF: Open ESP-IDF Installation Manager** → cài bản **v5.4.3**. Hoặc dùng Terminal: `brew tap espressif/eim && brew install eim && eim install -i v5.4.3`.
3. **File → Open Folder** và mở riêng thư mục `server_remote`, không mở thư mục gốc.
4. `Shift+Cmd+P` → **ESP-IDF: Select Current ESP-IDF Version** → chọn v5.4.3.

## 4. Cấu hình tay cầm

Cách nhanh: cho Mac vào đúng mạng mà tay cầm sẽ dùng rồi chạy `python3 tools/setup_remote.py` từ thư mục gốc. Script tự lấy IP của Mac, hỏi tên Wi-Fi, mật khẩu Wi-Fi và mật khẩu Mosquitto, rồi lưu vào `server_remote/sdkconfig`. Chạy lại mỗi khi IP hoặc Wi-Fi đổi, sau đó build và nạp lại.

Cách thủ công: `Shift+Cmd+P` → **ESP-IDF: SDK Configuration Editor (menuconfig)**.

| Mục | Giá trị |
|---|---|
| MQTT telemetry → Wi-Fi name / password | Wi-Fi 2.4 GHz ở kênh 6 |
| MQTT telemetry → Broker URI | `mqtt://<IP của Mac>:1883` |
| MQTT telemetry → Broker user / password | `rccar` và mật khẩu đặt ở bước 2 |
| RC radio → Peer station MAC | STA MAC của **xe** |
| RC radio → ESP-NOW channel | `6`, giống xe và router |
| Voice commands → BCLK / WS / SD | `4` / `5` / `6` theo README |

MAC của xe (`8c:45:98:8b:b3:3c`, đọc bằng esptool ngày 25/12/2026) và ba chân mic theo README đã được điền sẵn. **Kiểm tra lại MAC:** cắm xe vào máy, mở Monitor và so với dòng `rc_radio: STA MAC ...`. Sai MAC thì tay cầm không điều khiển được xe.

> Mật khẩu nằm trong `server_remote/sdkconfig`. Git đã bỏ qua file này, nhưng đừng gửi file hoặc nén kèm nó cho người khác. Mật khẩu cũng nằm trong thư mục build và trên board.
>
> **Không chạy "Set Espressif Device Target" / `idf.py set-target` sau khi đã điền**, vì lệnh đó tạo lại `sdkconfig` và mất các giá trị trên. Project đã đặt sẵn `esp32s3`. Nếu máy cũ còn `server_remote/sdkconfig` đang chạy tốt, hãy giữ một bản sao để đối chiếu.

## 5. Build và nạp tay cầm

1. Tháo hoặc kê bánh xe lên trước khi thử.
2. **ESP-IDF: Build Your Project**. Lần đầu cần mạng để tải ESP-SR.
3. Cắm USB tay cầm, **ESP-IDF: Select Port to Use** → chọn cổng dạng `/dev/tty.usbmodem...` hoặc `/dev/cu.usbmodem...`. Chỉ cắm một board để không nạp nhầm.
4. **ESP-IDF: Select Flash Method** → **UART**, rồi **ESP-IDF: Flash Your Project** và **ESP-IDF: Monitor Device**.
5. Không thấy cổng hoặc nạp lỗi: giữ nút **BOOT**, bấm **RESET**, thả BOOT rồi nạp lại. Không dùng `erase_flash`.

Nếu xe chưa nạp lần nào, mở riêng `client_car` và làm tương tự, với Peer MAC là STA MAC của **tay cầm**.

## 6. Kết quả mong đợi

Trong Monitor:

```text
telemetry: Router connected on channel 6
telemetry: MQTT connected; publishing to rccar/telemetry
```

Trong Terminal, mỗi khi có thay đổi và ít nhất mỗi giây một lần:

```text
rccar/status online
rccar/telemetry {"uptime_ms":137000,"command_id":1,"command":"forward","source":"manual","speed":204,"link":true,"moving":true,"blocked":false,"blocked_front":false,"blocked_rear":false,"estop":false}
```

| Trường | Ý nghĩa |
|---|---|
| `command` | Lệnh gần nhất đã gửi: `stop`, `forward`, `backward`, `left`, `right`, `emergency_stop` |
| `source` | `manual` (nút bấm), `voice` (giọng nói), `system` |
| `speed` | Tốc độ đặt 0–255, không phải tốc độ đo được |
| `command_id` | Tăng mỗi khi có lệnh mới |
| `link` | Tay cầm còn nhận được tín hiệu từ xe |
| `moving`, `blocked`, `estop` | Xe báo về: đang chạy, có vật cản, dừng khẩn. Là `null` khi mất kết nối |
| `blocked_front`, `blocked_rear` | Vật cản phía trước, phía sau. Là `null` khi mất kết nối, hoặc khi xe chạy firmware cũ chỉ báo chung |

Hết 5 giây của lệnh giọng nói, `command` vẫn giữ lệnh cuối còn `moving` về `false`. `rccar/status` chuyển thành `offline` khi tay cầm tắt, có thể trễ khoảng 20 giây.

## 7. Xem trên web

Bấm đúp `mo-web.command` ở thư mục gốc. File này bật Mosquitto nếu chưa chạy, đọc mật khẩu đã lưu trong `server_remote/sdkconfig` và mở http://localhost:8137. Trang chỉ xem được trên máy này. Giữ cửa sổ Terminal đó khi xem.

Mở thẳng `web/index.html` thì chạy bản demo với dữ liệu mô phỏng. Phía có vật cản được tô đỏ. Tính năng này cần firmware mới trên cả hai board: **nạp tay cầm trước, xe sau**, vì tay cầm bản cũ sẽ báo mất kết nối khi nhận trạng thái vật cản kiểu mới. Tay cầm không gửi thời điểm nghe thấy “Hi ESP”.

## 8. Khi chưa thấy dữ liệu

| Log của tay cầm | Cách xử lý |
|---|---|
| `MQTT off: set the Wi-Fi name...` | Chưa điền tên Wi-Fi hoặc broker trong menuconfig |
| `Wi-Fi "..." not found on channel 6` | Sai tên, router chưa ở kênh 6, hoặc tay cầm quá xa. Công suất phát đang giới hạn 8 dBm |
| `Router disconnected, reason=15` hoặc `reason=204` | Thường là sai mật khẩu Wi-Fi |
| Vào được router nhưng không có `MQTT connected` | Kiểm tra IP Mac, mật khẩu broker, tường lửa và cửa sổ Mosquitto |
| `No fresh car status` | Lỗi kết nối với xe, kiểm tra MAC và kênh. Không liên quan đến MQTT |

Sau khi có dữ liệu, thử tắt Mosquitto rồi tắt router trong lúc bấm nút (bánh vẫn kê) để xác nhận xe vẫn nghe lệnh.
