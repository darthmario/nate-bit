/*
 * Nate-bit chip link: how the main chip talks to the video chip
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The main chip sends a one-way stream of small packets over SPI. Every
 * packet is
 *
 *   0xA5  type  length-low  length-high  payload...  crc8
 *
 * where the CRC-8 (polynomial 0x07) covers type, length and payload.
 * Numbers in a payload are zigzag varints, so small values take one byte.
 * The receiver skips anything that doesn't check out and looks for the
 * next 0xA5, so a reset on either side only loses the packet in flight.
 *
 * Nothing comes back over the data lines. The main chip keeps its own copy
 * of the screen to answer SPRITEX, HIT and POINT without waiting, and the
 * video chip drives two signal lines: VSYNC toggles at the start of each
 * frame, and BUSY is high while its buffer is filling up.
 *
 * This file has no hardware in it, so the desktop tests run the very same
 * encoder and decoder that the two chips do.
 */
#ifndef NATEBIT_NBLINK_H
#define NATEBIT_NBLINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../video/vchip.h"
#include "../video/vsound.h"

#define NBLINK_SYNC 0xA5
#define NBLINK_MAX_PAYLOAD 2048 /* fits four MML parts of the usual size */
#define NBLINK_MAX_ARGS 8
#define NBLINK_MAX_STRS 4

enum {
    NBLINK_RESET = 1, /* start over: clear the screen, stop the sound */
    NBLINK_VIDEO,     /* cmd, n, args...           (vchip_command) */
    NBLINK_TEXT,      /* raw characters             (vchip_text) */
    NBLINK_SOUND,     /* cmd, n, args..., nstr, strings each ending in 0 */
    NBLINK_CURSOR,    /* 1 to show the blinking cursor, 0 to hide it */
};

/* ---- sending side (main chip) ---- */

typedef void (*NbLinkSend)(void *ctx, const uint8_t *data, size_t len);

typedef struct {
    NbLinkSend send;
    void *ctx;
    uint8_t buf[NBLINK_MAX_PAYLOAD + 5];
} NbLinkTx;

void nblink_tx_init(NbLinkTx *t, NbLinkSend send, void *ctx);
void nblink_reset(NbLinkTx *t);
void nblink_video(NbLinkTx *t, int cmd, const int32_t *args, int n);
void nblink_text(NbLinkTx *t, const char *s, size_t n);
/* false if the strings don't fit in one packet (nothing is sent) */
bool nblink_sound(NbLinkTx *t, int cmd, const int32_t *args, int n, const char *const *strs, int nstr);
void nblink_cursor(NbLinkTx *t, bool on);

/* ---- receiving side (video chip) ---- */

typedef struct {
    VChip *video;
    VSound *sound; /* may be NULL */
    int state;
    int type;
    size_t len, got;
    uint8_t crc;
    uint8_t payload[NBLINK_MAX_PAYLOAD];
    uint32_t packets, errors; /* for checking the wiring */
} NbLinkRx;

void nblink_rx_init(NbLinkRx *r, VChip *video, VSound *sound);
/* feed received bytes; complete packets are applied as they arrive */
void nblink_rx_feed(NbLinkRx *r, const uint8_t *data, size_t len);

uint8_t nblink_crc8(uint8_t crc, const uint8_t *p, size_t n);

#endif
