#include "car_audio.h"

#include <stdint.h>
#include <string.h>
#include "driver/i2s_std.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

extern const uint8_t ready_start[] asm("_binary_system_ready_wav_start");
extern const uint8_t ready_end[] asm("_binary_system_ready_wav_end");
extern const uint8_t listening_start[] asm("_binary_listening_wav_start");
extern const uint8_t listening_end[] asm("_binary_listening_wav_end");
extern const uint8_t front_start[] asm("_binary_obstacle_front_wav_start");
extern const uint8_t front_end[] asm("_binary_obstacle_front_wav_end");
extern const uint8_t rear_start[] asm("_binary_obstacle_rear_wav_start");
extern const uint8_t rear_end[] asm("_binary_obstacle_rear_wav_end");

static const struct {
    const uint8_t *start, *end;
    const char *name;
} clips[] = {
    {ready_start, ready_end, "system_ready"},
    {listening_start, listening_end, "listening"},
    {front_start, front_end, "obstacle_front"},
    {rear_start, rear_end, "obstacle_rear"}
};
static const char *TAG = "car_audio";
static QueueHandle_t queue;
static QueueHandle_t done_queue;
static i2s_chan_handle_t tx;
static pcnt_unit_handle_t signal_counters[3];
static const int speaker_pins[] = {8, 9, 10};
typedef struct {
    car_audio_clip_t clip;
    uint32_t session, sequence;
} audio_request_t;

static uint32_t le32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool wave_pcm(const uint8_t *p, size_t len, const uint8_t **data, size_t *bytes)
{
    if (len < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return false;
    bool format_ok = false;
    for (size_t offset = 12; offset + 8 <= len;) {
        const uint8_t *chunk = p + offset;
        size_t size = le32(chunk + 4);
        offset += 8;
        if (size > len - offset) return false;
        if (!memcmp(chunk, "fmt ", 4)) {
            const uint8_t *fmt = p + offset;
            format_ok = size >= 16 && fmt[0] == 1 && !fmt[1] &&
                fmt[2] == 1 && !fmt[3] && le32(fmt + 4) == 16000 &&
                fmt[14] == 16 && !fmt[15];
        } else if (!memcmp(chunk, "data", 4) && format_ok) {
            *data = p + offset;
            *bytes = size & ~(size_t)1;
            return true;
        }
        offset += size + (size & 1);
    }
    return false;
}

static void init_signal_counters(void)
{
    for (unsigned i = 0; i < 3; ++i) {
        pcnt_unit_handle_t unit = NULL;
        pcnt_channel_handle_t channel = NULL;
        const pcnt_unit_config_t unit_cfg = {
            .low_limit = -30000, .high_limit = 30000, .flags.accum_count = 1,
        };
        const pcnt_chan_config_t channel_cfg = {
            .edge_gpio_num = speaker_pins[i], .level_gpio_num = -1,
            .flags.io_loop_back = 1,
        };
        esp_err_t err = pcnt_new_unit(&unit_cfg, &unit);
        if (err == ESP_OK) err = pcnt_new_channel(unit, &channel_cfg, &channel);
        if (err == ESP_OK) err = pcnt_channel_set_edge_action(channel, PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                                              PCNT_CHANNEL_EDGE_ACTION_HOLD);
        if (err == ESP_OK) err = pcnt_unit_add_watch_point(unit, 30000);
        if (err == ESP_OK) err = pcnt_unit_enable(unit);
        if (err == ESP_OK) signal_counters[i] = unit;
        else {
            ESP_LOGW(TAG, "GPIO%d counter unavailable: %s", speaker_pins[i], esp_err_to_name(err));
            if (channel) pcnt_del_channel(channel);
            if (unit) pcnt_del_unit(unit);
        }
    }
}

static void begin_signal_measurement(void)
{
    for (unsigned i = 0; i < 3; ++i) {
        if (!signal_counters[i]) continue;
        pcnt_unit_clear_count(signal_counters[i]);
        pcnt_unit_start(signal_counters[i]);
    }
}

static void finish_signal_measurement(void)
{
    for (unsigned i = 0; i < 3; ++i) {
        if (!signal_counters[i]) continue;
        pcnt_unit_stop(signal_counters[i]);
        int count = 0;
        if (pcnt_unit_get_count(signal_counters[i], &count) == ESP_OK)
            ESP_LOGI(TAG, "Signal GPIO%d: %d rising edges", speaker_pins[i], count);
    }
}

static void audio_task(void *arg)
{
    audio_request_t request;
    int16_t stereo[512];
    while (xQueueReceive(queue, &request, portMAX_DELAY) == pdPASS) {
        car_audio_clip_t clip = request.clip;
        const bool tone = clip == AUDIO_TEST_TONE;
        const char *name = tone ? "test_tone_1kHz" : clips[clip].name;
        const uint8_t *data = NULL;
        size_t bytes = 2 * 16000 * 3;
        if (!tone && !wave_pcm(clips[clip].start, clips[clip].end - clips[clip].start, &data, &bytes)) {
            ESP_LOGW(TAG, "Invalid WAV: %s", clips[clip].name);
            continue;
        }
        if (clip == AUDIO_LISTENING) {
            // Recordings may contain a long silent tail. Keep 40 ms after speech.
            size_t last = bytes;
            while (last >= 2) {
                int16_t sample = (int16_t)(data[last - 2] | (uint16_t)data[last - 1] << 8);
                if (sample > 128 || sample < -128) break;
                last -= 2;
            }
            if (last && last + 1280 < bytes) bytes = last + 1280;
        }
        ESP_LOGI(TAG, "Playing %s", name);
        esp_err_t ret = i2s_channel_enable(tx);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Enable failed: %s", esp_err_to_name(ret));
            continue;
        }
        // Establish stable I2S clocks before the first speech sample.
        memset(stereo, 0, sizeof(stereo));
        size_t written;
        for (unsigned i = 0; i < 8; ++i)
            i2s_channel_write(tx, stereo, sizeof(stereo), &written, 100);
        if (tone) begin_signal_measurement();
        static const int16_t sine[] = {0, 4592, 8485, 11087, 12000, 11087, 8485, 4592,
                                       0, -4592, -8485, -11087, -12000, -11087, -8485, -4592};
        while (bytes) {
            size_t count = bytes / 2;
            if (count > 256) count = 256;
            for (size_t i = 0; i < count; ++i) {
                int16_t sample = tone ? sine[i % 16] :
                    (int16_t)(data[2*i] | (uint16_t)data[2*i+1] << 8);
                stereo[2*i] = stereo[2*i+1] = sample;
            }
            size_t written = 0;
            ret = i2s_channel_write(tx, stereo, count * 4, &written, 100);
            if (ret != ESP_OK || written != count * 4) {
                if (ret == ESP_OK) ret = ESP_FAIL;
                break;
            }
            if (!tone) data += count * 2;
            bytes -= count * 2;
        }
        // Let the final DMA samples finish playing.
        memset(stereo, 0, sizeof(stereo));
        for (unsigned i = 0; i < 2; ++i)
            i2s_channel_write(tx, stereo, sizeof(stereo), &written, 100);
        vTaskDelay(pdMS_TO_TICKS(40));
        if (tone) finish_signal_measurement();
        i2s_channel_disable(tx);
        ESP_LOGI(TAG, "Finished %s (%s)", name, esp_err_to_name(ret));
        if (ret == ESP_OK && request.session) xQueueOverwrite(done_queue, &request);
    }
}

