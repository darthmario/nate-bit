/*
 * Nate-bit BASIC - compiler: tokens to bytecode in one pass
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A small recursive descent compiler. A quick pre-pass finds SUB, FUNCTION
 * and DEF FN names so they can be called before they are defined; then one
 * pass emits bytecode, resolving labels and line numbers at the end.
 * Types are static: names ending in $ hold text, everything else numbers
 * (with % forcing whole numbers), so most type mistakes are caught here.
 */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nb_internal.h"

#define MAX_LOCALS 255
#define MAX_PARAMS 16
#define MAX_CTL 64

typedef struct {
    int *v;
    int n, cap;
} IVec;

static void iv_push(IVec *iv, int x) {
    if (iv->n == iv->cap) {
        iv->cap = iv->cap ? iv->cap * 2 : 8;
        iv->v = realloc(iv->v, (size_t)iv->cap * sizeof(int));
        if (!iv->v) abort();
    }
    iv->v[iv->n++] = x;
}

typedef char Name[NB_MAXNAME + 2];

typedef struct {
    bool local;
    int slot;
    char type; /* 's' or 'n' */
    bool isint;
    const char *name;
} VarRef;

typedef struct {
    Name name;
    bool isfunc;
    char ret;
    int nparams;
    Name pnames[MAX_PARAMS];
    int32_t addr;
    IVec fixups;
    int line;
} Sub;

typedef struct {
    int32_t num; /* NB_NO_LINE for named labels */
    Name name;
    uint32_t addr;
    int scope;
    int dataidx;
    int line;
} Label;

typedef struct {
    uint32_t pc;
    int32_t num;
    Name name;
    int scope;
    int line;
    bool isdata;
} LFix;

typedef struct {
    Name name;
    NbValue v; /* strings hold an index into strs in v.u.i */
    char type;
} Const;

enum { CT_IF, CT_FOR, CT_WHILE, CT_DO, CT_SELECT, CT_REPEAT, CT_SUB };
static const char *ct_names[] = {"IF", "FOR", "WHILE", "DO", "SELECT CASE", "REPEAT", "SUB"};

typedef struct {
    int kind;
    int line;
    uint32_t top;
    IVec exits;
    int32_t falsefix; /* IF / SELECT: pending jump to the next branch */
    int ncases;
    VarRef var, limit, step, temp;
    int repeat_kind; /* 0 REPEAT..UNTIL, 1 TIMES, 2 FOREVER */
    uint32_t skipfix; /* SUB: jump over the body */
    uint32_t enterfix;
} Ctl;

typedef struct {
    NbTokList tl;
    int pos;
    const NbProgram *prog;
    int nprog;
    const char *imm;

    uint8_t *bc;
    uint32_t size, cap;

    Name *gnames;
    char *gtypes;
    int ng, gcap;
    Name *anames;
    char *atypes;
    int na, acap;

    Name lnames[MAX_LOCALS];
    char ltypes[MAX_LOCALS];
    int nl;
    int cur_sub;

    Sub *subs;
    int nsubs, subcap;
    Label *labels;
    int nlabels, labcap;
    LFix *fixes;
    int nfix, fixcap;
    Const *consts;
    int nconsts, constcap;
    Ctl ctl[MAX_CTL];
    int nctl;

    NbStr **strs;
    int nstrs, strcap;
    NbDataItem *data;
    int ndata, datacap;
    NbLinePc *lines;
    int nlines, linecap;

    Name sprite_names[64]; /* plain-English sprites get numbers in order */
    int nsprites;

    int temps;
    int cur_line;
    NbError *err;
    jmp_buf jb;
} C;

/* ------------------------------------------------------------------ */
/* errors                                                              */
/* ------------------------------------------------------------------ */

_Noreturn static void cerr_at(C *c, int line, const char *hint, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->err->msg, sizeof c->err->msg, fmt, ap);
    va_end(ap);
    snprintf(c->err->hint, sizeof c->err->hint, "%s", hint ? hint : "");
    c->err->line = line >= c->nprog ? -1 : line;
    c->err->ok = false;
    longjmp(c->jb, 1);
}

#define cerr(c, hint, ...) cerr_at(c, (c)->tl.toks[(c)->pos].line, hint, __VA_ARGS__)

static void *grow(void *p, int *cap, int n, size_t sz) {
    if (n < *cap) return p;
    *cap = *cap ? *cap * 2 : 16;
    p = realloc(p, (size_t)*cap * sz);
    if (!p) abort();
    return p;
}

/* ------------------------------------------------------------------ */
/* tokens                                                              */
/* ------------------------------------------------------------------ */

static NbTok *peek(C *c) { return &c->tl.toks[c->pos]; }
static NbTok *peek2(C *c) {
    return c->pos + 1 < c->tl.n ? &c->tl.toks[c->pos + 1] : &c->tl.toks[c->pos];
}
static NbTok *next(C *c) {
    NbTok *t = &c->tl.toks[c->pos];
    if (t->type != TK_EOF) c->pos++;
    return t;
}

static bool t_kw(const NbTok *t, int id) {
    return t->type == TK_KW && (t->kw >> 8) == KK_SYN && (t->kw & 255) == id;
}
static bool t_op(const NbTok *t, char op) { return t->type == TK_OP && t->op == op; }
static bool accept_kw(C *c, int id) {
    if (t_kw(peek(c), id)) {
        next(c);
        return true;
    }
    return false;
}
static bool accept_op(C *c, char op) {
    if (t_op(peek(c), op)) {
        next(c);
        return true;
    }
    return false;
}

static const char *tok_text(C *c, const NbTok *t, char *buf, size_t cap) {
    switch (t->type) {
    case TK_EOL:
    case TK_EOF: return "the end of the line";
    case TK_KW:
    case TK_IDENT: snprintf(buf, cap, "%s", t->name); return buf;
    case TK_STR: snprintf(buf, cap, "some text in quotes"); return buf;
    case TK_NUM: snprintf(buf, cap, "the number %.*s", t->end - t->start,
                          (t->line < c->nprog ? nb_program_text(c->prog, t->line) : c->imm) +
                              t->start);
        return buf;
    case TK_OP:
        if (t->op == OPC_LE) return "<=";
        if (t->op == OPC_GE) return ">=";
        if (t->op == OPC_NE) return "<>";
        snprintf(buf, cap, "%c", t->op);
        return buf;
    }
    return "?";
}

static void expect_op(C *c, char op) {
    if (accept_op(c, op)) return;
    char b[64];
    cerr(c, NULL, "I expected %c but found %s", op, tok_text(c, peek(c), b, sizeof b));
}

static void expect_kw(C *c, int id, const char *word) {
    if (accept_kw(c, id)) return;
    char b[64];
    cerr(c, NULL, "I expected %s but found %s", word, tok_text(c, peek(c), b, sizeof b));
}

static bool at_stmt_end(C *c) {
    NbTok *t = peek(c);
    return t->type == TK_EOL || t->type == TK_EOF || t_op(t, ':') || t_kw(t, KW_ELSE);
}

static const char *line_text(C *c, int line) {
    return line < c->nprog ? nb_program_text(c->prog, line) : c->imm;
}

/* ------------------------------------------------------------------ */
/* emitting                                                            */
/* ------------------------------------------------------------------ */

static void emit8(C *c, int b) {
    if (c->size == c->cap) {
        c->cap = c->cap ? c->cap * 2 : 1024;
        c->bc = realloc(c->bc, c->cap);
        if (!c->bc) abort();
    }
    c->bc[c->size++] = (uint8_t)b;
}
static void emit16(C *c, int v) {
    emit8(c, v & 255);
    emit8(c, (v >> 8) & 255);
}
static void emit32(C *c, uint32_t v) {
    emit16(c, (int)(v & 0xffff));
    emit16(c, (int)(v >> 16));
}
static void patch32(C *c, uint32_t at, uint32_t v) {
    c->bc[at] = v & 255;
    c->bc[at + 1] = (v >> 8) & 255;
    c->bc[at + 2] = (v >> 16) & 255;
    c->bc[at + 3] = (v >> 24) & 255;
}
/* emit a jump and return the position of its operand */
static uint32_t emit_jump(C *c, int op, uint32_t target) {
    emit8(c, op);
    uint32_t at = c->size;
    emit32(c, target);
    return at;
}
static void patch_here(C *c, uint32_t at) { patch32(c, at, c->size); }
static void patch_list(C *c, IVec *iv) {
    for (int i = 0; i < iv->n; i++) patch_here(c, (uint32_t)iv->v[i]);
    free(iv->v);
    memset(iv, 0, sizeof *iv);
}

static void emit_int(C *c, int32_t v) {
    emit8(c, OP_PUSHI);
    emit32(c, (uint32_t)v);
}
static void emit_float(C *c, float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    emit8(c, OP_PUSHF);
    emit32(c, u);
}

static int add_str(C *c, const char *s, size_t len) {
    for (int i = 0; i < c->nstrs; i++)
        if (c->strs[i]->len == len && memcmp(c->strs[i]->data, s, len) == 0) return i;
    c->strs = grow(c->strs, &c->strcap, c->nstrs, sizeof(NbStr *));
    c->strs[c->nstrs] = nb_str_new(s, len);
    if (c->nstrs >= 65535) cerr(c, NULL, "This program has too many pieces of text");
    return c->nstrs++;
}
static void emit_str(C *c, const char *s, size_t len) {
    emit8(c, OP_PUSHS);
    emit16(c, add_str(c, s, len));
}

