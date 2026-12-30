/*
 * Nate-bit: HDMI (DVI) output from the RP2350's HSTX
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on the dvi_out_hstx_encoder example in pico-examples,
 * Copyright (c) 2024 Raspberry Pi (Trading) Ltd., BSD-3-Clause.
 *
 * The HSTX peripheral's TMDS encoder makes the DVI signal from RGB565
 * pixels. Two DMA channels take turns feeding it a command list and then
 * the pixels for each line. Our 320x240 screen is doubled to 640x480: each
 * 32-bit word holds the same pixel twice, and each row is sent twice. The
 * interrupt draws the next row (bitmap, sprites and text) while the
 * current one goes out, so no full frame buffer is needed.
 *
 * Pins, as on the Pico DVI Sock (https://github.com/Wren6991/Pico-DVI-Sock):
 *   GP12 D0+  GP13 D0-   GP14 CK+  GP15 CK-
 *   GP16 D2+  GP17 D2-   GP18 D1+  GP19 D1-
 * with about 270 ohm resistors in series if your board doesn't have them.
 */
#include "dvi.h"

#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "pico/stdlib.h"

#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu

#define SYNC_V0_H0 (TMDS_CTRL_00 | (TMDS_CTRL_00 << 10) | (TMDS_CTRL_00 << 20))
#define SYNC_V0_H1 (TMDS_CTRL_01 | (TMDS_CTRL_00 << 10) | (TMDS_CTRL_00 << 20))
#define SYNC_V1_H0 (TMDS_CTRL_10 | (TMDS_CTRL_00 << 10) | (TMDS_CTRL_00 << 20))
#define SYNC_V1_H1 (TMDS_CTRL_11 | (TMDS_CTRL_00 << 10) | (TMDS_CTRL_00 << 20))

#define MODE_H_FRONT_PORCH 16
#define MODE_H_SYNC_WIDTH 96
#define MODE_H_BACK_PORCH 48
#define MODE_H_ACTIVE_PIXELS 640

#define MODE_V_FRONT_PORCH 10
#define MODE_V_SYNC_WIDTH 2
#define MODE_V_BACK_PORCH 33
#define MODE_V_ACTIVE_LINES 480

#define MODE_V_TOTAL_LINES (MODE_V_FRONT_PORCH + MODE_V_SYNC_WIDTH + MODE_V_BACK_PORCH + MODE_V_ACTIVE_LINES)
#define MODE_V_BLANK_LINES (MODE_V_TOTAL_LINES - MODE_V_ACTIVE_LINES)

#define HSTX_CMD_RAW_REPEAT (0x1u << 12)
#define HSTX_CMD_TMDS (0x2u << 12)
#define HSTX_CMD_NOP (0xfu << 12)

/* command lists are padded with NOPs to be at least the HSTX FIFO size */
static uint32_t vblank_line_vsync_off[] = {
    HSTX_CMD_RAW_REPEAT | MODE_H_FRONT_PORCH, SYNC_V1_H1,
    HSTX_CMD_RAW_REPEAT | MODE_H_SYNC_WIDTH, SYNC_V1_H0,
    HSTX_CMD_RAW_REPEAT | (MODE_H_BACK_PORCH + MODE_H_ACTIVE_PIXELS), SYNC_V1_H1,
    HSTX_CMD_NOP,
};

static uint32_t vblank_line_vsync_on[] = {
    HSTX_CMD_RAW_REPEAT | MODE_H_FRONT_PORCH, SYNC_V0_H1,
    HSTX_CMD_RAW_REPEAT | MODE_H_SYNC_WIDTH, SYNC_V0_H0,
    HSTX_CMD_RAW_REPEAT | (MODE_H_BACK_PORCH + MODE_H_ACTIVE_PIXELS), SYNC_V0_H1,
    HSTX_CMD_NOP,
};

static uint32_t vactive_line[] = {
    HSTX_CMD_RAW_REPEAT | MODE_H_FRONT_PORCH, SYNC_V1_H1, HSTX_CMD_NOP,
    HSTX_CMD_RAW_REPEAT | MODE_H_SYNC_WIDTH, SYNC_V1_H0, HSTX_CMD_NOP,
    HSTX_CMD_RAW_REPEAT | MODE_H_BACK_PORCH, SYNC_V1_H1,
    HSTX_CMD_TMDS | MODE_H_ACTIVE_PIXELS,
};

static uint dma_ping_ch, dma_pong_ch; /* the two channels, whichever were free */

static VChip *screen;
static uint32_t palette[256];
static uint32_t linebuf[2][VCHIP_W];
static volatile uint32_t frames;
static bool dma_pong = false;
static uint v_scanline = 2;
static bool vactive_cmdlist_posted = false;

static void (*vblank_fn)(void);

uint32_t dvi_frame_count(void) { return frames; }
void dvi_on_vblank(void (*fn)(void)) { vblank_fn = fn; }

