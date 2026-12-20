/*
 * Nate-bit desktop builds: files on the host computer
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include "host.h"

#include <dirent.h>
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

char *host_dir_text(void) {
    size_t cap = 256, n = 0;
    char *out = malloc(cap);
    if (!out) return NULL;
    out[0] = 0;
    DIR *d = opendir(".");
    if (!d) return out;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l > 4 && strcasecmp(e->d_name + l - 4, ".bas") == 0) {
            if (n + l + 2 > cap) {
                cap = (n + l + 2) * 2;
                char *nb = realloc(out, cap);
                if (!nb) break;
                out = nb;
            }
            memcpy(out + n, e->d_name, l);
            n += l;
            out[n++] = '\n';
            out[n] = 0;
        }
    }
    closedir(d);
    return out;
}

void host_dir(FILE *f) {
    char *t = host_dir_text();
    if (t) fputs(t, f);
    free(t);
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