/* ------------------------------------------------------------------ */
/* names                                                               */
/* ------------------------------------------------------------------ */

static char name_type(const char *name) {
    size_t l = strlen(name);
    return l && name[l - 1] == '$' ? 's' : 'n';
}
static bool name_isint(const char *name) {
    size_t l = strlen(name);
    return l && name[l - 1] == '%';
}

static int find_sub(C *c, const char *name) {
    for (int i = 0; i < c->nsubs; i++)
        if (strcmp(c->subs[i].name, name) == 0) return i;
    return -1;
}

static Const *find_const(C *c, const char *name) {
    for (int i = 0; i < c->nconsts; i++)
        if (strcmp(c->consts[i].name, name) == 0) return &c->consts[i];
    return NULL;
}

static int add_global(C *c, const char *name, char type) {
    c->gnames = grow(c->gnames, &c->gcap, c->ng, sizeof(Name));
    c->gtypes = realloc(c->gtypes, (size_t)c->gcap);
    if (!c->gtypes) abort();
    snprintf(c->gnames[c->ng], sizeof(Name), "%s", name);
    c->gtypes[c->ng] = type;
    if (c->ng >= 65535) cerr(c, NULL, "This program has too many variables");
    return c->ng++;
}

static int add_local(C *c, const char *name, char type) {
    if (c->nl >= MAX_LOCALS) cerr(c, NULL, "This SUB has too many local variables");
    snprintf(c->lnames[c->nl], sizeof(Name), "%s", name);
    c->ltypes[c->nl] = type;
    return c->nl++;
}

static VarRef var_ref(C *c, const char *name) {
    VarRef v;
    v.type = name_type(name);
    v.isint = name_isint(name);
    if (c->cur_sub >= 0) {
        for (int i = 0; i < c->nl; i++)
            if (strcmp(c->lnames[i], name) == 0) {
                v.local = true;
                v.slot = i;
                v.name = c->lnames[i];
                return v;
            }
    }
    v.local = false;
    for (int i = 0; i < c->ng; i++)
        if (strcmp(c->gnames[i], name) == 0) {
            v.slot = i;
            v.name = c->gnames[i];
            return v;
        }
    v.slot = add_global(c, name, v.type);
    v.name = c->gnames[v.slot];
    return v;
}

static VarRef new_temp(C *c, char type) {
    char name[16];
    snprintf(name, sizeof name, "\x01T%d", c->temps++);
    VarRef v;
    v.type = type;
    v.isint = false;
    if (c->cur_sub >= 0) {
        v.local = true;
        v.slot = add_local(c, name, type);
        v.name = c->lnames[v.slot];
    } else {
        v.local = false;
        v.slot = add_global(c, name, type);
        v.name = c->gnames[v.slot];
    }
    return v;
}

static int array_ref(C *c, const char *name) {
    for (int i = 0; i < c->na; i++)
        if (strcmp(c->anames[i], name) == 0) return i;
    c->anames = grow(c->anames, &c->acap, c->na, sizeof(Name));
    c->atypes = realloc(c->atypes, (size_t)c->acap);
    if (!c->atypes) abort();
    snprintf(c->anames[c->na], sizeof(Name), "%s", name);
    c->atypes[c->na] = name_type(name);
    return c->na++;
}

static void emit_load(C *c, VarRef v) {
    emit8(c, v.local ? OP_LOADL : OP_LOADG);
    emit16(c, v.slot);
}

static void type_check(C *c, const char *name, char want, char got) {
    if (want == got) return;
    if (want == 's')
        cerr(c, "Put text in quotes, or use STR$() to turn a number into text.",
             "%s holds text, but got a number", name);
    cerr(c, "Use VAL() to turn text into a number, or end the name with $ to hold text.",
         "%s holds a number, but got text", name);
}

static void emit_store(C *c, VarRef v, char exprtype) {
    type_check(c, v.name, v.type, exprtype);
    if (v.isint) emit8(c, OP_TOINT);
    emit8(c, v.local ? OP_STOREL : OP_STOREG);
    emit16(c, v.slot);
}

static void define_label(C *c, int32_t num, const char *name, int line) {
    for (int i = 0; i < c->nlabels; i++) {
        Label *l = &c->labels[i];
        if ((num != NB_NO_LINE && l->num == num) ||
            (num == NB_NO_LINE && l->num == NB_NO_LINE && strcmp(l->name, name) == 0)) {
            if (num != NB_NO_LINE)
                cerr_at(c, line, "Each line number can only be used once.",
                        "Line %ld is in the program twice", (long)num);
            cerr_at(c, line, "Each label can only be used once.",
                    "The label %s is in the program twice", name);
        }
    }
    c->labels = grow(c->labels, &c->labcap, c->nlabels, sizeof(Label));
    Label *l = &c->labels[c->nlabels++];
    l->num = num;
    snprintf(l->name, sizeof l->name, "%s", name ? name : "");
    l->addr = c->size;
    l->scope = c->cur_sub;
    l->dataidx = c->ndata;
    l->line = line;
}

static void add_fix(C *c, uint32_t pc, const NbTok *target, bool isdata) {
    c->fixes = grow(c->fixes, &c->fixcap, c->nfix, sizeof(LFix));
    LFix *f = &c->fixes[c->nfix++];
    f->pc = pc;
    f->scope = c->cur_sub;
    f->line = target->line;
    f->isdata = isdata;
    if (target->type == TK_NUM) {
        f->num = target->ival;
        f->name[0] = 0;
    } else {
        f->num = NB_NO_LINE;
        snprintf(f->name, sizeof f->name, "%s", target->name);
    }
}

/* parse a GOTO/GOSUB target and emit its 32-bit operand */
static void emit_target(C *c, bool isdata) {
    NbTok *t = peek(c);
    if (!(t->type == TK_NUM && !t->isf) && t->type != TK_IDENT) {
        char b[64];
        cerr(c, "Write a line number like GOTO 100 or a label like GOTO start.",
             "I expected a line number or label but found %s", tok_text(c, t, b, sizeof b));
    }
    next(c);
    add_fix(c, c->size, t, isdata);
    emit32(c, 0);
}

/* ------------------------------------------------------------------ */
/* expressions                                                         */
/* ------------------------------------------------------------------ */

static char expr(C *c);

static char need(C *c, char got, char want, const char *what) {
    if (got != want) {
        if (want == 'n')
            cerr(c, "Use VAL() to turn text into a number.", "%s needs a number, not text", what);
        cerr(c, "Put text in quotes, or use STR$() to turn a number into text.",
             "%s needs text, not a number", what);
    }
    return got;
}

static int sprite_slot(C *c, const char *name) {
    for (int i = 0; i < c->nsprites; i++)
        if (strcmp(c->sprite_names[i], name) == 0) return i + 1;
    if (c->nsprites >= 64) cerr(c, NULL, "There are only 64 sprites");
    snprintf(c->sprite_names[c->nsprites], sizeof(Name), "%s", name);
    return ++c->nsprites;
}

/* an argument that may be a built-in name: I image, S sound, N sprite */
static bool asset_arg(C *c, char kind, int *image) {
    NbTok *t = peek(c);
    NbTok *t2 = peek2(c);
    if (image) *image = 0;
    if (t->type != TK_IDENT) return false;
    if (!(t_op(t2, ',') || t_op(t2, ')') || t2->type == TK_EOL || t_op(t2, ':') ||
          t_kw(t2, KW_AT) || t_kw(t2, KW_TO) || t_kw(t2, KW_ELSE) || t2->type == TK_EOF))
        return false;
    int id = 0;
    if (kind == 'S') id = nb_asset_sound(t->name);
    else id = nb_asset_image(t->name);
    if (!id) return false;
    next(c);
    if (image) *image = id;
    if (kind == 'N') emit_int(c, sprite_slot(c, t->name));
    else emit_int(c, id);
    return true;
}

static void arg_of(C *c, char type, const char *what) {
    if ((type == 'I' || type == 'S' || type == 'N') && asset_arg(c, type, NULL)) return;
    char want = type == 's' ? 's' : 'n';
    need(c, expr(c), want, what);
}

static void call_sub_args(C *c, Sub *s, bool parens) {
    int n = 0;
    if (parens) expect_op(c, '(');
    if (!(parens ? t_op(peek(c), ')') : at_stmt_end(c))) {
        do {
            if (n >= s->nparams)
                cerr(c, NULL, "%s takes %d value%s, but got more", s->name, s->nparams,
                     s->nparams == 1 ? "" : "s");
            const char *p = s->pnames[n];
            char got = expr(c);
            if (got != name_type(p))
                cerr(c, NULL, "%s needs %s for %s", s->name,
                     name_type(p) == 's' ? "text" : "a number", p);
            if (name_isint(p)) emit8(c, OP_TOINT);
            n++;
        } while (accept_op(c, ','));
    }
    if (parens) expect_op(c, ')');
    if (n != s->nparams)
        cerr(c, NULL, "%s takes %d value%s, but got %d", s->name, s->nparams,
             s->nparams == 1 ? "" : "s", n);
}

static void emit_call(C *c, Sub *s) {
    emit8(c, OP_CALL);
    iv_push(&s->fixups, (int)c->size);
    emit32(c, 0);
    emit8(c, s->nparams + (s->isfunc ? 1 : 0));
}