static void __scratch_x("") dma_irq_handler(void) {
    uint ch_num = dma_pong ? dma_pong_ch : dma_ping_ch;
    dma_channel_hw_t *ch = &dma_hw->ch[ch_num];
    dma_hw->intr = 1u << ch_num;
    dma_pong = !dma_pong;
    int render_row = -1;

    if (v_scanline >= MODE_V_FRONT_PORCH && v_scanline < MODE_V_FRONT_PORCH + MODE_V_SYNC_WIDTH) {
        ch->read_addr = (uintptr_t)vblank_line_vsync_on;
        ch->transfer_count = count_of(vblank_line_vsync_on);
    } else if (v_scanline < MODE_V_BLANK_LINES) {
        ch->read_addr = (uintptr_t)vblank_line_vsync_off;
        ch->transfer_count = count_of(vblank_line_vsync_off);
        if (v_scanline == 0) {
            frames++;
            screen->frame++;
            if (vblank_fn) vblank_fn();
        } else if (v_scanline == 1) {
            /* pick up PALETTE changes and get the first row ready */
            vchip_palette565(screen, palette);
            render_row = 0;
        }
    } else if (!vactive_cmdlist_posted) {
        ch->read_addr = (uintptr_t)vactive_line;
        ch->transfer_count = count_of(vactive_line);
        vactive_cmdlist_posted = true;
    } else {
        uint line = v_scanline - MODE_V_BLANK_LINES;
        uint row = line / 2;
        ch->read_addr = (uintptr_t)linebuf[row & 1];
        ch->transfer_count = VCHIP_W; /* 320 words = 640 doubled pixels */
        vactive_cmdlist_posted = false;
        /* on the second copy of a row, draw the next row into the other buffer */
        if ((line & 1) && row + 1 < VCHIP_H) render_row = (int)row + 1;
    }

    if (!vactive_cmdlist_posted) v_scanline = (v_scanline + 1) % MODE_V_TOTAL_LINES;
    if (render_row >= 0) vchip_render_line565(screen, render_row, palette, linebuf[render_row & 1]);
}

void dvi_start(VChip *s) {
    screen = s;
    vchip_palette565(screen, palette);
    vchip_render_line565(screen, 0, palette, linebuf[0]);

    /* TMDS encoder: RGB565, blue in bits 4:0 to lane 0, green 10:5 to lane 1,
     * red 15:11 to lane 2 */
    hstx_ctrl_hw->expand_tmds =
        4 << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB | 8 << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB |
        5 << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB | 3 << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB |
        4 << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB | 29 << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB;

    /* each 32-bit word is two 16-bit pixels (the same one twice);
     * control symbols are a whole word */
    hstx_ctrl_hw->expand_shift =
        2 << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB | 16 << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB |
        1 << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB | 0 << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB;

    /* the clock comes from clk_sys, 126 MHz: see CMakeLists.txt */
    /* clock period of 5 cycles, pop from the expander every 5 cycles,
     * shift out 2 bits per cycle */
    hstx_ctrl_hw->csr = 0;
    hstx_ctrl_hw->csr = HSTX_CTRL_CSR_EXPAND_EN_BITS | 5u << HSTX_CTRL_CSR_CLKDIV_LSB |
                        5u << HSTX_CTRL_CSR_N_SHIFTS_LSB | 2u << HSTX_CTRL_CSR_SHIFT_LSB |
                        HSTX_CTRL_CSR_EN_BITS;

    hstx_ctrl_hw->bit[2] = HSTX_CTRL_BIT0_CLK_BITS;
    hstx_ctrl_hw->bit[3] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
    for (uint lane = 0; lane < 3; ++lane) {
        static const int lane_to_output_bit[3] = {0, 6, 4};
        int bit = lane_to_output_bit[lane];
        uint32_t sel = (lane * 10) << HSTX_CTRL_BIT0_SEL_P_LSB | (lane * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB;
        hstx_ctrl_hw->bit[bit] = sel;
        hstx_ctrl_hw->bit[bit + 1] = sel | HSTX_CTRL_BIT0_INV_BITS;
    }
    for (int i = 12; i <= 19; ++i) gpio_set_function(i, 0); /* HSTX */

    dma_ping_ch = (uint)dma_claim_unused_channel(true);
    dma_pong_ch = (uint)dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(dma_ping_ch);
    channel_config_set_chain_to(&c, dma_pong_ch);
    channel_config_set_dreq(&c, DREQ_HSTX);
    dma_channel_configure(dma_ping_ch, &c, &hstx_fifo_hw->fifo, vblank_line_vsync_off,
                          count_of(vblank_line_vsync_off), false);
    c = dma_channel_get_default_config(dma_pong_ch);
    channel_config_set_chain_to(&c, dma_ping_ch);
    channel_config_set_dreq(&c, DREQ_HSTX);
    dma_channel_configure(dma_pong_ch, &c, &hstx_fifo_hw->fifo, vblank_line_vsync_off,
                          count_of(vblank_line_vsync_off), false);

    dma_hw->ints0 = (1u << dma_ping_ch) | (1u << dma_pong_ch);
    dma_hw->inte0 = (1u << dma_ping_ch) | (1u << dma_pong_ch);
    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
    irq_set_priority(DMA_IRQ_0, 0); /* ahead of USB, so lines are never late */
    irq_set_enabled(DMA_IRQ_0, true);
    bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
    dma_channel_start(dma_ping_ch);
}
