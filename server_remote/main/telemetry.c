#include "telemetry.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "rc_console.h"
#include "sdkconfig.h"

/*
 * ESP-NOW and the router share one radio, so everything here stays on CONFIG_RC_WIFI_CHANNEL.
 * Leaving that channel for longer than RC_LINK_MS would make the car stop.
 */

enum {
    STEP_MS = 100,
    REPORT_MS = 1000,
    CONNECT_TIMEOUT_MS = 15000,
    RETRY_MIN_MS = 5000,
    RETRY_MAX_MS = 60000,
    TASK_PRIORITY = 2, /* Below voice (4), joystick (5) and dispatcher (6). */
};

typedef struct {
    uint32_t command_id;
    uint8_t command;
    uint8_t source;
    uint8_t speed;
    uint8_t flags;
    bool linked;
} telemetry_state_t;

typedef enum { NET_WAIT, NET_SCAN, NET_CONNECT, NET_UP } net_state_t;

static const char *TAG = "telemetry";
static QueueHandle_t outbox;
static telemetry_state_t current;
static bool prepared;
static atomic_bool scan_done, got_ip, wifi_lost, mqtt_ready;
static esp_mqtt_client_handle_t mqtt;

static void push_state(void)
{
    if (!outbox) return;
    if (xQueueSend(outbox, &current, 0) == pdPASS) return;
    /* Full: drop the oldest entry so that the newest state always gets through. */
    telemetry_state_t dropped;
    xQueueReceive(outbox, &dropped, 0);
    xQueueSend(outbox, &current, 0);
}

void telemetry_command(const rc_frame_t *frame)
{
    if (frame->type != RC_COMMAND) return;
    if (!rc_motion(frame->command) && frame->command != CMD_STOP &&
        frame->command != CMD_EMERGENCY_STOP) return;
    /* The dispatcher repeats a neutral STOP while a voice command runs; the car ignores it. */
    bool neutral = frame->command == CMD_STOP && frame->source == SOURCE_MANUAL &&
                   !(frame->flags & RC_WANT_ACK);
    if (neutral && current.source == SOURCE_VOICE) return;
    /* Manual frames repeat every 50 ms. Each voice frame is a new spoken command. */
    if (frame->source != SOURCE_VOICE && frame->command == current.command &&
        frame->source == current.source && frame->speed == current.speed) return;
    current.command = frame->command;
    current.source = frame->source;
    current.speed = frame->speed;
    ++current.command_id;
    push_state();
}

void telemetry_car_status(uint8_t flags)
{
    if (current.linked && current.flags == flags) return;
    current.linked = true;
    current.flags = flags;
    push_state();
}

void telemetry_car_lost(void)
{
    if (!current.linked) return;
    current.linked = false;
    current.flags = 0;
    push_state();
}

static const char *command_name(uint8_t command)
{
    switch (command) {
    case CMD_FORWARD: return "forward";
    case CMD_BACKWARD: return "backward";
    case CMD_LEFT: return "left";
    case CMD_RIGHT: return "right";
    case CMD_EMERGENCY_STOP: return "emergency_stop";
    default: return "stop";
    }
}

static const char *source_name(uint8_t source)
{
    switch (source) {
    case SOURCE_MANUAL: return "manual";
    case SOURCE_VOICE: return "voice";
    default: return "system";
    }
}

static const char *car_flag(const telemetry_state_t *state, uint8_t flag)
{
    if (!state->linked) return "null"; /* Unknown without a link to the car. */
    return state->flags & flag ? "true" : "false";
}

static const char *blocked_side(const telemetry_state_t *state, uint8_t side)
{
    /* Older car firmware reports an obstacle without saying which side. */
    if ((state->flags & RC_BLOCKED) &&
        !(state->flags & (RC_BLOCKED_FRONT | RC_BLOCKED_REAR))) return "null";
    return car_flag(state, side);
}