static char builtin_call(C *c, const NbKeyword *k) {
    int argc = 0;
    if (k->maxargs == 0 || (k->minargs == 0 && !t_op(peek(c), '('))) {
        if (t_op(peek(c), '(') && k->maxargs == 0) {
            next(c);
            expect_op(c, ')');
        }
    } else {
        expect_op(c, '(');
        /* collect argument positions first so optional-first works */
        int start = c->pos;
        int depth = 0, count = 1;
        for (int i = c->pos; c->tl.toks[i].type != TK_EOL && c->tl.toks[i].type != TK_EOF; i++) {
            NbTok *t = &c->tl.toks[i];
            if (t_op(t, '(')) depth++;
            else if (t_op(t, ')')) {
                if (depth == 0) break;
                depth--;
            } else if (t_op(t, ',') && depth == 0) count++;
        }
        if (t_op(&c->tl.toks[start], ')')) count = 0;
        if (count < k->minargs || count > k->maxargs) {
            if (k->minargs == k->maxargs)
                cerr(c, NULL, "%s needs %d value%s in its brackets", k->name, k->minargs,
                     k->minargs == 1 ? "" : "s");
            cerr(c, NULL, "%s needs %d to %d values in its brackets", k->name, k->minargs,
                 k->maxargs);
        }
        int skip = k->optfirst ? k->maxargs - count : 0;
        for (int i = 0; i < count; i++) {
            if (i) expect_op(c, ',');
            arg_of(c, k->types[i + skip], k->name);
        }
        argc = count;
        expect_op(c, ')');
    }
    emit8(c, OP_BI);
    emit8(c, k->id);
    emit8(c, argc);
    return k->ret;
}

static int index_list(C *c) {
    expect_op(c, '(');
    int n = 0;
    do {
        need(c, expr(c), 'n', "An array position");
        n++;
    } while (accept_op(c, ','));
    expect_op(c, ')');
    if (n > 4) cerr(c, NULL, "Arrays can have at most 4 dimensions");
    return n;
}

static char primary(C *c) {
    NbTok *t = peek(c);
    char b[64];
    switch (t->type) {
    case TK_NUM:
        next(c);
        if (t->isf) emit_float(c, t->fval);
        else emit_int(c, t->ival);
        return 'n';
    case TK_STR:
        next(c);
        emit_str(c, line_text(c, t->line) + t->start, (size_t)(t->end - t->start));
        return 's';
    case TK_OP:
        if (t->op == '(') {
            next(c);
            char ty = expr(c);
            expect_op(c, ')');
            return ty;
        }
        break;
    case TK_KW: {
        int kind = t->kw >> 8, id = t->kw & 255;
        if (kind == KK_FUNC) {
            next(c);
            return builtin_call(c, nb_kw_by_id(KK_FUNC, id));
        }
        if (kind == KK_SYN && id == KW_TRUE) { next(c); emit_int(c, -1); return 'n'; }
        if (kind == KK_SYN && id == KW_FALSE) { next(c); emit_int(c, 0); return 'n'; }
        if (kind == KK_SYN && id == KW_PI) { next(c); emit_float(c, 3.14159265f); return 'n'; }
        cerr(c, NULL, "%s can't be used as a value", t->name);
    }
    case TK_IDENT: {
        next(c);
        Const *k = find_const(c, t->name);
        if (k) {
            if (k->type == 's') {
                emit8(c, OP_PUSHS);
                emit16(c, k->v.u.i);
            } else if (k->v.t == NB_INT) emit_int(c, k->v.u.i);
            else emit_float(c, k->v.u.f);
            return k->type;
        }
        int si = find_sub(c, t->name);
        bool own_result = c->cur_sub >= 0 && si == c->cur_sub && !t_op(peek(c), '(');
        if (si >= 0 && !own_result) {
            Sub *s = &c->subs[si];
            if (!s->isfunc)
                cerr(c, "Use FUNCTION instead of SUB when it should give back a value.",
                     "SUB %s doesn't give back a value", s->name);
            /* result slot, then the arguments */
            if (s->ret == 's') emit_str(c, "", 0);
            else emit_int(c, 0);
            if (s->nparams > 0 || t_op(peek(c), '(')) call_sub_args(c, s, true);
            emit_call(c, s);
            return s->ret;
        }
        if (t_op(peek(c), '(')) {
            int a = array_ref(c, t->name);
            int n = index_list(c);
            emit8(c, OP_ALOAD);
            emit16(c, a);
            emit8(c, n);
            return name_type(t->name);
        }
        VarRef v = var_ref(c, t->name);
        emit_load(c, v);
        return v.type;
    }
    default: break;
    }
    cerr(c, NULL, "I expected a number or a value but found %s", tok_text(c, t, b, sizeof b));
    return 0;
}

static char unary(C *c);

static char power(C *c) {
    char a = primary(c);
    while (t_op(peek(c), '^')) {
        next(c);
        need(c, a, 'n', "^");
        need(c, unary(c), 'n', "^");
        emit8(c, OP_POW);
    }
    return a;
}

static char unary(C *c) {
    if (accept_op(c, '-')) {
        need(c, unary(c), 'n', "A minus sign");
        emit8(c, OP_NEG);
        return 'n';
    }
    if (accept_op(c, '+')) return need(c, unary(c), 'n', "A plus sign");
    return power(c);
}

static char mul(C *c) {
    char a = unary(c);
    for (;;) {
        NbTok *t = peek(c);
        int op = t_op(t, '*') ? OP_MUL : t_op(t, '/') ? OP_DIV : 0;
        if (!op) return a;
        next(c);
        need(c, a, 'n', op == OP_MUL ? "*" : "/");
        need(c, unary(c), 'n', op == OP_MUL ? "*" : "/");
        emit8(c, op);
    }
}

static char idiv(C *c) {
    char a = mul(c);
    while (accept_op(c, '\\')) {
        need(c, a, 'n', "\\");
        need(c, mul(c), 'n', "\\");
        emit8(c, OP_IDIV);
    }
    return a;
}

static char modexp(C *c) {
    char a = idiv(c);
    while (accept_kw(c, KW_MOD)) {
        need(c, a, 'n', "MOD");
        need(c, idiv(c), 'n', "MOD");
        emit8(c, OP_MOD);
    }
    return a;
}

static char add(C *c) {
    char a = modexp(c);
    for (;;) {
        NbTok *t = peek(c);
        if (t_op(t, '+')) {
            next(c);
            char b = modexp(c);
            if (a != b)
                cerr(c, "Use STR$() to turn a number into text, or VAL() for the other way.",
                     "I can't add text and a number together");
            emit8(c, a == 's' ? OP_CONCAT : OP_ADD);
        } else if (t_op(t, '-')) {
            next(c);
            need(c, a, 'n', "-");
            need(c, modexp(c), 'n', "-");
            emit8(c, OP_SUB);
        } else {
            return a;
        }
    }
}

static char compare(C *c) {
    char a = add(c);
    for (;;) {
        NbTok *t = peek(c);
        if (t->type != TK_OP) return a;
        int op;
        switch (t->op) {
        case '=': op = OP_EQ; break;
        case OPC_NE: op = OP_NE; break;
        case '<': op = OP_LT; break;
        case '>': op = OP_GT; break;
        case OPC_LE: op = OP_LE; break;
        case OPC_GE: op = OP_GE; break;
        default: return a;
        }
        next(c);
        char b = add(c);
        if (a != b) cerr(c, NULL, "I can't compare text with a number");
        emit8(c, op);
        a = 'n';
    }
}

static char notexp(C *c) {
    if (accept_kw(c, KW_NOT)) {
        need(c, notexp(c), 'n', "NOT");
        emit8(c, OP_NOT);
        return 'n';
    }
    return compare(c);
}

static char andexp(C *c) {
    char a = notexp(c);
    while (accept_kw(c, KW_AND)) {
        need(c, a, 'n', "AND");
        need(c, notexp(c), 'n', "AND");
        emit8(c, OP_AND);
    }
    return a;
}

static char orexp(C *c) {
    char a = andexp(c);
    while (accept_kw(c, KW_OR)) {
        need(c, a, 'n', "OR");
        need(c, andexp(c), 'n', "OR");
        emit8(c, OP_OR);
    }
    return a;
}

static char expr(C *c) {
    char a = orexp(c);
    while (accept_kw(c, KW_XOR)) {
        need(c, a, 'n', "XOR");
        need(c, orexp(c), 'n', "XOR");
        emit8(c, OP_XOR);
    }
    return a;
}

/* ------------------------------------------------------------------ */
/* assignment targets                                                  */
/* ------------------------------------------------------------------ */

typedef struct {
    bool array;
    VarRef v;
    int arr, ndims;
    char type;
    bool isint;
    const char *name;
} LVal;

/* parse a variable or array element; array indices are emitted now */
static LVal lvalue(C *c) {
    NbTok *t = peek(c);
    char b[64];
    if (t->type != TK_IDENT) {
        if (t->type == TK_KW)
            cerr(c, "Pick another name; this word is part of BASIC.",
                 "%s is a BASIC word, so it can't be a variable", t->name);
        cerr(c, NULL, "I expected a variable but found %s", tok_text(c, t, b, sizeof b));
    }
    next(c);
    LVal lv;
    memset(&lv, 0, sizeof lv);
    lv.type = name_type(t->name);
    lv.isint = name_isint(t->name);
    if (find_const(c, t->name)) cerr(c, NULL, "%s is a CONST, so it can't be changed", t->name);
    if (t_op(peek(c), '(')) {
        lv.array = true;
        lv.arr = array_ref(c, t->name);
        lv.name = c->anames[lv.arr];
        lv.ndims = index_list(c);
    } else {
        int si = find_sub(c, t->name);
        if (si >= 0 && si != c->cur_sub)
            cerr(c, NULL, "%s is the name of a SUB or FUNCTION", t->name);
        lv.v = var_ref(c, t->name);
        lv.name = lv.v.name;
    }
    return lv;
}

