/*
 * Nate-bit video chip firmware: the second Raspberry Pi Pico 2
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Step 4 of the plan. This chip owns the screen and the sound. It listens
 * to the main chip over SPI (see firmware/link/nblink.h for the packets),
 * draws into the same video chip model the emulator uses, sends it out as
 * HDMI and plays music and sound effects through an I2S DAC.
 *
 * Core 0 makes the HDMI signal (one interrupt per line) and keeps the BUSY
 * line up to date. Core 1 unpacks commands, draws, and keeps the sound
 * buffer full.
 *
 * Pins (the main chip's side is in firmware/main/pico/link.c):
 *   GP0  SPI RX   <- main GP3 (data)
 *   GP1  SPI CS   <- main GP1
 *   GP2  SPI SCK  <- main GP2
 *   GP4  VSYNC    -> main GP4, toggles at the start of every frame
 *   GP5  BUSY     -> main GP5, high while the command buffer is over half full
 *   GP12-19       HDMI, as on the Pico DVI Sock
 *   GP20 I2S DIN  -> DAC data
 *   GP21 I2S BCK  -> DAC bit clock
 *   GP22 I2S LRCK -> DAC left/right clock
 * Connect GND between the two boards too.
 */
#include <stdio.h>
#include <string.h>

#include "../../link/nblink.h"
#include "../vchip.h"
#include "../vsound.h"
#include "dvi.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/spi.h"
#include "i2s.pio.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#define PIN_SPI_RX 0
#define PIN_SPI_CS 1
#define PIN_SPI_SCK 2
#define PIN_VSYNC 4
#define PIN_BUSY 5
#define PIN_I2S_DIN 20
#define PIN_I2S_BCK 21 /* LRCK is the next pin */

static VChip video;
static VSound sound;
static NbLinkRx rx;

/* ---- commands in: SPI slave, DMA into a ring buffer that never stops ---- */

#define RING_BITS 15
#define RING_SIZE (1u << RING_BITS)
static uint8_t ring[RING_SIZE] __attribute__((aligned(RING_SIZE)));
static int spi_dma;
static volatile uint32_t ring_tail; /* next byte core 1 will read */

static uint32_t ring_head(void) {
    return (uint32_t)(dma_hw->ch[spi_dma].write_addr - (uintptr_t)ring) & (RING_SIZE - 1);
}

static void link_start(void) {
    spi_init(spi0, 8 * 1000 * 1000);
    spi_set_slave(spi0, true);
    /* mode 3, so CS may stay low for a whole packet */
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(PIN_SPI_RX, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SPI_CS, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SPI_SCK, GPIO_FUNC_SPI);

    spi_dma = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(spi_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_ring(&c, true, RING_BITS);
    channel_config_set_dreq(&c, spi_get_dreq(spi0, false));
    dma_channel_configure(spi_dma, &c, ring, &spi_get_hw(spi0)->dr, dma_encode_endless_transfer_count(), true);
}

/* every half millisecond, on core 0: tell the main chip to wait if core 1
 * is falling behind (a big filled BOX, say). At 8 MHz half a millisecond is
 * 500 bytes, so half the ring is a wide safety margin. */
static bool busy_tick(repeating_timer_t *t) {
    uint32_t waiting = (ring_head() - ring_tail) & (RING_SIZE - 1);
    gpio_put(PIN_BUSY, waiting > RING_SIZE / 2);
    return true;
}

static void __not_in_flash_func(on_vblank)(void) { gpio_xor_mask(1u << PIN_VSYNC); }

/* ---- sound out: PIO I2S fed by DMA from a ring of stereo samples ---- */

#define AUDIO_BITS 12 /* 4 KB: 1024 stereo samples, 23 ms */
#define AUDIO_SIZE (1u << AUDIO_BITS)
#define AUDIO_WORDS (AUDIO_SIZE / 4)
static uint32_t audio[AUDIO_WORDS] __attribute__((aligned(AUDIO_SIZE)));
static int audio_dma;
static uint32_t audio_fill; /* next word core 1 will write */

static void audio_start(void) {
    PIO pio = pio0;
    uint sm = pio_claim_unused_sm(pio, true);
    uint offset = pio_add_program(pio, &i2s_program);
    pio_gpio_init(pio, PIN_I2S_DIN);
    pio_gpio_init(pio, PIN_I2S_BCK);
    pio_gpio_init(pio, PIN_I2S_BCK + 1);
    pio_sm_set_consecutive_pindirs(pio, sm, PIN_I2S_DIN, 1, true);
    pio_sm_set_consecutive_pindirs(pio, sm, PIN_I2S_BCK, 2, true);

    pio_sm_config c = i2s_program_get_default_config(offset);
    sm_config_set_out_pins(&c, PIN_I2S_DIN, 1);
    sm_config_set_sideset_pins(&c, PIN_I2S_BCK);
    sm_config_set_out_shift(&c, false, true, 32); /* MSB first, autopull */
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (VSOUND_RATE * 64.0f));
    pio_sm_init(pio, sm, offset + i2s_offset_entry_point, &c);

    audio_dma = dma_claim_unused_channel(true);
    dma_channel_config d = dma_channel_get_default_config(audio_dma);
    channel_config_set_transfer_data_size(&d, DMA_SIZE_32);
    channel_config_set_read_increment(&d, true);
    channel_config_set_write_increment(&d, false);
    channel_config_set_ring(&d, false, AUDIO_BITS);
    channel_config_set_dreq(&d, pio_get_dreq(pio, sm, true));
    dma_channel_configure(audio_dma, &d, &pio->txf[sm], audio, dma_encode_endless_transfer_count(), true);
    pio_sm_set_enabled(pio, sm, true);
}

