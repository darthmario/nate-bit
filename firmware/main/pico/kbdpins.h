/*
 * Nate-bit main chip: the wires to the keyboard board
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NB_KBDPINS_H
#define NB_KBDPINS_H

#include <stdint.h>

void kbdpins_setup(void);
/* one 24-bit transfer and a LATCH pulse, about 25 us; a KbdTransfer */
uint32_t kbdpins_transfer(void *ctx, uint32_t word);

#endif
