/*
 * Nate-bit BASIC - shared internals of the interpreter
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef NB_INTERNAL_H
#define NB_INTERNAL_H

#include "nb.h"

#define NB_MAXNAME 40

/* ------------------------------------------------------------------ */
/* Strings and values                                                  */
/* ------------------------------------------------------------------ */

NbStr *nb_str_new(const char *s, size_t len);
NbStr *nb_str_cstr(const char *s);
static inline void nb_str_retain(NbStr *s) { s->refs++; }
void nb_str_release(NbStr *s);

static inline NbValue nb_int(int32_t i) { NbValue v; v.t = NB_INT; v.u.i = i; return v; }
static inline NbValue nb_strv(NbStr *s) { NbValue v; v.t = NB_STRV; v.u.s = s; return v; }
/* a number: whole values that fit become integers, the rest floats */
NbValue nb_num(double d);
static inline double nb_tod(NbValue v) { return v.t == NB_INT ? (double)v.u.i : (double)v.u.f; }
static inline void nb_release(NbValue v) { if (v.t == NB_STRV) nb_str_release(v.u.s); }
static inline void nb_retain(NbValue v) { if (v.t == NB_STRV) nb_str_retain(v.u.s); }

/* format a number without padding; returns length */
int nb_fmt_num(NbValue v, char *buf, size_t cap);
/* parse the number at the start of s (VAL semantics); *ok false if none */
double nb_parse_num(const char *s, const char **end, bool *ok);

/* ------------------------------------------------------------------ */
/* Keywords                                                            */
/* ------------------------------------------------------------------ */

enum { KK_SYN, KK_STMT, KK_FUNC };

/* Syntax keywords handled directly by the compiler. */
enum {
    KW_PRINT = 1, KW_INPUT, KW_LET, KW_IF, KW_THEN, KW_ELSE, KW_ELSEIF, KW_ENDIF, KW_END,
    KW_GOTO, KW_GOSUB, KW_RETURN, KW_FOR, KW_TO, KW_STEP, KW_NEXT, KW_WHILE, KW_WEND,
    KW_DO, KW_LOOP, KW_UNTIL, KW_SELECT, KW_CASE, KW_IS, KW_SUB, KW_FUNCTION, KW_LOCAL,
    KW_EXIT, KW_CONST, KW_DIM, KW_DATA, KW_READ, KW_RESTORE, KW_REM, KW_AND, KW_OR,
    KW_NOT, KW_XOR, KW_MOD, KW_STOP, KW_CALL, KW_DEF, KW_ON, KW_AT, KW_SHOW, KW_HIDE,
    KW_MOVE, KW_PLAY, KW_LINE, KW_SFX, KW_TRUE, KW_FALSE, KW_PI, KW_SOUND, KW_REPEAT,
    KW_SWAP, KW_RANDOMIZE, KW_CLEAR,
    /* commands that only work at the READY prompt */
    KW_RUN, KW_LIST, KW_NEW, KW_LOAD, KW_SAVE, KW_DIR, KW_BYE, KW_EDIT, KW_RENUM, KW_CONT,
    KW_COUNT_
};

/* Statements compiled to OP_STMT (simple argument lists). */
enum {
    ST_CLS = 1, ST_LOCATE, ST_COLOR, ST_PLOT, ST_DRAWLINE, ST_BOX, ST_CIRCLE, ST_PALETTE,
    ST_SPRITE, ST_SPRITESHOW, ST_SPRITEHIDE, ST_SPRITEMOVE, ST_SFX, ST_SOUND, ST_PLAY,
    ST_VOLUME, ST_STOPMUSIC, ST_WAIT, ST_FRAME, ST_RANDOMIZE, ST_BEEP, ST_LIGHTS,
};

/* Built-in functions compiled to OP_BI. */
enum {
    BI_ABS = 1, BI_INT, BI_FIX, BI_SGN, BI_SQR, BI_SIN, BI_COS, BI_TAN, BI_ATN, BI_LOG,
    BI_EXP, BI_RND, BI_MIN, BI_MAX, BI_LEFT, BI_RIGHT, BI_MID, BI_LEN, BI_STR, BI_VAL,
    BI_CHR, BI_ASC, BI_INSTR, BI_UCASE, BI_LCASE, BI_SPACE, BI_LTRIM, BI_RTRIM, BI_TRIM,
    BI_HEX, BI_STRING, BI_TIMER, BI_INKEY, BI_JOY, BI_BUTTON, BI_KEY, BI_SPRITEX,
    BI_SPRITEY, BI_HIT, BI_POINT,
};

typedef struct {
    const char *name;
    uint8_t kind; /* KK_* */
    uint8_t id;   /* KW_*, ST_* or BI_* */
    /* for KK_STMT and KK_FUNC: */
    int8_t minargs, maxargs;
    const char *types; /* per argument: n number, s string, I image, S sound, N sprite */
    char ret;          /* KK_FUNC: 'n' or 's' */
    bool optfirst;     /* optional argument is the first, not the last */
} NbKeyword;