static void store_lvalue(C *c, LVal *lv, char exprtype) {
    if (!lv->array) {
        emit_store(c, lv->v, exprtype);
        return;
    }
    type_check(c, lv->name, lv->type, exprtype);
    if (lv->isint) emit8(c, OP_TOINT);
    emit8(c, OP_ASTORE);
    emit16(c, lv->arr);
    emit8(c, lv->ndims);
}

/* ------------------------------------------------------------------ */
/* statements                                                          */
/* ------------------------------------------------------------------ */

static void statements(C *c, bool single_if);
static void statement(C *c);

static Ctl *push_ctl(C *c, int kind) {
    if (c->nctl >= MAX_CTL) cerr(c, NULL, "Too many blocks inside each other");
    Ctl *k = &c->ctl[c->nctl++];
    memset(k, 0, sizeof *k);
    k->kind = kind;
    k->line = peek(c)->line;
    k->falsefix = -1;
    return k;
}

static Ctl *top_ctl(C *c, int kind, const char *closer) {
    if (c->nctl == 0 || c->ctl[c->nctl - 1].kind != kind) {
        if (c->nctl > 0 && c->ctl[c->nctl - 1].kind != CT_SUB) {
            Ctl *o = &c->ctl[c->nctl - 1];
            char ln[32];
            nb_program_line_name(c->prog, o->line, ln, sizeof ln);
            cerr(c, NULL, "%s doesn't match the %s on %s", closer, ct_names[o->kind], ln);
        }
        cerr(c, NULL, "%s without %s", closer, ct_names[kind]);
    }
    return &c->ctl[c->nctl - 1];
}

static void pop_ctl(C *c) {
    Ctl *k = &c->ctl[--c->nctl];
    free(k->exits.v);
}

static void st_print(C *c) {
    if (t_op(peek(c), '#')) cerr(c, NULL, "PRINT # for files isn't built yet");
    bool nl = true;
    while (!at_stmt_end(c)) {
        NbTok *t = peek(c);
        if (t_op(t, ';')) {
            next(c);
            nl = false;
            continue;
        }
        if (t_op(t, ',')) {
            next(c);
            emit8(c, OP_PRINTZONE);
            nl = false;
            continue;
        }
        if (t->type == TK_IDENT && (strcmp(t->name, "TAB") == 0 || strcmp(t->name, "SPC") == 0) &&
            t_op(peek2(c), '(')) {
            bool tab = t->name[0] == 'T';
            next(c);
            next(c);
            need(c, expr(c), 'n', tab ? "TAB" : "SPC");
            expect_op(c, ')');
            emit8(c, tab ? OP_PRINTTAB : OP_PRINTSPC);
            nl = false;
            continue;
        }
        expr(c);
        emit8(c, OP_PRINT);
        nl = true;
    }
    if (nl) emit8(c, OP_PRINTNL);
}

/* count INPUT/READ targets and their types without compiling them */
static int scan_targets(C *c, char *types, int max) {
    int n = 0, i = c->pos;
    for (;;) {
        NbTok *t = &c->tl.toks[i];
        if (t->type != TK_IDENT) break;
        if (n < max) types[n] = name_type(t->name);
        n++;
        i++;
        if (t_op(&c->tl.toks[i], '(')) {
            int depth = 0;
            for (; c->tl.toks[i].type != TK_EOL && c->tl.toks[i].type != TK_EOF; i++) {
                if (t_op(&c->tl.toks[i], '(')) depth++;
                else if (t_op(&c->tl.toks[i], ')') && --depth == 0) {
                    i++;
                    break;
                }
            }
        }
        if (!t_op(&c->tl.toks[i], ',')) break;
        i++;
    }
    return n;
}

static void st_input(C *c, bool whole_line) {
    int flags = whole_line ? 4 : 0;
    NbTok *t = peek(c);
    if (t->type == TK_STR && (t_op(peek2(c), ';') || t_op(peek2(c), ','))) {
        next(c);
        emit_str(c, line_text(c, t->line) + t->start, (size_t)(t->end - t->start));
        flags |= 1;
        if (t_op(next(c), ',')) flags |= 2;
    }
    char types[32];
    int n = scan_targets(c, types, 32);
    if (n == 0) lvalue(c); /* reports the error */
    if (n > 32) cerr(c, NULL, "INPUT can fill at most 32 variables");
    if (whole_line && (n != 1 || types[0] != 's'))
        cerr(c, NULL, "LINE INPUT needs one text variable, like LINE INPUT name$");
    emit8(c, OP_INPUT);
    emit8(c, flags);
    emit8(c, n);
    for (int i = 0; i < n; i++) emit8(c, types[i]);
    for (int i = 0; i < n; i++) {
        if (i) expect_op(c, ',');
        LVal lv = lvalue(c);
        emit8(c, OP_INPUTGET);
        emit8(c, i);
        store_lvalue(c, &lv, lv.type);
    }
}

static void st_read(C *c) {
    do {
        LVal lv = lvalue(c);
        emit8(c, OP_READ);
        emit8(c, lv.type);
        store_lvalue(c, &lv, lv.type);
    } while (accept_op(c, ','));
}

static void st_data(C *c) {
    NbTok *t = next(c);
    if (t->type != TK_DATA) return;
    const char *s = line_text(c, t->line);
    int i = t->start, end = t->end;
    for (;;) {
        while (i < end && s[i] == ' ') i++;
        NbDataItem item;
        memset(&item, 0, sizeof item);
        if (i < end && s[i] == '"') {
            int j = i + 1;
            while (j < end && s[j] != '"') j++;
            item.raw = nb_str_new(s + i + 1, (size_t)(j - i - 1));
            i = j < end ? j + 1 : j;
            while (i < end && s[i] != ',') i++;
        } else {
            int j = i;
            while (j < end && s[j] != ',') j++;
            int k = j;
            while (k > i && s[k - 1] == ' ') k--;
            item.raw = nb_str_new(s + i, (size_t)(k - i));
            bool ok;
            const char *e;
            double d = nb_parse_num(item.raw->data, &e, &ok);
            if (item.raw->len == 0) {
                item.isnum = true;
                item.num = nb_int(0);
            } else if (ok && *e == 0) {
                item.isnum = true;
                item.num = nb_num(d);
            }
            i = j;
        }
        c->data = grow(c->data, &c->datacap, c->ndata, sizeof(NbDataItem));
        c->data[c->ndata++] = item;
        if (i < end && s[i] == ',') {
            i++;
            continue;
        }
        break;
    }
}

static void goto_or_stmts(C *c) {
    NbTok *t = peek(c);
    if (t->type == TK_NUM && !t->isf) {
        emit8(c, OP_JMP);
        emit_target(c, false);
    } else {
        statements(c, true);
    }
}

static void st_if(C *c) {
    need(c, expr(c), 'n', "IF");
    if (accept_kw(c, KW_GOTO)) {
        /* IF x GOTO 100 */
        uint32_t f = emit_jump(c, OP_JZ, 0);
        emit8(c, OP_JMP);
        emit_target(c, false);
        patch_here(c, f);
        return;
    }
    expect_kw(c, KW_THEN, "THEN");
    if (peek(c)->type == TK_EOL) {
        Ctl *k = push_ctl(c, CT_IF);
        k->falsefix = (int32_t)emit_jump(c, OP_JZ, 0);
        return;
    }
    uint32_t f = emit_jump(c, OP_JZ, 0);
    goto_or_stmts(c);
    if (accept_kw(c, KW_ELSE)) {
        uint32_t e = emit_jump(c, OP_JMP, 0);
        patch_here(c, f);
        goto_or_stmts(c);
        patch_here(c, e);
    } else {
        patch_here(c, f);
    }
}

static void st_elseif(C *c) {
    Ctl *k = top_ctl(c, CT_IF, "ELSEIF");
    if (k->falsefix < 0) cerr(c, NULL, "ELSEIF can't come after ELSE");
    iv_push(&k->exits, (int)emit_jump(c, OP_JMP, 0));
    patch_here(c, (uint32_t)k->falsefix);
    need(c, expr(c), 'n', "ELSEIF");
    expect_kw(c, KW_THEN, "THEN");
    k->falsefix = (int32_t)emit_jump(c, OP_JZ, 0);
}

static void st_else(C *c) {
    if (t_kw(peek(c), KW_IF)) {
        /* ELSE IF ... THEN, the way most people first write it */
        next(c);
        st_elseif(c);
        return;
    }
    Ctl *k = top_ctl(c, CT_IF, "ELSE");
    if (k->falsefix < 0) cerr(c, NULL, "This IF already has an ELSE");
    iv_push(&k->exits, (int)emit_jump(c, OP_JMP, 0));
    patch_here(c, (uint32_t)k->falsefix);
    k->falsefix = -1;
}

