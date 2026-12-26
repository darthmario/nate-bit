/*
 * Nate-bit BASIC - virtual machine
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A stack machine. All state is in NbVM so several programs can run side by
 * side later (for example one per GUI window). Game statements turn into
 * single calls to the platform's video and sound hooks.
 */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nb_internal.h"

#define STACK_SIZE 256
#define MAX_FRAMES 200
#define MAX_GOSUB 256
#define MAX_ARRAY_ELEMS (1 << 22)
#define ZONE_WIDTH 10

typedef struct {
    uint8_t type;
    int nd;
    int dims[4];
    int count;
    NbValue *v;
} NbArray;

typedef char Name[NB_MAXNAME + 2];

typedef struct {
    uint32_t ret;
    int base;
    int gp;
} Frame;

struct NbVM {
    NbHal *hal;
    NbValue *g;
    int ng;
    NbArray **arr;
    int na;
    Name *gn; /* names of the variables, to keep them across lines */
    Name *an;
    NbValue stack[STACK_SIZE];
    int sp;
    NbValue *loc;
    int lsp, lcap;
    Frame frames[MAX_FRAMES];
    int fp;
    struct {
        uint32_t ret;
        int fp;
    } gosub[MAX_GOSUB];
    int gp;
    int data_ptr;
    NbValue in[32];
    int nin;
    int col;
    uint32_t rng;
    uint32_t t0;
    NbStr *empty;
    /* during a run */
    const NbCode *code;
    NbError *err;
    uint32_t op_pc;
};

/* ------------------------------------------------------------------ */
/* setup                                                               */
/* ------------------------------------------------------------------ */

NbVM *nb_vm_new(NbHal *hal) {
    NbVM *vm = calloc(1, sizeof *vm);
    if (!vm) abort();
    vm->hal = hal;
    vm->empty = nb_str_new("", 0);
    vm->rng = hal->millis ? hal->millis(hal) * 2654435761u + 1 : 12345;
    if (!vm->rng) vm->rng = 1;
    vm->t0 = hal->millis ? hal->millis(hal) : 0;
    return vm;
}

static void free_array(NbArray *a) {
    if (!a) return;
    for (int i = 0; i < a->count; i++) nb_release(a->v[i]);
    free(a->v);
    free(a);
}

void nb_vm_clear(NbVM *vm) {
    for (int i = 0; i < vm->ng; i++) nb_release(vm->g[i]);
    free(vm->g);
    vm->g = NULL;
    vm->ng = 0;
    for (int i = 0; i < vm->na; i++) free_array(vm->arr[i]);
    free(vm->arr);
    vm->arr = NULL;
    vm->na = 0;
    free(vm->gn);
    vm->gn = NULL;
    free(vm->an);
    vm->an = NULL;
}

static void reset_stacks(NbVM *vm) {
    for (int i = 0; i < vm->sp; i++) nb_release(vm->stack[i]);
    vm->sp = 0;
    for (int i = 0; i < vm->lsp; i++) nb_release(vm->loc[i]);
    vm->lsp = 0;
    vm->fp = 0;
    vm->gp = 0;
    for (int i = 0; i < vm->nin; i++) nb_release(vm->in[i]);
    vm->nin = 0;
}

void nb_vm_free(NbVM *vm) {
    if (!vm) return;
    reset_stacks(vm);
    nb_vm_clear(vm);
    free(vm->loc);
    nb_str_release(vm->empty);
    free(vm);
}

static NbValue empty_of(NbVM *vm, char type) {
    if (type == 's') {
        nb_str_retain(vm->empty);
        return nb_strv(vm->empty);
    }
    return nb_int(0);
}

/* Lay out variable storage the way this code expects, carrying values
 * over by name. Immediate-mode lines are compiled one at a time, so the
 * same variable can land in a different slot each time. */
static void fit_vars(NbVM *vm, const NbCode *code) {
    int cg = code->nglobals, ca = code->narrays;
    /* the code's variables first, in its order; then any others the VM
     * already had, so they survive until a later line uses them again */
    int maxg = cg + vm->ng, maxa = ca + vm->na;
    NbValue *g = malloc((size_t)(maxg ? maxg : 1) * sizeof(NbValue));
    Name *gn = malloc((size_t)(maxg ? maxg : 1) * sizeof(Name));
    NbArray **arr = calloc((size_t)(maxa ? maxa : 1), sizeof(NbArray *));
    Name *an = malloc((size_t)(maxa ? maxa : 1) * sizeof(Name));
    if (!g || !arr || !gn || !an) abort();
    bool *gused = calloc((size_t)(vm->ng ? vm->ng : 1), 1);
    bool *aused = calloc((size_t)(vm->na ? vm->na : 1), 1);
    if (!gused || !aused) abort();
    int ng = 0, na = 0;
    for (int i = 0; i < cg; i++, ng++) {
        memcpy(gn[i], code->gnames[i], sizeof(Name));
        int j = 0;
        while (j < vm->ng && (gused[j] || strcmp(vm->gn[j], gn[i]) != 0)) j++;
        if (j < vm->ng && gn[i][0] != 1) {
            g[i] = vm->g[j];
            gused[j] = true;
        } else {
            g[i] = empty_of(vm, code->gtypes[i]);
        }
    }
    for (int j = 0; j < vm->ng; j++) {
        if (gused[j]) continue;
        if (vm->gn[j][0] == 1) {
            nb_release(vm->g[j]);
            continue;
        }
        g[ng] = vm->g[j];
        memcpy(gn[ng], vm->gn[j], sizeof(Name));
        ng++;
    }
    for (int i = 0; i < ca; i++, na++) {
        memcpy(an[i], code->anames[i], sizeof(Name));
        for (int j = 0; j < vm->na; j++)
            if (!aused[j] && strcmp(vm->an[j], an[i]) == 0) {
                arr[i] = vm->arr[j];
                aused[j] = true;
                break;
            }
    }
    for (int j = 0; j < vm->na; j++) {
        if (aused[j]) continue;
        if (!vm->arr[j]) continue;
        arr[na] = vm->arr[j];
        memcpy(an[na], vm->an[j], sizeof(Name));
        na++;
    }
    free(gused);
    free(aused);
    free(vm->g);
    free(vm->gn);
    free(vm->arr);
    free(vm->an);
    vm->g = g;
    vm->ng = ng;
    vm->gn = gn;
    vm->arr = arr;
    vm->na = na;
    vm->an = an;
}

