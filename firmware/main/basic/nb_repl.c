/*
 * Nate-bit BASIC - the READY prompt
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Numbered lines are stored in the program. Commands like RUN and LIST act
 * on it. Anything else runs straight away, with the program's variables
 * and SUBs available, the way classic BASIC's direct mode works.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nb_internal.h"

struct NbRepl {
    NbHal *hal;
    NbProgram *prog;
    NbVM *vm;
    bool dirty; /* program changed since variables were made */
};

static void say(NbHal *h, const char *s) { h->write(h, s, strlen(s)); }

static void sayf(NbHal *h, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void sayf(NbHal *h, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 1) n = (int)sizeof buf - 1;
    h->write(h, buf, (size_t)n);
}

NbRepl *nb_repl_new(NbHal *hal) {
    NbRepl *r = calloc(1, sizeof *r);
    if (!r) abort();
    r->hal = hal;
    r->prog = nb_program_new();
    r->vm = nb_vm_new(hal);
    return r;
}

void nb_repl_free(NbRepl *r) {
    if (!r) return;
    nb_vm_free(r->vm);
    nb_program_free(r->prog);
    free(r);
}

NbProgram *nb_repl_program(NbRepl *r) { return r->prog; }

void nb_repl_banner(NbRepl *r) {
    say(r->hal, "NATE-BIT BASIC " NB_VERSION "\n");
    say(r->hal, "Type BYE to leave.\n\nREADY.\n");
}

void nb_print_error(NbHal *hal, const NbProgram *prog, const NbError *err) {
    char where[48] = "";
    if (err->line >= 0) {
        char ln[32];
        nb_program_line_name(prog, err->line, ln, sizeof ln);
        snprintf(where, sizeof where, " on %s", ln);
    }
    if (err->hint[0]) sayf(hal, "Oops! %s%s. %s\n", err->msg, where, err->hint);
    else sayf(hal, "Oops! %s%s.\n", err->msg, where);
}

static void report(NbRepl *r, int status, const NbError *err) {
    NbHal *h = r->hal;
    if (nb_vm_column(r->vm) != 0 && status != NB_RUN_BREAK) say(h, "\n");
    nb_vm_set_column(r->vm, 0);
    char ln[32] = "";
    if (err->line >= 0) nb_program_line_name(r->prog, err->line, ln, sizeof ln);
    switch (status) {
    case NB_RUN_ERROR: nb_print_error(h, r->prog, err); break;
    case NB_RUN_BREAK:
        if (ln[0]) sayf(h, "\nBreak on %s.\n", ln);
        else say(h, "\nBreak.\n");
        break;
    case NB_RUN_STOP:
        if (ln[0]) sayf(h, "Stopped on %s.\n", ln);
        else say(h, "Stopped.\n");
        break;
    default: break;
    }
}

static int run_program(NbRepl *r) {
    NbError err;
    NbCode *code = nb_compile(r->prog, NULL, &err);
    if (!code) {
        nb_print_error(r->hal, r->prog, &err);
        return NB_RUN_ERROR;
    }
    int st = nb_vm_run(r->vm, code, &err);
    report(r, st, &err);
    nb_code_free(code);
    r->dirty = false;
    return st;
}

static void run_immediate(NbRepl *r, const char *line) {
    NbError err;
    if (r->dirty) {
        nb_vm_clear(r->vm);
        r->dirty = false;
    }
    NbCode *code = nb_compile(r->prog, line, &err);
    if (!code && err.line >= 0) {
        /* the stored program has a mistake; run the line on its own */
        NbProgram *empty = nb_program_new();
        NbError err2;
        code = nb_compile(empty, line, &err2);
        nb_program_free(empty);
        if (code) {
            nb_vm_clear(r->vm);
            r->dirty = true;
        } else {
            err = err2;
        }
    }
    if (!code) {
        nb_print_error(r->hal, r->prog, &err);
        return;
    }
    int st = nb_vm_run_immediate(r->vm, code, &err);
    report(r, st, &err);
    nb_code_free(code);
}

/* the word after LOAD, SAVE, RUN or DIR: in quotes or a bare word */
static bool file_word(const char *s, char *name, size_t cap) {
    while (*s == ' ') s++;
    if (!*s) return false;
    size_t n = 0;
    if (*s == '"') {
        s++;
        while (*s && *s != '"' && n + 5 < cap) name[n++] = *s++;
    } else {
        while (*s && *s != ' ' && n + 5 < cap) name[n++] = *s++;
    }
    name[n] = 0;
    return n > 0;
}

/* a file name, with .bas added when it has no extension */
static bool file_arg(const char *s, char *name, size_t cap) {
    if (!file_word(s, name, cap)) return false;
    const char *file = strrchr(name, ':');
    file = file ? file + 1 : name;
    if (!*file) return false; /* just a drive, like "SD:" */
    if (!strchr(file, '.')) strcat(name, ".bas");
    return true;
}

