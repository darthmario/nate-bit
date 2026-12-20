/*
 * Nate-bit ROM: drive, built into the firmware
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NATEBIT_ROMFS_H
#define NATEBIT_ROMFS_H

#include <stddef.h>

typedef struct {
    const char *name;
    const char *data;
    size_t len;
} RomFile;

/* ends with a NULL name; generated from rom-drive/demos at build time */
extern const RomFile rom_files[];

#endif
