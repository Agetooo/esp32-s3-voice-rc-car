cmake_minimum_required(VERSION 3.16)
set(IDF_TARGET esp32s3 CACHE STRING "Vehicle target")
set(COMPONENT_DIRS "$ENV{IDF_PATH}/components" main
    components/motor_driver
    ../shared_components/rc_radio)
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(rc_car)
if(NOT IDF_TARGET STREQUAL "esp32s3")
    message(FATAL_ERROR "The vehicle requires ESP32-S3")
endif()