static bool load_file(NbRepl *r, const char *name) {
    NbHal *h = r->hal;
    if (!h->read_file) {
        say(h, "Oops! There's no disk to load from.\n");
        return false;
    }
    size_t len;
    char why[NB_WHY_CAP] = "";
    char *src = h->read_file(h, name, &len, why);
    if (!src) {
        if (why[0]) sayf(h, "Oops! %s\n", why);
        else sayf(h, "Oops! I can't find the file %s.\n", name);
        return false;
    }
    nb_program_set_source(r->prog, src, len);
    free(src);
    r->dirty = true;
    return true;
}

static void list(NbRepl *r, const char *args) {
    long from = -1, to = -1;
    const char *p = args;
    while (*p == ' ') p++;
    if (isdigit((unsigned char)*p)) {
        from = strtol(p, (char **)&p, 10);
        to = from;
    }
    while (*p == ' ') p++;
    if (*p == '-') {
        p++;
        while (*p == ' ') p++;
        to = isdigit((unsigned char)*p) ? strtol(p, NULL, 10) : -1;
        if (from < 0) from = 0;
    }
    bool ranged = from >= 0;
    char num[16];
    for (int i = 0; i < nb_program_count(r->prog); i++) {
        int32_t n = nb_program_number(r->prog, i);
        if (ranged && (n == NB_NO_LINE || n < from || (to >= 0 && n > to))) continue;
        if (n != NB_NO_LINE) {
            snprintf(num, sizeof num, "%ld ", (long)n);
            say(r->hal, num);
        }
        say(r->hal, nb_program_text(r->prog, i));
        say(r->hal, "\n");
    }
}

static bool word_is(const char *s, const char *w, const char **rest) {
    size_t n = strlen(w);
    for (size_t i = 0; i < n; i++)
        if (toupper((unsigned char)s[i]) != w[i]) return false;
    if (isalnum((unsigned char)s[n]) || s[n] == '$' || s[n] == '_') return false;
    *rest = s + n;
    return true;
}

bool nb_repl_line(NbRepl *r, const char *line) {
    NbHal *h = r->hal;
    while (*line == ' ' || *line == '\t') line++;
    if (!*line) return true;

    if (isdigit((unsigned char)*line)) {
        char *end;
        long n = strtol(line, &end, 10);
        if (n > 99999999) {
            say(h, "Oops! Line numbers go up to 99999999.\n");
            return true;
        }
        nb_program_enter(r->prog, (int32_t)n, end);
        r->dirty = true;
        return true;
    }

    const char *rest;
    char name[256];
    if (word_is(line, "BYE", &rest) || word_is(line, "QUIT", &rest) ||
        word_is(line, "SYSTEM", &rest))
        return false;
    if (word_is(line, "RUN", &rest)) {
        if (file_arg(rest, name, sizeof name) && !load_file(r, name)) {
            say(h, "READY.\n");
            return true;
        }
        run_program(r);
    } else if (word_is(line, "LIST", &rest)) {
        list(r, rest);
    } else if (word_is(line, "NEW", &rest)) {
        nb_program_clear(r->prog);
        nb_vm_clear(r->vm);
        r->dirty = false;
    } else if (word_is(line, "LOAD", &rest)) {
        if (!file_arg(rest, name, sizeof name)) say(h, "Oops! LOAD needs a file name, like LOAD \"rocket\".\n");
        else load_file(r, name);
    } else if (word_is(line, "SAVE", &rest)) {
        if (!file_arg(rest, name, sizeof name)) {
            say(h, "Oops! SAVE needs a file name, like SAVE \"rocket\".\n");
        } else if (!h->write_file) {
            say(h, "Oops! There's no disk to save to.\n");
        } else {
            size_t len;
            char why[NB_WHY_CAP] = "";
            char *src = nb_program_to_source(r->prog, &len);
            if (h->write_file(h, name, src, len, why)) sayf(h, "Saved %s.\n", name);
            else if (why[0]) sayf(h, "Oops! %s\n", why);
            else sayf(h, "Oops! I couldn't save %s.\n", name);
            free(src);
        }
    } else if (word_is(line, "DIR", &rest) || word_is(line, "FILES", &rest)) {
        char drive[32];
        if (!file_word(rest, drive, sizeof drive)) drive[0] = 0;
        if (h->dir) h->dir(h, drive);
        else say(h, "Oops! There's no disk.\n");
    } else if (word_is(line, "EDIT", &rest)) {
        say(h, "The full-screen editor isn't built yet. Type numbered lines to change the program.\n");
    } else if (word_is(line, "RENUM", &rest) || word_is(line, "CONT", &rest)) {
        say(h, "Oops! That command isn't built yet.\n");
    } else {
        run_immediate(r, line);
    }
    say(h, "READY.\n");
    return true;
}

int nb_repl_run_source(NbRepl *r, const char *src, size_t len) {
    nb_program_set_source(r->prog, src, len);
    r->dirty = true;
    return run_program(r);
}
