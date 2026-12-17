#include "sdkconfig.h"
#include "voice_kws.h"

#if CONFIG_RC_VOICE_KWS
#include <math.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "remote_commands.h"
#include "board_inputs.h"

#if __has_include("voice_model.generated.h")
#include "voice_model.generated.h"

enum { FRAME = 640, FRAMES = 25, BANDS = 16, CLASSES = 7 };
static const unsigned bins[BANDS] = {4, 6, 8, 11, 14, 18, 23, 29, 36, 45, 56, 70, 87, 108, 134, 166};
static const car_command_t commands[] = {CMD_FORWARD, CMD_BACKWARD, CMD_LEFT, CMD_RIGHT, CMD_STOP};
static i2s_chan_handle_t mic;
static int32_t samples[FRAME];
static float features[FRAMES * BANDS];
static float window[FRAME], coeff[BANDS];
static const char *TAG = "voice_kws";

static bool capture(void)
{
    for (unsigned f = 0; f < FRAMES; ++f) {
        size_t got = 0;
        if (i2s_channel_read(mic, samples, sizeof(samples), &got, 150) != ESP_OK ||
            got != sizeof(samples)) return false;

        for (unsigned b = 0; b < BANDS; ++b) {
            float prev = 0, older = 0;
            for (unsigned i = 0; i < FRAME; ++i) {
                float x = (float)(samples[i] >> 16) * (1.0f / 32768) * window[i];
                float next = x + coeff[b] * prev - older;
                older = prev;
                prev = next;
            }
            float energy = prev * prev + older * older - coeff[b] * prev * older;
            features[f * BANDS + b] = log1pf(fmaxf(energy, 0));
        }
    }
    return true;
}

static void classify(void)
{
    float scores[CLASSES];
    float largest = -INFINITY;
    for (unsigned c = 0; c < CLASSES; ++c) scores[c] = kws_b2[c];
    for (unsigned h = 0; h < KWS_HIDDEN; ++h) {
        float activation = kws_b1[h];
        for (unsigned i = 0; i < FRAMES * BANDS; ++i)
            activation += features[i] * kws_w1[h][i];
        for (unsigned c = 0; c < CLASSES; ++c)
            scores[c] += fmaxf(activation, 0) * kws_w2[c][h];
    }
    unsigned best = 0;
    for (unsigned c = 0; c < CLASSES; ++c) {
        if (scores[c] > largest) {
            best = c;
            largest = scores[c];
        }
    }
    float sum = 0, runner = 0;
    for (unsigned c = 0; c < CLASSES; ++c) {
        float score = expf(scores[c] - largest);
        sum += score;
        if (c != best) runner = fmaxf(runner, score);
    }
    float confidence = 1 / sum;
    if (best >= sizeof(commands) / sizeof(commands[0]) ||
        !(confidence >= 0.85f && (1 - runner) / sum >= 0.25f)) {
        ESP_LOGI(TAG, "Rejected class=%u score=%.2f", best, confidence);
        return;
    }
    if (commands[best] != CMD_STOP && !remote_submit_voice(CMD_VOICE_MODE)) {
        ESP_LOGW(TAG, "Voice mode queue full");
        return;
    }
    if (!remote_submit_voice(commands[best])) ESP_LOGW(TAG, "Voice queue full");
}

static void listen_task(void *arg)
{
    bool ready = false;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (!gpio_get_level(CONFIG_RC_VOICE_BUTTON)) {
            ready = true;
            continue;
        }
        if (!ready) continue;
        ready = false;
        if (i2s_channel_enable(mic) != ESP_OK) continue;
        bool captured = capture();
        if (i2s_channel_disable(mic) != ESP_OK) {
            ESP_LOGE(TAG, "I2S stop failed");
            vTaskDelete(NULL);
            return;
        }
        if (captured) classify();
    }
}

static esp_err_t setup(void)
{
    const int pins[] = {CONFIG_RC_VOICE_BCLK, CONFIG_RC_VOICE_WS, CONFIG_RC_VOICE_SD, CONFIG_RC_VOICE_BUTTON};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        if (!board_inputs_gpio_usable(pins[i]) || (i < 2 && !GPIO_IS_VALID_OUTPUT_GPIO(pins[i])))
            return ESP_ERR_INVALID_ARG;
#if !CONFIG_RC_REMOTE_MOCK
        const int control[] = {CONFIG_RC_JOYSTICK_X, CONFIG_RC_JOYSTICK_Y, CONFIG_RC_BUTTON_LEFT,
                               CONFIG_RC_BUTTON_RIGHT, CONFIG_RC_BUTTON_STOP};
        for (unsigned j = 0; j < sizeof(control) / sizeof(control[0]); ++j)
            if (pins[i] == control[j]) return ESP_ERR_INVALID_ARG;
#endif
        for (unsigned j = 0; j < i; ++j)
            if (pins[i] == pins[j]) return ESP_ERR_INVALID_ARG;
    }
    const gpio_config_t button = {.pin_bit_mask = 1ULL << pins[3], .mode = GPIO_MODE_INPUT,
                                 .pull_down_en = GPIO_PULLDOWN_ENABLE};
    esp_err_t result = gpio_config(&button);
    if (result != ESP_OK) return result;
    const i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    result = i2s_new_channel(&channel, NULL, &mic);
    if (result != ESP_OK) return result;
    const i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = pins[0], .ws = pins[1],
                     .dout = I2S_GPIO_UNUSED, .din = pins[2]},
    };
    result = i2s_channel_init_std_mode(mic, &config);
    if (result == ESP_OK) {
        for (unsigned i = 0; i < FRAME; ++i) window[i] = 0.5f - 0.5f * cosf(2 * M_PI * i / (FRAME - 1));
        for (unsigned b = 0; b < BANDS; ++b) coeff[b] = 2 * cosf(2 * M_PI * bins[b] / FRAME);
        if (xTaskCreate(listen_task, "voice_kws", 4096, NULL, 3, NULL) == pdPASS) return ESP_OK;
        result = ESP_ERR_NO_MEM;
    }
    i2s_del_channel(mic);
    return result;
}

void voice_kws_start(void)
{
    esp_err_t result = setup();
    if (result != ESP_OK) ESP_LOGE(TAG, "Voice disabled: %s", esp_err_to_name(result));
}

#else
void voice_kws_start(void)
{
    ESP_LOGW("voice_kws", "Voice disabled: voice_model.generated.h not installed");
}
#endif
#endif
