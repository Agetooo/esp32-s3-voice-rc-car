#ifndef BOARD_INPUTS_H
#define BOARD_INPUTS_H
#include "esp_err.h"
#include "sdkconfig.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t x;
    uint8_t y;
    bool left;
    bool right;
    bool emergency;
} remote_sample_t;

esp_err_t board_inputs_init(void);
bool board_inputs_gpio_usable(int pin);
bool board_inputs_read(remote_sample_t *sample);
#if CONFIG_RC_REMOTE_MOCK
esp_err_t board_buttons_init(void);
uint8_t board_buttons_read(void);
#endif
#endif
