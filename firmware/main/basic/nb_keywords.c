/*
 * Nate-bit BASIC - keyword table
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Every reserved word lives here. Syntax words are handled by the compiler,
 * simple statements become one OP_STMT, and functions become one OP_BI.
 * Adding a new simple statement or function is one line here plus its case
 * in nb_vm.c.
 */
#include <string.h>

#include "nb_internal.h"

#define SYN(n, id) {n, KK_SYN, id, 0, 0, NULL, 0, false}
#define STM(n, id, mn, mx, ty) {n, KK_STMT, id, mn, mx, ty, 0, false}
#define FN(n, id, mn, mx, ty, r) {n, KK_FUNC, id, mn, mx, ty, r, false}
#define FNO(n, id, mn, mx, ty, r) {n, KK_FUNC, id, mn, mx, ty, r, true}

static const NbKeyword kws[] = {
    SYN("PRINT", KW_PRINT), SYN("?", KW_PRINT), SYN("INPUT", KW_INPUT), SYN("LET", KW_LET),
    SYN("IF", KW_IF), SYN("THEN", KW_THEN), SYN("ELSE", KW_ELSE), SYN("ELSEIF", KW_ELSEIF),
    SYN("ENDIF", KW_ENDIF), SYN("END", KW_END), SYN("GOTO", KW_GOTO), SYN("GOSUB", KW_GOSUB),
    SYN("RETURN", KW_RETURN), SYN("FOR", KW_FOR), SYN("TO", KW_TO), SYN("STEP", KW_STEP),
    SYN("NEXT", KW_NEXT), SYN("WHILE", KW_WHILE), SYN("WEND", KW_WEND), SYN("DO", KW_DO),
    SYN("LOOP", KW_LOOP), SYN("UNTIL", KW_UNTIL), SYN("SELECT", KW_SELECT),
    SYN("CASE", KW_CASE), SYN("IS", KW_IS), SYN("SUB", KW_SUB), SYN("FUNCTION", KW_FUNCTION),
    SYN("LOCAL", KW_LOCAL), SYN("EXIT", KW_EXIT), SYN("CONST", KW_CONST), SYN("DIM", KW_DIM),
    SYN("DATA", KW_DATA), SYN("READ", KW_READ), SYN("RESTORE", KW_RESTORE),
    SYN("REM", KW_REM), SYN("AND", KW_AND), SYN("OR", KW_OR), SYN("NOT", KW_NOT),
    SYN("XOR", KW_XOR), SYN("MOD", KW_MOD), SYN("STOP", KW_STOP), SYN("CALL", KW_CALL),
    SYN("DEF", KW_DEF), SYN("ON", KW_ON), SYN("AT", KW_AT), SYN("SHOW", KW_SHOW),
    SYN("HIDE", KW_HIDE), SYN("MOVE", KW_MOVE), SYN("PLAY", KW_PLAY), SYN("LINE", KW_LINE),
    SYN("SFX", KW_SFX), SYN("TRUE", KW_TRUE), SYN("FALSE", KW_FALSE), SYN("PI", KW_PI),
    SYN("SOUND", KW_SOUND), SYN("REPEAT", KW_REPEAT), SYN("SWAP", KW_SWAP), SYN("RANDOMIZE", KW_RANDOMIZE),
    SYN("CLEAR", KW_CLEAR),
    SYN("RUN", KW_RUN), SYN("LIST", KW_LIST), SYN("NEW", KW_NEW), SYN("LOAD", KW_LOAD),
    SYN("SAVE", KW_SAVE), SYN("DIR", KW_DIR), SYN("BYE", KW_BYE), SYN("EDIT", KW_EDIT),
    SYN("RENUM", KW_RENUM), SYN("CONT", KW_CONT),

    /* text screen */
    STM("CLS", ST_CLS, 0, 0, ""),
    STM("HOME", ST_CLS, 0, 0, ""), /* Applesoft */
    STM("LOCATE", ST_LOCATE, 2, 2, "nn"),
    STM("COLOR", ST_COLOR, 1, 2, "nn"),
    STM("COLOUR", ST_COLOR, 1, 2, "nn"),
    STM("BEEP", ST_BEEP, 0, 0, ""),
    /* graphics */
    STM("PLOT", ST_PLOT, 2, 3, "nnn"),
    STM("BOX", ST_BOX, 4, 6, "nnnnnn"),
    STM("CIRCLE", ST_CIRCLE, 3, 5, "nnnnn"),
    STM("PALETTE", ST_PALETTE, 4, 4, "nnnn"),
    /* sprites (SHOW, HIDE and MOVE are parsed by the compiler) */
    STM("SPRITE", ST_SPRITE, 3, 4, "nnnI"),
    /* sound */
    STM("VOLUME", ST_VOLUME, 1, 1, "n"),
    STM("STOPMUSIC", ST_STOPMUSIC, 0, 0, ""),
    /* the lights above the keyboard */
    STM("LIGHTS", ST_LIGHTS, 1, 1, "n"),
    /* timing */
    STM("WAIT", ST_WAIT, 1, 1, "n"),
    STM("FRAME", ST_FRAME, 0, 0, ""),

    /* math */
    FN("ABS", BI_ABS, 1, 1, "n", 'n'), FN("INT", BI_INT, 1, 1, "n", 'n'),
    FN("FIX", BI_FIX, 1, 1, "n", 'n'), FN("SGN", BI_SGN, 1, 1, "n", 'n'),
    FN("SQR", BI_SQR, 1, 1, "n", 'n'), FN("SIN", BI_SIN, 1, 1, "n", 'n'),
    FN("COS", BI_COS, 1, 1, "n", 'n'), FN("TAN", BI_TAN, 1, 1, "n", 'n'),
    FN("ATN", BI_ATN, 1, 1, "n", 'n'), FN("LOG", BI_LOG, 1, 1, "n", 'n'),
    FN("EXP", BI_EXP, 1, 1, "n", 'n'), FN("RND", BI_RND, 0, 1, "n", 'n'),
    FN("MIN", BI_MIN, 2, 2, "nn", 'n'), FN("MAX", BI_MAX, 2, 2, "nn", 'n'),
    /* strings */
    FN("LEFT$", BI_LEFT, 2, 2, "sn", 's'), FN("RIGHT$", BI_RIGHT, 2, 2, "sn", 's'),
    FN("MID$", BI_MID, 2, 3, "snn", 's'), FN("LEN", BI_LEN, 1, 1, "s", 'n'),
    FN("STR$", BI_STR, 1, 1, "n", 's'), FN("VAL", BI_VAL, 1, 1, "s", 'n'),
    FN("CHR$", BI_CHR, 1, 1, "n", 's'), FN("ASC", BI_ASC, 1, 1, "s", 'n'),
    FNO("INSTR", BI_INSTR, 2, 3, "nss", 'n'), FN("UCASE$", BI_UCASE, 1, 1, "s", 's'),
    FN("LCASE$", BI_LCASE, 1, 1, "s", 's'), FN("SPACE$", BI_SPACE, 1, 1, "n", 's'),
    FN("LTRIM$", BI_LTRIM, 1, 1, "s", 's'), FN("RTRIM$", BI_RTRIM, 1, 1, "s", 's'),
    FN("TRIM$", BI_TRIM, 1, 1, "s", 's'), FN("HEX$", BI_HEX, 1, 1, "n", 's'),
    FN("STRING$", BI_STRING, 2, 2, "ns", 's'),
    /* time and input */
    FN("TIMER", BI_TIMER, 0, 0, "", 'n'), FN("INKEY$", BI_INKEY, 0, 0, "", 's'),
    FN("JOY", BI_JOY, 1, 1, "n", 'n'), FN("BUTTON", BI_BUTTON, 1, 1, "n", 'n'),
    FN("KEY", BI_KEY, 1, 1, "n", 'n'),
    /* sprites and screen */
    FN("SPRITEX", BI_SPRITEX, 1, 1, "N", 'n'), FN("SPRITEY", BI_SPRITEY, 1, 1, "N", 'n'),
    FN("HIT", BI_HIT, 2, 2, "NN", 'n'), FN("POINT", BI_POINT, 2, 2, "nn", 'n'),
};

