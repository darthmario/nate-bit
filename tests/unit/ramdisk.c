/*
 * A RAM disk standing in for the SD card in the desktop test: the same
 * FatFs disk_* functions that pico/sdcard.c gives on the Pico 2.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "diskio.h"
#include "ramdisk.h"

uint8_t *ramdisk_data;
uint32_t ramdisk_sectors;
bool ramdisk_present;
bool ramdisk_locked;
unsigned ramdisk_writes;

static DSTATUS status(void) {
    if (!ramdisk_present) return STA_NOINIT | STA_NODISK;
    return ramdisk_locked ? STA_PROTECT : 0;
}

DSTATUS disk_status(BYTE pdrv) { return pdrv ? STA_NOINIT : status(); }
DSTATUS disk_initialize(BYTE pdrv) { return pdrv ? STA_NOINIT : status(); }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv || !ramdisk_present) return RES_NOTRDY;
    if (sector + count > ramdisk_sectors) return RES_PARERR;
    memcpy(buff, ramdisk_data + (size_t)sector * 512, (size_t)count * 512);
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv || !ramdisk_present) return RES_NOTRDY;
    if (ramdisk_locked) return RES_WRPRT;
    if (sector + count > ramdisk_sectors) return RES_PARERR;
    memcpy(ramdisk_data + (size_t)sector * 512, buff, (size_t)count * 512);
    ramdisk_writes++;
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv || !ramdisk_present) return RES_NOTRDY;
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)buff = ramdisk_sectors; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

bool ramdisk_new(uint32_t sectors) {
    free(ramdisk_data);
    ramdisk_data = calloc(sectors, 512);
    ramdisk_sectors = sectors;
    ramdisk_present = ramdisk_data != NULL;
    ramdisk_locked = false;
    return ramdisk_present;
}
