#include <stdatomic.h>
#include <inttypes.h>
#include <string.h>

#include "car_safety.h"
#include "car_audio.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_task_wdt.h"
#include "freertos/task.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "l298n_driver.h"
#include "rc_console.h"
#include "rc_radio.h"
#include "sdkconfig.h"

static QueueHandle_t radio_inbox;
enum { LOCAL_STOP = 1, LOCAL_RESET = 2, LOCAL_REBOOT = 4 };
static atomic_uint local_actions;
static const char *TAG = "rc_car";

#if CONFIG_RC_IR_ENABLE
typedef struct {
    const char *name;
    int gpio;
    bool enabled;
    bool blocked;
    uint8_t hit_streak;
    uint8_t clear_streak;
} ir_channel_t;

static ir_channel_t ir_front = {.name = "front", .gpio = CONFIG_RC_IR_FRONT_GPIO};
static ir_channel_t ir_rear = {.name = "rear", .gpio = CONFIG_RC_IR_REAR_GPIO};

static bool ir_gpio_usable(int pin)
{
    if (!GPIO_IS_VALID_GPIO(pin)) return false;
#if CONFIG_IDF_TARGET_ESP32S3
    if (pin == 0 || pin == 3 || pin == 19 || pin == 20 ||
        (pin >= 26 && pin <= 37) ||
        pin == 43 || pin == 44 || pin == 45 || pin == 46 || pin == 48 ||
        (pin >= 4 && pin <= 10)) {
        return false;
    }
#endif
    return true;
}

static void ir_init_channel(ir_channel_t *ch)
{
    if (ch->gpio < 0) {
        ESP_LOGI("rc_ir", "%s IR disabled", ch->name);
        return;
    }
    if (!ir_gpio_usable(ch->gpio)) {
        ESP_LOGE("rc_ir", "%s IR rejected unsafe GPIO%d", ch->name, ch->gpio);
        return;
    }
    ESP_ERROR_CHECK(gpio_reset_pin((gpio_num_t)ch->gpio));
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << ch->gpio,
        .mode = GPIO_MODE_INPUT,
#if CONFIG_RC_IR_ACTIVE_LOW
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
#else
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
#endif
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    ch->enabled = true;
    ESP_LOGI("rc_ir", "%s IR ready GPIO%d (active_%s, level=%d)",
             ch->name, ch->gpio,
#if CONFIG_RC_IR_ACTIVE_LOW
             "low",
#else
             "high",
#endif
             gpio_get_level((gpio_num_t)ch->gpio));
}

static bool ir_sample(ir_channel_t *ch)
{
    if (!ch->enabled) return false;
    int level = gpio_get_level((gpio_num_t)ch->gpio);
#if CONFIG_RC_IR_ACTIVE_LOW
    bool raw_hit = (level == 0);
#else
    bool raw_hit = (level != 0);
#endif
    bool prev = ch->blocked;
    if (raw_hit) {
        ch->clear_streak = 0;
        if (ch->hit_streak < 3) ch->hit_streak++;
        if (ch->hit_streak >= 3) ch->blocked = true;
    } else {
        ch->hit_streak = 0;
        if (ch->clear_streak < 3) ch->clear_streak++;
        if (ch->clear_streak >= 3) ch->blocked = false;
    }
    if (ch->blocked != prev) {
        if (ch->blocked) {
            ESP_LOGW("rc_ir", "[%s GPIO%d] OBSTACLE DETECTED (level=%d)", ch->name, ch->gpio, level);
        } else {
            ESP_LOGI("rc_ir", "[%s GPIO%d] OBSTACLE CLEARED (level=%d)", ch->name, ch->gpio, level);
        }
    }
    return ch->blocked;
}
#endif

static uint32_t new_session(uint32_t previous)
{
    uint32_t session;
    do { session = esp_random(); } while (!session || session == previous);
    return session;
}

#if CONFIG_RC_CAR_CONSOLE
static void car_console(const char *line)
{
    if (!strcmp(line, "system emergency_stop")) atomic_fetch_or(&local_actions, LOCAL_STOP);
    else if (!strcmp(line, "system reset")) atomic_fetch_or(&local_actions, LOCAL_RESET);
    else if (!strcmp(line, "system reboot")) atomic_fetch_or(&local_actions, LOCAL_REBOOT);
    else if (!strcmp(line, "audio ready")) car_audio_play(AUDIO_READY);
    else if (!strcmp(line, "audio listening")) car_audio_play(AUDIO_LISTENING);
    else if (!strcmp(line, "audio front")) car_audio_play(AUDIO_OBSTACLE_FRONT);
    else if (!strcmp(line, "audio rear")) car_audio_play(AUDIO_OBSTACLE_REAR);
    else if (!strcmp(line, "audio tone")) car_audio_play(AUDIO_TEST_TONE);
#if CONFIG_RC_IR_ENABLE
    else if (!strcmp(line, "ir") || !strcmp(line, "sensor")) {
        ESP_LOGI(TAG, "IR front (GPIO%d): enabled=%u raw=%d blocked=%u",
                 ir_front.gpio, ir_front.enabled ? 1u : 0u,
                 ir_front.enabled ? gpio_get_level((gpio_num_t)ir_front.gpio) : -1,
                 ir_front.blocked ? 1u : 0u);
        ESP_LOGI(TAG, "IR rear  (GPIO%d): enabled=%u raw=%d blocked=%u",
                 ir_rear.gpio, ir_rear.enabled ? 1u : 0u,
                 ir_rear.enabled ? gpio_get_level((gpio_num_t)ir_rear.gpio) : -1,
                 ir_rear.blocked ? 1u : 0u);
    }
#endif
    else ESP_LOGW(TAG, "Unknown car bench command");
}
#endif

