idf_component_register(SRCS "rc_radio.c" "rc_protocol.c" "rc_console.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_wifi esp_event esp_netif nvs_flash esp_driver_usb_serial_jtag esp_timer)
