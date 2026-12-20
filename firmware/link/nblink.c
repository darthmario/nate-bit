/*
 * Nate-bit chip link: packet encoder and decoder
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "nblink.h"

#include <string.h>

uint8_t nblink_crc8(uint8_t crc, const uint8_t *p, size_t n) {
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (uint8_t)(crc & 0x80 ? (crc << 1) ^ 0x07 : crc << 1);
    }
    return crc;
}

/* ---- sending ---- */

void nblink_tx_init(NbLinkTx *t, NbLinkSend send, void *ctx) {
    t->send = send;
    t->ctx = ctx;
}

static size_t put_varint(uint8_t *p, int32_t v) {
    uint32_t z = ((uint32_t)v << 1) ^ (uint32_t)(v >> 31); /* zigzag */
    size_t n = 0;
    while (z >= 0x80) {
        p[n++] = (uint8_t)(z | 0x80);
        z >>= 7;
    }
    p[n++] = (uint8_t)z;
    return n;
}

/* the payload is already in t->buf + 4 */
static void finish(NbLinkTx *t, int type, size_t len) {
    uint8_t *b = t->buf;
    b[0] = NBLINK_SYNC;
    b[1] = (uint8_t)type;
    b[2] = (uint8_t)len;
    b[3] = (uint8_t)(len >> 8);
    b[4 + len] = nblink_crc8(0, b + 1, len + 3);
    t->send(t->ctx, b, len + 5);
}

void nblink_reset(NbLinkTx *t) {
    /* zeros first, as many as the longest packet: a receiver caught in the
     * middle of a packet (say the main chip was reset) runs off its end,
     * and then sees nothing that looks like the start of one */
    static const uint8_t pad[64] = {0};
    for (size_t left = NBLINK_MAX_PAYLOAD + 5; left > 0;) {
        size_t n = left < sizeof pad ? left : sizeof pad;
        t->send(t->ctx, pad, n);
        left -= n;
    }
    finish(t, NBLINK_RESET, 0);
}

static size_t put_args(uint8_t *p, int cmd, const int32_t *args, int n) {
    if (n < 0) n = 0;
    if (n > NBLINK_MAX_ARGS) n = NBLINK_MAX_ARGS;
    size_t len = put_varint(p, cmd);
    len += put_varint(p + len, n);
    for (int i = 0; i < n; i++) len += put_varint(p + len, args[i]);
    return len;
}

void nblink_video(NbLinkTx *t, int cmd, const int32_t *args, int n) {
    finish(t, NBLINK_VIDEO, put_args(t->buf + 4, cmd, args, n));
}

void nblink_text(NbLinkTx *t, const char *s, size_t n) {
    while (n > 0) {
        size_t part = n < NBLINK_MAX_PAYLOAD ? n : NBLINK_MAX_PAYLOAD;
        memcpy(t->buf + 4, s, part);
        finish(t, NBLINK_TEXT, part);
        s += part;
        n -= part;
    }
}

bool nblink_sound(NbLinkTx *t, int cmd, const int32_t *args, int n, const char *const *strs, int nstr) {
    uint8_t *p = t->buf + 4;
    size_t len = put_args(p, cmd, args, n);
    if (nstr < 0) nstr = 0;
    if (nstr > NBLINK_MAX_STRS) nstr = NBLINK_MAX_STRS;
    len += put_varint(p + len, nstr);
    for (int i = 0; i < nstr; i++) {
        size_t sl = strlen(strs[i]) + 1;
        if (len + sl > NBLINK_MAX_PAYLOAD) return false;
        memcpy(p + len, strs[i], sl);
        len += sl;
    }
    finish(t, NBLINK_SOUND, len);
    return true;
}

void nblink_cursor(NbLinkTx *t, bool on) {
    t->buf[4] = on ? 1 : 0;
    finish(t, NBLINK_CURSOR, 1);
}

/* ---- receiving ---- */

enum { RX_SYNC, RX_TYPE, RX_LEN0, RX_LEN1, RX_PAYLOAD, RX_CRC };

