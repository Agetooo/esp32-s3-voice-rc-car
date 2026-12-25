#include "rc_radio.h"
#include "rc_console.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

static uint8_t peer[ESP_NOW_ETH_ALEN];
static uint8_t station[ESP_NOW_ETH_ALEN];
static QueueHandle_t receive_queue;
static bool radio_ready;

static bool parse_mac(const char *s)
{
    if (strlen(s) != 17) return false;
    for (unsigned octet = 0; octet < sizeof(peer); ++octet) {
        unsigned offset = octet * 3;
        if (octet && s[offset - 1] != ':') return false;
        unsigned value;
        unsigned char high = s[offset], low = s[offset + 1];
        if (!((high >= '0' && high <= '9') || (high >= 'A' && high <= 'F') ||
              (high >= 'a' && high <= 'f')) ||
            !((low >= '0' && low <= '9') || (low >= 'A' && low <= 'F') ||
              (low >= 'a' && low <= 'f'))) return false;
        if (sscanf(s + offset, "%2x", &value) != 1) return false;
        peer[octet] = value;
    }
    const uint8_t zero[sizeof(peer)] = {0};
    return !(peer[0] & 1) && memcmp(peer, zero, sizeof(peer)) != 0;
}

static void on_receive(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (len == RC_FRAME_SIZE && !memcmp(info->src_addr, peer, sizeof(peer)) &&
        !memcmp(info->des_addr, station, sizeof(station)) && data[0] == 'R' && data[1] == 2) {
        rc_rx_t event = {.received_ms = rc_now_ms()};
        memcpy(event.bytes, data, sizeof(event.bytes));
        xQueueSend(receive_queue, &event, 0);
    }
}

esp_err_t rc_radio_start(const char *peer_mac, unsigned channel, QueueHandle_t inbox)
{
    bool paired = parse_mac(peer_mac);
    if (*peer_mac && !paired) return ESP_ERR_INVALID_ARG;

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    /* The remote may already have created the loop for its MQTT telemetry. */
    esp_err_t loop = esp_event_loop_create_default();
    ESP_ERROR_CHECK(loop == ESP_ERR_INVALID_STATE ? ESP_OK : loop);
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&config));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, station));
    ESP_LOGI("rc_radio", "STA MAC %02x:%02x:%02x:%02x:%02x:%02x",
             station[0], station[1], station[2], station[3], station[4], station[5]);
    if (!paired) {
        ESP_LOGW("rc_radio", "Peer MAC unset. Radio control disabled.");
        return ESP_OK;
    }

    ESP_ERROR_CHECK(esp_now_init());
    esp_now_peer_info_t entry = {.channel = channel, .ifidx = WIFI_IF_STA};
    memcpy(entry.peer_addr, peer, sizeof(peer));
    ESP_ERROR_CHECK(esp_now_add_peer(&entry));
    receive_queue = inbox;
    esp_err_t result = esp_now_register_recv_cb(on_receive);
    radio_ready = result == ESP_OK;
    return result;
}

esp_err_t rc_radio_send(const rc_frame_t *frame)
{
    uint8_t bytes[RC_FRAME_SIZE];
    if (!radio_ready) return ESP_ERR_INVALID_STATE;
    if (!rc_encode(frame, bytes)) return ESP_ERR_INVALID_ARG;
    return esp_now_send(peer, bytes, sizeof(bytes));
}