static void end_if(C *c) {
    Ctl *k = top_ctl(c, CT_IF, "END IF");
    if (k->falsefix >= 0) patch_here(c, (uint32_t)k->falsefix);
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void st_for(C *c) {
    NbTok *t = peek(c);
    if (t->type != TK_IDENT) cerr(c, NULL, "FOR needs a variable, like FOR i = 1 TO 10");
    next(c);
    if (name_type(t->name) == 's') cerr(c, NULL, "FOR needs a number variable, not %s", t->name);
    VarRef v = var_ref(c, t->name);
    expect_op(c, '=');
    need(c, expr(c), 'n', "FOR");
    emit_store(c, v, 'n');
    expect_kw(c, KW_TO, "TO");
    VarRef lim = new_temp(c, 'n');
    need(c, expr(c), 'n', "TO");
    emit_store(c, lim, 'n');
    VarRef step = new_temp(c, 'n');
    if (accept_kw(c, KW_STEP)) need(c, expr(c), 'n', "STEP");
    else emit_int(c, 1);
    emit_store(c, step, 'n');
    Ctl *k = push_ctl(c, CT_FOR);
    k->var = v;
    k->limit = lim;
    k->step = step;
    k->top = c->size;
    emit_load(c, v);
    emit_load(c, lim);
    emit_load(c, step);
    emit8(c, OP_FORTEST);
    iv_push(&k->exits, (int)emit_jump(c, OP_JZ, 0));
}

static void close_for(C *c, Ctl *k) {
    emit_load(c, k->var);
    emit_load(c, k->step);
    emit8(c, OP_ADD);
    emit_store(c, k->var, 'n');
    emit_jump(c, OP_JMP, k->top);
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void st_next(C *c) {
    if (at_stmt_end(c)) {
        close_for(c, top_ctl(c, CT_FOR, "NEXT"));
        return;
    }
    do {
        NbTok *t = peek(c);
        if (t->type != TK_IDENT) cerr(c, NULL, "NEXT needs the FOR variable's name");
        next(c);
        Ctl *k = top_ctl(c, CT_FOR, "NEXT");
        if (strcmp(k->var.name, t->name) != 0)
            cerr(c, NULL, "NEXT %s doesn't match FOR %s", t->name, k->var.name);
        close_for(c, k);
    } while (accept_op(c, ','));
}

static void st_while(C *c) {
    Ctl *k = push_ctl(c, CT_WHILE);
    k->top = c->size;
    need(c, expr(c), 'n', "WHILE");
    iv_push(&k->exits, (int)emit_jump(c, OP_JZ, 0));
}

static void end_while(C *c, const char *closer) {
    Ctl *k = top_ctl(c, CT_WHILE, closer);
    emit_jump(c, OP_JMP, k->top);
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void st_do(C *c) {
    Ctl *k = push_ctl(c, CT_DO);
    k->top = c->size;
    if (accept_kw(c, KW_WHILE)) {
        need(c, expr(c), 'n', "DO WHILE");
        iv_push(&k->exits, (int)emit_jump(c, OP_JZ, 0));
    } else if (accept_kw(c, KW_UNTIL)) {
        need(c, expr(c), 'n', "DO UNTIL");
        iv_push(&k->exits, (int)emit_jump(c, OP_JNZ, 0));
    }
}

static void st_loop(C *c) {
    Ctl *k = top_ctl(c, CT_DO, "LOOP");
    if (accept_kw(c, KW_WHILE)) {
        need(c, expr(c), 'n', "LOOP WHILE");
        emit_jump(c, OP_JNZ, k->top);
    } else if (accept_kw(c, KW_UNTIL)) {
        need(c, expr(c), 'n', "LOOP UNTIL");
        emit_jump(c, OP_JZ, k->top);
    } else {
        emit_jump(c, OP_JMP, k->top);
    }
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void st_repeat(C *c) {
    Ctl *k = push_ctl(c, CT_REPEAT);
    /* TIMES and FOREVER are only special here, so they stay free as names */
    if (peek(c)->type == TK_IDENT && strcmp(peek(c)->name, "FOREVER") == 0) {
        next(c);
        k->repeat_kind = 2;
        k->top = c->size;
        return;
    }
    if (at_stmt_end(c)) {
        k->repeat_kind = 0;
        k->top = c->size;
        return;
    }
    /* REPEAT n TIMES */
    k->repeat_kind = 1;
    k->temp = new_temp(c, 'n');
    need(c, expr(c), 'n', "REPEAT");
    if (peek(c)->type != TK_IDENT || strcmp(peek(c)->name, "TIMES") != 0)
        cerr(c, NULL, "I expected TIMES, like REPEAT 3 TIMES");
    next(c);
    emit_store(c, k->temp, 'n');
    k->top = c->size;
    emit_load(c, k->temp);
    emit_int(c, 0);
    emit8(c, OP_GT);
    iv_push(&k->exits, (int)emit_jump(c, OP_JZ, 0));
    emit_load(c, k->temp);
    emit_int(c, 1);
    emit8(c, OP_SUB);
    emit_store(c, k->temp, 'n');
}

static void st_until(C *c) {
    Ctl *k = top_ctl(c, CT_REPEAT, "UNTIL");
    if (k->repeat_kind != 0) cerr(c, NULL, "This REPEAT ends with END REPEAT, not UNTIL");
    need(c, expr(c), 'n', "UNTIL");
    emit_jump(c, OP_JZ, k->top);
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void end_repeat(C *c) {
    Ctl *k = top_ctl(c, CT_REPEAT, "END REPEAT");
    emit_jump(c, OP_JMP, k->top);
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void st_select(C *c) {
    expect_kw(c, KW_CASE, "CASE");
    Ctl *k = push_ctl(c, CT_SELECT);
    char ty = expr(c);
    k->temp = new_temp(c, ty);
    emit_store(c, k->temp, ty);
}

static void st_case(C *c) {
    Ctl *k = top_ctl(c, CT_SELECT, "CASE");
    if (k->ncases > 0) iv_push(&k->exits, (int)emit_jump(c, OP_JMP, 0));
    if (k->falsefix >= 0) patch_here(c, (uint32_t)k->falsefix);
    k->falsefix = -1;
    k->ncases++;
    if (accept_kw(c, KW_ELSE)) return;
    IVec hits = {0};
    do {
        NbTok *t = peek(c);
        bool is = accept_kw(c, KW_IS);
        t = peek(c);
        int op = 0;
        if (t->type == TK_OP) {
            switch (t->op) {
            case '=': op = OP_EQ; break;
            case OPC_NE: op = OP_NE; break;
            case '<': op = OP_LT; break;
            case '>': op = OP_GT; break;
            case OPC_LE: op = OP_LE; break;
            case OPC_GE: op = OP_GE; break;
            }
        }
        if (is && !op) cerr(c, NULL, "CASE IS needs a comparison, like CASE IS > 10");
        emit_load(c, k->temp);
        if (op) {
            next(c);
            if (expr(c) != k->temp.type) cerr(c, NULL, "CASE doesn't match the SELECT type");
            emit8(c, op);
        } else {
            if (expr(c) != k->temp.type) cerr(c, NULL, "CASE doesn't match the SELECT type");
            if (accept_kw(c, KW_TO)) {
                /* temp >= a AND temp <= b */
                emit8(c, OP_GE);
                emit_load(c, k->temp);
                if (expr(c) != k->temp.type) cerr(c, NULL, "CASE doesn't match the SELECT type");
                emit8(c, OP_LE);
                emit8(c, OP_AND);
            } else {
                emit8(c, OP_EQ);
            }
        }
        iv_push(&hits, (int)emit_jump(c, OP_JNZ, 0));
    } while (accept_op(c, ','));
    k->falsefix = (int32_t)emit_jump(c, OP_JMP, 0);
    patch_list(c, &hits);
}

static void end_select(C *c) {
    Ctl *k = top_ctl(c, CT_SELECT, "END SELECT");
    if (k->falsefix >= 0) patch_here(c, (uint32_t)k->falsefix);
    patch_list(c, &k->exits);
    pop_ctl(c);
}

static void begin_sub(C *c, bool isfunc, bool deffn) {
    NbTok *t = peek(c);
    if (t->type != TK_IDENT)
        cerr(c, NULL, "%s needs a name", deffn ? "DEF" : isfunc ? "FUNCTION" : "SUB");
    next(c);
    if (c->cur_sub >= 0) cerr(c, NULL, "A SUB or FUNCTION can't be inside another one");
    if (c->nctl > 0) {
        char ln[32];
        nb_program_line_name(c->prog, c->ctl[c->nctl - 1].line, ln, sizeof ln);
        cerr(c, NULL, "%s starts inside the %s on %s", t->name, ct_names[c->ctl[c->nctl - 1].kind],
             ln);
    }
    int si = find_sub(c, t->name);
    if (si < 0) cerr(c, NULL, "SUB and FUNCTION must start their own line");
    Sub *s = &c->subs[si];
    if (s->addr >= 0) cerr(c, NULL, "%s is defined twice", s->name);
    Ctl *k = push_ctl(c, CT_SUB);
    k->skipfix = emit_jump(c, OP_JMP, 0);
    s->addr = (int32_t)c->size;
    c->cur_sub = si;
    c->nl = 0;
    if (s->isfunc) add_local(c, s->name, s->ret);
    /* parameters were collected by the pre-pass; skip their tokens */
    if (accept_op(c, '(')) {
        while (!accept_op(c, ')')) {
            if (peek(c)->type == TK_EOL) cerr(c, NULL, "I expected )");
            next(c);
        }
    }
    for (int i = 0; i < s->nparams; i++) add_local(c, s->pnames[i], name_type(s->pnames[i]));
    emit8(c, OP_ENTER);
    k->enterfix = c->size;
    emit16(c, 0);
}

static void end_sub(C *c, bool isfunc) {
    if (c->nctl > 0 && c->ctl[c->nctl - 1].kind != CT_SUB) {
        Ctl *o = &c->ctl[c->nctl - 1];
        char ln[32];
        nb_program_line_name(c->prog, o->line, ln, sizeof ln);
        cerr(c, NULL, "The %s on %s isn't finished before END %s", ct_names[o->kind], ln,
             isfunc ? "FUNCTION" : "SUB");
    }
    if (c->cur_sub < 0 || c->nctl == 0)
        cerr(c, NULL, "END %s without %s", isfunc ? "FUNCTION" : "SUB", isfunc ? "FUNCTION" : "SUB");
    Sub *s = &c->subs[c->cur_sub];
    if (s->isfunc != isfunc)
        cerr(c, NULL, "%s %s ends with END %s", s->isfunc ? "FUNCTION" : "SUB", s->name,
             s->isfunc ? "FUNCTION" : "SUB");
    Ctl *k = &c->ctl[c->nctl - 1];
    patch_list(c, &k->exits);
    emit8(c, isfunc ? OP_RETF : OP_RET);
    c->bc[k->enterfix] = c->nl & 255;
    c->bc[k->enterfix + 1] = (c->nl >> 8) & 255;
    patch_here(c, k->skipfix);
    pop_ctl(c);
    c->cur_sub = -1;
    c->nl = 0;
}

static void st_def(C *c) {
    /* DEF FNA(X) = expression */
    begin_sub(c, true, true);
    expect_op(c, '=');
    Sub *s = &c->subs[c->cur_sub];
    char ty = expr(c);
    if (ty != s->ret) cerr(c, NULL, "%s gives back the wrong kind of value", s->name);
    emit8(c, OP_STOREL);
    emit16(c, 0);
    end_sub(c, true);
}

static void st_exit(C *c) {
    NbTok *t = next(c);
    int kind = -1;
    if (t_kw(t, KW_FOR)) kind = CT_FOR;
    else if (t_kw(t, KW_WHILE)) kind = CT_WHILE;
    else if (t_kw(t, KW_DO)) kind = CT_DO;
    else if (t_kw(t, KW_REPEAT)) kind = CT_REPEAT;
    else if (t_kw(t, KW_SUB) || t_kw(t, KW_FUNCTION)) kind = CT_SUB;
    else cerr(c, NULL, "EXIT needs FOR, WHILE, DO, REPEAT, SUB or FUNCTION after it");
    for (int i = c->nctl - 1; i >= 0; i--) {
        if (c->ctl[i].kind == kind) {
            iv_push(&c->ctl[i].exits, (int)emit_jump(c, OP_JMP, 0));
            return;
        }
        if (c->ctl[i].kind == CT_SUB) break;
    }
    cerr(c, NULL, "EXIT %s isn't inside a %s", t->name, t->name);
}

static void st_return(C *c) {
    if (c->cur_sub >= 0 && c->subs[c->cur_sub].isfunc && !at_stmt_end(c)) {
        Sub *s = &c->subs[c->cur_sub];
        char ty = expr(c);
        if (ty != s->ret) cerr(c, NULL, "%s gives back the wrong kind of value", s->name);
        emit8(c, OP_STOREL);
        emit16(c, 0);
        for (int i = c->nctl - 1; i >= 0; i--)
            if (c->ctl[i].kind == CT_SUB) {
                iv_push(&c->ctl[i].exits, (int)emit_jump(c, OP_JMP, 0));
                return;
            }
    }
    emit8(c, OP_RETURN);
}

static void st_end(C *c) {
    NbTok *t = peek(c);
    if (t_kw(t, KW_IF)) { next(c); end_if(c); }
    else if (t_kw(t, KW_SUB)) { next(c); end_sub(c, false); }
    else if (t_kw(t, KW_FUNCTION)) { next(c); end_sub(c, true); }
    else if (t_kw(t, KW_SELECT)) { next(c); end_select(c); }
    else if (t_kw(t, KW_WHILE)) { next(c); end_while(c, "END WHILE"); }
    else if (t_kw(t, KW_REPEAT)) { next(c); end_repeat(c); }
    else emit8(c, OP_END);
}

static void st_dim(C *c) {
    do {
        NbTok *t = peek(c);
        if (t->type != TK_IDENT) cerr(c, NULL, "DIM needs an array name, like DIM scores(10)");
        next(c);
        if (!t_op(peek(c), '(')) {
            var_ref(c, t->name); /* DIM x just declares a variable */
            continue;
        }
        int a = array_ref(c, t->name);
        int n = index_list(c);
        emit8(c, OP_DIM);
        emit16(c, a);
        emit8(c, n);
    } while (accept_op(c, ','));
}

static void st_local(C *c) {
    if (c->cur_sub < 0) cerr(c, "LOCAL only works inside a SUB or FUNCTION.", "LOCAL outside a SUB");
    do {
        NbTok *t = peek(c);
        if (t->type != TK_IDENT) cerr(c, NULL, "LOCAL needs variable names");
        next(c);
        int slot = -1;
        for (int i = 0; i < c->nl; i++)
            if (strcmp(c->lnames[i], t->name) == 0) slot = i;
        if (slot < 0) slot = add_local(c, t->name, name_type(t->name));
        if (name_type(t->name) == 's') emit_str(c, "", 0);
        else emit_int(c, 0);
        emit8(c, OP_STOREL);
        emit16(c, slot);
    } while (accept_op(c, ','));
}

static void st_const(C *c) {
    do {
        NbTok *t = peek(c);
        if (t->type != TK_IDENT) cerr(c, NULL, "CONST needs a name, like CONST SPEED = 4");
        next(c);
        if (find_const(c, t->name)) cerr(c, NULL, "%s is already a CONST", t->name);
        expect_op(c, '=');
        bool neg = accept_op(c, '-');
        NbTok *v = next(c);
        c->consts = grow(c->consts, &c->constcap, c->nconsts, sizeof(Const));
        Const *k = &c->consts[c->nconsts];
        snprintf(k->name, sizeof k->name, "%s", t->name);
        if (v->type == TK_NUM) {
            k->type = 'n';
            k->v = v->isf ? nb_num(neg ? -v->fval : v->fval) : nb_int(neg ? -v->ival : v->ival);
            if (v->isf) { k->v.t = NB_FLT; k->v.u.f = neg ? -v->fval : v->fval; }
        } else if (v->type == TK_STR && !neg) {
            k->type = 's';
            k->v = nb_int(add_str(c, line_text(c, v->line) + v->start, (size_t)(v->end - v->start)));
        } else if (v->type == TK_IDENT && find_const(c, v->name)) {
            Const *o = find_const(c, v->name);
            k->type = o->type;
            k->v = o->v;
            if (neg && o->type == 'n') {
                if (o->v.t == NB_INT) k->v.u.i = -o->v.u.i;
                else k->v.u.f = -o->v.u.f;
            }
        } else {
            cerr(c, NULL, "CONST needs a number or text in quotes");
        }
        if (name_type(t->name) != k->type) type_check(c, t->name, name_type(t->name), k->type);
        c->nconsts++;
    } while (accept_op(c, ','));
}

static void st_on(C *c) {
    need(c, expr(c), 'n', "ON");
    bool gosub;
    if (accept_kw(c, KW_GOTO)) gosub = false;
    else if (accept_kw(c, KW_GOSUB)) gosub = true;
    else cerr(c, NULL, "ON needs GOTO or GOSUB, like ON choice GOTO 100, 200");
    /* count the targets first */
    int n = 1;
    for (int i = c->pos; c->tl.toks[i].type != TK_EOL && !t_op(&c->tl.toks[i], ':') &&
                         !t_kw(&c->tl.toks[i], KW_ELSE);
         i++)
        if (t_op(&c->tl.toks[i], ',')) n++;
    if (n > 255) cerr(c, NULL, "Too many targets after ON");
    emit8(c, OP_ON);
    emit8(c, gosub);
    emit8(c, n);
    for (int i = 0; i < n; i++) {
        if (i) expect_op(c, ',');
        emit_target(c, false);
    }
}

static void emit_stmt(C *c, int id, int argc) {
    emit8(c, OP_STMT);
    emit8(c, id);
    emit8(c, argc);
}

/* a statement from the table: plain comma separated arguments */
static void st_simple(C *c, const NbKeyword *k) {
    int n = 0;
    if (!at_stmt_end(c)) {
        do {
            if (n >= k->maxargs)
                cerr(c, NULL, "%s takes at most %d value%s", k->name, k->maxargs,
                     k->maxargs == 1 ? "" : "s");
            arg_of(c, k->types[n], k->name);
            n++;
        } while (accept_op(c, ','));
    }
    if (n < k->minargs)
        cerr(c, NULL, "%s needs %s%d value%s", k->name, k->minargs == k->maxargs ? "" : "at least ",
             k->minargs, k->minargs == 1 ? "" : "s");
    emit_stmt(c, k->id, n);
}

static void st_show(C *c) {
    /* SHOW CAT AT x, y  |  SHOW n AT x, y  |  SHOW n */
    int image = 0;
    if (!asset_arg(c, 'N', &image)) need(c, expr(c), 'n', "SHOW");
    if (accept_kw(c, KW_AT)) {
        need(c, expr(c), 'n', "SHOW ... AT");
        expect_op(c, ',');
        need(c, expr(c), 'n', "SHOW ... AT");
        if (image) {
            emit_int(c, image);
            emit_stmt(c, ST_SPRITE, 4);
        } else {
            emit_stmt(c, ST_SPRITE, 3);
        }
    } else {
        if (image) {
            /* SHOW CAT on its own: put it in the middle of the screen */
            emit_int(c, 152);
            emit_int(c, 112);
            emit_int(c, image);
            emit_stmt(c, ST_SPRITE, 4);
        } else {
            emit_stmt(c, ST_SPRITESHOW, 1);
        }
    }
}

static void st_move(C *c) {
    /* MOVE CAT TO x, y  |  MOVE n, x, y */
    if (!asset_arg(c, 'N', NULL)) need(c, expr(c), 'n', "MOVE");
    if (!accept_kw(c, KW_TO)) expect_op(c, ',');
    need(c, expr(c), 'n', "MOVE");
    expect_op(c, ',');
    need(c, expr(c), 'n', "MOVE");
    emit_stmt(c, ST_SPRITEMOVE, 3);
}

static void st_play(C *c) {
    /* PLAY SOUND COIN  |  PLAY "melody" [, "bass" ...] */
    if (accept_kw(c, KW_SOUND)) {
        arg_of(c, 'S', "PLAY SOUND");
        emit_stmt(c, ST_SFX, 1);
        return;
    }
    int n = 0;
    do {
        if (n >= 4) cerr(c, NULL, "PLAY can play at most 4 parts at once");
        need(c, expr(c), 's', "PLAY");
        n++;
    } while (accept_op(c, ','));
    emit_stmt(c, ST_PLAY, n);
}

static void st_swap(C *c) {
    NbTok *a = peek(c);
    LVal x = lvalue(c);
    expect_op(c, ',');
    LVal y = lvalue(c);
    if (x.array || y.array) cerr_at(c, a->line, NULL, "SWAP only works on plain variables for now");
    if (x.type != y.type) cerr_at(c, a->line, NULL, "SWAP needs two variables of the same kind");
    emit_load(c, x.v);
    emit_load(c, y.v);
    emit_store(c, x.v, x.type);
    emit_store(c, y.v, y.type);
}

static void st_assign(C *c) {
    NbTok *t = peek(c);
    LVal lv = lvalue(c);
    if (!accept_op(c, '=')) {
        const char *s = nb_kw_suggest(t->name);
        char hint[96] = "";
        if (s) snprintf(hint, sizeof hint, "Did you mean %s?", s);
        cerr_at(c, t->line, hint, "I don't know the word %s", t->name);
    }
    char ty = expr(c);
    store_lvalue(c, &lv, ty);
}

static void st_call(C *c, bool explicit_call) {
    NbTok *t = next(c);
    int si = t->type == TK_IDENT ? find_sub(c, t->name) : -1;
    if (si < 0) cerr(c, NULL, "There's no SUB called %s", t->name);
    Sub *s = &c->subs[si];
    if (s->isfunc) {
        /* calling a FUNCTION as a statement throws the result away */
        if (s->ret == 's') emit_str(c, "", 0);
        else emit_int(c, 0);
    }
    bool parens = t_op(peek(c), '(') && (s->nparams != 1 || explicit_call);
    if (t_op(peek(c), '(') && s->nparams == 1 && !explicit_call) {
        /* jump(5): see whether the brackets wrap the whole argument */
        int depth = 0, i = c->pos;
        for (; c->tl.toks[i].type != TK_EOL; i++) {
            if (t_op(&c->tl.toks[i], '(')) depth++;
            else if (t_op(&c->tl.toks[i], ')') && --depth == 0) break;
        }
        NbTok *after = &c->tl.toks[i + 1];
        parens = after->type == TK_EOL || t_op(after, ':') || t_kw(after, KW_ELSE);
    }
    call_sub_args(c, s, parens);
    emit_call(c, s);
    if (s->isfunc) emit8(c, OP_POP);
}

static void st_ready_only(C *c, const NbTok *t) {
    cerr_at(c, t->line, "Type it at the READY prompt instead.",
            "%s only works at the READY prompt", t->name);
}

static void statement(C *c) {
    NbTok *t = peek(c);
    char b[64];
    if (t->type == TK_IDENT) {
        int si = find_sub(c, t->name);
        if (si >= 0 && si != c->cur_sub && !t_op(peek2(c), '=')) {
            st_call(c, false);
            return;
        }
        if (t_op(peek2(c), '=') || t_op(peek2(c), '(')) {
            st_assign(c);
            return;
        }
        const char *s = nb_kw_suggest(t->name);
        char hint[96] = "";
        if (s) snprintf(hint, sizeof hint, "Did you mean %s?", s);
        cerr(c, hint, "I don't know the word %s", t->name);
    }
    if (t->type != TK_KW) {
        if (t->type == TK_NUM)
            cerr(c, "Line numbers go at the start of a line.", "I didn't expect %s here",
                 tok_text(c, t, b, sizeof b));
        cerr(c, NULL, "I didn't expect %s here", tok_text(c, t, b, sizeof b));
    }
    int kind = t->kw >> 8, id = t->kw & 255;
    next(c);
    if (kind == KK_STMT) {
        st_simple(c, nb_kw_by_id(KK_STMT, id));
        return;
    }
    if (kind == KK_FUNC)
        cerr_at(c, t->line, "Use it inside a statement, like PRINT or x = ...",
                "%s gives back a value, so it can't be used on its own", t->name);
    switch (id) {
    case KW_PRINT: st_print(c); break;
    case KW_INPUT: st_input(c, false); break;
    case KW_LET: st_assign(c); break;
    case KW_IF: st_if(c); break;
    case KW_ELSE: st_else(c); break;
    case KW_ELSEIF: st_elseif(c); break;
    case KW_ENDIF: end_if(c); break;
    case KW_END: st_end(c); break;
    case KW_GOTO:
        emit8(c, OP_JMP);
        emit_target(c, false);
        break;
    case KW_GOSUB:
        emit8(c, OP_GOSUB);
        emit_target(c, false);
        break;
    case KW_RETURN: st_return(c); break;
    case KW_FOR: st_for(c); break;
    case KW_NEXT: st_next(c); break;
    case KW_WHILE: st_while(c); break;
    case KW_WEND: end_while(c, "WEND"); break;
    case KW_DO: st_do(c); break;
    case KW_LOOP: st_loop(c); break;
    case KW_REPEAT: st_repeat(c); break;
    case KW_UNTIL: st_until(c); break;
    case KW_SELECT: st_select(c); break;
    case KW_CASE: st_case(c); break;
    case KW_SUB: begin_sub(c, false, false); break;
    case KW_FUNCTION: begin_sub(c, true, false); break;
    case KW_DEF: st_def(c); break;
    case KW_LOCAL: st_local(c); break;
    case KW_EXIT: st_exit(c); break;
    case KW_CONST: st_const(c); break;
    case KW_DIM: st_dim(c); break;
    case KW_DATA: st_data(c); break;
    case KW_READ: st_read(c); break;
    case KW_RESTORE:
        emit8(c, OP_RESTORE);
        if (at_stmt_end(c)) emit32(c, 0);
        else emit_target(c, true);
        break;
    case KW_STOP: emit8(c, OP_STOP); break;
    case KW_CALL: st_call(c, true); break;
    case KW_ON: st_on(c); break;
    case KW_SHOW: st_show(c); break;
    case KW_HIDE:
        if (!asset_arg(c, 'N', NULL)) need(c, expr(c), 'n', "HIDE");
        emit_stmt(c, ST_SPRITEHIDE, 1);
        break;
    case KW_MOVE: st_move(c); break;
    case KW_PLAY: st_play(c); break;
    case KW_SFX:
        arg_of(c, 'S', "SFX");
        emit_stmt(c, ST_SFX, 1);
        break;
    case KW_SOUND: {
        static const NbKeyword k = {"SOUND", KK_STMT, ST_SOUND, 2, 2, "nn", 0, false};
        st_simple(c, &k);
        break;
    }
    case KW_LINE:
        if (accept_kw(c, KW_INPUT)) {
            st_input(c, true);
        } else {
            static const NbKeyword k = {"LINE", KK_STMT, ST_DRAWLINE, 4, 5, "nnnnn", 0, false};
            st_simple(c, &k);
        }
        break;
    case KW_RANDOMIZE: {
        static const NbKeyword k = {"RANDOMIZE", KK_STMT, ST_RANDOMIZE, 0, 1, "n", 0, false};
        st_simple(c, &k);
        break;
    }
    case KW_SWAP: st_swap(c); break;
    case KW_CLEAR: emit8(c, OP_CLEARVARS); break;
    case KW_RUN:
    case KW_LIST:
    case KW_NEW:
    case KW_LOAD:
    case KW_SAVE:
    case KW_DIR:
    case KW_BYE:
    case KW_EDIT:
    case KW_RENUM:
    case KW_CONT: st_ready_only(c, t); break;
    default: cerr_at(c, t->line, NULL, "%s can't start a statement", t->name);
    }
}

static void statements(C *c, bool single_if) {
    for (;;) {
        NbTok *t = peek(c);
        if (t->type == TK_EOL || t->type == TK_EOF) return;
        if (single_if && t_kw(t, KW_ELSE)) return;
        if (t_op(t, ':')) {
            next(c);
            continue;
        }
        statement(c);
        t = peek(c);
        if (t_op(t, ':')) {
            next(c);
            continue;
        }
        if (t->type == TK_EOL || t->type == TK_EOF) return;
        if (single_if && t_kw(t, KW_ELSE)) return;
        if (t_kw(t, KW_ELSE))
            cerr(c, "Put ELSE at the start of its own line, or use a one-line IF.",
                 "I didn't expect ELSE here");
        char b[64];
        cerr(c, NULL, "I didn't expect %s here", tok_text(c, t, b, sizeof b));
    }
}

/* ------------------------------------------------------------------ */
/* program                                                             */
/* ------------------------------------------------------------------ */

static void prepass(C *c) {
    for (int i = 0; i < c->tl.n; i++) {
        NbTok *t = &c->tl.toks[i];
        bool start = i == 0 || c->tl.toks[i - 1].type == TK_EOL || t_op(&c->tl.toks[i - 1], ':');
        if (!start) continue;
        bool isfunc;
        if (t_kw(t, KW_SUB)) isfunc = false;
        else if (t_kw(t, KW_FUNCTION) || t_kw(t, KW_DEF)) isfunc = true;
        else continue;
        NbTok *n = &c->tl.toks[i + 1];
        if (n->type != TK_IDENT) continue;
        if (find_sub(c, n->name) >= 0) continue; /* reported when compiled */
        c->subs = grow(c->subs, &c->subcap, c->nsubs, sizeof(Sub));
        Sub *s = &c->subs[c->nsubs++];
        memset(s, 0, sizeof *s);
        snprintf(s->name, sizeof s->name, "%s", n->name);
        s->isfunc = isfunc;
        s->ret = name_type(n->name);
        s->addr = -1;
        s->line = n->line;
        int j = i + 2;
        if (t_op(&c->tl.toks[j], '(')) {
            j++;
            while (c->tl.toks[j].type == TK_IDENT) {
                if (s->nparams >= MAX_PARAMS) {
                    c->pos = j;
                    cerr(c, NULL, "%s has too many parameters", s->name);
                }
                snprintf(s->pnames[s->nparams++], sizeof(Name), "%s", c->tl.toks[j].name);
                j++;
                if (!t_op(&c->tl.toks[j], ',')) break;
                j++;
            }
            if (!t_op(&c->tl.toks[j], ')')) {
                c->pos = j;
                cerr(c, "Write the parameters like SUB jump(height, speed).",
                     "I couldn't read the parameters of %s", s->name);
            }
        }
    }
}

static void check_blocks_closed(C *c) {
    if (c->nctl > 0) {
        Ctl *k = &c->ctl[c->nctl - 1];
        static const char *closers[] = {"END IF", "NEXT", "WEND", "LOOP", "END SELECT",
                                        "END REPEAT", "END SUB"};
        const char *closer = closers[k->kind];
        if (k->kind == CT_SUB && c->cur_sub >= 0 && c->subs[c->cur_sub].isfunc)
            closer = "END FUNCTION";
        if (k->kind == CT_REPEAT && k->repeat_kind == 0) closer = "UNTIL";
        cerr_at(c, k->line, NULL, "This %s is missing its %s",
                k->kind == CT_SUB && closer[4] == 'F' ? "FUNCTION" : ct_names[k->kind], closer);
    }
}

static void begin_line(C *c, int line) {
    c->lines = grow(c->lines, &c->linecap, c->nlines, sizeof(NbLinePc));
    c->lines[c->nlines].pc = c->size;
    c->lines[c->nlines].line = line;
    c->nlines++;
    if (line < c->nprog) {
        int32_t num = nb_program_number(c->prog, line);
        if (num != NB_NO_LINE) define_label(c, num, NULL, line);
    }
}

static void resolve(C *c) {
    for (int i = 0; i < c->nfix; i++) {
        LFix *f = &c->fixes[i];
        Label *found = NULL;
        for (int j = 0; j < c->nlabels; j++) {
            Label *l = &c->labels[j];
            if (f->num != NB_NO_LINE ? l->num == f->num
                                     : (l->num == NB_NO_LINE && strcmp(l->name, f->name) == 0)) {
                found = l;
                break;
            }
        }
        if (!found) {
            if (f->num != NB_NO_LINE)
                cerr_at(c, f->line, NULL, "There's no line %ld to go to", (long)f->num);
            cerr_at(c, f->line, "Labels are a name and a colon on their own line, like start:",
                    "There's no label called %s", f->name);
        }
        if (f->isdata) {
            patch32(c, f->pc, (uint32_t)found->dataidx);
            continue;
        }
        if (found->scope != f->scope)
            cerr_at(c, f->line, NULL, "GOTO and GOSUB can't jump into or out of a SUB");
        patch32(c, f->pc, found->addr);
    }
    for (int i = 0; i < c->nsubs; i++) {
        Sub *s = &c->subs[i];
        for (int j = 0; j < s->fixups.n; j++) patch32(c, (uint32_t)s->fixups.v[j], (uint32_t)s->addr);
    }
}

static void free_c(C *c) {
    free(c->tl.toks);
    free(c->bc);
    free(c->gnames);
    free(c->gtypes);
    free(c->anames);
    free(c->atypes);
    for (int i = 0; i < c->nsubs; i++) free(c->subs[i].fixups.v);
    free(c->subs);
    free(c->labels);
    free(c->fixes);
    free(c->consts);
    for (int i = 0; i < c->nctl; i++) free(c->ctl[i].exits.v);
    for (int i = 0; i < c->nstrs; i++) nb_str_release(c->strs[i]);
    free(c->strs);
    for (int i = 0; i < c->ndata; i++) nb_str_release(c->data[i].raw);
    free(c->data);
    free(c->lines);
}

NbCode *nb_compile(const NbProgram *prog, const char *immediate, NbError *err) {
    C *c = calloc(1, sizeof *c);
    if (!c) abort();
    c->prog = prog;
    c->nprog = nb_program_count(prog);
    c->imm = immediate;
    c->cur_sub = -1;
    c->err = err;
    memset(err, 0, sizeof *err);
    err->ok = true;
    err->line = -1;

    for (int i = 0; i < c->nprog; i++)
        if (!nb_lex_line(&c->tl, nb_program_text(prog, i), i, err)) goto fail_lex;
    if (immediate && !nb_lex_line(&c->tl, immediate, c->nprog, err)) goto fail_lex;
    {
        /* end marker */
        NbTokList *tl = &c->tl;
        if (tl->n == tl->cap) {
            tl->cap = tl->cap ? tl->cap * 2 : 16;
            tl->toks = realloc(tl->toks, (size_t)tl->cap * sizeof(NbTok));
            if (!tl->toks) abort();
        }
        memset(&tl->toks[tl->n], 0, sizeof(NbTok));
        tl->toks[tl->n].type = TK_EOF;
        tl->toks[tl->n].line = tl->n ? tl->toks[tl->n - 1].line : 0;
        tl->n++;
    }

    if (setjmp(c->jb)) {
        free_c(c);
        free(c);
        return NULL;
    }

    prepass(c);
    bool in_imm = false;
    uint32_t imm_entry = 0;
    while (peek(c)->type != TK_EOF) {
        NbTok *t = peek(c);
        if (t->line >= c->nprog && !in_imm) {
            check_blocks_closed(c);
            emit8(c, OP_END);
            in_imm = true;
            imm_entry = c->size;
        }
        begin_line(c, t->line);
        /* label: at the start of a line */
        if (t->type == TK_IDENT && t_op(peek2(c), ':') && find_sub(c, t->name) < 0) {
            define_label(c, NB_NO_LINE, t->name, t->line);
            next(c);
            next(c);
        }
        statements(c, false);
        if (peek(c)->type == TK_EOL) next(c);
    }
    check_blocks_closed(c);
    if (!in_imm) emit8(c, OP_END);
    emit8(c, OP_END);
    resolve(c);

    NbCode *code = calloc(1, sizeof *code);
    if (!code) abort();
    code->bc = c->bc;
    code->size = c->size;
    code->imm_entry = imm_entry;
    code->strs = c->strs;
    code->nstrs = c->nstrs;
    code->data = c->data;
    code->ndata = c->ndata;
    code->lines = c->lines;
    code->nlines = c->nlines;
    code->prog_lines = c->nprog;
    code->gtypes = c->gtypes;
    code->nglobals = c->ng;
    code->atypes = c->atypes;
    code->narrays = c->na;
    code->gnames = c->gnames;
    code->anames = c->anames;
    c->anames = NULL;
    c->bc = NULL;
    c->strs = NULL;
    c->nstrs = 0;
    c->data = NULL;
    c->ndata = 0;
    c->lines = NULL;
    c->gtypes = NULL;
    c->atypes = NULL;
    c->gnames = NULL;
    free_c(c);
    free(c);
    return code;

fail_lex:
    err->ok = false;
    if (err->line >= c->nprog) err->line = -1;
    free_c(c);
    free(c);
    return NULL;
}

void nb_code_free(NbCode *code) {
    if (!code) return;
    free(code->bc);
    for (int i = 0; i < code->nstrs; i++) nb_str_release(code->strs[i]);
    free(code->strs);
    for (int i = 0; i < code->ndata; i++) nb_str_release(code->data[i].raw);
    free(code->data);
    free(code->lines);
    free(code->gtypes);
    free(code->atypes);
    free(code->gnames);
    free(code->anames);
    free(code);
}

size_t nb_code_size(const NbCode *code) { return code->size; }

int nb_code_line_for_pc(const NbCode *code, uint32_t pc) {
    int lo = 0, hi = code->nlines - 1, best = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (code->lines[mid].pc <= pc) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    if (best < 0) return -1;
    int line = code->lines[best].line;
    return line >= code->prog_lines ? -1 : line;
}
