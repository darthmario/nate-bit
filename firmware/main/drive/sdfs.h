/*
 * Nate-bit SD card: a FAT32 card through FatFs
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NATEBIT_SDFS_H
#define NATEBIT_SDFS_H

#include "drive.h"

/* The card as an NbDisk. The sectors come from FatFs's disk_* functions:
 * pico/sdcard.c on the Pico 2, a RAM disk in the desktop test. */
NbDisk *sdfs_disk(void);

#endif
