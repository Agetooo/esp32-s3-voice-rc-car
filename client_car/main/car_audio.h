#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    AUDIO_READY,
    AUDIO_LISTENING,
    AUDIO_OBSTACLE_FRONT,
    AUDIO_OBSTACLE_REAR,
    AUDIO_TEST_TONE
} car_audio_clip_t;

esp_err_t car_audio_init(void);
void car_audio_play(car_audio_clip_t clip);
void car_audio_play_listening(uint32_t session, uint32_t sequence);
bool car_audio_take_done(uint32_t *session, uint32_t *sequence);
