/*
 * Nate-bit BASIC - tokenizer
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nb_internal.h"

static NbTok *push(NbTokList *tl, int type, int line, int start, int end) {
    if (tl->n == tl->cap) {
        tl->cap = tl->cap ? tl->cap * 2 : 256;
        tl->toks = realloc(tl->toks, (size_t)tl->cap * sizeof(NbTok));
        if (!tl->toks) abort();
    }
    NbTok *t = &tl->toks[tl->n++];
    memset(t, 0, sizeof *t);
    t->type = (uint8_t)type;
    t->line = line;
    t->start = start;
    t->end = end;
    return t;
}

static int kw_index(const NbKeyword *k) {
    /* index of the keyword in the table, stored in the token */
    return (int)k->id | (k->kind << 8);
}

bool nb_lex_line(NbTokList *tl, const char *s, int line, NbError *err) {
    int i = 0;
    int n = (int)strlen(s);
    while (i < n) {
        char c = s[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        int start = i;
        if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)s[i + 1])) ||
            (c == '&' && (s[i + 1] == 'H' || s[i + 1] == 'h'))) {
            const char *end;
            bool ok;
            double d = nb_parse_num(s + i, &end, &ok);
            /* "1E" followed by a letter is a number then a word, e.g. 10 END */
            int len = (int)(end - (s + i));
            if (!ok || len <= 0) {
                len = 0;
                d = 0;
                while (isdigit((unsigned char)s[i + len])) d = d * 10 + (s[i + len++] - '0');
                if (len == 0) len = 1;
            }
            bool isf = false;
            for (int k = 0; k < len; k++)
                if (s[i + k] == '.' || s[i + k] == 'e' || s[i + k] == 'E') isf = true;
            if (c == '&') isf = false;
            NbTok *t = push(tl, TK_NUM, line, start, start + len);
            if (!isf && d >= -2147483648.0 && d <= 2147483647.0) {
                t->ival = (int32_t)d;
            } else {
                t->isf = true;
                t->fval = (float)d;
            }
            i += len;
            continue;
        }
        if (c == '"') {
            int j = i + 1;
            while (j < n && s[j] != '"') j++;
            push(tl, TK_STR, line, i + 1, j);
            i = j < n ? j + 1 : j;
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_') {
            char name[NB_MAXNAME + 2];
            int len = 0;
            int j = i;
            while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '_')) {
                if (len < NB_MAXNAME) name[len++] = (char)toupper((unsigned char)s[j]);
                j++;
            }
            if (j < n && (s[j] == '$' || s[j] == '%')) name[len++] = s[j++];
            name[len] = 0;
            if (j - i > NB_MAXNAME + 1) {
                snprintf(err->msg, sizeof err->msg, "The name %.12s... is too long", name);
                snprintf(err->hint, sizeof err->hint, "Names can be up to %d letters.",
                         NB_MAXNAME);
                err->line = line;
                return false;
            }
            const NbKeyword *k = nb_kw_lookup(name);
            if (k && k->kind == KK_SYN && k->id == KW_REM) {
                i = n; /* comment to end of line */
                continue;
            }
            if (k) {
                NbTok *t = push(tl, TK_KW, line, start, j);
                t->kw = (uint16_t)kw_index(k);
                memcpy(t->name, name, (size_t)len + 1);
                i = j;
                if (k->kind == KK_SYN && k->id == KW_DATA) {
                    /* the rest of the statement is raw text */
                    int d = i;
                    bool q = false;
                    while (d < n && (q || s[d] != ':')) {
                        if (s[d] == '"') q = !q;
                        d++;
                    }
                    push(tl, TK_DATA, line, i, d);
                    i = d;
                }
                continue;
            }
            NbTok *t = push(tl, TK_IDENT, line, start, j);
            memcpy(t->name, name, (size_t)len + 1);
            i = j;
            continue;
        }
        if (c == '\'') break; /* comment */
        if (c == '?') {
            NbTok *t = push(tl, TK_KW, line, start, i + 1);
            t->kw = (uint16_t)kw_index(nb_kw_lookup("PRINT"));
            strcpy(t->name, "PRINT");
            i++;
            continue;
        }
        char op = 0;
        int len = 1;
        char d2 = i + 1 < n ? s[i + 1] : 0;
        if ((c == '<' && d2 == '=') || (c == '=' && d2 == '<')) op = OPC_LE, len = 2;
        else if ((c == '>' && d2 == '=') || (c == '=' && d2 == '>')) op = OPC_GE, len = 2;
        else if ((c == '<' && d2 == '>') || (c == '>' && d2 == '<')) op = OPC_NE, len = 2;
        else if (strchr("+-*/\\^=<>(),;:#", c)) op = c;
        if (!op) {
            snprintf(err->msg, sizeof err->msg, "I don't understand the symbol %c", c);
            err->hint[0] = 0;
            err->line = line;
            return false;
        }
        NbTok *t = push(tl, TK_OP, line, start, i + len);
        t->op = op;
        i += len;
    }
    push(tl, TK_EOL, line, n, n);
    return true;
}
