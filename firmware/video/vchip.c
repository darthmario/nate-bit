/*
 * Nate-bit video chip model
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "vchip.h"

#include <stdlib.h>
#include <string.h>

#include "../main/basic/nb.h"
#include "font8x8.h"

/* On the Pico the per-line renderer runs from RAM, not flash */
#if defined(NATEBIT_PICO)
#include "pico.h"
#define HOT(f) __not_in_flash_func(f)
#else
#define HOT(f) f
#endif

/* The built-in friends, 16x16, drawn by Casey. Letters pick colours from the palette:
 * . clear, k black, w white, r red, o orange, y yellow, g green, b blue,
 * n brown, p pink, e grey. */
static const char *const sprite_art[NB_IMG_COUNT][16] = {
    [NB_IMG_CAT] = {
        "................",
        "....w......w....",
        "...www....www...",
        "...wpww..wwpw...",
        "...wpww..wwpw...",
        "..wwwwwwwwwwww..",
        ".wwwwwwwwwwwwww.",
        ".wwwkwwwwwwkwww.",
        ".wwwwwwrrwwwwww.",
        "..wwwkwwwwkwww..",
        "...wwwkkkkwww...",
        "....wwwwwwww....",
        "....yyyggyyy....",
        "...wwwwwwwwww...",
        "..wwwwwwwwwwww..",
        "..wwwwwwwwwwww..",
    },
    [NB_IMG_DOG] = {
        "................",
        "..nnn......nnn..",
        "..nnnnnnnnnnnn..",
        ".nnnnnnnnnnnnnn.",
        ".nnonnnnnnnnonn.",
        ".noonnknnknnoon.",
        ".no.nnnnnnnn.on.",
        ".n..nnnnnnnn..n.",
        "...nnnnkknnnn...",
        "...nnknkknknn...",
        "....nnkkkknn....",
        ".....nnppnn.....",
        ".....nnnnnn.....",
        "....gggyyggg....",
        "...nnnnnnnnnn...",
        "..nnnnnnnnnnnn..",
    },
    [NB_IMG_STAR] = {
        ".......yy.......",
        ".......yy.......",
        "y.....yyyy.....y",
        "yy....yyyy....yy",
        "yyy..yyyyyy..yyy",
        "yyyyyykyykyyyyyy",
        "yyyyyykyykyyyyyy",
        ".yyyyyyyyyyyyyy.",
        "..yyykkkkkkyyy..",
        "...yyykkkkyyy...",
        "..yyyyykkyyyyy..",
        "..yyyyyyyyyyyy..",
        ".yyyyyyyyyyyyyy.",
        ".yyyyy....yyyyy.",
        "yyyyy......yyyyy",
        "yyy..........yyy",
    },
    [NB_IMG_HEART] = {
        "................",
        "..rrrr....rrrr..",
        ".rrrrrr..rrrrrr.",
        "rrpprrrrrrrrrrrr",
        "rpprrrrrrrrrrrrr",
        "rprrrrrrrrrrrrrr",
        "rrrrrrrrrrrrrrrr",
        "rrrrrrrrrrrrrrrr",
        "rrrrrrrrrrrrrrrr",
        ".rrrrrrrrrrrrrr.",
        "..rrrrrrrrrrrr..",
        "...rrrrrrrrrr...",
        "....rrrrrrrr....",
        ".....rrrrrr.....",
        "......rrrr......",
        ".......rr.......",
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
        ".bbbbbbbbbbbbbb.",
        ".bbbbbbbbbbbbb..",
        "..bbbbbbbbbbbb..",
        "...bbbbbbbbbb...",
        ".....bbbbbb.....",
        "................",
    },
};

/* palette 0-15 follows the classic 16-colour set */
static const uint32_t base16[16] = {
    0x000000, 0xFFFFFF, 0x9F4E44, 0x6ABFC6, 0xA057A3, 0x5CAB5E, 0x50459B, 0xC9D487,
    0xA1683C, 0x6D5412, 0xCB7E75, 0x626262, 0x898989, 0x9AE29B, 0x887ECB, 0xADADAD,
};

static inline int art_colour(char ch) {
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
    v->fg = 14;
    v->bg = 6;
    v->text_paper = VCHIP_TEXT_CLEAR;
    memset(v->fb, v->bg, sizeof v->fb);
    for (int r = 0; r < VCHIP_ROWS; r++)
        for (int c = 0; c < VCHIP_COLS; c++) v->text_bg[r][c] = VCHIP_TEXT_CLEAR;
}

static void clear_text(VChip *v) {
    memset(v->text, 0, sizeof v->text);
    for (int r = 0; r < VCHIP_ROWS; r++)
        for (int c = 0; c < VCHIP_COLS; c++) v->text_bg[r][c] = VCHIP_TEXT_CLEAR;
    v->crow = v->ccol = 0;
}