void nblink_rx_init(NbLinkRx *r, VChip *video, VSound *sound) {
    memset(r, 0, sizeof *r);
    r->video = video;
    r->sound = sound;
}

typedef struct {
    const uint8_t *p, *end;
    bool bad;
} Reader;

static int32_t get_varint(Reader *rd) {
    uint32_t z = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        if (rd->p >= rd->end) {
            rd->bad = true;
            return 0;
        }
        uint8_t b = *rd->p++;
        z |= (uint32_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) return (int32_t)((z >> 1) ^ (0u - (z & 1)));
    }
    rd->bad = true;
    return 0;
}

/* cmd and arguments; unused arguments are zero so a short packet is harmless */
static int get_args(Reader *rd, int32_t args[NBLINK_MAX_ARGS], int *n) {
    int cmd = get_varint(rd);
    int count = get_varint(rd);
    if (count < 0 || count > NBLINK_MAX_ARGS) rd->bad = true;
    memset(args, 0, sizeof(int32_t) * NBLINK_MAX_ARGS);
    for (int i = 0; i < count && !rd->bad; i++) args[i] = get_varint(rd);
    *n = rd->bad ? 0 : count;
    return cmd;
}

static void apply(NbLinkRx *r) {
    Reader rd = {r->payload, r->payload + r->len, false};
    int32_t args[NBLINK_MAX_ARGS];
    int n;
    switch (r->type) {
    case NBLINK_RESET:
        vchip_init(r->video);
        if (r->sound) vsound_init(r->sound);
        break;
    case NBLINK_VIDEO: {
        int cmd = get_args(&rd, args, &n);
        if (rd.bad) break;
        vchip_command(r->video, cmd, args, n);
        break;
    }
    case NBLINK_TEXT: vchip_text(r->video, (const char *)r->payload, (int)r->len); break;
    case NBLINK_SOUND: {
        int cmd = get_args(&rd, args, &n);
        int nstr = get_varint(&rd);
        if (rd.bad || nstr < 0 || nstr > NBLINK_MAX_STRS) break;
        const char *strs[NBLINK_MAX_STRS];
        for (int i = 0; i < nstr; i++) {
            const uint8_t *z = memchr(rd.p, 0, (size_t)(rd.end - rd.p));
            if (!z) return;
            strs[i] = (const char *)rd.p;
            rd.p = z + 1;
        }
        if (r->sound) vsound_command(r->sound, cmd, args, n, strs, nstr);
        break;
    }
    case NBLINK_CURSOR:
        if (r->len >= 1) r->video->cursor_on = r->payload[0] != 0;
        break;
    default: break; /* from a newer main chip: skip it */
    }
}

void nblink_rx_feed(NbLinkRx *r, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        switch (r->state) {
        case RX_SYNC:
            if (b == NBLINK_SYNC) r->state = RX_TYPE;
            break;
        case RX_TYPE:
            r->type = b;
            r->crc = nblink_crc8(0, &b, 1);
            r->state = RX_LEN0;
            break;
        case RX_LEN0:
            r->len = b;
            r->crc = nblink_crc8(r->crc, &b, 1);
            r->state = RX_LEN1;
            break;
        case RX_LEN1:
            r->len |= (size_t)b << 8;
            r->crc = nblink_crc8(r->crc, &b, 1);
            r->got = 0;
            if (r->len > NBLINK_MAX_PAYLOAD) {
                r->errors++;
                r->state = RX_SYNC;
            } else r->state = r->len ? RX_PAYLOAD : RX_CRC;
            break;
        case RX_PAYLOAD: {
            /* copy as much of the payload as is here in one go */
            size_t take = r->len - r->got;
            if (take > len - i) take = len - i;
            memcpy(r->payload + r->got, data + i, take);
            r->crc = nblink_crc8(r->crc, data + i, take);
            r->got += take;
            i += take - 1;
            if (r->got == r->len) r->state = RX_CRC;
            break;
        }
        case RX_CRC:
            r->state = RX_SYNC;
            if (b == r->crc) {
                r->packets++;
                apply(r);
            } else r->errors++;
            break;
        }
    }
}