/* ------------------------------------------------------------------ */
/* output                                                              */
/* ------------------------------------------------------------------ */

static void out(NbVM *vm, const char *s, size_t n) {
    vm->hal->write(vm->hal, s, n);
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n' || s[i] == '\r') vm->col = 0;
        else vm->col++;
    }
}

static void out_spaces(NbVM *vm, int n) {
    static const char sp[] = "                                ";
    while (n > 0) {
        int k = n > 32 ? 32 : n;
        out(vm, sp, (size_t)k);
        n -= k;
    }
}

/* ------------------------------------------------------------------ */
/* errors                                                              */
/* ------------------------------------------------------------------ */

static void rt_error(NbVM *vm, const char *hint, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(vm->err->msg, sizeof vm->err->msg, fmt, ap);
    va_end(ap);
    snprintf(vm->err->hint, sizeof vm->err->hint, "%s", hint ? hint : "");
    vm->err->ok = false;
    vm->err->line = nb_code_line_for_pc(vm->code, vm->op_pc);
}

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool to_i32(double d, int32_t *out) {
    if (!(d >= -2147483648.0 && d <= 2147483647.0)) return false;
    *out = (int32_t)d;
    return true;
}

static uint32_t rnd_next(NbVM *vm) {
    uint32_t x = vm->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    vm->rng = x;
    return x;
}

static NbStr *substr(NbStr *s, int from, int len) {
    if (from < 0) from = 0;
    if (from > (int)s->len) from = (int)s->len;
    if (len < 0) len = 0;
    if (from + len > (int)s->len) len = (int)s->len - from;
    return nb_str_new(s->data + from, (size_t)len);
}

static const char *aname(NbVM *vm, int a) { return vm->code->anames[a]; }

static NbArray *make_array(NbVM *vm, int a, int nd, const int32_t *ub) {
    NbArray *arr = calloc(1, sizeof *arr);
    if (!arr) abort();
    arr->type = (uint8_t)vm->code->atypes[a];
    arr->nd = nd;
    long count = 1;
    for (int i = 0; i < nd; i++) {
        if (ub[i] < 0) {
            free(arr);
            rt_error(vm, NULL, "An array can't have a negative size");
            return NULL;
        }
        arr->dims[i] = ub[i] + 1;
        count *= arr->dims[i];
        if (count > MAX_ARRAY_ELEMS) {
            free(arr);
            rt_error(vm, NULL, "The array %s() is too big", aname(vm, a));
            return NULL;
        }
    }
    arr->count = (int)count;
    arr->v = malloc((size_t)count * sizeof(NbValue));
    if (!arr->v) {
        free(arr);
        rt_error(vm, NULL, "There isn't enough memory for %s()", aname(vm, a));
        return NULL;
    }
    for (long i = 0; i < count; i++) arr->v[i] = empty_of(vm, (char)arr->type);
    return arr;
}

/* pop nd indices and return the element pointer, or NULL on error */
static NbValue *array_elem(NbVM *vm, int a, int nd, NbValue *idx) {
    NbArray *arr = vm->arr[a];
    if (!arr) {
        /* used without DIM: classic BASIC gives it 0 to 10 */
        int32_t ub[4] = {10, 10, 10, 10};
        arr = vm->arr[a] = make_array(vm, a, nd, ub);
        if (!arr) return NULL;
    }
    if (arr->nd != nd) {
        rt_error(vm, NULL, "%s() has %d dimension%s, but %d %s given", aname(vm, a), arr->nd,
                 arr->nd == 1 ? "" : "s", nd, nd == 1 ? "was" : "were");
        return NULL;
    }
    long off = 0;
    for (int i = 0; i < nd; i++) {
        int32_t k;
        if (!to_i32(nb_tod(idx[i]), &k) || k < 0 || k >= arr->dims[i]) {
            char b[32];
            nb_fmt_num(idx[i], b, sizeof b);
            rt_error(vm, NULL, "Position %s is outside %s()", b, aname(vm, a));
            snprintf(vm->err->hint, sizeof vm->err->hint, "It goes from 0 to %d.",
                     arr->dims[i] - 1);
            return NULL;
        }
        off = off * arr->dims[i] + k;
    }
    return &arr->v[off];
}

static void print_value(NbVM *vm, NbValue v) {
    if (v.t == NB_STRV) {
        out(vm, v.u.s->data, v.u.s->len);
        return;
    }
    char b[40];
    int n;
    /* classic BASIC: a space where the sign would go, and one after */
    if (nb_tod(v) >= 0) {
        b[0] = ' ';
        n = 1 + nb_fmt_num(v, b + 1, sizeof b - 1);
    } else {
        n = nb_fmt_num(v, b, sizeof b);
    }
    b[n++] = ' ';
    out(vm, b, (size_t)n);
}

/* ------------------------------------------------------------------ */
/* INPUT                                                               */
/* ------------------------------------------------------------------ */

