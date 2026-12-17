#include "rc_console.h"

#include "driver/usb_serial_jtag.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static rc_line_handler_t handle_line;

uint64_t rc_now_ms(void)
{
    return (uint64_t)esp_timer_get_time() / 1000;
}

static void serial_task(void *arg)
{
    char line[80];
    size_t used = 0;
    bool discard = false;
    for (;;) {
        uint8_t byte;
        if (usb_serial_jtag_read_bytes(&byte, 1, portMAX_DELAY) != 1) continue;
        if (byte == '\r' || byte == '\n') {
            if (used && !discard) {
                line[used] = '\0';
                handle_line(line);
            }
            used = 0;
            discard = false;
        } else if (byte < 32 || byte > 126 || used == sizeof(line) - 1) {
            discard = true;
        } else if (!discard) {
            line[used++] = byte;
        }
    }
}

esp_err_t rc_console_start(rc_line_handler_t handler)
{
    usb_serial_jtag_driver_config_t config = {.rx_buffer_size = 256, .tx_buffer_size = 256};
    esp_err_t result = usb_serial_jtag_driver_install(&config);
    if (result != ESP_OK) return result;
    handle_line = handler;
    return xTaskCreate(serial_task, "rc_serial", 3072, NULL, 4, NULL) == pdPASS
        ? ESP_OK : ESP_ERR_NO_MEM;
}
