/*
 * Nate-bit drives: the ROM: drive and the SD card
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "drive.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NAME_MAX_LEN 64

enum { DRV_ANY, DRV_SD, DRV_ROM };

static int lower(int c) { return tolower((unsigned char)c); }

static bool same_name(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) a++, b++;
    return lower(*a) == lower(*b);
}

/* "SD:rocket.bas" -> DRV_SD and "rocket.bas" */
static int split_drive(const char *name, const char **file) {
    while (*name == ' ') name++;
    int drv = DRV_ANY;
    if (lower(name[0]) == 's' && lower(name[1]) == 'd' && name[2] == ':') {
        drv = DRV_SD;
        name += 3;
    } else if (lower(name[0]) == 'r' && lower(name[1]) == 'o' && lower(name[2]) == 'm' && name[3] == ':') {
        drv = DRV_ROM;
        name += 4;
    }
    while (*name == '/') name++;
    *file = name;
    return drv;
}

bool nbdrive_name_ok(const char *name) {
    size_t n = strlen(name);
    if (n == 0 || n > NAME_MAX_LEN || name[0] == '.' || name[0] == ' ') return false;
    if (name[n - 1] == '.' || name[n - 1] == ' ') return false;
    for (const char *p = name; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 32 || c >= 127 || strchr("/\\:*?\"<>|", c)) return false;
    }
    return true;
}

void nbdrive_message(int err, const char *name, char *why) {
    if (!name) name = "that file";
    switch (err) {
    case NB_DISK_OK: why[0] = 0; break;
    case NB_DISK_NOT_FOUND: snprintf(why, NB_WHY_CAP, "I can't find the file %s.", name); break;
    case NB_DISK_NO_CARD: snprintf(why, NB_WHY_CAP, "There's no SD card in the slot."); break;
    case NB_DISK_UNFORMATTED:
        snprintf(why, NB_WHY_CAP, "The SD card needs formatting as FAT32 on a computer first.");
        break;
    case NB_DISK_FULL: snprintf(why, NB_WHY_CAP, "The SD card is full."); break;
    case NB_DISK_LOCKED: snprintf(why, NB_WHY_CAP, "The SD card is locked. Slide its little switch up."); break;
    case NB_DISK_BAD_NAME:
        snprintf(why, NB_WHY_CAP, "I can't use %.40s as a file name. Try letters and numbers.", name);
        break;
    case NB_DISK_READ_ONLY: snprintf(why, NB_WHY_CAP, "Nothing can be saved on the ROM: drive."); break;
    case NB_DISK_TOO_BIG: snprintf(why, NB_WHY_CAP, "%.40s is too big to fit in memory.", name); break;
    default:
        snprintf(why, NB_WHY_CAP, "Something went wrong with the SD card. Try taking it out and back in.");
        break;
    }
}

static const RomFile *rom_find(NbDrives *d, const char *file) {
    if (!d->rom) return NULL;
    for (const RomFile *f = d->rom; f->name; f++)
        if (same_name(f->name, file)) return f;
    return NULL;
}

char *nbdrive_read(NbDrives *d, const char *name, size_t *len, char *why) {
    const char *file;
    int drv = split_drive(name, &file);
    why[0] = 0;
    if (!nbdrive_name_ok(file)) {
        nbdrive_message(NB_DISK_BAD_NAME, file, why);
        return NULL;
    }
    int err = NB_DISK_NOT_FOUND;
    if (drv != DRV_ROM) {
        if (d->sd) {
            char *data = NULL;
            err = d->sd->read(d->sd->user, file, &data, len);
            if (err == NB_DISK_OK) return data;
        } else if (drv == DRV_SD) {
            err = NB_DISK_NO_CARD;
        }
        /* a bare name falls back to ROM: when the card doesn't have it */
        if (drv == DRV_SD || (err != NB_DISK_NOT_FOUND && err != NB_DISK_NO_CARD &&
                              err != NB_DISK_UNFORMATTED)) {
            nbdrive_message(err, file, why);
            return NULL;
        }
    }
    const RomFile *f = rom_find(d, file);
    if (!f) {
        /* say "no card" only when the user asked for the card */
        nbdrive_message(NB_DISK_NOT_FOUND, file, why);
        return NULL;
    }
    char *copy = malloc(f->len + 1);
    if (!copy) {
        nbdrive_message(NB_DISK_TOO_BIG, file, why);
        return NULL;
    }
    memcpy(copy, f->data, f->len);
    copy[f->len] = 0;
    *len = f->len;
    return copy;
}

