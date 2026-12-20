# Nate-bit video chip firmware for the second RP2350 (Raspberry Pi Pico 2)
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk
#   cmake --build build
#
# gives build/natebit-video.uf2 for the video chip's Pico 2.

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2 CACHE STRING "Board type")
include(pico_sdk_import.cmake)

project(natebit_video C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(natebit-video
    pico/main.c
    pico/dvi.c
    vchip.c
    vsound.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../link/nblink.c
)

pico_generate_pio_header(natebit-video ${CMAKE_CURRENT_SOURCE_DIR}/pico/i2s.pio)

target_compile_definitions(natebit-video PRIVATE NATEBIT_PICO=1)
target_compile_options(natebit-video PRIVATE -Wall -Wno-unused-parameter)

target_link_libraries(natebit-video
    pico_stdlib
    pico_multicore
    hardware_dma
    hardware_irq
    hardware_pio
    hardware_spi
)

# USB is only for status messages while checking the wiring
pico_enable_stdio_usb(natebit-video 1)
pico_enable_stdio_uart(natebit-video 0)

pico_add_extra_outputs(natebit-video)
