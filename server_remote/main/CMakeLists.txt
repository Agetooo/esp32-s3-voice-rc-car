idf_component_register(SRCS "edge_main.c" "board_inputs.c" "remote_commands.c" "voice_kws.c" "voice_english.c"
                            "telemetry.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES rc_radio esp_adc esp_driver_gpio esp_driver_i2s heap esp_psram esp_wifi
                                     esp_event esp_netif mqtt)

file(GLOB voice_model CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/voice_model.generated.h")
if(voice_model)
    target_sources(${COMPONENT_LIB} PRIVATE ${voice_model})
    set_property(SOURCE voice_kws.c APPEND PROPERTY OBJECT_DEPENDS "${voice_model}")
endif()
