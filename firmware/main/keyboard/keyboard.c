/*
 * Nate-bit keyboard: reading the 68-key board and turning keys into characters
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "keyboard.h"

#include <string.h>

/* a key has changed once this many scans in a row say so. Key contacts
 * bounce for up to about 5 ms. */
#define SETTLE_SCANS 3
/* this many unanswered scans in a row mean the cable is out */
#define LOST_SCANS 5
#define REPEAT_FIRST (400 / KBD_SCAN_MS)
#define REPEAT_NEXT (50 / KBD_SCAN_MS)

/* what each key is, as in hardware/keyboard/matrix.csv; 0 = no key there */
static const uint8_t base[KBD_ROWS][KBD_COLS] = {
    {KC_ESC, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', KC_BACKSPACE},
    {KC_TAB, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '[', ']', KC_BREAK},
    {KC_CAPS, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ';', '\'', 0, KC_ENTER},
    {KC_SHIFT, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', ',', '.', '/', KC_SHIFT, KC_UP, KC_END},
    {KC_CTRL, KC_ALT, KC_FN, 0, 0, 0, ' ', 0, 0, KC_INS, KC_DEL, KC_LEFT, KC_DOWN, KC_RIGHT},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, KC_START, KC_SELECT, 0, KC_OPTION, KC_HELP},
};

static const char plain_keys[] = "1234567890-=[];',./";
static const char shift_keys[] = "!@#$%^&*()_+{}:\"<>?";

void kbd_init(Keyboard *k, KbdTransfer transfer, KbdEmit emit, void *ctx) {
    memset(k, 0, sizeof *k);
    k->transfer = transfer;
    k->emit = emit;
    k->ctx = ctx;
    k->repeat_col = k->repeat_row = -1;
}

bool kbd_held(const Keyboard *k, int code) {
    if (code >= 'a' && code <= 'z') code -= 32;
    return code > 0 && code < 256 && (k->held[code / 32] >> (code % 32) & 1);
}

uint8_t kbd_joy(const Keyboard *k) {
    uint8_t bits = 0;
    if (kbd_held(k, KC_UP)) bits |= 1;
    if (kbd_held(k, KC_DOWN)) bits |= 2;
    if (kbd_held(k, KC_LEFT)) bits |= 4;
    if (kbd_held(k, KC_RIGHT)) bits |= 8;
    if (kbd_held(k, ' ') || kbd_held(k, 'Z')) bits |= 16;
    return bits;
}

/* what a key types with the modifiers held now, or -1 for nothing */
static int typed(const Keyboard *k, int code) {
    bool shift = kbd_held(k, KC_SHIFT);
    if (code >= KC_SHIFT) return -1;
    if (kbd_held(k, KC_FN)) {
        /* the symbols without a key of their own */
        if (code == KC_ESC) return shift ? '~' : '`';
        if (code == '/') return shift ? '|' : '\\';
    }
    if (code >= 'A' && code <= 'Z') {
        if (kbd_held(k, KC_CTRL)) return code - 'A' + 1; /* CTRL+C is 3, a break */
        return shift != k->caps ? code : code + 32;
    }
    if (shift && code > ' ' && code < 127) {
        const char *p = strchr(plain_keys, code);
        if (p) return shift_keys[p - plain_keys];
    }
    return code;
}

static bool repeats(int code) {
    return code != KC_ESC && code != KC_BREAK && code != KC_ENTER && code < KC_START;
}

/* work out what KEY() should say. Two keys are SHIFT, so start afresh. */
static void update_held(Keyboard *k) {
    uint32_t held[8] = {0};
    for (int c = 0; c < KBD_COLS; c++)
        for (int r = 0; r < KBD_ROWS; r++)
            if (k->down[c] >> r & 1) held[base[r][c] / 32] |= 1u << (base[r][c] % 32);
    for (int i = 0; i < 8; i++) k->held[i] = held[i];
}

static void release_all(Keyboard *k) {
    memset(k->down, 0, sizeof k->down);
    memset(k->count, 0, sizeof k->count);
    k->repeat_col = k->repeat_row = -1;
    update_held(k);
}

/* read the rows of every column; false if no keyboard answered */
static bool read_keys(Keyboard *k, uint8_t now[KBD_COLS]) {
    /* two more transfers than columns, since the answers come two later */
    for (int i = 0; i < KBD_COLS + 2; i++) {
        uint32_t cols = i < KBD_COLS ? 0xffffu & ~(1u << i) : 0xffffu;
        uint32_t back = k->transfer(k->ctx, (uint32_t)k->lights << 16 | cols);
        if ((back >> 22 & 3) != 2) return false;
        if (i >= 2) now[i - 2] = ~(back >> 16) & 0x3f;
    }
    return true;
}

void kbd_scan(Keyboard *k) {
    uint8_t now[KBD_COLS], pressed[KBD_COLS] = {0};
    if (!read_keys(k, now)) {
        if (k->bad_scans < LOST_SCANS && ++k->bad_scans == LOST_SCANS) {
            k->connected = false;
            release_all(k); /* or keys held when the cable came out would stick */
        }
        return;
    }
    k->bad_scans = 0;
    k->connected = true;

    bool changed = false;
    for (int c = 0; c < KBD_COLS; c++)
        for (int r = 0; r < KBD_ROWS; r++) {
            uint8_t bit = (uint8_t)(1u << r);
            if (!base[r][c] || !((now[c] ^ k->down[c]) & bit)) {
                k->count[c][r] = 0;
            } else if (++k->count[c][r] >= SETTLE_SCANS) {
                k->count[c][r] = 0;
                k->down[c] ^= bit;
                pressed[c] |= k->down[c] & bit;
                changed = true;
            }
        }
    /* held is up to date before anything is typed, so SHIFT counts even
     * when it goes down in the same scan as the letter */
    if (changed) update_held(k);

    if (k->repeat_col >= 0 && !(k->down[k->repeat_col] >> k->repeat_row & 1)) k->repeat_col = -1;
    if (k->repeat_col >= 0 && --k->repeat_wait <= 0) {
        int out = typed(k, base[k->repeat_row][k->repeat_col]);
        k->repeat_wait = REPEAT_NEXT;
        if (out >= 0 && repeats(out)) k->emit(k->ctx, out, true);
    }

    for (int c = 0; c < KBD_COLS; c++)
        for (int r = 0; r < KBD_ROWS; r++) {
            if (!(pressed[c] >> r & 1)) continue;
            if (base[r][c] == KC_CAPS) k->caps = !k->caps;
            int out = typed(k, base[r][c]);
            if (out < 0) continue;
            k->emit(k->ctx, out, false);
            /* the newest key is the one that repeats */
            k->repeat_col = repeats(out) ? c : -1;
            k->repeat_row = r;
            k->repeat_wait = REPEAT_FIRST;
        }
}
