/*
 * Nate-bit video chip model
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Portable C model of what the second RP2350 does with the commands it
 * receives: a 320x240 bitmap in 256 colours plus 64 sprites. The desktop
 * build uses it directly; the real video firmware will share this code and
 * add HDMI output, tiles and the text layer.
 */
#ifndef NATEBIT_VCHIP_H
#define NATEBIT_VCHIP_H

#include <stdbool.h>
#include <stdint.h>

#define VCHIP_W 320
#define VCHIP_H 240
#define VCHIP_SPRITES 64
#define VCHIP_SPRITE_SIZE 16
#define VCHIP_COLS 40
#define VCHIP_ROWS 30
#define VCHIP_TEXT_CLEAR 0xFFFF /* no background behind a character */

typedef struct {
    int16_t x, y;
    uint8_t image;
    bool visible;
} VSprite;

typedef struct {
    uint8_t fb[VCHIP_H][VCHIP_W];
    uint32_t palette[256]; /* 0xRRGGBB */
    VSprite sprites[VCHIP_SPRITES];
    uint8_t fg, bg;
    /* text layer, drawn on top of everything */
    uint8_t text[VCHIP_ROWS][VCHIP_COLS];
    uint8_t text_fg[VCHIP_ROWS][VCHIP_COLS];
    uint16_t text_bg[VCHIP_ROWS][VCHIP_COLS];
    uint16_t text_paper; /* background for new characters, or VCHIP_TEXT_CLEAR */
    int crow, ccol;
    bool cursor_on;  /* show the blinking cursor */
    uint32_t frame;  /* frame counter, for blinking */
} VChip;

void vchip_init(VChip *v);
void vchip_command(VChip *v, int cmd, const int32_t *args, int n);
int32_t vchip_query(VChip *v, int cmd, const int32_t *args, int n);
/* write text at the cursor: handles newline, backspace, wrapping and scrolling */
void vchip_text(VChip *v, const char *s, int n);
/* RGB565 colour for each palette entry, doubled into both halves of a
 * word, as the HDMI output on the Pico wants it */
void vchip_palette565(const VChip *v, uint32_t pal[256]);
/* compose one row (0-239) as doubled RGB565 words, 320 of them */
void vchip_render_line565(const VChip *v, int y, const uint32_t pal[256], uint32_t *out);
/* compose bitmap and sprites into 0xRRGGBB pixels, VCHIP_W x VCHIP_H */
void vchip_render(const VChip *v, uint32_t *rgb);

#endif
