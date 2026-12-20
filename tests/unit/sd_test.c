/*
 * Tests for the drives (ROM: and SD:) and the FatFs side of the SD card,
 * with a RAM disk formatted as FAT32 in place of a real card.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../firmware/main/drive/drive.h"
#include "../../firmware/main/drive/sdfs.h"
#include "ff.h"
#include "ramdisk.h"

static int failures;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                 \
        }                                                               \
    } while (0)

static const char rom_hello[] = "PRINT \"HELLO FROM ROM\"\n";
static const RomFile rom[] = {
    {"hello.bas", rom_hello, sizeof rom_hello - 1},
    {"catch.bas", rom_hello, sizeof rom_hello - 1},
    {NULL, NULL, 0},
};

/* DIR output goes here */
static char out[8192];
static size_t outlen;

static void cap_write(NbHal *h, const char *s, size_t n) {
    if (outlen + n >= sizeof out) n = sizeof out - outlen - 1;
    memcpy(out + outlen, s, n);
    outlen += n;
    out[outlen] = 0;
}

static NbHal hal = {.write = cap_write};

static const char *dir(NbDrives *d, const char *which) {
    outlen = 0;
    out[0] = 0;
    nbdrive_dir(d, &hal, which);
    return out;
}

static bool reads(NbDrives *d, const char *name, const char *want) {
    char why[NB_WHY_CAP];
    size_t len = 0;
    char *got = nbdrive_read(d, name, &len, why);
    bool ok = got && len == strlen(want) && strcmp(got, want) == 0;
    if (!ok) printf("  reading %s gave %s (%s)\n", name, got ? got : "nothing", why);
    free(got);
    return ok;
}

static bool read_fails(NbDrives *d, const char *name, const char *msg) {
    char why[NB_WHY_CAP];
    size_t len;
    char *got = nbdrive_read(d, name, &len, why);
    bool ok = !got && strstr(why, msg);
    if (!ok) printf("  reading %s: wanted \"%s\", got \"%s\"\n", name, msg, why);
    free(got);
    return ok;
}

static bool writes(NbDrives *d, const char *name, const char *data) {
    char why[NB_WHY_CAP];
    bool ok = nbdrive_write(d, name, data, strlen(data), why);
    if (!ok) printf("  writing %s: %s\n", name, why);
    return ok;
}

static bool write_fails(NbDrives *d, const char *name, const char *data, size_t len, const char *msg) {
    char why[NB_WHY_CAP];
    bool ok = !nbdrive_write(d, name, data, len, why) && strstr(why, msg);
    if (!ok) printf("  writing %s: wanted \"%s\", got \"%s\"\n", name, msg, why);
    return ok;
}

static void format_fat32(uint32_t sectors) {
    ramdisk_new(sectors);
    static BYTE work[FF_MAX_SS];
    MKFS_PARM opt = {FM_FAT32, 0, 0, 0, 0};
    FRESULT r = f_mkfs("", &opt, work, sizeof work);
    if (r != FR_OK) printf("f_mkfs failed: %d\n", (int)r);
    CHECK(r == FR_OK);
}

