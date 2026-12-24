#include "sdkconfig.h"

#if CONFIG_RC_VOICE_ENGLISH
#include <stdlib.h>

#include "board_inputs.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model_path.h"
#include "rc_console.h"
#include "remote_commands.h"

static const char *TAG = "voice_english";
static const float command_score_threshold = 0.15f;
enum { COMMAND_WINDOW_MS = 5000 };
static const struct {
    const char *phrase;
    car_command_t command;
} words[] = {
    {"move forward", CMD_FORWARD}, {"move backward", CMD_BACKWARD},
    {"turn left", CMD_LEFT}, {"turn right", CMD_RIGHT}, {"stop", CMD_STOP},
    {"reverse", CMD_BACKWARD},
};

static const esp_afe_sr_iface_t *afe;
static esp_afe_sr_data_t *audio;
static i2s_chan_handle_t mic;
static int16_t *pcm;
static int32_t *slots;
static size_t feed_samples;
enum { TRACE_IDLE, TRACE_CLEAN, TRACE_DETECT, TRACE_RESULTS, TRACE_DISPATCH };
static RTC_NOINIT_ATTR volatile struct {
    uint32_t magic;
    uint32_t stage;
    uint32_t frame;
} voice_trace;
#define VOICE_TRACE_MAGIC UINT32_C(0x564f4943)

static bool check_pins(void)
{
    const int pins[] = {CONFIG_RC_VOICE_BCLK, CONFIG_RC_VOICE_WS, CONFIG_RC_VOICE_SD};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        if (!board_inputs_gpio_usable(pins[i]) ||
            (i < 2 && !GPIO_IS_VALID_OUTPUT_GPIO(pins[i]))) return false;
        for (unsigned j = 0; j < i; ++j)
            if (pins[i] == pins[j]) return false;
#if !CONFIG_RC_REMOTE_MOCK
        const int controls[] = {CONFIG_RC_JOYSTICK_X, CONFIG_RC_JOYSTICK_Y,
                                CONFIG_RC_BUTTON_LEFT, CONFIG_RC_BUTTON_RIGHT, CONFIG_RC_BUTTON_STOP};
        for (unsigned j = 0; j < sizeof(controls) / sizeof(controls[0]); ++j)
            if (pins[i] == controls[j]) return false;
#endif
    }
    return true;
}

static void feed_task(void *arg)
{
    size_t filled = 0;
    unsigned chunks = 0, read_errors = 0;
    int low = INT16_MAX, high = INT16_MIN;
    uint64_t next_report = rc_now_ms() + 1000;
    while (true) {
        size_t got = 0;
        esp_err_t result = i2s_channel_read(mic, (uint8_t *)slots + filled,
                                           feed_samples * sizeof(*slots) - filled, &got, 100);
        if (result != ESP_OK || !got) {
            ++read_errors;
            filled = 0;
            vTaskDelay(pdMS_TO_TICKS(10));
        } else {
            filled += got;
            if (filled == feed_samples * sizeof(*slots)) {
                filled = 0;
                ++chunks;
                for (size_t i = 0; i < feed_samples; ++i) {
                    int16_t sample = (int16_t)(slots[i] >> 16);
                    pcm[i] = sample;
                    if (sample < low) low = sample;
                    if (sample > high) high = sample;
                }
                afe->feed(audio, pcm);
            }
        }
        uint64_t now = rc_now_ms();
        if (now >= next_report) {
            ESP_LOGI(TAG, "Mic: chunks=%u read_errors=%u peak_to_peak=%d",
                     chunks, read_errors, chunks ? high - low : 0);
            next_report = now + 1000;
            chunks = read_errors = 0;
            low = INT16_MAX;
            high = INT16_MIN;
        }
    }
}

static bool add_commands(void)
{
    for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        esp_err_t err = esp_mn_commands_add(i + 1, words[i].phrase);
        if (err != ESP_OK) return false;
    }
    return esp_mn_commands_update() == NULL;
}

