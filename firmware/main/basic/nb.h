/*
 * Nate-bit BASIC - public interface
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The interpreter is portable C11 with no global state: everything lives in
 * the NbProgram, NbCode, NbVM and NbRepl objects, and all contact with the
 * outside world goes through an NbHal supplied by the platform (the desktop
 * build today, the RP2350 kernel later).
 */
#ifndef NB_H
#define NB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NB_VERSION "0.1.0"

/* ------------------------------------------------------------------ */
/* Values                                                              */
/* ------------------------------------------------------------------ */

typedef struct NbStr {
    uint32_t refs;
    uint32_t len;
    char data[]; /* always NUL terminated */
} NbStr;

enum { NB_INT = 0, NB_FLT = 1, NB_STRV = 2 };

typedef struct {
    uint8_t t;
    union {
        int32_t i;
        float f;
        NbStr *s;
    } u;
} NbValue;

/* ------------------------------------------------------------------ */
/* Platform layer                                                      */
/* ------------------------------------------------------------------ */

/* Commands sent to the video chip. On hardware each one becomes a small
 * packet on the SPI link; on the desktop they go straight to the model in
 * firmware/video. Arguments are 32-bit integers. */
enum {
    NB_V_CLS = 1,      /* clear text and bitmap layers */
    NB_V_LOCATE,       /* row, col (1-based) */
    NB_V_COLOR,        /* fg [, bg] */
    NB_V_PLOT,         /* x, y [, c] */
    NB_V_LINE,         /* x1, y1, x2, y2 [, c] */
    NB_V_BOX,          /* x1, y1, x2, y2 [, c [, fill]] */
    NB_V_CIRCLE,       /* x, y, r [, c [, fill]] */
    NB_V_PALETTE,      /* index, r, g, b */
    NB_V_SPRITE,       /* n, x, y [, image] : place and show */
    NB_V_SPRITE_SHOW,  /* n, visible */
    NB_V_SPRITE_MOVE,  /* n, x, y */
    NB_V_SPRITE_IMAGE, /* n, image */
};

/* Queries answered by the video chip. */
enum {
    NB_Q_SPRITEX = 1, /* n */
    NB_Q_SPRITEY,     /* n */
    NB_Q_HIT,         /* a, b : -1 if the two sprites overlap */
    NB_Q_POINT,       /* x, y : colour at pixel */
};

/* Commands sent to the sound side of the video chip. */
enum {
    NB_S_SFX = 1, /* id */
    NB_S_SOUND,   /* frequency Hz, duration in frames */
    NB_S_PLAY,    /* 1-4 MML strings */
    NB_S_VOLUME,  /* 0-15 */
    NB_S_STOP,
};

/* Input queries. */
enum {
    NB_I_JOY = 1, /* port: bits 1 up, 2 down, 4 left, 8 right, 16 fire */
    NB_I_BUTTON,  /* port: -1 if fire pressed */
    NB_I_KEY,     /* key code: -1 if held down */
};

/* Built-in sprite images and sounds ("built-in friends"). */
enum { NB_IMG_CAT = 1, NB_IMG_DOG, NB_IMG_STAR, NB_IMG_HEART, NB_IMG_BALL, NB_IMG_COUNT };
enum { NB_SFX_BOING = 1, NB_SFX_JUMP, NB_SFX_COIN, NB_SFX_ZAP, NB_SFX_CRASH, NB_SFX_COUNT };