static bool split_fields(const char *line, int want, const char *types, NbValue *outv, int *have,
                         bool whole) {
    const char *p = line;
    while (*have < want) {
        if (whole) {
            outv[(*have)++] = nb_strv(nb_str_cstr(line));
            return true;
        }
        while (*p == ' ' || *p == '\t') p++;
        char buf[256];
        int len = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && len < 255) buf[len++] = *p++;
            if (*p == '"') p++;
            while (*p && *p != ',') p++;
        } else {
            while (*p && *p != ',' && len < 255) buf[len++] = *p++;
            while (len && (buf[len - 1] == ' ' || buf[len - 1] == '\t')) len--;
        }
        buf[len] = 0;
        char ty = types[*have];
        if (ty == 's') {
            outv[*have] = nb_strv(nb_str_new(buf, (size_t)len));
        } else {
            bool ok;
            const char *e;
            double d = nb_parse_num(buf, &e, &ok);
            while (*e == ' ') e++;
            if (len == 0) {
                ok = true;
                d = 0;
                e = buf + len;
            }
            if (!ok || *e) return false;
            outv[*have] = nb_num(d);
        }
        (*have)++;
        if (*p == ',') p++;
        else break;
    }
    return true;
}

static bool do_input(NbVM *vm, int flags, int n, const char *types) {
    NbStr *prompt = NULL;
    if (flags & 1) prompt = vm->stack[--vm->sp].u.s;
    for (int i = 0; i < vm->nin; i++) nb_release(vm->in[i]);
    vm->nin = 0;
    bool ok = false;
    for (;;) {
        if (prompt) out(vm, prompt->data, prompt->len);
        if (!(flags & 2) && !(flags & 4)) out(vm, "? ", 2);
        int have = 0;
        char line[512];
        bool redo = false;
        while (have < n) {
            if (have > 0) out(vm, "?? ", 3);
            if (!vm->hal->read_line(vm->hal, line, sizeof line)) {
                for (int i = 0; i < have; i++) nb_release(vm->in[i]);
                rt_error(vm, NULL, "There's no more input to read");
                goto done;
            }
            vm->col = 0;
            if (vm->hal->break_requested && vm->hal->break_requested(vm->hal)) {
                for (int i = 0; i < have; i++) nb_release(vm->in[i]);
                vm->err->ok = false;
                vm->err->msg[0] = 0;
                goto done;
            }
            int before = have;
            if (!split_fields(line, n, types, vm->in, &have, (flags & 4) != 0)) {
                for (int i = 0; i < have; i++) nb_release(vm->in[i]);
                (void)before;
                out(vm, "Oops! That's not a number. Try again.\n", 38);
                redo = true;
                break;
            }
        }
        if (redo) continue;
        vm->nin = n;
        ok = true;
        break;
    }
done:
    if (prompt) nb_str_release(prompt);
    return ok;
}

/* ------------------------------------------------------------------ */
/* built-in functions                                                  */
/* ------------------------------------------------------------------ */

