/*
 * Checks the chip link: whatever the main chip sends, the video chip must
 * end up with exactly the screen and sound it would have had if the
 * commands were applied directly. Also feeds it noise, cut-up packets and
 * a reset in the middle of a packet.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../firmware/link/nblink.h"
#include "../../firmware/main/basic/nb.h"

static VChip direct_v, link_v;
static VSound direct_s, link_s;
static NbLinkRx rx;
static NbLinkTx tx;

/* the wire: bytes collect here and are fed to the receiver in odd-sized
 * pieces, the way DMA hands them over */
static uint8_t wire[1 << 20];
static size_t wire_len;

static uint32_t seed = 12345;
static uint32_t rnd(void) {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

static void send(void *ctx, const uint8_t *d, size_t n) {
    (void)ctx;
    if (wire_len + n > sizeof wire) {
        fprintf(stderr, "wire full\n");
        exit(1);
    }
    memcpy(wire + wire_len, d, n);
    wire_len += n;
}

static void flush_wire(void) {
    size_t at = 0;
    while (at < wire_len) {
        size_t n = 1 + rnd() % 97;
        if (n > wire_len - at) n = wire_len - at;
        nblink_rx_feed(&rx, wire + at, n);
        at += n;
    }
    wire_len = 0;
}

static int failures;
static void check(const char *what) {
    flush_wire();
    if (memcmp(&direct_v, &link_v, sizeof direct_v) != 0) {
        printf("link_test: screen differs after %s\n", what);
        failures++;
    }
    if (memcmp(&direct_s, &link_s, sizeof direct_s) != 0) {
        printf("link_test: sound differs after %s\n", what);
        failures++;
    }
}

static int32_t rarg(void) {
    switch (rnd() % 4) {
    case 0: return (int32_t)(rnd() % 16);
    case 1: return (int32_t)(rnd() % 400) - 40;
    case 2: return (int32_t)rnd() - (1 << 23);
    default: return rnd() & 1 ? 2147483647 : (-2147483647 - 1);
    }
}

static const char *const tunes[] = {"T120 O4 L8 CDEFGAB>C", "@1 O3 C2 E2 G2", "V8 @3 L16 CCCC", ""};

static void random_step(void) {
    int32_t a[NBLINK_MAX_ARGS];
    int kind = (int)(rnd() % 10);
    if (kind < 6) {
        int cmd = 1 + (int)(rnd() % NB_V_SPRITE_IMAGE);
        int n = 6;
        for (int i = 0; i < n; i++) a[i] = rarg();
        /* keep arguments sensible where the chip trusts BASIC to have checked them */
        if (cmd == NB_V_SPRITE || cmd == NB_V_SPRITE_IMAGE) a[cmd == NB_V_SPRITE ? 3 : 1] = (int32_t)(rnd() % NB_IMG_COUNT);
        /* mostly near the screen, sometimes wild: the chip must cope with both */
        if ((cmd == NB_V_LINE || cmd == NB_V_CIRCLE || cmd == NB_V_BOX) && rnd() % 8)
            for (int i = 0; i < 4; i++) a[i] = (int32_t)(rnd() % 400) - 40;
        vchip_command(&direct_v, cmd, a, n);
        nblink_video(&tx, cmd, a, n);
    } else if (kind < 8) {
        char s[200];
        int n = (int)(rnd() % sizeof s);
        for (int i = 0; i < n; i++) s[i] = (char)(rnd() % 8 == 0 ? '\n' : 32 + rnd() % 95);
        vchip_text(&direct_v, s, n);
        nblink_text(&tx, s, (size_t)n);
    } else if (kind == 8) {
        bool on = rnd() & 1;
        direct_v.cursor_on = on;
        nblink_cursor(&tx, on);
    } else {
        int cmd = 1 + (int)(rnd() % NB_S_STOP);
        a[0] = cmd == NB_S_SFX ? (int32_t)(1 + rnd() % 5) : (int32_t)(rnd() % 2000);
        a[1] = (int32_t)(rnd() % 120);
        const char *strs[4];
        int ns = cmd == NB_S_PLAY ? 1 + (int)(rnd() % 4) : 0;
        for (int i = 0; i < ns; i++) strs[i] = tunes[rnd() % 4];
        vsound_command(&direct_s, cmd, a, 2, strs, ns);
        nblink_sound(&tx, cmd, a, 2, strs, ns);
    }
}

int main(void) {
    vchip_init(&direct_v);
    vchip_init(&link_v);
    vsound_init(&direct_s);
    vsound_init(&link_s);
    nblink_rx_init(&rx, &link_v, &link_s);
    nblink_tx_init(&tx, send, NULL);

    /* ordinary traffic, with sound rendering in between like the real chip */
    int16_t buf[735];
    for (int round = 0; round < 200; round++) {
        for (int i = 0; i < 50; i++) random_step();
        check("random commands");
        vsound_render(&direct_s, buf, 735);
        vsound_render(&link_s, buf, 735);
    }

    /* one long MML string, and text longer than one packet */
    static char longtune[1500], longtext[5000];
    for (size_t i = 0; i + 1 < sizeof longtune; i++) longtune[i] = "CDEFGAB "[i % 8];
    for (size_t i = 0; i < sizeof longtext; i++) longtext[i] = (char)(32 + i % 95);
    const char *lt[1] = {longtune};
    vsound_command(&direct_s, NB_S_PLAY, NULL, 0, lt, 1);
    nblink_sound(&tx, NB_S_PLAY, NULL, 0, lt, 1);
    vchip_text(&direct_v, longtext, (int)sizeof longtext);
    nblink_text(&tx, longtext, sizeof longtext);
    check("long packets");

    /* a damaged packet is dropped and the next one still arrives */
    uint32_t errs = rx.errors;
    int32_t a[3] = {5, 5, 9};
    nblink_video(&tx, NB_V_PLOT, a, 3);
    wire[wire_len - 2] ^= 0x10;
    nblink_video(&tx, NB_V_PLOT, a, 2);
    vchip_command(&direct_v, NB_V_PLOT, a, 2);
    check("a damaged packet");
    if (rx.errors != errs + 1) {
        printf("link_test: damaged packet not counted\n");
        failures++;
    }

    /* the main chip restarts halfway through sending a packet */
    nblink_text(&tx, longtext, 1000);
    wire_len = 600;
    nblink_reset(&tx);
    vchip_init(&direct_v);
    vsound_init(&direct_s);
    for (int i = 0; i < 200; i++) random_step();
    check("a reset in the middle of a packet");

    /* noise must never crash it; afterwards a reset brings it back */
    for (int i = 0; i < 2000000; i++) {
        uint8_t b = (uint8_t)rnd();
        if (rnd() % 64 == 0) b = NBLINK_SYNC;
        nblink_rx_feed(&rx, &b, 1);
    }
    nblink_reset(&tx);
    vchip_init(&direct_v);
    vsound_init(&direct_s);
    for (int i = 0; i < 200; i++) random_step();
    check("noise and a reset");

    if (failures) return 1;
    printf("link_test: ok (%lu packets, %lu rejected)\n", (unsigned long)rx.packets, (unsigned long)rx.errors);
    return 0;
}
