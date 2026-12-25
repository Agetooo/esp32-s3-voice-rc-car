#include <stdatomic.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "board_inputs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rc_console.h"
#include "rc_radio.h"
#include "remote_commands.h"
#include "sdkconfig.h"
#include "telemetry.h"
#include "voice_kws.h"

#if CONFIG_RC_VOICE_ENGLISH
void voice_english_start(void);
#endif

typedef struct {
    car_command_t command;
    uint64_t at_ms;
} voice_event_t;

typedef struct {
    rc_frame_t frame;
    uint64_t at_ms;
    uint8_t buttons;
} joystick_event_t;

static QueueHandle_t status_inbox, voice_inbox, joystick_inbox, bench_inbox;
static atomic_uint ping_requests;
static atomic_uint bench_speed = 120;
static atomic_bool emergency;
static atomic_bool disconnected;
static atomic_uint audio_done_count;
#if CONFIG_RC_REMOTE_MOCK
static atomic_uint mock_axes = (50u << 8) | 50u;
#endif
static const char *TAG = "edge_remote";

unsigned remote_audio_done_count(void)
{
    return atomic_load(&audio_done_count);
}

bool remote_submit_voice(car_command_t command)
{
    if (command == CMD_EMERGENCY_STOP) {
        atomic_store(&emergency, true);
        return true;
    }
    voice_event_t event = {.command = command, .at_ms = rc_now_ms()};
    return xQueueSend(voice_inbox, &event, 0) == pdPASS;
}

#if CONFIG_RC_REMOTE_MOCK
static void remote_console(const char *line)
{
    car_command_t command;
    unsigned x, y;
    char extra;
    static const char *const commands[] = {"stop", "forward", "backward", "left", "right"};
    for (unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        if (!strcmp(line, commands[i])) {
            rc_frame_t frame = {.type = RC_COMMAND, .source = SOURCE_MANUAL,
                                .command = i, .flags = RC_WANT_ACK};
            if (i != CMD_STOP) {
                frame.speed = atomic_load(&bench_speed);
                frame.duration_ms = 250;
            }
            if (xQueueSend(bench_inbox, &frame, 0) != pdPASS) ESP_LOGW(TAG, "Command queue full");
            return;
        }
    }
    if (!strcmp(line, "help")) {
        ESP_LOGI(TAG, "help | status | ping [count] | forward | backward | left | right | stop | speed 1..100");
    } else if (!strcmp(line, "status")) {
        ESP_LOGI(TAG, "configured speed=%u/255 PSRAM bytes=%u",
                 atomic_load(&bench_speed), (unsigned)esp_psram_get_size());
    } else if (!strcmp(line, "ping")) {
        atomic_store(&ping_requests, 1);
    } else if (sscanf(line, "ping %u %c", &x, &extra) == 1 && x >= 1 && x <= 1000) {
        atomic_store(&ping_requests, x);
    } else if (sscanf(line, "speed %u %c", &x, &extra) == 1 && x >= 1 && x <= 100) {
        atomic_store(&bench_speed, 255 * x / 100);
    } else if (remote_parse(line, &command)) {
        if (!remote_submit_voice(command)) ESP_LOGW(TAG, "Voice queue full");
    } else if (!strcmp(line, "system emergency_stop")) {
        remote_submit_voice(CMD_EMERGENCY_STOP);
    } else if (!strcmp(line, "system disconnect")) {
        atomic_store(&disconnected, true);
    } else if (!strcmp(line, "system reconnect")) {
        atomic_store(&disconnected, false);
    } else if (sscanf(line, "joystick %u %u %c", &x, &y, &extra) == 2 && x <= 100 && y <= 100) {
        atomic_store(&mock_axes, (x << 8) | y);
    } else {
        ESP_LOGW(TAG, "Unknown remote bench command");
    }
}
#endif