#define NKW (int)(sizeof kws / sizeof kws[0])

const NbKeyword *nb_kw_lookup(const char *upper) {
    for (int i = 0; i < NKW; i++)
        if (strcmp(kws[i].name, upper) == 0) return &kws[i];
    return NULL;
}

const NbKeyword *nb_kw_by_id(int kind, int id) {
    for (int i = 0; i < NKW; i++)
        if (kws[i].kind == kind && kws[i].id == id) return &kws[i];
    return NULL;
}

static int edit_distance(const char *a, const char *b) {
    int la = (int)strlen(a), lb = (int)strlen(b);
    if (la > 15 || lb > 15) return 99;
    int d[16][16];
    for (int i = 0; i <= la; i++) d[i][0] = i;
    for (int j = 0; j <= lb; j++) d[0][j] = j;
    for (int i = 1; i <= la; i++)
        for (int j = 1; j <= lb; j++) {
            int c = d[i - 1][j - 1] + (a[i - 1] != b[j - 1]);
            if (d[i - 1][j] + 1 < c) c = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < c) c = d[i][j - 1] + 1;
            /* swapped letters count as one slip */
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] &&
                d[i - 2][j - 2] + 1 < c)
                c = d[i - 2][j - 2] + 1;
            d[i][j] = c;
        }
    return d[la][lb];
}

const char *nb_kw_suggest(const char *upper) {
    const char *best = NULL;
    int bestd = 99;
    int len = (int)strlen(upper);
    for (int i = 0; i < NKW; i++) {
        if (kws[i].name[0] == '?') continue;
        int d = edit_distance(upper, kws[i].name);
        if (d < bestd) {
            bestd = d;
            best = kws[i].name;
        }
    }
    /* one slip for short words, two for longer ones */
    if (bestd <= (len >= 5 ? 2 : 1)) return best;
    return NULL;
}

static const char *images[] = {NULL, "CAT", "DOG", "STAR", "HEART", "BALL"};
static const char *sounds[] = {NULL, "BOING", "JUMP", "COIN", "ZAP", "CRASH"};

int nb_asset_image(const char *upper) {
    for (int i = 1; i < NB_IMG_COUNT; i++)
        if (strcmp(images[i], upper) == 0) return i;
    return 0;
}

int nb_asset_sound(const char *upper) {
    for (int i = 1; i < NB_SFX_COUNT; i++)
        if (strcmp(sounds[i], upper) == 0) return i;
    return 0;
}
