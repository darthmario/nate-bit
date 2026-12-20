/*
 * Nate-bit BASIC - program store
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Programs are kept as the text that was typed, so LIST shows every line
 * the way it was written and SAVE writes plain text. Line numbers are
 * optional: numbered lines typed at the READY prompt are kept in order,
 * and files can mix numbered and unnumbered lines.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nb_internal.h"

typedef struct {
    int32_t number;
    char *text;
} Line;

struct NbProgram {
    Line *lines;
    int n, cap;
};

NbProgram *nb_program_new(void) {
    NbProgram *p = calloc(1, sizeof *p);
    if (!p) abort();
    return p;
}

void nb_program_clear(NbProgram *p) {
    for (int i = 0; i < p->n; i++) free(p->lines[i].text);
    p->n = 0;
}

void nb_program_free(NbProgram *p) {
    if (!p) return;
    nb_program_clear(p);
    free(p->lines);
    free(p);
}

int nb_program_count(const NbProgram *p) { return p->n; }
const char *nb_program_text(const NbProgram *p, int i) { return p->lines[i].text; }
int32_t nb_program_number(const NbProgram *p, int i) { return p->lines[i].number; }

static char *dup_trimmed(const char *s) {
    size_t len = strlen(s);
    while (len && (s[len - 1] == ' ' || s[len - 1] == '\r' || s[len - 1] == '\n' ||
                   s[len - 1] == '\t'))
        len--;
    char *r = malloc(len + 1);
    if (!r) abort();
    memcpy(r, s, len);
    r[len] = 0;
    return r;
}

static void insert_at(NbProgram *p, int pos, int32_t number, const char *text) {
    if (p->n == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 64;
        p->lines = realloc(p->lines, (size_t)p->cap * sizeof(Line));
        if (!p->lines) abort();
    }
    memmove(&p->lines[pos + 1], &p->lines[pos], (size_t)(p->n - pos) * sizeof(Line));
    p->lines[pos].number = number;
    p->lines[pos].text = dup_trimmed(text);
    p->n++;
}

void nb_program_enter(NbProgram *p, int32_t number, const char *text) {
    while (*text == ' ' || *text == '\t') text++;
    for (int i = 0; i < p->n; i++) {
        if (p->lines[i].number == number) {
            free(p->lines[i].text);
            if (*text) {
                p->lines[i].text = dup_trimmed(text);
            } else {
                memmove(&p->lines[i], &p->lines[i + 1], (size_t)(p->n - i - 1) * sizeof(Line));
                p->n--;
            }
            return;
        }
    }
    if (!*text) return;
    int pos = p->n;
    for (int i = 0; i < p->n; i++) {
        if (p->lines[i].number != NB_NO_LINE && p->lines[i].number > number) {
            pos = i;
            break;
        }
    }
    insert_at(p, pos, number, text);
}

void nb_program_append(NbProgram *p, int32_t number, const char *text) {
    insert_at(p, p->n, number, text);
}

/* split "  120 PRINT x" into 120 and "PRINT x" */
static const char *split_number(const char *s, int32_t *number) {
    const char *q = s;
    while (*q == ' ' || *q == '\t') q++;
    if (!isdigit((unsigned char)*q)) {
        *number = NB_NO_LINE;
        return s;
    }
    long v = 0;
    while (isdigit((unsigned char)*q) && v < 100000000) v = v * 10 + (*q++ - '0');
    while (*q == ' ' || *q == '\t') q++;
    *number = (int32_t)v;
    return q;
}

void nb_program_set_source(NbProgram *p, const char *src, size_t len) {
    nb_program_clear(p);
    size_t i = 0;
    char *buf = malloc(len + 1);
    if (!buf) abort();
    while (i < len) {
        size_t j = i;
        while (j < len && src[j] != '\n') j++;
        size_t l = j - i;
        memcpy(buf, src + i, l);
        buf[l] = 0;
        int32_t num;
        const char *text = split_number(buf, &num);
        nb_program_append(p, num, text);
        i = j + 1;
    }
    free(buf);
}

char *nb_program_to_source(const NbProgram *p, size_t *outlen) {
    size_t cap = 1, len = 0;
    for (int i = 0; i < p->n; i++) cap += strlen(p->lines[i].text) + 16;
    char *r = malloc(cap);
    if (!r) abort();
    for (int i = 0; i < p->n; i++) {
        if (p->lines[i].number != NB_NO_LINE)
            len += (size_t)snprintf(r + len, cap - len, "%ld ", (long)p->lines[i].number);
        len += (size_t)snprintf(r + len, cap - len, "%s\n", p->lines[i].text);
    }
    r[len] = 0;
    if (outlen) *outlen = len;
    return r;
}

void nb_program_line_name(const NbProgram *p, int index, char *buf, size_t cap) {
    if (index >= 0 && index < p->n && p->lines[index].number != NB_NO_LINE)
        snprintf(buf, cap, "line %ld", (long)p->lines[index].number);
    else
        snprintf(buf, cap, "line %d", index + 1);
}
