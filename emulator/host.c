/*
 * Nate-bit desktop builds: files on the host computer
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include "host.h"

#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

char *host_read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    char *buf = malloc(cap);
    size_t r;
    while (buf && (r = fread(buf + n, 1, cap - n, f)) > 0) {
        n += r;
        if (n == cap) {
            char *nb = realloc(buf, cap *= 2);
            if (!nb) free(buf);
            buf = nb;
        }
    }
    fclose(f);
    if (!buf) return NULL;
    *len = n;
    return buf;
}

bool host_write_file(const char *path, const char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

/* ------------------------------------------------------------------ */
/* The SD card as a folder                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    NbDisk disk;
    const char *folder;
} HostDisk;

static bool is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* FAT ignores case, so the folder does too: "ROCKET.BAS" finds
 * rocket.bas. Puts the full path of the file in path, whether it exists
 * or not; false if it doesn't. */
static bool find_file(HostDisk *d, const char *name, char *path, size_t cap) {
    snprintf(path, cap, "%s/%s", d->folder, name);
    DIR *dir = opendir(d->folder);
    if (!dir) return false;
    struct dirent *e;
    bool found = false;
    while (!found && (e = readdir(dir))) {
        if (strcasecmp(e->d_name, name) == 0) {
            snprintf(path, cap, "%s/%s", d->folder, e->d_name);
            found = true;
        }
    }
    closedir(dir);
    return found;
}

static int hd_read(void *user, const char *name, char **data, size_t *len) {
    HostDisk *d = user;
    char path[1024];
    if (!is_dir(d->folder)) return NB_DISK_NO_CARD;
    if (!find_file(d, name, path, sizeof path)) return NB_DISK_NOT_FOUND;
    char *buf = host_read_file(path, len);
    if (!buf) return NB_DISK_ERROR;
    char *b2 = realloc(buf, *len + 1);
    if (!b2) {
        free(buf);
        return NB_DISK_TOO_BIG;
    }
    b2[*len] = 0;
    *data = b2;
    return NB_DISK_OK;
}

static int hd_write(void *user, const char *name, const char *data, size_t len) {
    HostDisk *d = user;
    char path[1024], tmp[1024];
    if (!is_dir(d->folder)) return NB_DISK_NO_CARD;
    find_file(d, name, path, sizeof path); /* replace "Rocket.bas" if it's there */
    /* write a new file and swap it in, so a crash can't leave half a program */
    snprintf(tmp, sizeof tmp, "%s/.natebit-save.tmp", d->folder);
    if (!host_write_file(tmp, data, len)) {
        int err = errno == ENOSPC ? NB_DISK_FULL : errno == EROFS || errno == EACCES ? NB_DISK_LOCKED : NB_DISK_ERROR;
        remove(tmp);
        return err;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return NB_DISK_ERROR;
    }
    return NB_DISK_OK;
}

static int hd_list(void *user, NbDiskEntry each, void *ctx) {
    HostDisk *d = user;
    DIR *dir = opendir(d->folder);
    if (!dir) return NB_DISK_NO_CARD;
    struct dirent *e;
    char path[1024];
    while ((e = readdir(dir))) {
        struct stat st;
        snprintf(path, sizeof path, "%s/%s", d->folder, e->d_name);
        if (e->d_name[0] != '.' && stat(path, &st) == 0 && S_ISREG(st.st_mode))
            each(ctx, e->d_name, (uint32_t)st.st_size);
    }
    closedir(dir);
    return NB_DISK_OK;
}

static int hd_free_kb(void *user, uint64_t *kb) {
    HostDisk *d = user;
    struct statvfs sv;
    if (statvfs(d->folder, &sv) != 0) return NB_DISK_ERROR;
    *kb = (uint64_t)sv.f_bavail * sv.f_frsize / 1024;
    return NB_DISK_OK;
}

NbDisk *host_sd_disk(const char *folder) {
    HostDisk *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->folder = folder;
    d->disk = (NbDisk){
        .user = d, .read = hd_read, .write = hd_write, .list = hd_list, .free_kb = hd_free_kb};
    return &d->disk;
}

bool host_save_ppm(const VChip *v, const char *path) {
    static uint32_t rgb[VCHIP_W * VCHIP_H];
    vchip_render(v, rgb);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", VCHIP_W, VCHIP_H);
    for (int i = 0; i < VCHIP_W * VCHIP_H; i++) {
        unsigned char px[3] = {(unsigned char)(rgb[i] >> 16), (unsigned char)(rgb[i] >> 8),
                               (unsigned char)rgb[i]};
        fwrite(px, 1, 3, f);
    }
    return fclose(f) == 0;
}