static int format_state(char *out, size_t size, const telemetry_state_t *state, uint64_t now)
{
    return snprintf(out, size,
                    "{\"uptime_ms\":%" PRIu64 ",\"command_id\":%" PRIu32
                    ",\"command\":\"%s\",\"source\":\"%s\",\"speed\":%u,\"link\":%s"
                    ",\"moving\":%s,\"blocked\":%s,\"blocked_front\":%s"
                    ",\"blocked_rear\":%s,\"estop\":%s}",
                    now, state->command_id, command_name(state->command),
                    source_name(state->source), state->speed, state->linked ? "true" : "false",
                    car_flag(state, RC_MOVING), car_flag(state, RC_BLOCKED),
                    blocked_side(state, RC_BLOCKED_FRONT), blocked_side(state, RC_BLOCKED_REAR),
                    car_flag(state, RC_ESTOP));
}

static void on_network(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT) {
        if (id == IP_EVENT_STA_GOT_IP) atomic_store(&got_ip, true);
    } else if (id == WIFI_EVENT_SCAN_DONE) {
        atomic_store(&scan_done, true);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "Router disconnected, reason=%d",
                 ((wifi_event_sta_disconnected_t *)data)->reason);
        atomic_store(&wifi_lost, true);
    }
}

static void on_mqtt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == MQTT_EVENT_CONNECTED) {
        ESP_LOGI(TAG, "MQTT connected; publishing to %s/telemetry", CONFIG_RC_MQTT_TOPIC);
        esp_mqtt_client_enqueue(mqtt, CONFIG_RC_MQTT_TOPIC "/status", "online", 0, 1, 1, true);
        atomic_store(&mqtt_ready, true);
    } else if (id == MQTT_EVENT_DISCONNECTED) {
        if (atomic_exchange(&mqtt_ready, false)) ESP_LOGW(TAG, "MQTT disconnected");
    }
}

static bool start_mqtt(void)
{
    const esp_mqtt_client_config_t config = {
        .broker.address.uri = CONFIG_RC_MQTT_URI,
        .credentials.username = *CONFIG_RC_MQTT_USER ? CONFIG_RC_MQTT_USER : NULL,
        .credentials.authentication.password =
            *CONFIG_RC_MQTT_PASSWORD ? CONFIG_RC_MQTT_PASSWORD : NULL,
        .session.keepalive = 15,
        .session.last_will = {.topic = CONFIG_RC_MQTT_TOPIC "/status", .msg = "offline",
                              .qos = 1, .retain = 1},
        .task.priority = TASK_PRIORITY,
    };
    mqtt = esp_mqtt_client_init(&config);
    return mqtt &&
        esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, on_mqtt, NULL) == ESP_OK &&
        esp_mqtt_client_start(mqtt) == ESP_OK;
}

static bool on_radio_channel(void)
{
    uint8_t primary = 0;
    wifi_second_chan_t second;
    return esp_wifi_get_channel(&primary, &second) == ESP_OK && primary == CONFIG_RC_WIFI_CHANNEL;
}

static bool start_scan(void)
{
    static uint8_t ssid[33] = CONFIG_RC_WIFI_SSID;
    /* One short scan on one channel stays well below RC_LINK_MS. */
    const wifi_scan_config_t scan = {
        .ssid = ssid, .channel = CONFIG_RC_WIFI_CHANNEL, .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE, .scan_time.active = {.min = 60, .max = 100},
    };
    return esp_wifi_scan_start(&scan, false) == ESP_OK;
}

static bool connect_router(void)
{
    wifi_ap_record_t found[4];
    uint16_t count = sizeof(found) / sizeof(found[0]);
    if (esp_wifi_scan_get_ap_records(&count, found) != ESP_OK) return false;
    for (unsigned i = 0; i < count; ++i) {
        /* A neighbouring channel can leak into the scan. */
        if (found[i].primary != CONFIG_RC_WIFI_CHANNEL) continue;
        wifi_config_t config = {.sta = {.bssid_set = true, .channel = CONFIG_RC_WIFI_CHANNEL,
                                        .scan_method = WIFI_FAST_SCAN,
                                        .sae_pwe_h2e = WPA3_SAE_PWE_BOTH}};
        memcpy(config.sta.ssid, CONFIG_RC_WIFI_SSID, strlen(CONFIG_RC_WIFI_SSID));
        memcpy(config.sta.password, CONFIG_RC_WIFI_PASSWORD, strlen(CONFIG_RC_WIFI_PASSWORD));
        memcpy(config.sta.bssid, found[i].bssid, sizeof(config.sta.bssid));
        return esp_wifi_set_config(WIFI_IF_STA, &config) == ESP_OK && esp_wifi_connect() == ESP_OK;
    }
    ESP_LOGW(TAG, "Wi-Fi \"%s\" not found on channel %d; driving is not affected",
             CONFIG_RC_WIFI_SSID, CONFIG_RC_WIFI_CHANNEL);
    return false;
}

