/*
 * Checks that the Pico's line-by-line HDMI renderer draws exactly what the
 * desktop's whole-frame renderer draws.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>

#include "../../firmware/main/basic/nb.h"
#include "../../firmware/video/vchip.h"

static VChip v;
static uint32_t frame[VCHIP_W * VCHIP_H];

int main(void) {
    vchip_init(&v);
    int32_t a[6];
    a[0] = 10; a[1] = 10; a[2] = 300; a[3] = 230; a[4] = 2; a[5] = 1;
    vchip_command(&v, NB_V_BOX, a, 6);
    a[0] = 160; a[1] = 120; a[2] = 50; a[3] = 7; a[4] = 1;
    vchip_command(&v, NB_V_CIRCLE, a, 5);
    for (int i = 1; i < NB_IMG_COUNT; i++) {
        a[0] = i; a[1] = i * 50 - 40; a[2] = i * 37 - 10; a[3] = i;
        vchip_command(&v, NB_V_SPRITE, a, 4);
    }
    a[0] = 9; a[1] = 310; a[2] = 230; a[3] = NB_IMG_STAR; /* partly off screen */
    vchip_command(&v, NB_V_SPRITE, a, 4);
    vchip_text(&v, "HELLO, NOVA!\nREADY.\n", 20);
    v.text_paper = 3;
    vchip_text(&v, "PAPER", 5);
    v.cursor_on = true;

    vchip_render(&v, frame);
    uint32_t pal[256], line[VCHIP_W];
    vchip_palette565(&v, pal);
    int bad = 0;
    for (int y = 0; y < VCHIP_H; y++) {
        vchip_render_line565(&v, y, pal, line);
        for (int x = 0; x < VCHIP_W; x++) {
            uint32_t c = frame[y * VCHIP_W + x];
            uint32_t p = ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F);
            if (line[x] != (p | p << 16) && bad++ < 5)
                printf("pixel %d,%d differs: %08lx vs %08lx\n", x, y, (unsigned long)line[x],
                       (unsigned long)(p | p << 16));
        }
    }
    if (bad) {
        printf("vchip line renderer: %d pixels differ\n", bad);
        return 1;
    }
    printf("vchip line renderer matches\n");
    return 0;
}
