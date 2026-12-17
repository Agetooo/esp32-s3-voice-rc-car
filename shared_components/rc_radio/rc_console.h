#ifndef RC_CONSOLE_H
#define RC_CONSOLE_H
#include "esp_err.h"
#include <stdint.h>

typedef void (*rc_line_handler_t)(const char *line);
esp_err_t rc_console_start(rc_line_handler_t handler);
uint64_t rc_now_ms(void);
#endif
