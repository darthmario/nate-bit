# Nate-bit main chip firmware for the RP2350 (Raspberry Pi Pico 2)
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk
#   cmake --build build
#
# gives build/natebit.uf2 to drag onto the Pico 2 in BOOTSEL mode.

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2 CACHE STRING "Board type")
include(pico_sdk_import.cmake)

project(natebit C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

# Programs in rom-drive/demos are built into the firmware as the ROM: drive
set(ROM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../rom-drive/demos)
file(GLOB ROM_FILES CONFIGURE_DEPENDS ${ROM_DIR}/*.bas)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/romfs.c
    COMMAND ${CMAKE_COMMAND} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/romfs.c
            -DFILES="${ROM_FILES}" -P ${CMAKE_CURRENT_SOURCE_DIR}/pico/romfs.cmake
    DEPENDS ${ROM_FILES} ${CMAKE_CURRENT_SOURCE_DIR}/pico/romfs.cmake
)

file(GLOB BASIC_SRC ${CMAKE_CURRENT_SOURCE_DIR}/basic/*.c)

# FatFs for the SD card; settings in third_party/fatfs/ffconf.h
set(FATFS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fatfs)

add_executable(natebit
    pico/main.c
    pico/link.c
    pico/sdcard.c
    pico/kbdpins.c
    pico/usbtext.c
    keyboard/keyboard.c
    drive/drive.c
    drive/sdfs.c
    ${FATFS_DIR}/ff.c
    ${FATFS_DIR}/ffunicode.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../video/pico/dvi.c
    ${BASIC_SRC}
    ${CMAKE_CURRENT_SOURCE_DIR}/../video/vchip.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../link/nblink.c
    ${CMAKE_CURRENT_BINARY_DIR}/romfs.c
)

target_include_directories(natebit PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/pico
    ${CMAKE_CURRENT_SOURCE_DIR}/drive
    ${FATFS_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../video/pico
)

target_compile_definitions(natebit PRIVATE
    NATEBIT_PICO=1
)
# 126 MHz instead of the usual 150. The HDMI output's pixel clock is a fifth of
# it, and 640x480 at 60 Hz needs 25.2 MHz; at 150 the picture ran at 71 Hz.
# 12 MHz crystal * 105 = 1260 MHz, / 5 / 2 = 126 MHz
target_compile_definitions(natebit PRIVATE
    SYS_CLK_HZ=126000000
    PLL_SYS_VCO_FREQ_HZ=1260000000
    PLL_SYS_POSTDIV1=5
    PLL_SYS_POSTDIV2=2
)
target_compile_options(natebit PRIVATE -Wall -Wno-unused-parameter)

target_link_libraries(natebit
    pico_stdlib
    pico_multicore
    hardware_clocks
    hardware_dma
    hardware_irq
    hardware_spi
)

# printf with full %G support for PRINT
pico_set_printf_implementation(natebit compiler)

# text goes to USB as well as the screen, and keys can come from there
pico_enable_stdio_usb(natebit 1)
pico_enable_stdio_uart(natebit 0)

pico_add_extra_outputs(natebit)