static bool builtin(NbVM *vm, int id, NbValue *a, int argc, NbValue *res) {
    NbHal *h = vm->hal;
    double x = argc > 0 && a[0].t != NB_STRV ? nb_tod(a[0]) : 0;
    char b[64];
    switch (id) {
    case BI_ABS: *res = nb_num(fabs(x)); return true;
    case BI_INT: *res = nb_num(floor(x)); return true;
    case BI_FIX: *res = nb_num(trunc(x)); return true;
    case BI_SGN: *res = nb_int(x > 0 ? 1 : x < 0 ? -1 : 0); return true;
    case BI_SQR:
        if (x < 0) {
            rt_error(vm, NULL, "SQR can't take the square root of a negative number");
            return false;
        }
        *res = nb_num(sqrtf((float)x));
        return true;
    case BI_SIN: *res = nb_num(sinf((float)x)); return true;
    case BI_COS: *res = nb_num(cosf((float)x)); return true;
    case BI_TAN: *res = nb_num(tanf((float)x)); return true;
    case BI_ATN: *res = nb_num(atanf((float)x)); return true;
    case BI_LOG:
        if (x <= 0) {
            rt_error(vm, NULL, "LOG needs a number bigger than 0");
            return false;
        }
        *res = nb_num(logf((float)x));
        return true;
    case BI_EXP: *res = nb_num(expf((float)x)); return true;
    case BI_RND:
        if (argc == 1 && x < 0) {
            vm->rng = (uint32_t)(int32_t)x * 2654435761u + 1;
            if (!vm->rng) vm->rng = 1;
        }
        if (argc == 1 && x > 1) {
            /* RND(6) rolls a die: a whole number from 1 to 6 */
            *res = nb_int((int32_t)(rnd_next(vm) % (uint32_t)x) + 1);
        } else {
            NbValue v;
            v.t = NB_FLT;
            v.u.f = (float)(rnd_next(vm) >> 8) / 16777216.0f;
            *res = v;
        }
        return true;
    case BI_MIN: *res = nb_tod(a[0]) < nb_tod(a[1]) ? a[0] : a[1]; return true;
    case BI_MAX: *res = nb_tod(a[0]) > nb_tod(a[1]) ? a[0] : a[1]; return true;
    case BI_LEFT:
    case BI_RIGHT: {
        double n = nb_tod(a[1]);
        if (n < 0) {
            rt_error(vm, NULL, "%s can't take a negative number of letters",
                     id == BI_LEFT ? "LEFT$" : "RIGHT$");
            return false;
        }
        int k = n > a[0].u.s->len ? (int)a[0].u.s->len : (int)n;
        *res = nb_strv(substr(a[0].u.s, id == BI_LEFT ? 0 : (int)a[0].u.s->len - k, k));
        return true;
    }
    case BI_MID: {
        double st = nb_tod(a[1]);
        double len = argc > 2 ? nb_tod(a[2]) : 1e9;
        if (st < 1 || len < 0) {
            rt_error(vm, "MID$ counts letters from 1.", "MID$ got a position it can't use");
            return false;
        }
        *res = nb_strv(substr(a[0].u.s, (int)st - 1, len > 1e8 ? 100000000 : (int)len));
        return true;
    }
    case BI_LEN: *res = nb_int((int32_t)a[0].u.s->len); return true;
    case BI_STR: {
        int n;
        if (x >= 0) {
            b[0] = ' ';
            n = 1 + nb_fmt_num(a[0], b + 1, sizeof b - 1);
        } else {
            n = nb_fmt_num(a[0], b, sizeof b);
        }
        *res = nb_strv(nb_str_new(b, (size_t)n));
        return true;
    }
    case BI_VAL: {
        bool ok;
        double d = nb_parse_num(a[0].u.s->data, NULL, &ok);
        *res = ok ? nb_num(d) : nb_int(0);
        return true;
    }
    case BI_CHR:
        if (x < 0 || x > 255) {
            rt_error(vm, NULL, "CHR$ needs a number from 0 to 255");
            return false;
        }
        b[0] = (char)(int)x;
        *res = nb_strv(nb_str_new(b, 1));
        return true;
    case BI_ASC:
        if (a[0].u.s->len == 0) {
            rt_error(vm, NULL, "ASC needs some text, but this text is empty");
            return false;
        }
        *res = nb_int((unsigned char)a[0].u.s->data[0]);
        return true;
    case BI_INSTR: {
        int start = 1;
        NbStr *hay, *needle;
        if (argc == 3) {
            start = (int)nb_tod(a[0]);
            hay = a[1].u.s;
            needle = a[2].u.s;
        } else {
            hay = a[0].u.s;
            needle = a[1].u.s;
        }
        if (start < 1) {
            rt_error(vm, NULL, "INSTR counts letters from 1");
            return false;
        }
        int found = 0;
        if ((uint32_t)start <= hay->len + 1) {
            if (needle->len == 0) found = start;
            else {
                const char *p = strstr(hay->data + start - 1, needle->data);
                found = p ? (int)(p - hay->data) + 1 : 0;
            }
        }
        *res = nb_int(found);
        return true;
    }
    case BI_UCASE:
    case BI_LCASE: {
        NbStr *s = nb_str_new(a[0].u.s->data, a[0].u.s->len);
        for (uint32_t i = 0; i < s->len; i++)
            s->data[i] = (char)(id == BI_UCASE ? toupper((unsigned char)s->data[i])
                                               : tolower((unsigned char)s->data[i]));
        *res = nb_strv(s);
        return true;
    }
    case BI_SPACE:
    case BI_STRING: {
        int n = (int)x;
        if (n < 0 || n > 65535) {
            rt_error(vm, NULL, "%s needs a count from 0 to 65535", id == BI_SPACE ? "SPACE$" : "STRING$");
            return false;
        }
        char ch = ' ';
        if (id == BI_STRING) {
            if (a[1].u.s->len == 0) {
                rt_error(vm, NULL, "STRING$ needs a letter to repeat");
                return false;
            }
            ch = a[1].u.s->data[0];
        }
        NbStr *s = nb_str_new(NULL, (size_t)n);
        memset(s->data, ch, (size_t)n);
        *res = nb_strv(s);
        return true;
    }
    case BI_LTRIM:
    case BI_RTRIM:
    case BI_TRIM: {
        NbStr *s = a[0].u.s;
        int from = 0, to = (int)s->len;
        if (id != BI_RTRIM)
            while (from < to && s->data[from] == ' ') from++;
        if (id != BI_LTRIM)
            while (to > from && s->data[to - 1] == ' ') to--;
        *res = nb_strv(substr(s, from, to - from));
        return true;
    }
    case BI_HEX: {
        int32_t v;
        if (!to_i32(x, &v)) {
            rt_error(vm, NULL, "HEX$ got a number that's too big");
            return false;
        }
        int n = snprintf(b, sizeof b, "%lX", (unsigned long)(uint32_t)v);
        *res = nb_strv(nb_str_new(b, (size_t)n));
        return true;
    }
    case BI_TIMER: {
        uint32_t ms = h->millis ? h->millis(h) - vm->t0 : 0;
        NbValue v;
        v.t = NB_FLT;
        v.u.f = (float)ms / 1000.0f;
        *res = nb_num(v.u.f);
        return true;
    }
    case BI_INKEY: {
        int k = h->inkey ? h->inkey(h) : -1;
        if (k < 0) {
            *res = empty_of(vm, 's');
        } else {
            b[0] = (char)k;
            *res = nb_strv(nb_str_new(b, 1));
        }
        return true;
    }
    case BI_JOY: *res = nb_int(h->input ? h->input(h, NB_I_JOY, (int32_t)x) : 0); return true;
    case BI_BUTTON: *res = nb_int(h->input ? h->input(h, NB_I_BUTTON, (int32_t)x) : 0); return true;
    case BI_KEY: *res = nb_int(h->input ? h->input(h, NB_I_KEY, (int32_t)x) : 0); return true;
    case BI_SPRITEX:
    case BI_SPRITEY:
    case BI_HIT:
    case BI_POINT: {
        int32_t args[2];
        for (int i = 0; i < argc; i++) args[i] = (int32_t)nb_tod(a[i]);
        int q = id == BI_SPRITEX ? NB_Q_SPRITEX
                : id == BI_SPRITEY ? NB_Q_SPRITEY
                : id == BI_HIT     ? NB_Q_HIT
                                   : NB_Q_POINT;
        *res = nb_int(h->video_query ? h->video_query(h, q, args, argc) : 0);
        return true;
    }
    }
    rt_error(vm, NULL, "Unknown function");
    return false;
}

