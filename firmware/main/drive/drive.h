/*
 * Nate-bit drives: the ROM: drive and the SD card
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * LOAD, SAVE, RUN "name" and DIR all come through here, on the Pico 2 and
 * on the desktop alike, so file names and messages work the same way on
 * both. A name can start with a drive, "ROM:" or "SD:". Without one,
 * LOAD looks on the SD card first and then in ROM:, and SAVE writes to the
 * SD card.
 *
 * The SD card itself is an NbDisk: FAT32 through FatFs on the Pico
 * (sdfs.c), or a folder on the host computer in the emulator.
 */
#ifndef NATEBIT_DRIVE_H
#define NATEBIT_DRIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../basic/nb.h"
#include "romfs.h"

enum {
    NB_DISK_OK = 0,
    NB_DISK_NOT_FOUND,
    NB_DISK_NO_CARD,     /* no card, or the card doesn't answer */
    NB_DISK_UNFORMATTED, /* no FAT file system on it */
    NB_DISK_FULL,
    NB_DISK_LOCKED,      /* write protected */
    NB_DISK_BAD_NAME,
    NB_DISK_READ_ONLY,   /* the ROM: drive */
    NB_DISK_TOO_BIG,     /* not enough memory to load it */
    NB_DISK_ERROR,
};

/* called once per file by NbDisk.list */
typedef void (*NbDiskEntry)(void *ctx, const char *name, uint32_t size);

typedef struct NbDisk {
    void *user;
    /* the whole file, NUL terminated, caller frees */
    int (*read)(void *user, const char *name, char **data, size_t *len);
    /* create or replace the file */
    int (*write)(void *user, const char *name, const char *data, size_t len);
    /* every file in the top folder; order doesn't matter */
    int (*list)(void *user, NbDiskEntry each, void *ctx);
    /* optional: free space in KB */
    int (*free_kb)(void *user, uint64_t *kb);
} NbDisk;

typedef struct {
    const RomFile *rom; /* NULL-terminated table, or NULL for none */
    NbDisk *sd;         /* NULL if this machine has no card slot */
} NbDrives;

/* Read a file for LOAD or RUN. On failure returns NULL and puts a
 * friendly reason in why (NB_WHY_CAP bytes). */
char *nbdrive_read(NbDrives *d, const char *name, size_t *len, char *why);
/* Write a file for SAVE. On failure returns false and fills why. */
bool nbdrive_write(NbDrives *d, const char *name, const char *data, size_t len, char *why);
/* DIR: print the programs on both drives, or on the one named in which
 * ("SD:", "ROM:" or "" for both). */
void nbdrive_dir(NbDrives *d, NbHal *hal, const char *which);

/* the message for an NB_DISK_* code; name may be NULL */
void nbdrive_message(int err, const char *name, char *why);
/* true if name (without a drive) is a file name both FAT and the host
 * computer accept */
bool nbdrive_name_ok(const char *name);

#endif