int main(void) {
    NbDrives none = {.rom = rom, .sd = NULL};
    NbDrives d = {.rom = rom, .sd = sdfs_disk()};

    /* names */
    CHECK(nbdrive_name_ok("rocket.bas"));
    CHECK(nbdrive_name_ok("my space game.bas"));
    CHECK(!nbdrive_name_ok("a/b.bas"));
    CHECK(!nbdrive_name_ok("what?.bas"));
    CHECK(!nbdrive_name_ok(".hidden.bas"));
    CHECK(!nbdrive_name_ok(""));

    /* a machine with no card slot: ROM: still works */
    CHECK(reads(&none, "hello.bas", rom_hello));
    CHECK(reads(&none, "ROM:HELLO.BAS", rom_hello));
    CHECK(read_fails(&none, "SD:hello.bas", "no SD card"));
    CHECK(write_fails(&none, "x.bas", "1", 1, "no SD card"));
    CHECK(write_fails(&none, "ROM:x.bas", "1", 1, "ROM:"));

    /* card slot empty */
    ramdisk_new(1);
    ramdisk_present = false;
    CHECK(reads(&d, "hello.bas", rom_hello)); /* falls back to ROM: */
    CHECK(read_fails(&d, "SD:hello.bas", "no SD card"));
    CHECK(read_fails(&d, "rocket.bas", "can't find the file rocket.bas"));
    CHECK(write_fails(&d, "rocket.bas", "1", 1, "no SD card"));
    CHECK(strstr(dir(&d, ""), "SD: There's no SD card in the slot.\nROM:\n  catch.bas\n  hello.bas\n"));

    /* a card that isn't formatted */
    ramdisk_new(4096);
    CHECK(write_fails(&d, "rocket.bas", "1", 1, "FAT32"));
    CHECK(reads(&d, "hello.bas", rom_hello));
    CHECK(strstr(dir(&d, "SD:"), "FAT32"));

    /* a FAT32 card (FAT32 needs at least 65525 clusters: 40 MB here) */
    format_fat32(40 * 2048);
    CHECK(strstr(dir(&d, "SD:"), "SD:\n  0 programs, "));
    const char *prog = "10 PRINT \"ROCKET\"\n20 GOTO 10\n";
    CHECK(writes(&d, "rocket.bas", prog));
    CHECK(reads(&d, "rocket.bas", prog));
    CHECK(reads(&d, "ROCKET.BAS", prog));   /* FAT ignores case */
    CHECK(reads(&d, "sd:Rocket.bas", prog));
    CHECK(read_fails(&d, "ROM:rocket.bas", "can't find"));
    CHECK(writes(&d, "SD:rocket.bas", "10 END\n")); /* replace with a shorter one */
    CHECK(reads(&d, "rocket.bas", "10 END\n"));
    CHECK(writes(&d, "My Space Game.bas", prog)); /* long names */
    CHECK(reads(&d, "my space game.bas", prog));
    CHECK(write_fails(&d, "what?.bas", "1", 1, "can't use what?.bas"));
    CHECK(write_fails(&d, "ROM:hello.bas", "1", 1, "ROM:"));

    /* your own copy on the card comes before the one in ROM: */
    CHECK(writes(&d, "hello.bas", "PRINT \"MINE\"\n"));
    CHECK(reads(&d, "hello.bas", "PRINT \"MINE\"\n"));
    CHECK(reads(&d, "ROM:hello.bas", rom_hello));

    /* an empty program saves and loads */
    CHECK(writes(&d, "empty.bas", ""));
    CHECK(reads(&d, "empty.bas", ""));

    const char *listing = dir(&d, "");
    CHECK(strstr(listing, "SD:\n  empty.bas             0\n  hello.bas            13\n"
                          "  My Space Game.bas     29\n  rocket.bas            7\n  4 programs, "));
    CHECK(strstr(listing, "MB free\nROM:\n  catch.bas\n  hello.bas\n"));
    CHECK(!strstr(listing, "NBSAVE")); /* no temp file left */
    CHECK(!strstr(dir(&d, "ROM:"), "SD:"));
    CHECK(strstr(dir(&d, "B:"), "Oops! DIR shows a drive"));

    /* a card that is too full keeps the old program */
    size_t big = 48u * 1024 * 1024;
    char *huge = malloc(big);
    memset(huge, 'A', big);
    CHECK(write_fails(&d, "rocket.bas", huge, big, "full"));
    free(huge);
    CHECK(reads(&d, "rocket.bas", "10 END\n"));
    CHECK(!strstr(dir(&d, ""), "NBSAVE"));

    /* a locked card can be read but not written */
    ramdisk_locked = true;
    CHECK(reads(&d, "rocket.bas", "10 END\n"));
    CHECK(write_fails(&d, "rocket.bas", "1", 1, "locked"));
    ramdisk_locked = false;

    /* pull the card, swap in another one: nothing stale is remembered */
    ramdisk_present = false;
    CHECK(read_fails(&d, "SD:rocket.bas", "no SD card"));
    format_fat32(40 * 2048);
    CHECK(read_fails(&d, "rocket.bas", "can't find"));
    CHECK(writes(&d, "two.bas", "PRINT 2\n"));
    CHECK(reads(&d, "two.bas", "PRINT 2\n"));
    CHECK(strstr(dir(&d, "SD:"), "  two.bas"));

    if (failures) {
        printf("sd_test: %d failed\n", failures);
        return 1;
    }
    printf("sd_test passed\n");
    return 0;
}
