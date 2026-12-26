/*
 * Nate-bit keyboard: reading the 68-key board and turning keys into characters
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Portable C with no hardware in it, so the desktop tests can run it
 * against a simulated board. firmware/main/pico/kbdpins.c moves the bits.
 *
 * The board (hardware/keyboard) has 14 columns and 6 rows. One transfer is
 * 24 bits, most significant first:
 *
 *   bits     sent                      read back
 *   23-16    lights, 1 = on            1, 0, then rows 5 to 0 (0 = pressed)
 *   15-14    1                         ignored
 *   13-0     columns, 0 = selected     ignored
 *
 * The rows for a column come back two transfers after it was selected.
 */
#ifndef NB_KEYBOARD_H
#define NB_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

/* Codes for keys that aren't characters. INKEY$ gives those up to KC_HELP
 * as CHR$(code); KEY(code) works for all of them. */
enum {
    KC_BREAK = 3,
    KC_BACKSPACE = 8,
    KC_TAB = 9,
    KC_ENTER = 13,
    KC_ESC = 27,
    KC_UP = 128,
    KC_DOWN,
    KC_LEFT,
    KC_RIGHT,
    KC_END,
    KC_INS,
    KC_DEL,
    KC_START,
    KC_SELECT,
    KC_OPTION,
    KC_HELP,
    KC_SHIFT,
    KC_CTRL,
    KC_ALT,
    KC_FN,
    KC_CAPS,
};

#define KBD_COLS 14
#define KBD_ROWS 6

/* call kbd_scan this often */
#define KBD_SCAN_MS 2

/* send 24 bits, pulse LATCH, and return the 24 bits that came back */
typedef uint32_t (*KbdTransfer)(void *ctx, uint32_t word);
/* a key was typed; repeat is true when it's a held key typing again */
typedef void (*KbdEmit)(void *ctx, int code, bool repeat);

typedef struct {
    KbdTransfer transfer;
    KbdEmit emit;
    void *ctx;
    volatile uint8_t lights; /* sent with every scan: the eight program lights; bit 7 is the leftmost */

    volatile bool connected;
    uint8_t bad_scans;
    bool caps;
    uint8_t down[KBD_COLS];             /* settled keys, one bit per row */
    uint8_t count[KBD_COLS][KBD_ROWS];  /* scans in a row that disagreed */
    volatile uint32_t held[8];          /* for KEY(): one bit per key code */
    int repeat_col, repeat_row;         /* the key being held, or -1 */
    int repeat_wait;                    /* scans until it types again */
} Keyboard;

void kbd_init(Keyboard *k, KbdTransfer transfer, KbdEmit emit, void *ctx);
/* read every key once and type what changed */
void kbd_scan(Keyboard *k);
/* is the key with this code held down? Letters by their capital, other
 * keys by what they type without SHIFT. Safe to call from the other core. */
bool kbd_held(const Keyboard *k, int code);
/* the arrows and Space or Z as JOY bits, the same as the emulator */
uint8_t kbd_joy(const Keyboard *k);

#endif
