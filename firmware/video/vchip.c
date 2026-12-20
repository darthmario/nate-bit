/*
 * Nate-bit video chip model
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "vchip.h"

#include <stdlib.h>
#include <string.h>

#include "../main/basic/nb.h"

/* The built-in friends, 16x16. Letters pick colours from the palette:
 * . clear, k black, w white, r red, o orange, y yellow, g green, b blue,
 * n brown, p pink, e grey. */
static const char *const sprite_art[NB_IMG_COUNT][16] = {
    [NB_IMG_CAT] = {
        "................",
        "..k..........k..",
        "..ko........ok..",
        "..kook....kook..",
        "..koooookoooook.",
        "..kooooooooook..",
        ".kowkooooowkok..",
        ".kokkooooookkok.",
        ".koooookpkooook.",
        "..kooookkkoook..",
        "...kooooooook...",
        "...kooooooook...",
        "..koookoookook..",
        "..kooookkoooook.",
        "...kk.k..k.kk...",
        "................",
    },
    [NB_IMG_DOG] = {
        "................",
        "...nnn....nnn...",
        "..nnnnwwwwnnnn..",
        "..nnnwwwwwwnnn..",
        "..nnwkwwwwkwnn..",
        "...nwwwwwwwwn...",
        "....wwwkkwww....",
        "....wwwkkwww....",
        ".....wwppww.....",
        "....wwwwwwww....",
        "...wwwwwwwwww.n.",
        "...wwwwwwwwwwnn.",
        "...wwwwwwwwww...",
        "...ww.ww.ww.ww..",
        "...kk.kk.kk.kk..",
        "................",
    },
    [NB_IMG_STAR] = {
        ".......yy.......",
        ".......yy.......",
        "......yyyy......",
        "......yyyy......",
        "yyyyyyyyyyyyyyyy",
        ".yyyyyyyyyyyyyy.",
        "..yyyykyykyyyy..",
        "...yyyyyyyyyy...",
        "....yyyyyyyy....",
        "....yyyyyyyy....",
        "...yyyyyyyyyy...",
        "...yyyy..yyyy...",
        "..yyyy....yyyy..",
        "..yyy......yyy..",
        ".yy..........yy.",
        "................",
    },
    [NB_IMG_HEART] = {
        "................",
        "..rrrr....rrrr..",
        ".rrrrrr..rrrrrr.",
        "rrwwrrrrrrrrrrrr",
        "rrwrrrrrrrrrrrrr",
        "rrrrrrrrrrrrrrrr",
        "rrrrrrrrrrrrrrrr",
        ".rrrrrrrrrrrrrr.",
        "..rrrrrrrrrrrr..",
        "...rrrrrrrrrr...",
        "....rrrrrrrr....",
        ".....rrrrrr.....",
        "......rrrr......",
        ".......rr.......",
        "................",
        "................",
    },
    [NB_IMG_BALL] = {
        "................",
        ".....bbbbbb.....",
        "...bbbbbbbbbb...",
        "..bbwwbbbbbbbb..",
        "..bwwbbbbbbbbb..",
        ".bbwbbbbbbbbbbb.",
        ".bbbbbbbbbbbbbb.",
        ".bbbbbbbbbbbbbb.",
        ".bbbbbbbbbbbbbb.",
        ".bbbbbbbbbbbbbb.",
        "..bbbbbbbbbbbb..",
        "..bbbbbbbbbbbb..",
        "...bbbbbbbbbb...",
        ".....bbbbbb.....",
        "................",
        "................",
    },
};

/* palette 0-15 follows the classic 16-colour set */
static const uint32_t base16[16] = {
    0x000000, 0xFFFFFF, 0x9F4E44, 0x6ABFC6, 0xA057A3, 0x5CAB5E, 0x50459B, 0xC9D487,
    0xA1683C, 0x6D5412, 0xCB7E75, 0x626262, 0x898989, 0x9AE29B, 0x887ECB, 0xADADAD,
};

static int art_colour(char ch) {
    switch (ch) {
    case 'k': return 0;
    case 'w': return 1;
    case 'r': return 2;
    case 'o': return 8;
    case 'y': return 7;
    case 'g': return 5;
    case 'b': return 14;
    case 'n': return 9;
    case 'p': return 10;
    case 'e': return 12;
    default: return -1;
    }
}

void vchip_init(VChip *v) {
    memset(v, 0, sizeof *v);
    for (int i = 0; i < 16; i++) v->palette[i] = base16[i];
    /* 16-231: a 6x6x6 colour cube */
    for (int i = 0; i < 216; i++) {
        int r = i / 36, g = (i / 6) % 6, b = i % 6;
        v->palette[16 + i] = (uint32_t)(r * 51) << 16 | (uint32_t)(g * 51) << 8 | (uint32_t)(b * 51);
    }
    /* 232-255: greys */
    for (int i = 0; i < 24; i++) {
        uint32_t g = (uint32_t)(8 + i * 10);
        v->palette[232 + i] = g << 16 | g << 8 | g;
    }
    v->fg = 1;
    v->bg = 6;
    memset(v->fb, v->bg, sizeof v->fb);
}

static void plot(VChip *v, int x, int y, int c) {
    if (x >= 0 && y >= 0 && x < VCHIP_W && y < VCHIP_H) v->fb[y][x] = (uint8_t)c;
}

static void hline(VChip *v, int x1, int x2, int y, int c) {
    if (x1 > x2) { int t = x1; x1 = x2; x2 = t; }
    for (int x = x1; x <= x2; x++) plot(v, x, y, c);
}