bool nbdrive_write(NbDrives *d, const char *name, const char *data, size_t len, char *why) {
    const char *file;
    int drv = split_drive(name, &file);
    why[0] = 0;
    int err;
    if (drv == DRV_ROM) err = NB_DISK_READ_ONLY;
    else if (!nbdrive_name_ok(file)) err = NB_DISK_BAD_NAME;
    else if (!d->sd) err = NB_DISK_NO_CARD;
    else err = d->sd->write(d->sd->user, file, data, len);
    if (err == NB_DISK_OK) return true;
    nbdrive_message(err, file, why);
    return false;
}

/* ------------------------------------------------------------------ */
/* DIR                                                                 */
/* ------------------------------------------------------------------ */

typedef struct {
    char name[NAME_MAX_LEN + 1];
    uint32_t size;
} Entry;

typedef struct {
    Entry *e;
    int n, cap;
    bool nomem;
} List;

static bool is_program(const char *name) {
    size_t n = strlen(name);
    return n > 4 && same_name(name + n - 4, ".bas") && name[0] != '.';
}

static void add_entry(void *ctx, const char *name, uint32_t size) {
    List *l = ctx;
    if (!is_program(name) || strlen(name) > NAME_MAX_LEN) return;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 32;
        Entry *e = realloc(l->e, (size_t)cap * sizeof *e);
        if (!e) {
            l->nomem = true;
            return;
        }
        l->e = e;
        l->cap = cap;
    }
    strcpy(l->e[l->n].name, name);
    l->e[l->n].size = size;
    l->n++;
}

static int by_name(const void *a, const void *b) {
    const char *x = ((const Entry *)a)->name, *y = ((const Entry *)b)->name;
    while (*x && lower(*x) == lower(*y)) x++, y++;
    return lower(*x) - lower(*y);
}

static void say(NbHal *h, const char *s) { h->write(h, s, strlen(s)); }

static void show_list(NbHal *h, List *l, bool sizes) {
    char line[NAME_MAX_LEN + 32];
    if (l->n > 1) qsort(l->e, (size_t)l->n, sizeof *l->e, by_name);
    for (int i = 0; i < l->n; i++) {
        if (sizes) snprintf(line, sizeof line, "  %-16s %6lu\n", l->e[i].name, (unsigned long)l->e[i].size);
        else snprintf(line, sizeof line, "  %s\n", l->e[i].name);
        say(h, line);
    }
}

static void dir_sd(NbDrives *d, NbHal *h) {
    char line[96];
    if (!d->sd) {
        say(h, "SD: there's no card slot.\n");
        return;
    }
    List l = {0};
    int err = d->sd->list(d->sd->user, add_entry, &l);
    if (err != NB_DISK_OK) {
        nbdrive_message(err, NULL, line);
        say(h, "SD: ");
        say(h, line);
        say(h, "\n");
        free(l.e);
        return;
    }
    say(h, "SD:\n");
    show_list(h, &l, true);
    snprintf(line, sizeof line, "  %d program%s", l.n, l.n == 1 ? "" : "s");
    say(h, line);
    uint64_t kb;
    if (d->sd->free_kb && d->sd->free_kb(d->sd->user, &kb) == NB_DISK_OK) {
        if (kb >= 10u * 1024 * 1024) snprintf(line, sizeof line, ", %lu GB free", (unsigned long)(kb / (1024 * 1024)));
        else if (kb >= 10u * 1024) snprintf(line, sizeof line, ", %lu MB free", (unsigned long)(kb / 1024));
        else snprintf(line, sizeof line, ", %lu KB free", (unsigned long)kb);
        say(h, line);
    }
    say(h, l.nomem ? " (more than would fit in memory)\n" : "\n");
    free(l.e);
}

static void dir_rom(NbDrives *d, NbHal *h) {
    List l = {0};
    if (d->rom)
        for (const RomFile *f = d->rom; f->name; f++) add_entry(&l, f->name, (uint32_t)f->len);
    say(h, "ROM:\n");
    show_list(h, &l, false);
    free(l.e);
}

void nbdrive_dir(NbDrives *d, NbHal *h, const char *which) {
    const char *rest;
    int drv = split_drive(which ? which : "", &rest);
    while (*rest == ' ') rest++;
    if (drv == DRV_ANY && *rest) {
        say(h, "Oops! DIR shows a drive: DIR, DIR \"SD:\" or DIR \"ROM:\".\n");
        return;
    }
    if (drv != DRV_ROM) dir_sd(d, h);
    if (drv != DRV_SD) dir_rom(d, h);
}
