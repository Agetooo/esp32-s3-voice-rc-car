idf_component_register(SRCS "espnow_main.c" "car_safety.c" "car_audio.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES rc_radio motor_driver esp_psram esp_system esp_hw_support esp_driver_gpio esp_driver_i2s esp_driver_pcnt
                       EMBED_FILES "audio/system_ready.wav" "audio/listening.wav"
                                   "audio/obstacle_front.wav" "audio/obstacle_rear.wav")