static void joystick_task(void *arg)
{
    TickType_t tick = xTaskGetTickCount();
#if CONFIG_RC_REMOTE_MOCK
    uint8_t previous_read = 0, stable_buttons = 0;
#endif
    for (;;) {
        remote_sample_t sample = {0};
        uint8_t buttons = 0;
#if CONFIG_RC_REMOTE_MOCK
        unsigned axes = atomic_load(&mock_axes);
        sample.x = axes >> 8;
        sample.y = axes & 0xff;
        bool valid = true;
        uint8_t raw = board_buttons_read();
        if (raw == previous_read && raw != stable_buttons) {
            stable_buttons = raw;
            ESP_LOGI(TAG, "Buttons input mask=0x%02x", stable_buttons);
        }
        previous_read = raw;
        buttons = stable_buttons;
#else
        bool valid = board_inputs_read(&sample);
#endif
        if (sample.emergency) atomic_store(&emergency, true);
        if (valid) {
            joystick_event_t event = {
                .frame = remote_joystick(sample.x, sample.y, sample.left, sample.right),
                .at_ms = rc_now_ms(),
                .buttons = buttons
            };
            if (buttons) {
                event.frame = (rc_frame_t){.type = RC_COMMAND, .source = SOURCE_MANUAL};
                if ((buttons & (buttons - 1)) == 0) {
                    event.frame.command = CMD_FORWARD + __builtin_ctz((unsigned)buttons);
                    event.frame.speed = RC_VOICE_DEFAULT_SPEED;
                    event.frame.duration_ms = RC_LINK_MS;
                }
            }
            xQueueOverwrite(joystick_inbox, &event);
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(50));
    }
}

static esp_err_t send_command(rc_frame_t frame, uint32_t session, uint32_t *sequence)
{
    frame.session = session;
    frame.sequence = (*sequence)++;
    esp_err_t result = rc_radio_send(&frame);
    if (result == ESP_OK) telemetry_command(&frame);
    return result;
}

