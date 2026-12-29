/*
 * Nate-bit main chip: text to and from a terminal over USB
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * BASIC runs on core 1, but only core 0 may use the USB port. The USB
 * interrupt runs on core 0, and in the Pico SDK 2.3.1 (TinyUSB) it reports
 * a finished packet before it has tidied up after it. Core 1 could start
 * the next packet in between, and then USB stopped for good. So text
 * crosses between the cores in two queues.
 */
#include "usbtext.h"

#include "pico/stdio_usb.h"
#include "pico/stdlib.h"
#include "pico/util/queue.h"
#include "tusb.h"

#define STALL_MS 500 /* how long BASIC waits for a terminal that stopped reading */

static queue_t out, in;

void usbtext_init(void) {
    queue_init(&out, 1, 512);
    queue_init(&in, 1, 64);
}

/* core 0 */
void usbtext_poll(void) {
    char buf[32];
    if (!stdio_usb_connected()) {
        while (queue_try_remove(&out, buf)) {} /* nobody to read it */
        return;
    }
    /* only as much as fits, so this never waits; \n goes out as two */
    int room = (int)tud_cdc_write_available() / 2, n = 0;
    if (room > (int)sizeof buf) room = sizeof buf;
    while (n < room && queue_try_remove(&out, &buf[n])) n++;
    if (n) {
        stdio_put_string(buf, n, false, true);
        stdio_flush();
    }
    /* what doesn't fit stays with the computer until BASIC catches up */
    while (!queue_is_full(&in)) {
        int c = getchar_timeout_us(0);
        if (c < 0) break;
        char ch = (char)c;
        queue_try_add(&in, &ch);
    }
}

/* core 1 */
void usbtext_write(const char *s, size_t n) {
    static bool stalled;
    for (size_t i = 0; i < n; i++) {
        if (!stdio_usb_connected()) {
            stalled = false;
            return;
        }
        if (queue_try_add(&out, &s[i])) {
            stalled = false;
            continue;
        }
        if (stalled) return; /* drop it rather than wait again */
        absolute_time_t until = make_timeout_time_ms(STALL_MS);
        while (!queue_try_add(&out, &s[i])) {
            if (time_reached(until)) {
                stalled = true;
                return;
            }
            sleep_us(100);
        }
    }
}

int usbtext_read(void) {
    char c;
    return queue_try_remove(&in, &c) ? (unsigned char)c : -1;
}

bool usbtext_open(void) { return stdio_usb_connected(); }