/* ------------------------------------------------------------------ */
/* simple statements                                                   */
/* ------------------------------------------------------------------ */

static bool wait_frames(NbVM *vm, int frames) {
    NbHal *h = vm->hal;
    while (frames-- > 0) {
        if (h->wait_frames) h->wait_frames(h, 1);
        if (h->break_requested && h->break_requested(h)) return false;
    }
    return true;
}

/* returns 0 ok, 1 error, 2 break */
static int statement(NbVM *vm, int id, NbValue *a, int argc) {
    NbHal *h = vm->hal;
    int32_t ia[8] = {0};
    if (id != ST_PLAY)
        for (int i = 0; i < argc && i < 8; i++) {
            double d = nb_tod(a[i]);
            if (!to_i32(d, &ia[i])) {
                rt_error(vm, NULL, "That number is too big");
                return 1;
            }
        }
    switch (id) {
    case ST_CLS:
        if (h->video) h->video(h, NB_V_CLS, ia, 0);
        vm->col = 0;
        return 0;
    case ST_LOCATE:
        if (h->video) h->video(h, NB_V_LOCATE, ia, 2);
        vm->col = ia[1] > 0 ? ia[1] - 1 : 0;
        return 0;
    case ST_COLOR:
    case ST_PLOT:
    case ST_DRAWLINE:
    case ST_BOX:
    case ST_CIRCLE:
    case ST_PALETTE: {
        int cmd = id == ST_COLOR      ? NB_V_COLOR
                  : id == ST_PLOT     ? NB_V_PLOT
                  : id == ST_DRAWLINE ? NB_V_LINE
                  : id == ST_BOX      ? NB_V_BOX
                  : id == ST_CIRCLE   ? NB_V_CIRCLE
                                      : NB_V_PALETTE;
        if (id == ST_PALETTE && (ia[0] < 0 || ia[0] > 255)) {
            rt_error(vm, NULL, "PALETTE colours go from 0 to 255");
            return 1;
        }
        if (h->video) h->video(h, cmd, ia, argc);
        return 0;
    }
    case ST_SPRITE:
    case ST_SPRITESHOW:
    case ST_SPRITEHIDE:
    case ST_SPRITEMOVE: {
        if (ia[0] < 1 || ia[0] > 64) {
            rt_error(vm, NULL, "Sprites are numbered from 1 to 64");
            return 1;
        }
        if (id == ST_SPRITE && argc == 4 && (ia[3] < 1 || ia[3] >= NB_IMG_COUNT)) {
            rt_error(vm, "Try CAT, DOG, STAR, HEART or BALL.", "There's no sprite picture %ld",
                     (long)ia[3]);
            return 1;
        }
        if (!h->video) return 0;
        if (id == ST_SPRITE) h->video(h, NB_V_SPRITE, ia, argc);
        else if (id == ST_SPRITEMOVE) h->video(h, NB_V_SPRITE_MOVE, ia, 3);
        else {
            ia[1] = id == ST_SPRITESHOW;
            h->video(h, NB_V_SPRITE_SHOW, ia, 2);
        }
        return 0;
    }
    case ST_SFX:
        if (ia[0] < 1 || ia[0] >= NB_SFX_COUNT) {
            rt_error(vm, "Try BOING, JUMP, COIN, ZAP or CRASH.", "There's no sound %ld", (long)ia[0]);
            return 1;
        }
        if (h->sound) h->sound(h, NB_S_SFX, ia, 1, NULL, 0);
        return 0;
    case ST_SOUND:
        if (h->sound) h->sound(h, NB_S_SOUND, ia, 2, NULL, 0);
        return 0;
    case ST_BEEP:
        ia[0] = 880;
        ia[1] = 6;
        if (h->sound) h->sound(h, NB_S_SOUND, ia, 2, NULL, 0);
        return 0;
    case ST_PLAY: {
        const char *strs[4];
        for (int i = 0; i < argc; i++) strs[i] = a[i].u.s->data;
        if (h->sound) h->sound(h, NB_S_PLAY, NULL, 0, strs, argc);
        return 0;
    }
    case ST_VOLUME:
        if (h->sound) h->sound(h, NB_S_VOLUME, ia, 1, NULL, 0);
        return 0;
    case ST_STOPMUSIC:
        if (h->sound) h->sound(h, NB_S_STOP, ia, 0, NULL, 0);
        return 0;
    case ST_LIGHTS:
        if (ia[0] < 0 || ia[0] > 255) {
            rt_error(vm, "LIGHTS 255 turns all eight on.", "LIGHTS goes from 0 to 255");
            return 1;
        }
        if (h->lights) h->lights(h, (uint8_t)ia[0]);
        return 0;
    case ST_WAIT: {
        double s = nb_tod(a[0]);
        if (s < 0) s = 0;
        return wait_frames(vm, (int)(s * 60 + 0.5)) ? 0 : 2;
    }
    case ST_FRAME: return wait_frames(vm, 1) ? 0 : 2;
    case ST_RANDOMIZE:
        vm->rng = argc ? (uint32_t)ia[0] * 2654435761u + 1 : (h->millis ? h->millis(h) : 1) * 2654435761u + 1;
        if (!vm->rng) vm->rng = 1;
        return 0;
    }
    rt_error(vm, NULL, "Unknown statement");
    return 1;
}

