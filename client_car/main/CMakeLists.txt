idf_component_register(SRCS "espnow_main.c" "car_safety.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES rc_radio motor_driver esp_psram esp_system esp_hw_support)