static void remote_task(void *arg)
{
    uint32_t session = 0, sequence = 0;
    uint64_t last_status = 0, next_sample = 0;
    uint8_t last_flags = UINT8_MAX, voice_speed = RC_VOICE_DEFAULT_SPEED;
    bool voice_mode = false, armed = false, ping_pending = false;
    unsigned ping_left = 0, ping_sent = 0, ping_ok = 0;
    uint64_t ping_at = 0, rtt_sum = 0, bench_until = 0;
    uint32_t ping_seq = 0;
    bool bench_link = false;
    bool audio_pending = false;
    uint32_t audio_sequence = 0;
    uint8_t sent_buttons = 0;
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        uint64_t now = rc_now_ms();
        if (atomic_load(&disconnected) || (session && now - last_status >= RC_LINK_MS)) {
            if (session) ESP_LOGW(TAG, "No fresh car status");
            telemetry_car_lost();
            session = 0;
            armed = false;
            voice_mode = false;
            xQueueReset(voice_inbox);
            xQueueReset(bench_inbox);
            bench_until = 0;
            bench_link = false;
            audio_pending = false;
            sent_buttons = 0;
        }
        for (unsigned i = 0; i < 8; ++i) {
            rc_rx_t event;
            rc_frame_t status;
            if (xQueueReceive(status_inbox, &event, 0) != pdPASS) break;
            if (atomic_load(&disconnected) || rc_now_ms() - event.received_ms >= RC_LINK_MS ||
                !rc_decode(event.bytes, sizeof(event.bytes), &status)) continue;
            if (status.type == RC_PONG && ping_pending && status.session == session &&
                status.sequence == ping_seq && event.received_ms >= ping_at &&
                event.received_ms - ping_at < 250) {
                uint64_t rtt = event.received_ms - ping_at;
                ++ping_ok;
                rtt_sum += rtt;
                ping_pending = false;
                ESP_LOGI(TAG, "PONG seq=%" PRIu32 " rtt=%" PRIu64 " ms", ping_seq, rtt);
                bench_link = true;
            }
            if (status.type == RC_COMMAND_ACK && status.session == session) {
                ESP_LOGI(TAG, "ACK seq=%" PRIu32 " flags=0x%02x", status.sequence, status.flags);
            }
            if (status.type == RC_AUDIO_DONE && status.session == session &&
                audio_pending && status.sequence == audio_sequence) {
                audio_pending = false;
                atomic_fetch_add(&audio_done_count, 1);
                ESP_LOGI(TAG, "Car finished listening audio seq=%" PRIu32, audio_sequence);
            }
            if (status.type != RC_STATUS) continue;
            if (session != status.session) {
                session = status.session;
                voice_mode = false;
                armed = false;
                last_flags = UINT8_MAX;
                bench_link = false;
                audio_pending = false;
                bench_until = 0;
                sent_buttons = 0;
                xQueueReset(bench_inbox);
                xQueueReset(voice_inbox);
            }
            last_status = event.received_ms;
            if (status.flags != last_flags) {
                ESP_LOGI(TAG, "session=%" PRIu32 " flags=0x%02x ack=%" PRIu32,
                         session, status.flags, status.sequence);
                last_flags = status.flags;
                telemetry_car_status(status.flags);
            }
            if (status.flags & RC_ESTOP) {
                atomic_store(&emergency, false);
                voice_mode = false;
                armed = false;
                xQueueReset(voice_inbox);
            }
        }
        unsigned requested = atomic_exchange(&ping_requests, 0);
        if (requested && !session) ESP_LOGW(TAG, "No peer session; PING not started");
        if (requested && session) {
            ping_left = requested;
            ping_sent = ping_ok = 0;
            rtt_sum = 0;
            ping_pending = false;
        }
        if (ping_pending && now >= ping_at + 250) ping_pending = false;
        if (session && ping_left && !ping_pending) {
            rc_frame_t ping = {.type = RC_PING, .source = SOURCE_SYSTEM,
                               .session = session, .sequence = sequence++};
            ping_seq = ping.sequence;
            ping_at = rc_now_ms();
            ping_pending = true;
            --ping_left;
            ++ping_sent;
            rc_radio_send(&ping);
            ESP_LOGI(TAG, "PING requested seq=%" PRIu32, ping_seq);
        } else if (ping_sent && !ping_pending && !ping_left) {
            ESP_LOGI(TAG, "PING result ack=%u/%u mean_rtt=%" PRIu64 " ms",
                     ping_ok, ping_sent, ping_ok ? rtt_sum / ping_ok : 0);
            ping_sent = 0;
        }
        if (session && !atomic_load(&disconnected)) {
            if (atomic_load(&emergency)) {
                rc_frame_t stop = {.type = RC_COMMAND, .source = SOURCE_SYSTEM,
                                   .command = CMD_EMERGENCY_STOP};
                send_command(stop, session, &sequence);
                voice_mode = false;
                armed = false;
                xQueueReset(voice_inbox);
            } else {
                joystick_event_t input;
                bool physical_active = xQueuePeek(joystick_inbox, &input, 0) == pdPASS &&
                    rc_now_ms() - input.at_ms < 100 && input.buttons;
                rc_frame_t bench;
                if (xQueueReceive(bench_inbox, &bench, 0) == pdPASS) {
                    if (bench.command == CMD_STOP || (bench_link && armed)) {
                        ESP_LOGI(TAG, "Command=%u seq=%" PRIu32, bench.command, sequence);
                        if (send_command(bench, session, &sequence) == ESP_OK)
                            bench_until = now + bench.duration_ms;
                    } else {
                        ESP_LOGW(TAG, "Run ping and center joystick before movement");
                    }
                }
                if (now >= next_sample) {
                    joystick_event_t joystick;
                    bool button_control = physical_active || sent_buttons;
                    uint8_t buttons = physical_active ? input.buttons : 0;
                    rc_frame_t periodic = {.type = RC_COMMAND, .source = SOURCE_SYSTEM,
                                           .command = CMD_HEARTBEAT};
                    if (button_control) {
                        if (!physical_active || armed) {
                            periodic = physical_active ? input.frame :
                                (rc_frame_t){.type = RC_COMMAND, .source = SOURCE_MANUAL};
                            if (buttons != sent_buttons || periodic.command == CMD_STOP)
                                periodic.flags = RC_WANT_ACK;
                        }
                        voice_mode = false;
                        bench_until = 0;
                        xQueueReset(voice_inbox);
                    } else if (now < bench_until) {
                        /* Keep the link alive without replacing a timed console command. */
                    } else if (xQueuePeek(joystick_inbox, &joystick, 0) == pdPASS &&
                        rc_now_ms() - joystick.at_ms < 100) {
                        if (joystick.frame.command == CMD_STOP) {
                            periodic = joystick.frame;
                        } else if (armed) {
                            periodic = joystick.frame;
                            voice_mode = false;
                            xQueueReset(voice_inbox);
                        }
                    } else if (!voice_mode) {
                        armed = false;
                        periodic.command = CMD_STOP;
                    }
                    if (send_command(periodic, session, &sequence) == ESP_OK) {
                        if (button_control && periodic.source == SOURCE_MANUAL) {
                            if (buttons != sent_buttons)
                                ESP_LOGI(TAG, "Button command=%u speed=%u mask=0x%02x seq=%" PRIu32,
                                         periodic.command, periodic.speed, buttons, sequence - 1);
                            sent_buttons = buttons;
                        }
                        if (periodic.source == SOURCE_MANUAL && periodic.command == CMD_STOP)
                            armed = true;
                    }
                    next_sample = now + 50;
                }
                voice_event_t event;
                if (xQueueReceive(voice_inbox, &event, 0) == pdPASS &&
                    rc_now_ms() - event.at_ms < RC_LINK_MS) {
                    rc_frame_t frame;
                    if ((!physical_active || event.command == CMD_STOP) &&
                        remote_voice(event.command, &voice_mode, &voice_speed, &frame) &&
                        (armed || !rc_motion(frame.command))) {
                        if (send_command(frame, session, &sequence) != ESP_OK) {
                            ESP_LOGW(TAG, "Voice command not queued by ESP-NOW");
                        } else if (frame.command == CMD_AUDIO_LISTENING) {
                            audio_pending = true;
                            audio_sequence = sequence - 1;
                        }
                    }
                }
            }
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(20));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "PSRAM physical=%u usable free=%u internal free=%u",
             (unsigned)esp_psram_get_size(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    ESP_ERROR_CHECK(esp_psram_get_size() == 8 * 1024 * 1024 ? ESP_OK : ESP_ERR_INVALID_SIZE);

    status_inbox = xQueueCreate(12, sizeof(rc_rx_t));
    voice_inbox = xQueueCreate(8, sizeof(voice_event_t));
    bench_inbox = xQueueCreate(8, sizeof(rc_frame_t));
    joystick_inbox = xQueueCreate(1, sizeof(joystick_event_t));
    ESP_ERROR_CHECK(status_inbox && voice_inbox && joystick_inbox && bench_inbox ? ESP_OK : ESP_ERR_NO_MEM);
#if !CONFIG_RC_REMOTE_MOCK
    ESP_ERROR_CHECK(board_inputs_init());
#else
    ESP_ERROR_CHECK(board_buttons_init());
    ESP_LOGI(TAG, "Buttons GPIO7/8/9/10 active low (forward/backward/left/right)");
#endif
    telemetry_prepare();
    ESP_ERROR_CHECK(rc_radio_start(CONFIG_RC_PEER_MAC, CONFIG_RC_WIFI_CHANNEL, status_inbox));
    // Use the ESP32-S3 Wi-Fi power table's 8 dBm setting on the handheld.
    esp_err_t tx_power_result = esp_wifi_set_max_tx_power(34);
    if (tx_power_result == ESP_OK) {
        ESP_LOGI(TAG, "Wi-Fi TX power capped at 8 dBm");
    } else {
        ESP_LOGW(TAG, "Could not cap Wi-Fi TX power: %s", esp_err_to_name(tx_power_result));
    }
    telemetry_start();
    ESP_ERROR_CHECK(xTaskCreate(joystick_task, "joystick", 3072, NULL, 5, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(remote_task, "dispatcher", 4096, NULL, 6, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
#if CONFIG_RC_VOICE_ENGLISH
    voice_english_start();
#elif CONFIG_RC_VOICE_KWS
    voice_kws_start();
#endif
#if CONFIG_RC_REMOTE_MOCK
    ESP_ERROR_CHECK(rc_console_start(remote_console));
#endif
}
