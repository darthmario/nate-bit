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
 * Keys come from the keyboard board (pico/kbdpins.c) and from a terminal on
 * a computer connected by USB, whichever is there, or both at once. Text
 * goes both to USB and to the screen. Programs are saved on an SD card
 * wired to SPI1 (pico/sdcard.c).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../basic/nb.h"
#include "../../link/nblink.h"
#include "../../video/vchip.h"
#include "../keyboard/keyboard.h"
#include "dvi.h"
#include "kbdpins.h"
#include "link.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/util/queue.h"
#include "drive.h"
#include "romfs.h"
#include "sdcard.h"
#include "sdfs.h"
#include "usbtext.h"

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

/* the keyboard board, read by core 0; its keys cross to BASIC on core 1
 * through typed_keys */
#define KEY_REPEAT 0x100 /* added to the code of a held key typing again */
static Keyboard keyboard;
static queue_t typed_keys;

static void on_key(void *ctx, int code, bool repeat) {
    int k = repeat ? code | KEY_REPEAT : code;
    queue_try_add(&typed_keys, &k); /* full: drop it */
}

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

/* the next key from the keyboard board or USB, or -1 */
static int read_key(void) {
    int k;
    if (queue_try_remove(&typed_keys, &k)) return k;
    return usbtext_read();
}

/* move waiting keys into the queue; true if ESC, BRK or Ctrl-C came */
static bool poll_keys(void) {
    bool brk = false;
    int c;
    while ((c = read_key()) >= 0) {
        if (c == KC_ESC || c == KC_BREAK) brk = true;
        /* a held key only types again once the program has caught up, so
         * it doesn't carry on after you let go */
        else if (!(c & KEY_REPEAT)) push_key(c);
        else if (khead == ktail) push_key(c & 0xff);
    }
    return brk;
}

static void p_write(NbHal *h, const char *s, size_t n) {
    screen_text(s, n);
    usbtext_write(s, n);
}

/* The power-on greeting goes by before a terminal can be open, so greet each
 * one as it connects, on USB only. Not while a program runs or asks for INPUT. */
static bool at_ready; /* waiting for a line at the READY prompt */

static void usb_say(const char *s) { usbtext_write(s, strlen(s)); }

static void greet_terminal(const char *typed, size_t len) {
    static bool was_open;
    bool open = usbtext_open();
    if (open && !was_open && at_ready) {
        sleep_ms(100); /* let the terminal get going */
        usb_say("\nNATE-BIT BASIC " NB_VERSION "\n");
        usb_say(linked ? "(video chip found)\n" : "(no video chip: HDMI from this board, no sound)\n");
        usb_say(keyboard.connected ? "(keyboard found)\n" : "(no keyboard: type here)\n");
        usb_say("\nREADY.\n");
        usbtext_write(typed, len);
    }
    was_open = open;
}

static bool p_read_line(NbHal *h, char *buf, size_t cap) {
    size_t len = 0;
    screen_cursor(true);
    for (;;) {
        greet_terminal(buf, len);
        int c = pop_key();
        /* one at a time, so text pasted over USB waits its turn */
        if (c < 0) c = read_key();
        if (c < 0) {
            sleep_ms(1);
            continue;
        }
        c &= 0xff;
        if (c == '\r' || c == '\n') break;
        if (c == 8 || c == 127) {
            if (len > 0) {
                len--;
                screen_text("\b", 1);
                usb_say("\b \b");
            }
        } else if (c >= 32 && c < 127 && len + 1 < cap) {
            char ch = (char)c;
            buf[len++] = ch;
            screen_text(&ch, 1);
            usbtext_write(&ch, 1);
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

/* until the controller ports come with the main board, the keyboard is
 * joystick 1 */
static int32_t p_input(NbHal *h, int cmd, int32_t arg) {
    if (cmd == NB_I_KEY) return kbd_held(&keyboard, arg) ? -1 : 0;
    uint8_t bits = arg <= 1 ? kbd_joy(&keyboard) : 0;
    if (cmd == NB_I_JOY) return bits;
    if (cmd == NB_I_BUTTON) return (bits & 16) ? -1 : 0;
    return 0;
}

static void p_lights(NbHal *h, uint8_t bits) { keyboard.lights = bits; }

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

/* the built-in ROM: drive and the SD card */
static NbDrives drives = {.rom = rom_files};

static char *p_read_file(NbHal *h, const char *name, size_t *len, char *why) {
    return nbdrive_read(&drives, name, len, why);
}

static bool p_write_file(NbHal *h, const char *name, const char *data, size_t len, char *why) {
    return nbdrive_write(&drives, name, data, len, why);
}

static void p_dir(NbHal *h, const char *drive) { nbdrive_dir(&drives, h, drive); }

static uint32_t basic_stack[32 * 1024 / 4];

static void basic_main(void) {
    NbHal hal = {
        .write = p_write,
        .read_line = p_read_line,
        .inkey = p_inkey,
        .break_requested = p_break,
        .video = p_video,
        .video_query = p_query,
        .input = p_input,
        .lights = p_lights,
        .sound = p_sound, /* only with the video chip, which has the DAC */
        .wait_frames = p_wait,
        .millis = p_millis,
        .read_file = p_read_file,
        .write_file = p_write_file,
        .dir = p_dir,
    };
    NbRepl *repl = nb_repl_new(&hal);
    nb_repl_banner(repl);
    char line[256];
    for (;;) {
        at_ready = true;
        p_read_line(&hal, line, sizeof line);
        at_ready = false;
        if (!nb_repl_line(repl, line))
            p_write(&hal, "There's nowhere to go! Just switch me off.\nREADY.\n", 50);
    }
}

int main(void) {
    stdio_init_all();
    usbtext_init();
    vchip_init(&video);
    sdcard_setup();
    drives.sd = sdfs_disk();
    queue_init(&typed_keys, sizeof(int), 32);
    kbdpins_setup();
    kbd_init(&keyboard, kbdpins_transfer, on_key, NULL);
    kbd_scan(&keyboard);
    linked = link_detect();
    if (linked) {
        link_start();
        nblink_tx_init(&tx, link_send, NULL);
        nblink_reset(&tx);
    }
    multicore_launch_core1_with_stack(basic_main, basic_stack, sizeof basic_stack);
    if (!linked) dvi_start(&video);
    /* a scan takes about 0.4 ms. With no keyboard it stops after one
     * transfer, and one plugged in later is picked up. */
    absolute_time_t next = get_absolute_time();
    for (;;) {
        kbd_scan(&keyboard);
        next = delayed_by_ms(next, KBD_SCAN_MS);
        /* and the USB port, which only this core may use */
        do {
            usbtext_poll();
            sleep_us(100);
        } while (!time_reached(next));
    }
}
