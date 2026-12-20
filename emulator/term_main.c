/*
 * Nate-bit desktop prototype: terminal front end
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Runs Nate-bit BASIC in a terminal. Text goes to the terminal; graphics
 * and sprites go to the video chip model, which can be saved as an image
 * with --screenshot. The SDL window that shows the screen live comes next.
 *
 *   natebit                      start at the READY prompt
 *   natebit game.bas             run a program, then exit
 *   natebit -i game.bas          load a program, then go to READY
 *   natebit --screenshot out.ppm game.bas
 *   natebit --trace game.bas     log video and sound commands to stderr
 */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "../firmware/main/basic/nb.h"
#include "../firmware/video/vchip.h"

typedef struct {
    VChip video;
    bool tty_out, tty_in;
    bool trace;
    struct timespec start;
} Term;

static volatile sig_atomic_t break_flag = 0;
static void on_sigint(int sig) {
    (void)sig;
    break_flag = 1;
}

static void t_write(NbHal *h, const char *s, size_t n) {
    (void)h;
    fwrite(s, 1, n, stdout);
}

static bool t_read_line(NbHal *h, char *buf, size_t cap) {
    (void)h;
    fflush(stdout);
    for (;;) {
        if (fgets(buf, (int)cap, stdin)) break;
        if (ferror(stdin) && errno == EINTR) {
            clearerr(stdin);
            continue;
        }
        return false;
    }
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    return true;
}

static int t_inkey(NbHal *h) {
    Term *t = h->user;
    if (!t->tty_in) return -1;
    fflush(stdout);
    struct termios old, raw;
    tcgetattr(0, &old);
    raw = old;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &raw);
    unsigned char c;
    ssize_t r = read(0, &c, 1);
    tcsetattr(0, TCSANOW, &old);
    return r == 1 ? c : -1;
}

static bool t_break(NbHal *h) {
    (void)h;
    if (break_flag) {
        break_flag = 0;
        return true;
    }
    return false;
}

static void t_video(NbHal *h, int cmd, const int32_t *a, int n) {
    Term *t = h->user;
    if (t->trace) {
        fprintf(stderr, "[video] %d", cmd);
        for (int i = 0; i < n; i++) fprintf(stderr, " %ld", (long)a[i]);
        fputc('\n', stderr);
    }
    vchip_command(&t->video, cmd, a, n);
    if (!t->tty_out) return;
    switch (cmd) {
    case NB_V_CLS: fputs("\x1b[2J\x1b[H", stdout); break;
    case NB_V_LOCATE: printf("\x1b[%ld;%ldH", (long)a[0], (long)a[1]); break;
    case NB_V_COLOR:
        printf("\x1b[38;5;%ldm", (long)(a[0] & 255));
        if (n > 1) printf("\x1b[48;5;%ldm", (long)(a[1] & 255));
        break;
    default: break;
    }
}

static int32_t t_query(NbHal *h, int cmd, const int32_t *a, int n) {
    Term *t = h->user;
    return vchip_query(&t->video, cmd, a, n);
}

static void t_sound(NbHal *h, int cmd, const int32_t *a, int n, const char *const *s, int ns) {
    Term *t = h->user;
    if (!t->trace) return;
    fprintf(stderr, "[sound] %d", cmd);
    for (int i = 0; i < n; i++) fprintf(stderr, " %ld", (long)a[i]);
    for (int i = 0; i < ns; i++) fprintf(stderr, " \"%s\"", s[i]);
    fputc('\n', stderr);
}

static int32_t t_input(NbHal *h, int cmd, int32_t arg) {
    (void)h;
    (void)cmd;
    (void)arg;
    return 0; /* no controllers in the terminal */
}

static void t_wait(NbHal *h, int frames) {
    (void)h;
    fflush(stdout);
    struct timespec ts = {0, 16666667L};
    while (frames-- > 0) nanosleep(&ts, NULL);
}

static uint32_t t_millis(NbHal *h) {
    Term *t = h->user;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((now.tv_sec - t->start.tv_sec) * 1000 + (now.tv_nsec - t->start.tv_nsec) / 1000000);
}