static void scroll_text(VChip *v) {
    memmove(v->text[0], v->text[1], sizeof v->text[0] * (VCHIP_ROWS - 1));
    memmove(v->text_fg[0], v->text_fg[1], sizeof v->text_fg[0] * (VCHIP_ROWS - 1));
    memmove(v->text_bg[0], v->text_bg[1], sizeof v->text_bg[0] * (VCHIP_ROWS - 1));
    memset(v->text[VCHIP_ROWS - 1], 0, sizeof v->text[0]);
    for (int c = 0; c < VCHIP_COLS; c++) v->text_bg[VCHIP_ROWS - 1][c] = VCHIP_TEXT_CLEAR;
}

static void newline(VChip *v) {
    v->ccol = 0;
    if (++v->crow >= VCHIP_ROWS) {
        scroll_text(v);
        v->crow = VCHIP_ROWS - 1;
    }
}

void vchip_text(VChip *v, const char *s, int n) {
    for (int i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '\n') {
            newline(v);
        } else if (ch == '\r') {
            v->ccol = 0;
        } else if (ch == '\b') {
            if (v->ccol > 0) v->ccol--;
            else if (v->crow > 0) {
                v->crow--;
                v->ccol = VCHIP_COLS - 1;
            }
            v->text[v->crow][v->ccol] = 0;
            v->text_bg[v->crow][v->ccol] = VCHIP_TEXT_CLEAR;
        } else if (ch == '\a') {
            /* bell: the sound side handles it */
        } else {
            if (v->ccol >= VCHIP_COLS) newline(v);
            v->text[v->crow][v->ccol] = ch;
            v->text_fg[v->crow][v->ccol] = v->fg;
            v->text_bg[v->crow][v->ccol] = v->text_paper;
            v->ccol++;
        }
    }
}

static void plot(VChip *v, int x, int y, int c) {
    if (x >= 0 && y >= 0 && x < VCHIP_W && y < VCHIP_H) v->fb[y][x] = (uint8_t)c;
}

static void hline(VChip *v, int x1, int x2, int y, int c) {
    if (y < 0 || y >= VCHIP_H) return;
    if (x1 > x2) { int t = x1; x1 = x2; x2 = t; }
    if (x1 < 0) x1 = 0;
    if (x2 >= VCHIP_W) x2 = VCHIP_W - 1;
    for (int x = x1; x <= x2; x++) v->fb[y][x] = (uint8_t)c;
}

/* Coordinates far off screen are pulled in to this distance, so a wild
 * LINE or CIRCLE can't overflow the maths or keep the chip busy for
 * minutes drawing where no one can see. */
#define FAR 16384
static int near(int32_t a) { return a < -FAR ? -FAR : a > FAR ? FAR : (int)a; }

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
    case NB_V_CLS:
        memset(v->fb, v->bg, sizeof v->fb);
        clear_text(v);
        break;
    case NB_V_LOCATE:
        v->crow = a[0] < 1 ? 0 : a[0] > VCHIP_ROWS ? VCHIP_ROWS - 1 : a[0] - 1;
        v->ccol = a[1] < 1 ? 0 : a[1] > VCHIP_COLS ? VCHIP_COLS - 1 : a[1] - 1;
        break;
    case NB_V_COLOR:
        /* COLOR fg [, bg]: bg is the screen colour used by CLS */
        v->fg = (uint8_t)a[0];
        if (n > 1) v->bg = (uint8_t)a[1];
        break;
    case NB_V_PLOT: plot(v, a[0], a[1], n > 2 ? a[2] & 255 : c); break;
    case NB_V_LINE: line(v, near(a[0]), near(a[1]), near(a[2]), near(a[3]), n > 4 ? a[4] & 255 : c); break;
    case NB_V_BOX: {
        int col = n > 4 ? a[4] & 255 : c;
        int x1 = near(a[0]), y1 = near(a[1]), x2 = near(a[2]), y2 = near(a[3]);
        if (y1 > y2) { int t = y1; y1 = y2; y2 = t; }
        if (n > 5 && a[5]) {
            for (int y = y1 < 0 ? 0 : y1; y <= y2 && y < VCHIP_H; y++) hline(v, x1, x2, y, col);
        } else {
            hline(v, x1, x2, y1, col);
            hline(v, x1, x2, y2, col);
            line(v, x1, y1, x1, y2, col);
            line(v, x2, y1, x2, y2, col);
        }
        break;
    }
    case NB_V_CIRCLE: circle(v, near(a[0]), near(a[1]), near(a[2]), n > 3 ? a[3] & 255 : c, n > 4 && a[4]); break;
    case NB_V_PALETTE:
        v->palette[a[0] & 255] = (uint32_t)(a[1] & 255) << 16 | (uint32_t)(a[2] & 255) << 8 | (uint32_t)(a[3] & 255);
        break;
    case NB_V_SPRITE: {
        VSprite *s = &v->sprites[((uint32_t)a[0] - 1u) & 63];
        s->x = (int16_t)a[1];
        s->y = (int16_t)a[2];
        if (n > 3) s->image = (uint8_t)a[3];
        if (!s->image) s->image = NB_IMG_BALL;
        s->visible = true;
        break;
    }
    case NB_V_SPRITE_SHOW: v->sprites[((uint32_t)a[0] - 1u) & 63].visible = a[1] != 0; break;
    case NB_V_SPRITE_MOVE:
        v->sprites[((uint32_t)a[0] - 1u) & 63].x = (int16_t)a[1];
        v->sprites[((uint32_t)a[0] - 1u) & 63].y = (int16_t)a[2];
        break;
    case NB_V_SPRITE_IMAGE: v->sprites[((uint32_t)a[0] - 1u) & 63].image = (uint8_t)a[1]; break;
    default: break;
    }
}

