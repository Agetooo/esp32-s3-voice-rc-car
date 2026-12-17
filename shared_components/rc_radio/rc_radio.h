#ifndef RC_RADIO_H
#define RC_RADIO_H
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "rc_protocol.h"

typedef struct {
    uint64_t received_ms;
    uint8_t bytes[RC_FRAME_SIZE];
} rc_rx_t;

esp_err_t rc_radio_start(const char *peer_mac, unsigned channel, QueueHandle_t inbox);
esp_err_t rc_radio_send(const rc_frame_t *frame);
#endif