static char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    char *buf = malloc(cap);
    size_t r;
    while (buf && (r = fread(buf + n, 1, cap - n, f)) > 0) {
        n += r;
        if (n == cap) buf = realloc(buf, cap *= 2);
    }
    fclose(f);
    if (!buf) return NULL;
    *len = n;
    return buf;
}

static char *t_read_file(NbHal *h, const char *name, size_t *len) {
    (void)h;
    return slurp(name, len);
}

static bool t_write_file(NbHal *h, const char *name, const char *data, size_t len) {
    (void)h;
    FILE *f = fopen(name, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

static void t_dir(NbHal *h) {
    (void)h;
    DIR *d = opendir(".");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l > 4 && strcasecmp(e->d_name + l - 4, ".bas") == 0) printf("%s\n", e->d_name);
    }
    closedir(d);
}

static bool save_ppm(const VChip *v, const char *path) {
    static uint32_t rgb[VCHIP_W * VCHIP_H];
    vchip_render(v, rgb);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", VCHIP_W, VCHIP_H);
    for (int i = 0; i < VCHIP_W * VCHIP_H; i++) {
        unsigned char px[3] = {(unsigned char)(rgb[i] >> 16), (unsigned char)(rgb[i] >> 8), (unsigned char)rgb[i]};
        fwrite(px, 1, 3, f);
    }
    return fclose(f) == 0;
}

static void usage(void) {
    fputs("usage: natebit [-i] [--trace] [--screenshot file.ppm] [program.bas]\n", stderr);
}

int main(int argc, char **argv) {
    static Term term;
    const char *file = NULL, *shot = NULL;
    bool interactive = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-i") == 0) interactive = true;
        else if (strcmp(argv[i], "--trace") == 0) term.trace = true;
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) shot = argv[++i];
        else if (strcmp(argv[i], "--version") == 0) {
            puts("Nate-bit BASIC " NB_VERSION);
            return 0;
        } else if (argv[i][0] == '-') {
            usage();
            return 2;
        } else file = argv[i];
    }

    term.tty_out = isatty(1);
    term.tty_in = isatty(0);
    clock_gettime(CLOCK_MONOTONIC, &term.start);
    vchip_init(&term.video);

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sigint;
    sigaction(SIGINT, &sa, NULL);

    NbHal hal = {
        .user = &term,
        .write = t_write,
        .read_line = t_read_line,
        .inkey = t_inkey,
        .break_requested = t_break,
        .video = t_video,
        .video_query = t_query,
        .sound = t_sound,
        .input = t_input,
        .wait_frames = t_wait,
        .millis = t_millis,
        .read_file = t_read_file,
        .write_file = t_write_file,
        .dir = t_dir,
    };

    NbRepl *repl = nb_repl_new(&hal);
    int status = 0;
    if (file && !interactive) {
        size_t len;
        char *src = slurp(file, &len);
        if (!src) {
            fprintf(stderr, "natebit: can't read %s\n", file);
            return 2;
        }
        int st = nb_repl_run_source(repl, src, len);
        free(src);
        status = st == NB_RUN_ERROR ? 1 : 0;
    } else {
        if (file) {
            size_t len;
            char *src = slurp(file, &len);
            if (!src) {
                fprintf(stderr, "natebit: can't read %s\n", file);
                return 2;
            }
            nb_program_set_source(nb_repl_program(repl), src, len);
            free(src);
        }
        nb_repl_banner(repl);
        char line[1024];
        for (;;) {
            break_flag = 0;
            if (!t_read_line(&hal, line, sizeof line)) break;
            if (!nb_repl_line(repl, line)) break;
        }
    }
    if (term.tty_out) fputs("\x1b[0m", stdout);
    fflush(stdout);
    if (shot && !save_ppm(&term.video, shot)) {
        fprintf(stderr, "natebit: can't write %s\n", shot);
        status = 2;
    }
    nb_repl_free(repl);
    return status;
}
