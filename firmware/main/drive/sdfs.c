/*
 * Nate-bit SD card: a FAT32 card through FatFs
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The card is mounted at the start of every LOAD, SAVE or DIR and let go
 * at the end, so it can be pulled out and swapped at the READY prompt
 * without FatFs writing old cached details onto a different card.
 * Mounting only reads a sector or two, so it costs a few milliseconds.
 */
#include "sdfs.h"

#include <stdlib.h>
#include <string.h>

#include "ff.h"

#define TEMP_NAME "NBSAVE.TMP"

static FATFS fs;

static int to_disk_err(FRESULT r) {
    switch (r) {
    case FR_OK: return NB_DISK_OK;
    case FR_NO_FILE:
    case FR_NO_PATH: return NB_DISK_NOT_FOUND;
    case FR_NOT_READY: return NB_DISK_NO_CARD;
    case FR_NO_FILESYSTEM: return NB_DISK_UNFORMATTED;
    case FR_WRITE_PROTECTED: return NB_DISK_LOCKED;
    case FR_INVALID_NAME: return NB_DISK_BAD_NAME;
    case FR_DENIED: return NB_DISK_FULL; /* also a full root folder on FAT16 */
    case FR_NOT_ENOUGH_CORE: return NB_DISK_TOO_BIG;
    default: return NB_DISK_ERROR;
    }
}

static FRESULT mount(void) { return f_mount(&fs, "", 1); }
static void unmount(void) { f_mount(NULL, "", 0); }

static int s_read(void *user, const char *name, char **data, size_t *len) {
    FRESULT r = mount();
    if (r != FR_OK) return to_disk_err(r);
    FIL f;
    r = f_open(&f, name, FA_READ);
    if (r == FR_OK) {
        FSIZE_t size = f_size(&f);
        char *buf = size < 0x1000000 ? malloc((size_t)size + 1) : NULL;
        UINT got = 0;
        if (!buf) r = FR_NOT_ENOUGH_CORE;
        else r = f_read(&f, buf, (UINT)size, &got);
        if (r == FR_OK && got != size) r = FR_DISK_ERR;
        f_close(&f);
        if (r == FR_OK) {
            buf[size] = 0;
            *data = buf;
            *len = (size_t)size;
        } else {
            free(buf);
        }
    }
    unmount();
    return to_disk_err(r);
}

static int s_write(void *user, const char *name, const char *data, size_t len) {
    FRESULT r = mount();
    if (r != FR_OK) return to_disk_err(r);
    /* Write a new file first and only then swap it for the old one, so
     * pulling the card or the power mid-save can't lose the old program. */
    FIL f;
    r = f_open(&f, TEMP_NAME, FA_WRITE | FA_CREATE_ALWAYS);
    if (r == FR_OK) {
        UINT put = 0;
        r = f_write(&f, data, (UINT)len, &put);
        if (r == FR_OK && put != len) r = FR_DENIED; /* the card filled up */
        FRESULT rc = f_close(&f);
        if (r == FR_OK) r = rc;
        if (r == FR_OK) {
            r = f_unlink(name);
            if (r == FR_NO_FILE) r = FR_OK;
        }
        if (r == FR_OK) r = f_rename(TEMP_NAME, name);
        if (r != FR_OK) f_unlink(TEMP_NAME);
    }
    unmount();
    return to_disk_err(r);
}

static int s_list(void *user, NbDiskEntry each, void *ctx) {
    FRESULT r = mount();
    if (r != FR_OK) return to_disk_err(r);
    DIR dir;
    r = f_opendir(&dir, "/");
    if (r == FR_OK) {
        FILINFO fi;
        while ((r = f_readdir(&dir, &fi)) == FR_OK && fi.fname[0]) {
            if (!(fi.fattrib & (AM_DIR | AM_HID | AM_SYS))) each(ctx, fi.fname, (uint32_t)fi.fsize);
        }
        f_closedir(&dir);
    }
    unmount();
    return to_disk_err(r);
}

static int s_free_kb(void *user, uint64_t *kb) {
    FRESULT r = mount();
    if (r != FR_OK) return to_disk_err(r);
    DWORD clusters;
    FATFS *pfs;
    r = f_getfree("", &clusters, &pfs);
    if (r == FR_OK) *kb = (uint64_t)clusters * pfs->csize * FF_MAX_SS / 1024;
    unmount();
    return to_disk_err(r);
}

static NbDisk disk = {
    .read = s_read,
    .write = s_write,
    .list = s_list,
    .free_kb = s_free_kb,
};

NbDisk *sdfs_disk(void) { return &disk; }