static void motor_output(uint8_t direction, uint8_t speed)
{
    l298n_apply(direction, speed);
    ESP_LOGI("motor", "direction=%u speed=%u", direction, speed);
}

static void car_task(void *arg)
{
    car_safety_t car;
    car_safety_init(&car, new_session(0));
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
    uint8_t previous_direction = CMD_STOP, previous_speed = 0;
    uint64_t next_status = 0;
#if CONFIG_RC_IR_ENABLE
    bool prev_front_blocked = false, prev_rear_blocked = false;
    uint64_t next_front_audio = 0, next_rear_audio = 0;
#endif
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        uint64_t now = rc_now_ms();
        if (car_link_expired(&car, now)) {
            car_new_session(&car, new_session(car.session));
            ESP_LOGW(TAG, "Link expired. Output stopped; new session.");
        }
        unsigned actions = atomic_exchange(&local_actions, 0);
        if (actions & LOCAL_REBOOT) {
            motor_output(CMD_STOP, 0);
            esp_restart();
        }
        if (actions & LOCAL_STOP) car_emergency_stop(&car);
        else if ((actions & LOCAL_RESET) && car_reset_stop(&car)) {
            car_new_session(&car, new_session(car.session));
        }

#if CONFIG_RC_IR_ENABLE
        bool front_blocked = ir_sample(&ir_front);
        bool rear_blocked = ir_sample(&ir_rear);
        car_set_obstacles(&car, front_blocked, rear_blocked);
        if (front_blocked && !prev_front_blocked && now >= next_front_audio) {
            car_audio_play(AUDIO_OBSTACLE_FRONT);
            next_front_audio = now + 3000;
        }
        if (rear_blocked && !prev_rear_blocked && now >= next_rear_audio) {
            car_audio_play(AUDIO_OBSTACLE_REAR);
            next_rear_audio = now + 3000;
        }
        prev_front_blocked = front_blocked;
        prev_rear_blocked = rear_blocked;
#endif

        for (unsigned i = 0; i < 8; ++i) {
            rc_frame_t frame;
            rc_rx_t event;
            if (xQueueReceive(radio_inbox, &event, 0) != pdPASS) break;
            uint64_t received_now = rc_now_ms();
            if (!rc_decode(event.bytes, sizeof(event.bytes), &frame)) continue;
            if (frame.type == RC_PING && frame.session == car.session &&
                received_now - event.received_ms < RC_LINK_MS) {
                frame.type = RC_PONG;
                rc_radio_send(&frame);
                ESP_LOGI(TAG, "PING received, PONG requested seq=%" PRIu32, frame.sequence);
            } else if (car_receive(&car, &frame, event.received_ms, received_now)) {
                if (frame.command == CMD_AUDIO_LISTENING)
                    car_audio_play_listening(frame.session, frame.sequence);
                if (!(frame.flags & RC_WANT_ACK)) continue;
                rc_frame_t ack = car_status(&car);
                ack.type = RC_COMMAND_ACK;
                rc_radio_send(&ack);
                ESP_LOGI(TAG, "Command=%u processed seq=%" PRIu32, frame.command, frame.sequence);
            }
        }
        uint32_t audio_session, audio_sequence;
        if (car_audio_take_done(&audio_session, &audio_sequence) && audio_session == car.session) {
            rc_frame_t done = {.type = RC_AUDIO_DONE, .source = SOURCE_SYSTEM,
                               .session = audio_session, .sequence = audio_sequence};
            rc_radio_send(&done);
            ESP_LOGI(TAG, "Listening playback done seq=%" PRIu32, audio_sequence);
        }
        car_tick(&car, rc_now_ms());
        if (previous_direction != car.direction || previous_speed != car.speed) {
            motor_output(car.direction, car.speed);
            previous_direction = car.direction;
            previous_speed = car.speed;
        }
        if (now >= next_status) {
            rc_frame_t status = car_status(&car);
            rc_radio_send(&status);
            next_status = now + 50;
        }
        ESP_ERROR_CHECK(esp_task_wdt_reset());
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(20));
    }
}

void app_main(void)
{
    l298n_output_init();
    radio_inbox = xQueueCreate(16, sizeof(rc_rx_t));
    ESP_ERROR_CHECK(radio_inbox ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_LOGI(TAG, "PSRAM bytes=%u", (unsigned)esp_psram_get_size());
    ESP_ERROR_CHECK(esp_psram_get_size() == 8 * 1024 * 1024 ? ESP_OK : ESP_ERR_INVALID_SIZE);
    motor_output(CMD_STOP, 0);
    ESP_ERROR_CHECK(rc_radio_start(CONFIG_RC_PEER_MAC, CONFIG_RC_WIFI_CHANNEL, radio_inbox));
    esp_err_t audio_result = car_audio_init();
#if CONFIG_RC_IR_ENABLE
    ir_init_channel(&ir_front);
    ir_init_channel(&ir_rear);
#endif
    ESP_ERROR_CHECK(xTaskCreate(car_task, "car_safety", 4096, NULL, 8, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
    if (audio_result == ESP_OK) car_audio_play(AUDIO_READY);
    else ESP_LOGW(TAG, "Speaker initialization failed");
#if CONFIG_RC_CAR_CONSOLE
    ESP_ERROR_CHECK(rc_console_start(car_console));
#endif
}
