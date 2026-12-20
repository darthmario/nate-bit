/*
 * Nate-bit main chip: SD card on SPI1
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NATEBIT_SDCARD_H
#define NATEBIT_SDCARD_H

/* The card's pins, on the main chip. The video chip link uses SPI0 on
 * GP1-GP5 and HDMI uses GP12-GP19, so the card gets SPI1. */
#define SD_PIN_MISO 8  /* card DO / DAT0 */
#define SD_PIN_CS 9    /* card CS / DAT3 */
#define SD_PIN_SCK 10  /* card CLK */
#define SD_PIN_MOSI 11 /* card DI / CMD */

/* set up the pins once at power-on; the card itself is woken up by FatFs
 * (disk_initialize) whenever BASIC uses it */
void sdcard_setup(void);

#endif