static void line(VChip *v, int x1, int y1, int x2, int y2, int c) {
    int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
    int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
    int e = dx + dy;
    for (;;) {
        plot(v, x1, y1, c);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x1 += sx; }
        if (e2 <= dx) { e += dx; y1 += sy; }
    }
}

static void circle(VChip *v, int cx, int cy, int r, int c, bool fill) {
    int x = r, y = 0, e = 1 - r;
    while (x >= y) {
        if (fill) {
            hline(v, cx - x, cx + x, cy + y, c);
            hline(v, cx - x, cx + x, cy - y, c);
            hline(v, cx - y, cx + y, cy + x, c);
            hline(v, cx - y, cx + y, cy - x, c);
        } else {
            plot(v, cx + x, cy + y, c); plot(v, cx - x, cy + y, c);
            plot(v, cx + x, cy - y, c); plot(v, cx - x, cy - y, c);
            plot(v, cx + y, cy + x, c); plot(v, cx - y, cy + x, c);
            plot(v, cx + y, cy - x, c); plot(v, cx - y, cy - x, c);
        }
        y++;
        if (e < 0) e += 2 * y + 1;
        else { x--; e += 2 * (y - x) + 1; }
    }
}

void vchip_command(VChip *v, int cmd, const int32_t *a, int n) {
    int c = v->fg;
    switch (cmd) {
    case NB_V_CLS: memset(v->fb, v->bg, sizeof v->fb); break;
    case NB_V_COLOR:
        v->fg = (uint8_t)a[0];
        if (n > 1) v->bg = (uint8_t)a[1];
        break;
    case NB_V_PLOT: plot(v, a[0], a[1], n > 2 ? a[2] & 255 : c); break;
    case NB_V_LINE: line(v, a[0], a[1], a[2], a[3], n > 4 ? a[4] & 255 : c); break;
    case NB_V_BOX: {
        int col = n > 4 ? a[4] & 255 : c;
        int x1 = a[0], y1 = a[1], x2 = a[2], y2 = a[3];
        if (y1 > y2) { int t = y1; y1 = y2; y2 = t; }
        if (n > 5 && a[5]) {
            for (int y = y1; y <= y2; y++) hline(v, x1, x2, y, col);
        } else {
            hline(v, x1, x2, y1, col);
            hline(v, x1, x2, y2, col);
            line(v, x1, y1, x1, y2, col);
            line(v, x2, y1, x2, y2, col);
        }
        break;
    }
    case NB_V_CIRCLE: circle(v, a[0], a[1], a[2], n > 3 ? a[3] & 255 : c, n > 4 && a[4]); break;
    case NB_V_PALETTE:
        v->palette[a[0] & 255] = (uint32_t)(a[1] & 255) << 16 | (uint32_t)(a[2] & 255) << 8 | (uint32_t)(a[3] & 255);
        break;
    case NB_V_SPRITE: {
        VSprite *s = &v->sprites[(a[0] - 1) & 63];
        s->x = (int16_t)a[1];
        s->y = (int16_t)a[2];
        if (n > 3) s->image = (uint8_t)a[3];
        if (!s->image) s->image = NB_IMG_BALL;
        s->visible = true;
        break;
    }
    case NB_V_SPRITE_SHOW: v->sprites[(a[0] - 1) & 63].visible = a[1] != 0; break;
    case NB_V_SPRITE_MOVE:
        v->sprites[(a[0] - 1) & 63].x = (int16_t)a[1];
        v->sprites[(a[0] - 1) & 63].y = (int16_t)a[2];
        break;
    case NB_V_SPRITE_IMAGE: v->sprites[(a[0] - 1) & 63].image = (uint8_t)a[1]; break;
    default: break;
    }
}

int32_t vchip_query(VChip *v, int cmd, const int32_t *a, int n) {
    (void)n;
    switch (cmd) {
    case NB_Q_SPRITEX: return v->sprites[(a[0] - 1) & 63].x;
    case NB_Q_SPRITEY: return v->sprites[(a[0] - 1) & 63].y;
    case NB_Q_HIT: {
        const VSprite *p = &v->sprites[(a[0] - 1) & 63], *q = &v->sprites[(a[1] - 1) & 63];
        if (p == q || !p->visible || !q->visible) return 0;
        bool hit = abs(p->x - q->x) < VCHIP_SPRITE_SIZE && abs(p->y - q->y) < VCHIP_SPRITE_SIZE;
        return hit ? -1 : 0;
    }
    case NB_Q_POINT:
        if (a[0] < 0 || a[1] < 0 || a[0] >= VCHIP_W || a[1] >= VCHIP_H) return -1;
        return v->fb[a[1]][a[0]];
    }
    return 0;
}

void vchip_render(const VChip *v, uint32_t *rgb) {
    for (int y = 0; y < VCHIP_H; y++)
        for (int x = 0; x < VCHIP_W; x++) rgb[y * VCHIP_W + x] = v->palette[v->fb[y][x]];
    /* lower numbered sprites are drawn on top */
    for (int i = VCHIP_SPRITES - 1; i >= 0; i--) {
        const VSprite *s = &v->sprites[i];
        if (!s->visible || s->image < 1 || s->image >= NB_IMG_COUNT) continue;
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 16; c++) {
                int col = art_colour(sprite_art[s->image][r][c]);
                int px = s->x + c, py = s->y + r;
                if (col >= 0 && px >= 0 && py >= 0 && px < VCHIP_W && py < VCHIP_H)
                    rgb[py * VCHIP_W + px] = v->palette[col];
            }
    }
}
