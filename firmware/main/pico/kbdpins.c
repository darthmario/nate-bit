/*
 * Nate-bit main chip: the wires to the keyboard board
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Pins, and the keyboard's 6-pin connector J1:
 *   GP20  SCK    -> J1 pin 3
 *   GP21  MOSI   -> J1 pin 4
 *   GP22  LATCH  -> J1 pin 5
 *   GP26  MISO   <- J1 pin 6
 * plus 3V3 to pin 1 and GND to pin 2. These aren't the chip's SPI pins, so
 * the bits are moved in software. An interrupt in the middle only makes a
 * bit longer, which the board doesn't mind.
 */
#include "kbdpins.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

#define PIN_SCK 20
#define PIN_MOSI 21
#define PIN_LATCH 22
#define PIN_MISO 26

static uint32_t half_bit; /* in clock cycles: 1 MHz on the cable */

static void out_pin(uint pin, bool level) {
    gpio_init(pin);
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

void kbdpins_setup(void) {
    half_bit = clock_get_hz(clk_sys) / 2000000;
    out_pin(PIN_SCK, false);
    out_pin(PIN_MOSI, false);
    out_pin(PIN_LATCH, true);
    gpio_init(PIN_MISO);
    gpio_set_dir(PIN_MISO, GPIO_IN);
    gpio_pull_down(PIN_MISO); /* reads 0, "no keyboard", with nothing plugged in */
}

uint32_t kbdpins_transfer(void *ctx, uint32_t word) {
    uint32_t back = 0;
    for (int i = 23; i >= 0; i--) {
        gpio_put(PIN_MOSI, word >> i & 1);
        busy_wait_at_least_cycles(half_bit);
        /* the board moves to its next bit on the rising edge, so look first */
        back = back << 1 | gpio_get(PIN_MISO);
        gpio_put(PIN_SCK, true);
        busy_wait_at_least_cycles(half_bit);
        gpio_put(PIN_SCK, false);
    }
    busy_wait_at_least_cycles(half_bit);
    gpio_put(PIN_LATCH, false);
    busy_wait_at_least_cycles(half_bit);
    gpio_put(PIN_LATCH, true);
    busy_wait_at_least_cycles(half_bit);
    return back;
}
