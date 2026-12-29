/*
 * Nate-bit main chip: text to and from a terminal over USB
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NB_USBTEXT_H
#define NB_USBTEXT_H

#include <stdbool.h>
#include <stddef.h>

void usbtext_init(void);

/* core 0 calls this often: it does all the work with the USB port */
void usbtext_poll(void);

/* for BASIC on core 1 */
void usbtext_write(const char *s, size_t n);
int usbtext_read(void); /* the next character typed, or -1 */
bool usbtext_open(void); /* is a terminal connected? */

#endif