esp_err_t car_audio_init(void)
{
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = 4;
    channel.dma_frame_num = 128;
    esp_err_t ret = i2s_new_channel(&channel, &tx, NULL);
    if (ret != ESP_OK) return ret;
    const i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = 8, .ws = 9, .dout = 10, .din = I2S_GPIO_UNUSED},
    };
    ret = i2s_channel_init_std_mode(tx, &config);
    if (ret != ESP_OK) { i2s_del_channel(tx); return ret; }
    init_signal_counters();
    queue = xQueueCreate(4, sizeof(audio_request_t));
    done_queue = xQueueCreate(1, sizeof(audio_request_t));
    if (!queue || !done_queue || xTaskCreate(audio_task, "car_audio", 4096, NULL, 4, NULL) != pdPASS) {
        if (queue) vQueueDelete(queue);
        if (done_queue) vQueueDelete(done_queue);
        queue = NULL;
        done_queue = NULL;
        i2s_del_channel(tx);
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "I2S speaker ready GPIO8/9/10");
    return ESP_OK;
}

void car_audio_play(car_audio_clip_t clip)
{
    audio_request_t request = {.clip = clip};
    if (queue && (unsigned)clip <= AUDIO_TEST_TONE &&
        xQueueSend(queue, &request, 0) != pdPASS) ESP_LOGW(TAG, "Audio queue full");
}

void car_audio_play_listening(uint32_t session, uint32_t sequence)
{
    audio_request_t request = {.clip = AUDIO_LISTENING, .session = session, .sequence = sequence};
    if (queue && xQueueSend(queue, &request, 0) != pdPASS) ESP_LOGW(TAG, "Audio queue full");
}

bool car_audio_take_done(uint32_t *session, uint32_t *sequence)
{
    audio_request_t request;
    if (!done_queue || xQueueReceive(done_queue, &request, 0) != pdPASS) return false;
    *session = request.session;
    *sequence = request.sequence;
    return true;
}
