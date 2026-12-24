#include <stdatomic.h>
#include <inttypes.h>
#include <string.h>

#include "car_safety.h"
#include "car_audio.h"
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
    ESP_ERROR_CHECK(xTaskCreate(car_task, "car_safety", 4096, NULL, 8, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
    if (audio_result == ESP_OK) car_audio_play(AUDIO_READY);
    else ESP_LOGW(TAG, "Speaker initialization failed");
#if CONFIG_RC_CAR_CONSOLE
    ESP_ERROR_CHECK(rc_console_start(car_console));
#endif
}