/* render sound into the part of the ring the DMA has already played */
static void audio_top_up(void) {
    uint32_t playing = (uint32_t)(dma_hw->ch[audio_dma].read_addr - (uintptr_t)audio) / 4;
    int16_t mono[128];
    for (;;) {
        /* everything from audio_fill up to a few words short of the one
         * being sent has been played and can be written again */
        uint32_t room = (playing - audio_fill - 4) & (AUDIO_WORDS - 1);
        if (room == 0) return;
        uint32_t n = room < 128 ? room : 128;
        if (n > AUDIO_WORDS - audio_fill) n = AUDIO_WORDS - audio_fill;
        vsound_render(&sound, mono, (int)n);
        for (uint32_t i = 0; i < n; i++) {
            uint16_t s = (uint16_t)mono[i];
            audio[audio_fill + i] = (uint32_t)s << 16 | s;
        }
        audio_fill = (audio_fill + n) & (AUDIO_WORDS - 1);
    }
}

/* ---- core 1: commands and sound ---- */

static void work(void) {
    audio_start();
    for (;;) {
        uint32_t head = ring_head(), tail = ring_tail;
        if (head != tail) {
            /* up to the end of the ring, then round again next time */
            uint32_t n = head > tail ? head - tail : RING_SIZE - tail;
            if (n > 256) n = 256; /* small bites, so the sound never runs dry */
            nblink_rx_feed(&rx, ring + tail, n);
            ring_tail = (tail + n) & (RING_SIZE - 1);
        }
        audio_top_up();
    }
}

int main(void) {
    stdio_init_all();
    vchip_init(&video);
    vsound_init(&sound);
    nblink_rx_init(&rx, &video, &sound);
    vchip_text(&video, "NATE-BIT VIDEO CHIP\nWaiting for the main chip...\n", 49);

    gpio_init(PIN_VSYNC);
    gpio_set_dir(PIN_VSYNC, GPIO_OUT);
    gpio_init(PIN_BUSY);
    gpio_set_dir(PIN_BUSY, GPIO_OUT);
    gpio_put(PIN_BUSY, 0);
    link_start();

    static repeating_timer_t busy_timer;
    add_repeating_timer_us(-500, busy_tick, NULL, &busy_timer);

    multicore_launch_core1(work);
    dvi_on_vblank(on_vblank);
    dvi_start(&video);
    uint32_t last_report = 0, last_frames = 0;
    for (;;) {
        __wfi();
        /* a word now and then on USB helps when checking the wiring.
         * Only core 0 may use USB: see usbtext.c in the main chip's firmware */
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (now - last_report > 5000) {
            uint32_t f = dvi_frame_count();
            uint32_t hz10 = (f - last_frames) * 10000 / (now - last_report); /* tenths of a frame a second */
            last_report = now;
            last_frames = f;
            printf("nate-bit video: %lu packets, %lu bad, screen at %lu.%lu Hz\n", (unsigned long)rx.packets,
                   (unsigned long)rx.errors, (unsigned long)(hz10 / 10), (unsigned long)(hz10 % 10));
        }
    }
}