static void dispatch(const esp_mn_results_t *result)
{
    if (!result || result->num < 1) {
        ESP_LOGI(TAG, "MultiNet: no candidate");
        return;
    }
    int id = result->command_id[0];
    if (id < 1 || (unsigned)id > sizeof(words) / sizeof(words[0])) {
        ESP_LOGI(TAG, "MultiNet invalid command id=%d", id);
        return;
    }
    car_command_t command = words[id - 1].command;
    if (!(result->prob[0] >= command_score_threshold)) {
        ESP_LOGI(TAG, "MultiNet rejected: %s score=%.2f threshold=%.2f",
                 words[id - 1].phrase, result->prob[0], command_score_threshold);
        return;
    }
    if (command != CMD_STOP && !remote_submit_voice(CMD_VOICE_MODE)) {
        ESP_LOGW(TAG, "Cannot queue voice mode");
        return;
    }
    if (remote_submit_voice(command))
        ESP_LOGI(TAG, "Recognized %s (%.2f)", words[id - 1].phrase, result->prob[0]);
    else
        ESP_LOGW(TAG, "Cannot queue voice command");
}

static void detect_task(void *arg)
{
    srmodel_list_t *models = esp_srmodel_init("model");
    const esp_mn_iface_t *mn = NULL;
    model_iface_data_t *model = NULL;
    bool commands_ready = false;
    bool mic_enabled = false;
    if (!models) goto fail;
    char *wake = esp_srmodel_filter(models, "wn9", "hiesp");
    char *english = esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
    if (!wake || !english) goto fail;

    mn = esp_mn_handle_from_name(english);
    if (!mn || !(model = mn->create(english, COMMAND_WINDOW_MS))) goto fail;
    if (esp_mn_commands_alloc(mn, model) != ESP_OK) goto fail;
    commands_ready = true;
    if (!add_commands()) goto fail;
    // The decoder can discard a candidate before it reaches dispatch().
    if (mn->set_det_threshold)
        mn->set_det_threshold(model, command_score_threshold);
    const int command_samples = mn->get_samp_chunksize(model);
    if (command_samples <= 0) goto fail;
    const int command_bytes = command_samples * (int)sizeof(int16_t);

    afe_config_t *config = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (!config) goto fail;
    config->aec_init = false;
    config->wakenet_init = true;
    config->wakenet_model_name = wake;
    afe = esp_afe_handle_from_config(config);
    if (afe) audio = afe->create_from_config(config);
    afe_config_free(config);
    if (!audio || afe->get_feed_channel_num(audio) != 1 ||
        afe->get_fetch_chunksize(audio) != command_samples) goto fail;

    int count = afe->get_feed_chunksize(audio);
    if (count <= 0) goto fail;
    feed_samples = count;
    slots = malloc(feed_samples * sizeof(*slots));
    pcm = malloc(feed_samples * sizeof(*pcm));
    if (!slots || !pcm) goto fail;

    const i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    if (i2s_new_channel(&channel, NULL, &mic) != ESP_OK) goto fail;
    i2s_std_config_t mic_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = CONFIG_RC_VOICE_BCLK,
                     .ws = CONFIG_RC_VOICE_WS, .dout = I2S_GPIO_UNUSED, .din = CONFIG_RC_VOICE_SD},
    };
    mic_config.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    if (i2s_channel_init_std_mode(mic, &mic_config) != ESP_OK ||
        i2s_channel_enable(mic) != ESP_OK) goto fail;
    mic_enabled = true;
    if (xTaskCreatePinnedToCore(feed_task, "voice_feed", 8192, NULL, 4, NULL, 0) != pdPASS)
        goto fail;

    ESP_LOGI(TAG, "Ready: say Hi ESP, then one command (score threshold %.2f)",
             command_score_threshold);
    uint64_t deadline = 0;
    uint64_t audio_wait_until = 0, quiet_until = 0;
    unsigned audio_done = 0;
    uint64_t next_fetch_report = 0;
    for (;;) {
        afe_fetch_result_t *frame = afe->fetch(audio);
        if (!frame || frame->ret_value != ESP_OK || !frame->data ||
            frame->data_size != command_bytes) {
            uint64_t now = rc_now_ms();
            if (now >= next_fetch_report) {
                ESP_LOGW(TAG, "AFE frame unavailable: status=%d bytes=%d",
                         frame ? frame->ret_value : ESP_FAIL, frame ? frame->data_size : 0);
                next_fetch_report = now + 1000;
            }
            deadline = 0;
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        uint64_t now = rc_now_ms();
        if (audio_wait_until) {
            if (remote_audio_done_count() != audio_done) {
                audio_wait_until = 0;
                quiet_until = now + 50;
            } else if (now >= audio_wait_until) {
                ESP_LOGW(TAG, "Listening audio confirmation timed out");
                audio_wait_until = 0;
            }
            continue;
        }
        if (quiet_until) {
            if (now >= quiet_until) {
                quiet_until = 0;
                voice_trace.frame = 0;
                voice_trace.stage = TRACE_CLEAN;
                mn->clean(model);
                voice_trace.stage = TRACE_IDLE;
                deadline = now + COMMAND_WINDOW_MS;
                ESP_LOGI(TAG, "Listening audio finished; say command now");
            }
            continue;
        }
        if (frame->wakeup_state == WAKENET_DETECTED) {
            deadline = 0;
            ESP_LOGI(TAG, "WakeNet detected Hi ESP");
            audio_done = remote_audio_done_count();
            if (remote_submit_voice(CMD_AUDIO_LISTENING))
                audio_wait_until = now + 7000;
            continue;
        }
        if (!deadline || now >= deadline) {
            if (deadline) ESP_LOGI(TAG, "Voice command window expired");
            deadline = 0;
            continue;
        }
        voice_trace.frame++;
        const bool log_frame = voice_trace.frame == 1 || voice_trace.frame % 16 == 0;
        if (log_frame) ESP_LOGI(TAG, "MultiNet detect begin frame=%lu", (unsigned long)voice_trace.frame);
        voice_trace.stage = TRACE_DETECT;
        esp_mn_state_t state = mn->detect(model, frame->data);
        voice_trace.stage = TRACE_IDLE;
        if (log_frame) ESP_LOGI(TAG, "MultiNet detect done frame=%lu state=%d", (unsigned long)voice_trace.frame, state);
        if (state == ESP_MN_STATE_DETECTED) {
            deadline = 0;
            voice_trace.stage = TRACE_RESULTS;
            const esp_mn_results_t *results = mn->get_results(model);
            voice_trace.stage = TRACE_DISPATCH;
            dispatch(results);
            voice_trace.stage = TRACE_IDLE;
        } else if (state == ESP_MN_STATE_TIMEOUT) {
            ESP_LOGI(TAG, "MultiNet timed out");
            deadline = 0;
        }
    }

fail:
    ESP_LOGE(TAG, "Voice startup failed; check models, memory and I2S");
    if (mic_enabled) i2s_channel_disable(mic);
    if (mic) i2s_del_channel(mic);
    free(pcm);
    free(slots);
    if (audio) afe->destroy(audio);
    if (commands_ready) esp_mn_commands_free();
    if (model) mn->destroy(model);
    if (models) esp_srmodel_deinit(models);
    vTaskDelete(NULL);
}

void voice_english_start(void)
{
    if (voice_trace.magic == VOICE_TRACE_MAGIC) {
        ESP_LOGI(TAG, "Previous voice trace: reset=%d stage=%lu frame=%lu", esp_reset_reason(),
                 (unsigned long)voice_trace.stage, (unsigned long)voice_trace.frame);
    }
    voice_trace.magic = VOICE_TRACE_MAGIC;
    voice_trace.stage = TRACE_IDLE;
    voice_trace.frame = 0;
    if (!check_pins()) {
        ESP_LOGW(TAG, "Voice disabled: configure the three INMP441 GPIOs");
        return;
    }
    if (xTaskCreatePinnedToCore(detect_task, "voice_detect", 16384, NULL, 4, NULL, 1) != pdPASS)
        ESP_LOGE(TAG, "Cannot start voice detection task");
}
#endif