/* ------------------------------------------------------------------ */
/* the interpreter loop                                                */
/* ------------------------------------------------------------------ */

#define PUSH(v)                                                                      \
    do {                                                                             \
        if (vm->sp >= STACK_SIZE) {                                                  \
            rt_error(vm, NULL, "This calculation is too complicated");               \
            goto fail;                                                               \
        }                                                                            \
        vm->stack[vm->sp++] = (v);                                                   \
    } while (0)
#define POP() (vm->stack[--vm->sp])
#define TOP (vm->stack[vm->sp - 1])
#define ERR(...)                       \
    do {                               \
        rt_error(vm, __VA_ARGS__);     \
        goto fail;                     \
    } while (0)

static int execute(NbVM *vm, const NbCode *code, uint32_t pc, NbError *err) {
    const uint8_t *bc = code->bc;
    vm->code = code;
    vm->err = err;
    memset(err, 0, sizeof *err);
    err->ok = true;
    err->line = -1;
    fit_vars(vm, code);
    reset_stacks(vm);
    unsigned budget = 4096;
    int result = NB_RUN_END;

    for (;;) {
        if (--budget == 0) {
            budget = 4096;
            if (vm->hal->break_requested && vm->hal->break_requested(vm->hal)) {
                vm->op_pc = pc;
                result = NB_RUN_BREAK;
                break;
            }
        }
        vm->op_pc = pc;
        uint8_t op = bc[pc++];
        switch (op) {
        case OP_END: goto finish;
        case OP_STOP: result = NB_RUN_STOP; goto finish;
        case OP_NOP: break;
        case OP_PUSHI:
            PUSH(nb_int((int32_t)rd32(bc + pc)));
            pc += 4;
            break;
        case OP_PUSHF: {
            uint32_t u = rd32(bc + pc);
            NbValue v;
            v.t = NB_FLT;
            memcpy(&v.u.f, &u, 4);
            pc += 4;
            PUSH(v);
            break;
        }
        case OP_PUSHS: {
            NbStr *s = code->strs[rd16(bc + pc)];
            pc += 2;
            nb_str_retain(s);
            PUSH(nb_strv(s));
            break;
        }
        case OP_POP: nb_release(POP()); break;
        case OP_LOADG: {
            NbValue v = vm->g[rd16(bc + pc)];
            pc += 2;
            nb_retain(v);
            PUSH(v);
            break;
        }
        case OP_STOREG: {
            NbValue *slot = &vm->g[rd16(bc + pc)];
            pc += 2;
            nb_release(*slot);
            *slot = POP();
            break;
        }
        case OP_LOADL: {
            NbValue v = vm->loc[vm->frames[vm->fp - 1].base + (int)rd16(bc + pc)];
            pc += 2;
            nb_retain(v);
            PUSH(v);
            break;
        }
        case OP_STOREL: {
            NbValue *slot = &vm->loc[vm->frames[vm->fp - 1].base + (int)rd16(bc + pc)];
            pc += 2;
            nb_release(*slot);
            *slot = POP();
            break;
        }
        case OP_TOINT: {
            NbValue *v = &TOP;
            if (v->t == NB_FLT) {
                int32_t i;
                if (!to_i32(trunc(v->u.f), &i)) ERR("Use a name without % for big numbers.", "That number is too big for a %% variable");
                *v = nb_int(i);
            }
            break;
        }
        case OP_ALOAD:
        case OP_ASTORE: {
            int a = (int)rd16(bc + pc);
            int nd = bc[pc + 2];
            pc += 3;
            NbValue val;
            if (op == OP_ASTORE) val = POP();
            NbValue *e = array_elem(vm, a, nd, &vm->stack[vm->sp - nd]);
            vm->sp -= nd; /* indices are numbers: nothing to release */
            if (!e) {
                if (op == OP_ASTORE) nb_release(val);
                goto fail;
            }
            if (op == OP_ALOAD) {
                nb_retain(*e);
                PUSH(*e);
            } else {
                nb_release(*e);
                *e = val;
            }
            break;
        }
        case OP_DIM: {
            int a = (int)rd16(bc + pc);
            int nd = bc[pc + 2];
            pc += 3;
            int32_t ub[4];
            for (int i = 0; i < nd; i++) {
                if (!to_i32(nb_tod(vm->stack[vm->sp - nd + i]), &ub[i]))
                    ERR(NULL, "The array %s() is too big", aname(vm, a));
            }
            vm->sp -= nd;
            if (vm->arr[a])
                ERR("Each array can only be DIMmed once.", "%s() already has a size", aname(vm, a));
            vm->arr[a] = make_array(vm, a, nd, ub);
            if (!vm->arr[a]) goto fail;
            break;
        }
        case OP_ADD:
        case OP_SUB:
        case OP_MUL: {
            NbValue b = POP(), a = TOP;
            if (a.t == NB_INT && b.t == NB_INT) {
                int64_t r = op == OP_ADD   ? (int64_t)a.u.i + b.u.i
                            : op == OP_SUB ? (int64_t)a.u.i - b.u.i
                                           : (int64_t)a.u.i * b.u.i;
                TOP = r >= INT32_MIN && r <= INT32_MAX ? nb_int((int32_t)r) : nb_num((double)r);
            } else {
                float x = (float)nb_tod(a), y = (float)nb_tod(b);
                TOP = nb_num(op == OP_ADD ? x + y : op == OP_SUB ? x - y : x * y);
            }
            break;
        }
        case OP_DIV: {
            NbValue b = POP();
            double y = nb_tod(b);
            if (y == 0) ERR("You can't divide by 0.", "Division by zero");
            TOP = nb_num((float)nb_tod(TOP) / (float)y);
            break;
        }
        case OP_IDIV:
        case OP_MOD: {
            NbValue b = POP();
            int32_t x, y;
            if (!to_i32(trunc(nb_tod(TOP)), &x) || !to_i32(trunc(nb_tod(b)), &y))
                ERR(NULL, "That number is too big for %s", op == OP_MOD ? "MOD" : "\\");
            if (y == 0) ERR("You can't divide by 0.", "Division by zero");
            if (y == -1) TOP = op == OP_MOD ? nb_int(0) : nb_num(-(double)x);
            else TOP = nb_int(op == OP_MOD ? x % y : x / y);
            break;
        }
        case OP_POW: {
            NbValue b = POP();
            double r = pow(nb_tod(TOP), nb_tod(b));
            if (isnan(r)) ERR(NULL, "I can't work out that power");
            TOP = nb_num((float)r);
            break;
        }
        case OP_NEG:
            if (TOP.t == NB_INT && TOP.u.i != INT32_MIN) TOP.u.i = -TOP.u.i;
            else TOP = nb_num(-nb_tod(TOP));
            break;
        case OP_CONCAT: {
            NbValue b = POP(), a = TOP;
            NbStr *s = nb_str_new(NULL, a.u.s->len + b.u.s->len);
            memcpy(s->data, a.u.s->data, a.u.s->len);
            memcpy(s->data + a.u.s->len, b.u.s->data, b.u.s->len);
            nb_release(a);
            nb_release(b);
            TOP = nb_strv(s);
            break;
        }
        case OP_EQ:
        case OP_NE:
        case OP_LT:
        case OP_GT:
        case OP_LE:
        case OP_GE: {
            NbValue b = POP(), a = TOP;
            int cmp;
            if (a.t == NB_STRV) {
                cmp = strcmp(a.u.s->data, b.u.s->data);
                nb_release(a);
                nb_release(b);
            } else {
                double x = nb_tod(a), y = nb_tod(b);
                cmp = x < y ? -1 : x > y ? 1 : 0;
            }
            bool r = op == OP_EQ   ? cmp == 0
                     : op == OP_NE ? cmp != 0
                     : op == OP_LT ? cmp < 0
                     : op == OP_GT ? cmp > 0
                     : op == OP_LE ? cmp <= 0
                                   : cmp >= 0;
            TOP = nb_int(r ? -1 : 0);
            break;
        }
        case OP_AND:
        case OP_OR:
        case OP_XOR: {
            NbValue b = POP();
            int32_t x, y;
            if (!to_i32(trunc(nb_tod(TOP)), &x) || !to_i32(trunc(nb_tod(b)), &y))
                ERR(NULL, "That number is too big for AND, OR or XOR");
            TOP = nb_int(op == OP_AND ? (x & y) : op == OP_OR ? (x | y) : (x ^ y));
            break;
        }
        case OP_NOT: {
            int32_t x;
            if (!to_i32(trunc(nb_tod(TOP)), &x)) ERR(NULL, "That number is too big for NOT");
            TOP = nb_int(~x);
            break;
        }
        case OP_JMP: pc = rd32(bc + pc); break;
        case OP_JZ:
        case OP_JNZ: {
            NbValue v = POP();
            bool zero = nb_tod(v) == 0;
            if (zero == (op == OP_JZ)) pc = rd32(bc + pc);
            else pc += 4;
            break;
        }
        case OP_FORTEST: {
            double step = nb_tod(POP()), lim = nb_tod(POP()), v = nb_tod(TOP);
            TOP = nb_int((step >= 0 ? v <= lim : v >= lim) ? -1 : 0);
            break;
        }
        case OP_GOSUB:
            if (vm->gp >= MAX_GOSUB) ERR("Is a GOSUB missing its RETURN?", "Too many GOSUBs inside each other");
            vm->gosub[vm->gp].ret = pc + 4;
            vm->gosub[vm->gp].fp = vm->fp;
            vm->gp++;
            pc = rd32(bc + pc);
            break;
        case OP_RETURN:
            if (vm->gp == 0 || vm->gosub[vm->gp - 1].fp != vm->fp)
                ERR("RETURN goes back to where a GOSUB came from.", "RETURN without GOSUB");
            pc = vm->gosub[--vm->gp].ret;
            break;
        case OP_ON: {
            bool gosub = bc[pc];
            int n = bc[pc + 1];
            uint32_t table = pc + 2;
            uint32_t after = table + 4u * (uint32_t)n;
            int32_t k;
            if (!to_i32(trunc(nb_tod(POP())), &k)) k = 0;
            if (k >= 1 && k <= n) {
                if (gosub) {
                    if (vm->gp >= MAX_GOSUB) ERR(NULL, "Too many GOSUBs inside each other");
                    vm->gosub[vm->gp].ret = after;
                    vm->gosub[vm->gp].fp = vm->fp;
                    vm->gp++;
                }
                pc = rd32(bc + table + 4u * (uint32_t)(k - 1));
            } else {
                pc = after;
            }
            break;
        }
        case OP_CALL: {
            uint32_t addr = rd32(bc + pc);
            int argc = bc[pc + 4];
            pc += 5;
            if (vm->fp >= MAX_FRAMES)
                ERR("Is a SUB calling itself forever?", "Too many SUBs calling each other");
            if (vm->lsp + argc + 256 > vm->lcap) {
                vm->lcap = (vm->lsp + argc + 256) * 2;
                vm->loc = realloc(vm->loc, (size_t)vm->lcap * sizeof(NbValue));
                if (!vm->loc) abort();
            }
            Frame *f = &vm->frames[vm->fp++];
            f->ret = pc;
            f->base = vm->lsp;
            f->gp = vm->gp;
            memcpy(&vm->loc[vm->lsp], &vm->stack[vm->sp - argc], (size_t)argc * sizeof(NbValue));
            vm->sp -= argc;
            vm->lsp += argc;
            pc = addr;
            break;
        }
        case OP_ENTER: {
            int n = (int)rd16(bc + pc);
            pc += 2;
            Frame *f = &vm->frames[vm->fp - 1];
            if (f->base + n + 1 > vm->lcap) {
                vm->lcap = (f->base + n + 1) * 2;
                vm->loc = realloc(vm->loc, (size_t)vm->lcap * sizeof(NbValue));
                if (!vm->loc) abort();
            }
            while (vm->lsp < f->base + n) vm->loc[vm->lsp++] = nb_int(0);
            break;
        }
        case OP_RET:
        case OP_RETF: {
            Frame *f = &vm->frames[vm->fp - 1];
            NbValue r = vm->loc[f->base];
            if (op == OP_RETF) vm->loc[f->base] = nb_int(0);
            for (int i = f->base; i < vm->lsp; i++) nb_release(vm->loc[i]);
            vm->lsp = f->base;
            vm->gp = f->gp;
            pc = f->ret;
            vm->fp--;
            if (op == OP_RETF) PUSH(r);
            break;
        }
        case OP_PRINT: {
            NbValue v = POP();
            print_value(vm, v);
            nb_release(v);
            break;
        }
        case OP_PRINTZONE: out_spaces(vm, ZONE_WIDTH - vm->col % ZONE_WIDTH); break;
        case OP_PRINTNL: out(vm, "\n", 1); break;
        case OP_PRINTTAB: {
            int n = (int)nb_tod(POP());
            if (n > vm->col) out_spaces(vm, n - vm->col);
            break;
        }
        case OP_PRINTSPC: {
            int n = (int)nb_tod(POP());
            if (n > 0) out_spaces(vm, n > 1000 ? 1000 : n);
            break;
        }
        case OP_INPUT: {
            int flags = bc[pc], n = bc[pc + 1];
            const char *types = (const char *)bc + pc + 2;
            pc += 2 + (uint32_t)n;
            if (!do_input(vm, flags, n, types)) {
                if (err->msg[0]) goto fail;
                result = NB_RUN_BREAK;
                goto finish;
            }
            break;
        }
        case OP_INPUTGET: {
            int i = bc[pc++];
            NbValue v = vm->in[i];
            vm->in[i] = nb_int(0);
            PUSH(v);
            break;
        }
        case OP_READ: {
            char ty = (char)bc[pc++];
            if (vm->data_ptr >= code->ndata) ERR("Add more DATA lines, or READ fewer times.", "There's no more DATA to READ");
            NbDataItem *d = &code->data[vm->data_ptr++];
            if (ty == 's') {
                nb_str_retain(d->raw);
                PUSH(nb_strv(d->raw));
            } else {
                if (!d->isnum) ERR(NULL, "READ wanted a number but the DATA has \"%s\"", d->raw->data);
                PUSH(d->num);
            }
            break;
        }
        case OP_RESTORE:
            vm->data_ptr = (int)rd32(bc + pc);
            pc += 4;
            break;
        case OP_BI: {
            int id = bc[pc], argc = bc[pc + 1];
            pc += 2;
            NbValue res = nb_int(0);
            NbValue *a = &vm->stack[vm->sp - argc];
            bool ok = builtin(vm, id, a, argc, &res);
            /* MIN/MAX return one of their arguments */
            if (ok) nb_retain(res);
            for (int i = 0; i < argc; i++) nb_release(a[i]);
            vm->sp -= argc;
            if (!ok) goto fail;
            if (id != BI_MIN && id != BI_MAX) nb_release(res); /* undo the retain above */
            PUSH(res);
            break;
        }
        case OP_STMT: {
            int id = bc[pc], argc = bc[pc + 1];
            pc += 2;
            NbValue *a = &vm->stack[vm->sp - argc];
            int r = statement(vm, id, a, argc);
            for (int i = 0; i < argc; i++) nb_release(a[i]);
            vm->sp -= argc;
            if (r == 1) goto fail;
            if (r == 2) {
                result = NB_RUN_BREAK;
                goto finish;
            }
            break;
        }
        case OP_CLEARVARS:
            for (int i = 0; i < vm->ng; i++) {
                char t = vm->g[i].t == NB_STRV ? 's' : 'n';
                nb_release(vm->g[i]);
                vm->g[i] = empty_of(vm, t);
            }
            for (int i = 0; i < vm->na; i++) {
                free_array(vm->arr[i]);
                vm->arr[i] = NULL;
            }
            vm->data_ptr = 0;
            break;
        default: ERR(NULL, "Internal error: bad instruction %d", op);
        }
    }
finish:
    reset_stacks(vm);
    vm->code = NULL;
    if (result == NB_RUN_BREAK || result == NB_RUN_STOP) err->line = nb_code_line_for_pc(code, vm->op_pc);
    return result;
fail:
    reset_stacks(vm);
    vm->code = NULL;
    return NB_RUN_ERROR;
}

int nb_vm_column(const NbVM *vm) { return vm->col; }
void nb_vm_set_column(NbVM *vm, int col) { vm->col = col; }

int nb_vm_run(NbVM *vm, const NbCode *code, NbError *err) {
    nb_vm_clear(vm);
    vm->data_ptr = 0;
    vm->col = 0;
    return execute(vm, code, 0, err);
}

int nb_vm_run_immediate(NbVM *vm, const NbCode *code, NbError *err) {
    vm->data_ptr = 0;
    return execute(vm, code, code->imm_entry, err);
}
