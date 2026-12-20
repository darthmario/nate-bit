/*
 * Nate-bit: HDMI (DVI) output from the RP2350's HSTX
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NATEBIT_DVI_H
#define NATEBIT_DVI_H

#include <stdint.h>

#include "../vchip.h"

/* Start 640x480 60 Hz output of the given screen, each pixel doubled.
 * Call on the core that should handle the scanline interrupts. */
void dvi_start(VChip *screen);
/* frames shown since start; goes up by one at the start of each vblank */
uint32_t dvi_frame_count(void);
/* call fn from the interrupt at the start of each vblank (keep it short) */
void dvi_on_vblank(void (*fn)(void));

#endif