int32_t vchip_query(VChip *v, int cmd, const int32_t *a, int n) {
    (void)n;
    switch (cmd) {
    case NB_Q_SPRITEX: return v->sprites[((uint32_t)a[0] - 1u) & 63].x;
    case NB_Q_SPRITEY: return v->sprites[((uint32_t)a[0] - 1u) & 63].y;
    case NB_Q_HIT: {
        const VSprite *p = &v->sprites[((uint32_t)a[0] - 1u) & 63], *q = &v->sprites[((uint32_t)a[1] - 1u) & 63];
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
    /* text layer on top */
    bool blink = v->cursor_on && (v->frame / 20) % 2 == 0;
    for (int r = 0; r < VCHIP_ROWS; r++)
        for (int c = 0; c < VCHIP_COLS; c++) {
            unsigned char ch = v->text[r][c];
            bool cur = blink && r == v->crow && c == v->ccol;
            if (!ch && !cur && v->text_bg[r][c] == VCHIP_TEXT_CLEAR) continue;
            const unsigned char *g = vchip_font[ch & 127];
            uint32_t fg = v->palette[cur ? v->fg : v->text_fg[r][c]];
            for (int y = 0; y < 8; y++) {
                uint32_t *row = &rgb[(r * 8 + y) * VCHIP_W + c * 8];
                for (int x = 0; x < 8; x++) {
                    bool on = (g[y] >> x) & 1;
                    if (cur) on = !on || ch == 0;
                    if (on) row[x] = fg;
                    else if (!cur && v->text_bg[r][c] != VCHIP_TEXT_CLEAR) row[x] = v->palette[v->text_bg[r][c] & 255];
                }
            }
        }
}

void HOT(vchip_palette565)(const VChip *v, uint32_t pal[256]) {
    for (int i = 0; i < 256; i++) {
        uint32_t c = v->palette[i];
        uint32_t p = ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F);
        pal[i] = p | p << 16;
    }
}

void HOT(vchip_render_line565)(const VChip *v, int y, const uint32_t pal[256], uint32_t *out) {
    const uint8_t *row = v->fb[y];
    for (int x = 0; x < VCHIP_W; x++) out[x] = pal[row[x]];
    for (int i = VCHIP_SPRITES - 1; i >= 0; i--) {
        const VSprite *s = &v->sprites[i];
        if (!s->visible || y < s->y || y >= s->y + 16 || s->image < 1 || s->image >= NB_IMG_COUNT)
            continue;
        const char *art = sprite_art[s->image][y - s->y];
        for (int c = 0; c < 16; c++) {
            int px = s->x + c;
            if (px < 0 || px >= VCHIP_W) continue;
            int col = art_colour(art[c]);
            if (col >= 0) out[px] = pal[col];
        }
    }
    int r = y / 8, gy = y % 8;
    bool blink = v->cursor_on && (v->frame / 20) % 2 == 0;
    for (int c = 0; c < VCHIP_COLS; c++) {
        unsigned char ch = v->text[r][c];
        bool cur = blink && r == v->crow && c == v->ccol;
        uint16_t bg = v->text_bg[r][c];
        if (!ch && !cur && bg == VCHIP_TEXT_CLEAR) continue;
        unsigned bits = vchip_font[ch & 127][gy];
        if (cur) bits = ch ? (~bits & 0xFF) : 0xFF;
        uint32_t fg = pal[cur ? v->fg : v->text_fg[r][c]];
        uint32_t *o = out + c * 8;
        for (int x = 0; x < 8; x++) {
            if ((bits >> x) & 1) o[x] = fg;
            else if (!cur && bg != VCHIP_TEXT_CLEAR) o[x] = pal[bg & 255];
        }
    }
}
