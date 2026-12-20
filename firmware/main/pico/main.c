/*
 * Nate-bit main chip firmware: BASIC on a Raspberry Pi Pico 2
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The same interpreter as the desktop build, on the RP2350. Core 1 runs
 * BASIC, on a 32 KB stack in main RAM since the compiler recurses.
 *
 * At power-on it looks for the video chip (a second Pico 2 running
 * firmware/video). If it's there, drawing, text and sound go to it over
 * SPI, and this chip keeps its own copy of the screen so SPRITEX, HIT and
 * POINT are answered at once. If not, this chip makes the HDMI signal
 * itself from core 0, without sound, so one Pico 2 is enough to start.
 *
 * To start with, the keyboard is a terminal on a computer connected by
 * USB, and text goes both there and to the screen.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../basic/nb.h"
#include "../../link/nblink.h"
#include "../../video/vchip.h"
#include "dvi.h"
#include "link.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "romfs.h"

/* the screen: the one shown, or a copy of the video chip's when linked */
static VChip video;
static bool linked;
static NbLinkTx tx;

static void screen_text(const char *s, size_t n) {
    if (linked) nblink_text(&tx, s, n);
    else vchip_text(&video, s, (int)n);
}

static void screen_cursor(bool on) {
    if (linked) nblink_cursor(&tx, on);
    else video.cursor_on = on;
}

static uint32_t frame_count(void) { return linked ? link_frame_count() : dvi_frame_count(); }

/* keys read while looking for ESC, kept for INKEY$ */
#define KEYQ 64
static int keyq[KEYQ];
static int khead, ktail;

static void push_key(int k) {
    int next = (khead + 1) % KEYQ;
    if (next != ktail) {
        keyq[khead] = k;
        khead = next;
    }
}

static int pop_key(void) {
    if (khead == ktail) return -1;
    int k = keyq[ktail];
    ktail = (ktail + 1) % KEYQ;
    return k;
}

/* move waiting USB characters into the queue; true if ESC or Ctrl-C came */
static bool poll_keys(void) {
    bool brk = false;
    int c;
    while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        if (c == 27 || c == 3) brk = true;
        else push_key(c);
    }
    return brk;
}

static void p_write(NbHal *h, const char *s, size_t n) {
    screen_text(s, n);
    fwrite(s, 1, n, stdout);
}

static bool p_read_line(NbHal *h, char *buf, size_t cap) {
    size_t len = 0;
    fflush(stdout);
    screen_cursor(true);
    for (;;) {
        int c = pop_key();
        if (c < 0) c = getchar_timeout_us(10000);
        if (c == PICO_ERROR_TIMEOUT || c < 0) continue;
        if (c == '\r' || c == '\n') break;
        if (c == 8 || c == 127) {
            if (len > 0) {
                len--;
                screen_text("\b", 1);
                fputs("\b \b", stdout);
                fflush(stdout);
            }
        } else if (c >= 32 && c < 127 && len + 1 < cap) {
            char ch = (char)c;
            buf[len++] = ch;
            screen_text(&ch, 1);
            putchar(ch);
            fflush(stdout);
        }
    }
    screen_cursor(false);
    buf[len] = 0;
    p_write(h, "\n", 1);
    return true;
}

static int p_inkey(NbHal *h) {
    if (poll_keys()) push_key(27);
    return pop_key();
}

static bool p_break(NbHal *h) { return poll_keys(); }

static void p_video(NbHal *h, int cmd, const int32_t *a, int n) {
    vchip_command(&video, cmd, a, n);
    if (linked) nblink_video(&tx, cmd, a, n);
}

static void p_sound(NbHal *h, int cmd, const int32_t *a, int n, const char *const *s, int ns) {
    if (linked && !nblink_sound(&tx, cmd, a, n, s, ns))
        {
        static const char msg[] = "That tune is too long to send to the sound chip.\n";
        p_write(h, msg, sizeof msg - 1);
    }
}

static int32_t p_query(NbHal *h, int cmd, const int32_t *a, int n) {
    return vchip_query(&video, cmd, a, n);
}

static void p_wait(NbHal *h, int frames) {
    while (frames-- > 0) {
        uint32_t f = frame_count();
        while (frame_count() == f) {
            if (poll_keys()) {
                push_key(27);
                return;
            }
            sleep_us(200);
        }
    }
}

static uint32_t p_millis(NbHal *h) { return to_ms_since_boot(get_absolute_time()); }

static const RomFile *rom_find(const char *name) {
    /* "ROM:" in front is optional, since ROM: is the only drive so far */
    if (strncasecmp(name, "ROM:", 4) == 0) name += 4;
    while (*name == '/') name++;
    for (const RomFile *f = rom_files; f->name; f++)
        if (strcasecmp(f->name, name) == 0) return f;
    return NULL;
}

static char *p_read_file(NbHal *h, const char *name, size_t *len) {
    const RomFile *f = rom_find(name);
    if (!f) return NULL;
    char *copy = malloc(f->len + 1);
    if (!copy) return NULL;
    memcpy(copy, f->data, f->len + 1);
    *len = f->len;
    return copy;
}

static bool p_write_file(NbHal *h, const char *name, const char *data, size_t len) {
    p_write(h, "The ROM: drive can't be changed, and the SD card isn't built yet.\n", 66);
    return false;
}

static void p_dir(NbHal *h) {
    p_write(h, "ROM:\n", 5);
    for (const RomFile *f = rom_files; f->name; f++) {
        p_write(h, "  ", 2);
        p_write(h, f->name, strlen(f->name));
        p_write(h, "\n", 1);
    }
}

static uint32_t basic_stack[32 * 1024 / 4];

static void basic_main(void) {
    NbHal hal = {
        .write = p_write,
        .read_line = p_read_line,
        .inkey = p_inkey,
        .break_requested = p_break,
        .video = p_video,
        .video_query = p_query,
        .input = NULL, /* controller ports come with the main board */
        .sound = p_sound, /* only with the video chip, which has the DAC */
        .wait_frames = p_wait,
        .millis = p_millis,
        .read_file = p_read_file,
        .write_file = p_write_file,
        .dir = p_dir,
    };
    NbRepl *repl = nb_repl_new(&hal);
    /* on USB only, to help when checking the wiring */
    printf(linked ? "(video chip found)\n" : "(no video chip: HDMI from this board, no sound)\n");
    nb_repl_banner(repl);
    char line[256];
    for (;;) {
        p_read_line(&hal, line, sizeof line);
        if (!nb_repl_line(repl, line))
            p_write(&hal, "There's nowhere to go! Just switch me off.\nREADY.\n", 50);
    }
}

int main(void) {
    stdio_init_all();
    vchip_init(&video);
    linked = link_detect();
    if (linked) {
        link_start();
        nblink_tx_init(&tx, link_send, NULL);
        nblink_reset(&tx);
    }
    multicore_launch_core1_with_stack(basic_main, basic_stack, sizeof basic_stack);
    if (!linked) dvi_start(&video);
    for (;;) __wfi();
}
