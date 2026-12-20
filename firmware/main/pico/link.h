/*
 * Nate-bit main chip: the SPI link to the video chip
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NATEBIT_LINK_H
#define NATEBIT_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* true if a video chip is attached and running (its VSYNC line toggles) */
bool link_detect(void);
/* set up SPI and the VSYNC counter; call once after link_detect */
void link_start(void);
/* an NbLinkSend: waits while the video chip is busy, then sends */
void link_send(void *ctx, const uint8_t *data, size_t len);
/* frames the video chip has shown since link_start */
uint32_t link_frame_count(void);

#endif
