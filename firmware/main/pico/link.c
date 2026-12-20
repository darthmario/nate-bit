/*
 * Nate-bit main chip: the SPI link to the video chip
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Pins (the video chip's side is in firmware/video/pico/main.c):
 *   GP1  SPI CS   -> video GP1
 *   GP2  SPI SCK  -> video GP2
 *   GP3  SPI TX   -> video GP0 (data)
 *   GP4  VSYNC    <- video GP4
 *   GP5  BUSY     <- video GP5
 * plus GND between the boards. The packets are in firmware/link/nblink.h.
 */
#include "link.h"

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"

#define PIN_SPI_CS 1
#define PIN_SPI_SCK 2
#define PIN_SPI_TX 3
#define PIN_VSYNC 4
#define PIN_BUSY 5

/* the video chip's SPI can follow at most a twelfth of its 150 MHz clock */
#define LINK_HZ (8 * 1000 * 1000)

static volatile uint32_t frames;

bool link_detect(void) {
    gpio_init(PIN_VSYNC);
    gpio_set_dir(PIN_VSYNC, GPIO_IN);
    gpio_pull_down(PIN_VSYNC);
    sleep_us(100);
    /* VSYNC changes 60 times a second once the video chip is going; give
     * it half a second, since both boards power up together */
    bool start = gpio_get(PIN_VSYNC);
    absolute_time_t until = make_timeout_time_ms(500);
    while (!time_reached(until))
        if (gpio_get(PIN_VSYNC) != start) return true;
    return false;
}

static void on_vsync(uint gpio, uint32_t events) {
    if (gpio == PIN_VSYNC) frames++;
}

void link_start(void) {
    spi_init(spi0, LINK_HZ);
    /* mode 3: the video chip's SPI then lets CS stay low across bytes */
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(PIN_SPI_CS, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SPI_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SPI_TX, GPIO_FUNC_SPI);

    gpio_init(PIN_BUSY);
    gpio_set_dir(PIN_BUSY, GPIO_IN);
    gpio_pull_down(PIN_BUSY);

    gpio_set_irq_enabled_with_callback(PIN_VSYNC, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, on_vsync);
}

void link_send(void *ctx, const uint8_t *data, size_t len) {
    while (gpio_get(PIN_BUSY)) tight_loop_contents();
    spi_write_blocking(spi0, data, len);
}

uint32_t link_frame_count(void) { return frames; }
