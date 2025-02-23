cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(keycon C CXX)
pico_sdk_init()

set(CMAKE_EXPORT_COMPILE_COMMANDS 1)

add_executable(keycon
    keycon.c
)

pico_enable_stdio_usb(keycon 1)

pico_add_extra_outputs(keycon)

target_include_directories(keycon PUBLIC .)

target_link_libraries(keycon PUBLIC pico_stdlib tinyusb_device tinyusb_board)