static void network_step(uint64_t now)
{
    static net_state_t state = NET_WAIT;
    static uint64_t deadline;
    static uint32_t retry_ms = RETRY_MIN_MS;
    static bool mqtt_started;
    bool failed = false;

    switch (state) {
    case NET_WAIT:
        if (!on_radio_channel())
            esp_wifi_set_channel(CONFIG_RC_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
        if (now < deadline) return;
        atomic_store(&scan_done, false);
        atomic_store(&got_ip, false);
        atomic_store(&wifi_lost, false);
        deadline = now + CONNECT_TIMEOUT_MS;
        if (start_scan()) state = NET_SCAN;
        else failed = true;
        break;
    case NET_SCAN:
        if (atomic_load(&scan_done)) {
            if (connect_router()) state = NET_CONNECT;
            else failed = true;
        } else if (now >= deadline) {
            esp_wifi_scan_stop();
            failed = true;
        }
        break;
    case NET_CONNECT:
        if (atomic_load(&wifi_lost) || now >= deadline) {
            failed = true;
        } else if (atomic_load(&got_ip)) {
            state = NET_UP;
            retry_ms = RETRY_MIN_MS;
            ESP_LOGI(TAG, "Router connected on channel %d", CONFIG_RC_WIFI_CHANNEL);
            if (!mqtt_started) {
                mqtt_started = true;
                if (!start_mqtt()) ESP_LOGE(TAG, "MQTT start failed; check the broker URI");
            }
        }
        break;
    case NET_UP:
        if (atomic_load(&wifi_lost)) {
            failed = true;
        } else if (!on_radio_channel()) {
            ESP_LOGW(TAG, "Router changed channel; leaving it to keep the car link");
            failed = true;
        }
        break;
    }
    if (failed) {
        esp_wifi_disconnect();
        state = NET_WAIT;
        deadline = now + retry_ms;
        retry_ms = retry_ms * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : retry_ms * 2;
    }
}

static void telemetry_task(void *arg)
{
    telemetry_state_t state = {0};
    uint64_t next_report = 0;
    for (;;) {
        bool changed = xQueueReceive(outbox, &state, pdMS_TO_TICKS(STEP_MS)) == pdPASS;
        uint64_t now = rc_now_ms();
        network_step(now);
        if (!atomic_load(&mqtt_ready) || (!changed && now < next_report)) continue;
        char json[320];
        int length = format_state(json, sizeof(json), &state, now);
        if (length > 0 && length < (int)sizeof(json))
            esp_mqtt_client_publish(mqtt, CONFIG_RC_MQTT_TOPIC "/telemetry", json, length, 0, 0);
        next_report = now + REPORT_MS;
    }
}

void telemetry_prepare(void)
{
    if (!*CONFIG_RC_WIFI_SSID || !*CONFIG_RC_MQTT_URI) {
        ESP_LOGW(TAG, "MQTT off: set the Wi-Fi name and broker URI in menuconfig");
        return;
    }
    if (strlen(CONFIG_RC_WIFI_SSID) > 32 || strlen(CONFIG_RC_WIFI_PASSWORD) > 64) {
        ESP_LOGE(TAG, "MQTT off: Wi-Fi name or password is too long");
        return;
    }
    if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK ||
        !esp_netif_create_default_wifi_sta()) {
        ESP_LOGE(TAG, "MQTT off: network interface unavailable");
        return;
    }
    prepared = true;
}

void telemetry_start(void)
{
    if (!prepared) return;
    /* ESP-NOW with the car uses the primary 20 MHz channel only. */
    esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    outbox = xQueueCreate(16, sizeof(telemetry_state_t));
    if (!outbox ||
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_network, NULL) != ESP_OK ||
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_network, NULL) != ESP_OK ||
        xTaskCreate(telemetry_task, "telemetry", 4096, NULL, TASK_PRIORITY, NULL) != pdPASS)
        ESP_LOGE(TAG, "MQTT off: not enough memory");
}
