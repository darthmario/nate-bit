/*
 * Nate-bit main chip: SD card on SPI1
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The FatFs disk_* functions for an SD card in SPI mode: the simple way to
 * talk to a card, which every card supports. The card is woken up again
 * on every LOAD, SAVE and DIR (see drive/sdfs.c), so a card that was
 * pulled out or swapped is noticed.
 *
 * Handles SDHC/SDXC cards (block addressed) and old SDSC cards (byte
 * addressed). Reads and writes go one 512-byte sector at a time, which is
 * plenty for BASIC programs.
 */
#include "sdcard.h"

#include "ff.h"
#include "diskio.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"

#define SD_SPI spi1
#define SLOW_HZ 400000     /* while waking the card up, as the spec asks */
#define FAST_HZ 12500000   /* afterwards; safe on short wires */

static DSTATUS status = STA_NOINIT;
static bool block_addressed; /* SDHC/SDXC: sector numbers, not bytes */

static uint8_t xfer(uint8_t out) {
    uint8_t in;
    spi_write_read_blocking(SD_SPI, &out, &in, 1);
    return in;
}

/* the card holds DO low while busy */
static bool wait_ready(uint32_t ms) {
    absolute_time_t until = make_timeout_time_ms(ms);
    do {
        if (xfer(0xFF) == 0xFF) return true;
    } while (absolute_time_diff_us(get_absolute_time(), until) > 0);
    return false;
}

static void deselect(void) {
    gpio_put(SD_PIN_CS, 1);
    xfer(0xFF); /* a few clocks so the card lets go of DO */
}

static bool select(void) {
    gpio_put(SD_PIN_CS, 0);
    xfer(0xFF);
    if (wait_ready(500)) return true;
    deselect();
    return false;
}

/* send a command and return its R1 reply (0xFF if no answer); the card
 * stays selected so the caller can read the rest. ACMDs have 0x80 set. */
static uint8_t command(uint8_t cmd, uint32_t arg) {
    if (cmd & 0x80) {
        cmd &= 0x7F;
        uint8_t r = command(55, 0);
        if (r > 1) return r;
    }
    deselect();
    if (!select()) return 0xFF;
    uint8_t crc = cmd == 0 ? 0x95 : cmd == 8 ? 0x87 : 0x01; /* only CMD0 and CMD8 need a real CRC */
    uint8_t pkt[6] = {(uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8),
                      (uint8_t)arg, crc};
    spi_write_blocking(SD_SPI, pkt, sizeof pkt);
    uint8_t r;
    int tries = 10;
    do r = xfer(0xFF);
    while ((r & 0x80) && --tries);
    return r;
}

/* ACMD41 or CMD1 until the card says it's ready, up to a second */
static bool wait_init(uint8_t cmd, uint32_t arg) {
    absolute_time_t until = make_timeout_time_ms(1000);
    while (command(cmd, arg) != 0) {
        if (absolute_time_diff_us(get_absolute_time(), until) <= 0) return false;
        sleep_ms(1);
    }
    return true;
}

void sdcard_setup(void) {
    spi_init(SD_SPI, SLOW_HZ);
    gpio_set_function(SD_PIN_MISO, GPIO_FUNC_SPI);
    gpio_set_function(SD_PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(SD_PIN_MOSI, GPIO_FUNC_SPI);
    gpio_pull_up(SD_PIN_MISO); /* some cards need it, and it reads 0xFF with no card */
    gpio_init(SD_PIN_CS);
    gpio_set_dir(SD_PIN_CS, GPIO_OUT);
    gpio_put(SD_PIN_CS, 1);
}

DSTATUS disk_initialize(BYTE pdrv) {
    if (pdrv) return STA_NOINIT;
    status = STA_NOINIT;
    spi_set_baudrate(SD_SPI, SLOW_HZ);
    gpio_put(SD_PIN_CS, 1);
    for (int i = 0; i < 10; i++) xfer(0xFF); /* 80 clocks with CS high wakes it */

    bool ok = false;
    for (int i = 0; i < 3 && !ok; i++) ok = command(0, 0) == 1; /* CMD0: go to SPI mode */
    if (ok) {
        uint8_t r7[4];
        if (command(8, 0x1AA) == 1) {
            /* SD version 2 or later */
            spi_read_blocking(SD_SPI, 0xFF, r7, 4);
            ok = r7[2] == 0x01 && r7[3] == 0xAA && wait_init(0x80 | 41, 1u << 30);
            if (ok && command(58, 0) == 0) { /* read the OCR: is it SDHC? */
                spi_read_blocking(SD_SPI, 0xFF, r7, 4);
                block_addressed = r7[0] & 0x40;
            } else {
                ok = false;
            }
        } else {
            /* SD version 1, or an MMC card */
            if (command(0x80 | 41, 0) <= 1) ok = wait_init(0x80 | 41, 0);
            else ok = wait_init(1, 0);
            block_addressed = false;
            if (ok) ok = command(16, 512) == 0; /* 512-byte blocks */
        }
    }
    deselect();
    if (ok) {
        spi_set_baudrate(SD_SPI, FAST_HZ);
        status = 0;
    }
    return status;
}

DSTATUS disk_status(BYTE pdrv) { return pdrv ? STA_NOINIT : status; }

static DRESULT failed(void) {
    deselect();
    status = STA_NOINIT; /* wake it up again next time */
    return RES_ERROR;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv || !count) return RES_PARERR;
    if (status & STA_NOINIT) return RES_NOTRDY;
    for (UINT i = 0; i < count; i++, sector++, buff += 512) {
        uint32_t addr = block_addressed ? (uint32_t)sector : (uint32_t)sector * 512;
        if (command(17, addr) != 0) return failed();
        absolute_time_t until = make_timeout_time_ms(200);
        uint8_t token;
        while ((token = xfer(0xFF)) == 0xFF)
            if (absolute_time_diff_us(get_absolute_time(), until) <= 0) break;
        if (token != 0xFE) return failed();
        spi_read_blocking(SD_SPI, 0xFF, buff, 512);
        xfer(0xFF); /* CRC, not checked */
        xfer(0xFF);
    }
    deselect();
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv || !count) return RES_PARERR;
    if (status & STA_NOINIT) return RES_NOTRDY;
    for (UINT i = 0; i < count; i++, sector++, buff += 512) {
        uint32_t addr = block_addressed ? (uint32_t)sector : (uint32_t)sector * 512;
        if (command(24, addr) != 0) return failed();
        xfer(0xFF);
        xfer(0xFE); /* start of data */
        spi_write_blocking(SD_SPI, buff, 512);
        xfer(0xFF); /* CRC, not checked in SPI mode */
        xfer(0xFF);
        if ((xfer(0xFF) & 0x1F) != 0x05) return failed(); /* data accepted? */
        if (!wait_ready(500)) return failed();
    }
    deselect();
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv) return RES_PARERR;
    if (status & STA_NOINIT) return RES_NOTRDY;
    if (cmd == CTRL_SYNC) {
        bool ok = select();
        deselect();
        return ok ? RES_OK : RES_ERROR;
    }
    return RES_PARERR; /* sizes are only needed by f_mkfs, which we leave out */
}