typedef struct NbHal NbHal;
struct NbHal {
    void *user;
    /* text output (the text layer) */
    void (*write)(NbHal *h, const char *s, size_t n);
    /* read one line of input, without the newline; false at end of input */
    bool (*read_line)(NbHal *h, char *buf, size_t cap);
    /* next key press, or -1 if none is waiting */
    int (*inkey)(NbHal *h);
    /* true once if ESC / BREAK / Ctrl-C was pressed since the last call */
    bool (*break_requested)(NbHal *h);
    void (*video)(NbHal *h, int cmd, const int32_t *args, int n);
    int32_t (*video_query)(NbHal *h, int cmd, const int32_t *args, int n);
    void (*sound)(NbHal *h, int cmd, const int32_t *args, int n, const char *const *strs, int nstr);
    int32_t (*input)(NbHal *h, int cmd, int32_t arg);
    /* optional: the eight program lights, one bit each; bit 7 is the leftmost */
    void (*lights)(NbHal *h, uint8_t bits);
    /* block until the given number of 60 Hz frames have passed */
    void (*wait_frames)(NbHal *h, int frames);
    uint32_t (*millis)(NbHal *h);
    /* optional: file access for LOAD/SAVE (NULL = not available). On
     * failure, why (NB_WHY_CAP bytes) may get a friendly reason. */
    char *(*read_file)(NbHal *h, const char *name, size_t *len, char *why);
    bool (*write_file)(NbHal *h, const char *name, const char *data, size_t len, char *why);
    /* optional: list files for DIR; drive is what followed DIR, unquoted */
    void (*dir)(NbHal *h, const char *drive);
};

#define NB_WHY_CAP 96

/* ------------------------------------------------------------------ */
/* Errors                                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    bool ok;
    int line; /* index into the program, or -1 for the immediate line */
    char msg[160];
    char hint[96];
} NbError;

/* ------------------------------------------------------------------ */
/* Program store: the lines as typed                                   */
/* ------------------------------------------------------------------ */

typedef struct NbProgram NbProgram;

#define NB_NO_LINE (-1)

NbProgram *nb_program_new(void);
void nb_program_free(NbProgram *p);
void nb_program_clear(NbProgram *p);
int nb_program_count(const NbProgram *p);
const char *nb_program_text(const NbProgram *p, int i);
int32_t nb_program_number(const NbProgram *p, int i);
/* add, replace or (with empty text) delete a numbered line */
void nb_program_enter(NbProgram *p, int32_t number, const char *text);
/* append a line, numbered or not, at the end (used when loading files) */
void nb_program_append(NbProgram *p, int32_t number, const char *text);
/* replace the program with the text of a .BAS file */
void nb_program_set_source(NbProgram *p, const char *src, size_t len);
/* the program as text, as it would be saved; caller frees */
char *nb_program_to_source(const NbProgram *p, size_t *len);
/* "line 40" or "line 3" (position) for error messages */
void nb_program_line_name(const NbProgram *p, int index, char *buf, size_t cap);

/* ------------------------------------------------------------------ */
/* Compiler and virtual machine                                        */
/* ------------------------------------------------------------------ */

typedef struct NbCode NbCode;
typedef struct NbVM NbVM;

/* Compile the program, plus an optional immediate-mode line appended after
 * it. Returns NULL and fills err on failure. */
NbCode *nb_compile(const NbProgram *prog, const char *immediate, NbError *err);
void nb_code_free(NbCode *code);
/* bytecode size, for tests and MEM */
size_t nb_code_size(const NbCode *code);

enum { NB_RUN_END = 0, NB_RUN_STOP, NB_RUN_BREAK, NB_RUN_ERROR };

NbVM *nb_vm_new(NbHal *hal);
void nb_vm_free(NbVM *vm);
/* forget all variables and arrays */
void nb_vm_clear(NbVM *vm);
/* run from the start of the program (RUN) */
int nb_vm_run(NbVM *vm, const NbCode *code, NbError *err);
/* run the immediate line compiled into code, keeping variables */
int nb_vm_run_immediate(NbVM *vm, const NbCode *code, NbError *err);

/* ------------------------------------------------------------------ */
/* READY prompt                                                        */
/* ------------------------------------------------------------------ */

typedef struct NbRepl NbRepl;

NbRepl *nb_repl_new(NbHal *hal);
void nb_repl_free(NbRepl *r);
void nb_repl_banner(NbRepl *r);
/* handle one typed line; returns false when the user asks to quit */
bool nb_repl_line(NbRepl *r, const char *line);
/* load source text and run it, printing any error; returns NB_RUN_* */
int nb_repl_run_source(NbRepl *r, const char *src, size_t len);
NbProgram *nb_repl_program(NbRepl *r);

/* helpers shared with platforms */
void nb_print_error(NbHal *hal, const NbProgram *prog, const NbError *err);

#endif
