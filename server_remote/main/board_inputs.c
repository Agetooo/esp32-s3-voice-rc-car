#include "board_inputs.h"

#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "sdkconfig.h"

static adc_oneshot_unit_handle_t adc;
static adc_channel_t x_channel, y_channel;

#if CONFIG_RC_REMOTE_MOCK
static const int direction_pins[] = {7, 8, 9, 10};

esp_err_t board_buttons_init(void)
{
    uint64_t mask = 0;
    for (unsigned i = 0; i < sizeof(direction_pins) / sizeof(direction_pins[0]); ++i) {
        int pin = direction_pins[i];
#if CONFIG_RC_VOICE_ENGLISH || CONFIG_RC_VOICE_KWS
        if (pin == CONFIG_RC_VOICE_BCLK || pin == CONFIG_RC_VOICE_WS ||
            pin == CONFIG_RC_VOICE_SD) return ESP_ERR_INVALID_ARG;
#endif
        mask |= 1ULL << pin;
    }
    const gpio_config_t buttons = {
        .pin_bit_mask = mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    return gpio_config(&buttons);
}

uint8_t board_buttons_read(void)
{
    uint8_t pressed = 0;
    for (unsigned i = 0; i < sizeof(direction_pins) / sizeof(direction_pins[0]); ++i)
        if (!gpio_get_level(direction_pins[i])) pressed |= 1u << i;
    return pressed;
}
#endif

bool board_inputs_gpio_usable(int pin)
{
    return GPIO_IS_VALID_GPIO(pin) && pin != 0 && pin != 3 && pin != 19 && pin != 20 &&
        (pin < 26 || pin > 37) && pin != 43 && pin != 44 && pin != 45 && pin != 46;
}

esp_err_t board_inputs_init(void)
{
    const int pins[] = {CONFIG_RC_JOYSTICK_X, CONFIG_RC_JOYSTICK_Y,
                        CONFIG_RC_BUTTON_LEFT, CONFIG_RC_BUTTON_RIGHT, CONFIG_RC_BUTTON_STOP};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        if (!board_inputs_gpio_usable(pins[i])) return ESP_ERR_INVALID_ARG;
        for (unsigned j = 0; j < i; ++j) {
            if (pins[i] == pins[j]) return ESP_ERR_INVALID_ARG;
        }
    }

    adc_unit_t x_unit, y_unit;
    if (adc_oneshot_io_to_channel(pins[0], &x_unit, &x_channel) != ESP_OK ||
        adc_oneshot_io_to_channel(pins[1], &y_unit, &y_channel) != ESP_OK ||
        x_unit != ADC_UNIT_1 || y_unit != ADC_UNIT_1) return ESP_ERR_INVALID_ARG;

    const adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    const adc_oneshot_chan_cfg_t channel = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    const gpio_config_t buttons = {
        .pin_bit_mask = (1ULL << pins[2]) | (1ULL << pins[3]) | (1ULL << pins[4]),
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE
    };
    ESP_ERROR_CHECK(gpio_config(&buttons));
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit, &adc));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, x_channel, &channel));
    return adc_oneshot_config_channel(adc, y_channel, &channel);
}

bool board_inputs_read(remote_sample_t *sample)
{
    int x, y;
    sample->emergency = gpio_get_level(CONFIG_RC_BUTTON_STOP);
    sample->left = gpio_get_level(CONFIG_RC_BUTTON_LEFT);
    sample->right = gpio_get_level(CONFIG_RC_BUTTON_RIGHT);
    if (adc_oneshot_read(adc, x_channel, &x) != ESP_OK ||
        adc_oneshot_read(adc, y_channel, &y) != ESP_OK) return false;
    sample->x = x * 100 / 4095;
    sample->y = y * 100 / 4095;
    return true;
}