const NbKeyword *nb_kw_lookup(const char *upper);
const NbKeyword *nb_kw_by_id(int kind, int id);
/* best "did you mean" match among keywords, or NULL */
const char *nb_kw_suggest(const char *upper);
/* image or sound asset id by name, or 0 */
int nb_asset_image(const char *upper);
int nb_asset_sound(const char *upper);

/* ------------------------------------------------------------------ */
/* Lexer                                                               */
/* ------------------------------------------------------------------ */

enum {
    TK_EOF, TK_EOL, TK_NUM, TK_STR, TK_IDENT, TK_KW, TK_OP, TK_DATA,
};
/* multi-character operators */
enum { OPC_LE = 1, OPC_GE, OPC_NE };

typedef struct {
    uint8_t type;
    uint16_t kw;    /* TK_KW: kind << 8 | id */
    char op;        /* TK_OP: + - * / \ ^ = < > ( ) , ; : # or OPC_* */
    bool isf;       /* TK_NUM: floating point literal */
    int line;       /* program line index (or nlines for immediate) */
    int start, end; /* byte offsets in the line text (TK_STR: inside quotes) */
    int32_t ival;
    float fval;
    char name[NB_MAXNAME + 2]; /* TK_IDENT: upper case with suffix */
} NbTok;

typedef struct {
    NbTok *toks;
    int n, cap;
} NbTokList;

/* tokenize one line, appending to the list; returns false with err set */
bool nb_lex_line(NbTokList *tl, const char *text, int line, NbError *err);

/* ------------------------------------------------------------------ */
/* Bytecode                                                            */
/* ------------------------------------------------------------------ */

enum {
    OP_END = 0, OP_STOP, OP_NOP,
    OP_PUSHI,   /* i32 */
    OP_PUSHF,   /* f32 */
    OP_PUSHS,   /* u16 string constant */
    OP_POP,
    OP_LOADG,   /* u16 */
    OP_STOREG,  /* u16 */
    OP_LOADL,   /* u16 */
    OP_STOREL,  /* u16 */
    OP_TOINT,   /* truncate number for % variables */
    OP_ALOAD,   /* u16 array, u8 dims */
    OP_ASTORE,  /* u16 array, u8 dims (value on top of indices) */
    OP_DIM,     /* u16 array, u8 dims */
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_IDIV, OP_MOD, OP_POW, OP_NEG,
    OP_CONCAT,
    OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE,
    OP_AND, OP_OR, OP_XOR, OP_NOT,
    OP_JMP,     /* u32 */
    OP_JZ,      /* u32: pop, jump if zero */
    OP_JNZ,     /* u32: pop, jump if not zero */
    OP_FORTEST, /* pops var, limit, step: pushes -1 while the loop goes on */
    OP_GOSUB,   /* u32 */
    OP_RETURN,
    OP_ON,      /* u8 gosub flag, u8 count, count x u32 */
    OP_CALL,    /* u32 address, u8 argc */
    OP_ENTER,   /* u16 locals */
    OP_RET,
    OP_RETF,
    OP_PRINT, OP_PRINTZONE, OP_PRINTNL, OP_PRINTTAB, OP_PRINTSPC,
    OP_INPUT,    /* u8 flags (1 prompt on stack, 2 no "?", 4 whole line), u8 count, count x type */
    OP_INPUTGET, /* u8 index */
    OP_READ,     /* u8 type 'n' or 's' */
    OP_RESTORE,  /* u32 data index */
    OP_BI,       /* u8 id, u8 argc */
    OP_STMT,     /* u8 id, u8 argc */
    OP_CLEARVARS,
    OP_SWAPG,    /* u16, u16 */
    OP_SWAPL,    /* u16, u16 */
    OP_COUNT_
};

typedef struct {
    NbStr *raw; /* text as written */
    bool isnum;
    NbValue num;
} NbDataItem;

typedef struct {
    uint32_t pc;
    int line;
} NbLinePc;

struct NbCode {
    uint8_t *bc;
    uint32_t size;
    uint32_t imm_entry; /* 0 if none */
    NbStr **strs;
    int nstrs;
    NbDataItem *data;
    int ndata;
    NbLinePc *lines;
    int nlines;
    int prog_lines; /* number of program lines; larger indices are immediate */
    char *gtypes;   /* per global: 's' string, else numeric */
    int nglobals;
    char *atypes;   /* per array */
    int narrays;
    char (*gnames)[NB_MAXNAME + 2];
    char (*anames)[NB_MAXNAME + 2];
};

int nb_code_line_for_pc(const NbCode *code, uint32_t pc);
/* current text column, so READY can start on a fresh line */
int nb_vm_column(const NbVM *vm);
void nb_vm_set_column(NbVM *vm, int col);

#endif
