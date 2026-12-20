/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RAMDISK_H
#define RAMDISK_H
#include <stdbool.h>
#include <stdint.h>
extern uint8_t *ramdisk_data;
extern uint32_t ramdisk_sectors;
extern bool ramdisk_present, ramdisk_locked;
extern unsigned ramdisk_writes;
/* a blank (unformatted) disk of this many 512-byte sectors */
bool ramdisk_new(uint32_t sectors);
#endif
