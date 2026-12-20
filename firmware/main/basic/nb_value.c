/*
 * Nate-bit BASIC - strings and numbers
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nb_internal.h"

NbStr *nb_str_new(const char *s, size_t len) {
    NbStr *r = malloc(sizeof(NbStr) + len + 1);
    if (!r) abort();
    r->refs = 1;
    r->len = (uint32_t)len;
    if (len && s) memcpy(r->data, s, len);
    r->data[len] = 0;
    return r;
}

NbStr *nb_str_cstr(const char *s) { return nb_str_new(s, strlen(s)); }

void nb_str_release(NbStr *s) {
    if (--s->refs == 0) free(s);
}

NbValue nb_num(double d) {
    NbValue v;
    if (d == floor(d) && d >= -2147483648.0 && d <= 2147483647.0) {
        v.t = NB_INT;
        v.u.i = (int32_t)d;
    } else {
        v.t = NB_FLT;
        v.u.f = (float)d;
    }
    return v;
}

int nb_fmt_num(NbValue v, char *buf, size_t cap) {
    if (v.t == NB_INT) return snprintf(buf, cap, "%ld", (long)v.u.i);
    float f = v.u.f;
    if (isnan(f)) return snprintf(buf, cap, "NaN");
    if (isinf(f)) return snprintf(buf, cap, f < 0 ? "-Infinity" : "Infinity");
    char tmp[40];
    snprintf(tmp, sizeof tmp, "%.7G", (double)f);
    /* 1E+10 rather than 1E+010 or 1E+10 with padding */
    char *e = strchr(tmp, 'E');
    if (e) {
        char *p = e + 2; /* skip sign */
        while (*p == '0' && p[1]) memmove(p, p + 1, strlen(p));
    }
    return snprintf(buf, cap, "%s", tmp);
}

double nb_parse_num(const char *s, const char **end, bool *ok) {
    const char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (p[0] == '&' && (p[1] == 'H' || p[1] == 'h')) {
        p += 2;
        const char *q = p;
        long v = 0;
        while (isxdigit((unsigned char)*q)) {
            int c = toupper((unsigned char)*q);
            v = v * 16 + (c <= '9' ? c - '0' : c - 'A' + 10);
            q++;
        }
        *ok = q != p;
        if (end) *end = q;
        return (double)(int32_t)(uint32_t)v;
    }
    char *e;
    double d = strtod(p, &e);
    /* strtod accepts things BASIC doesn't, like "inf" and hex floats */
    if (e == p || (!isdigit((unsigned char)*p) && *p != '.' && *p != '-' && *p != '+')) {
        *ok = false;
        if (end) *end = s;
        return 0;
    }
    for (const char *q = p; q < e; q++) {
        if (!(isdigit((unsigned char)*q) || *q == '.' || *q == '-' || *q == '+' || *q == 'e' ||
              *q == 'E')) {
            *ok = false;
            if (end) *end = s;
            return 0;
        }
    }
    *ok = true;
    if (end) *end = e;
    return d;
}
