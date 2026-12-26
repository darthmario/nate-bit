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
 *   natebit --wav out.wav game.bas   record the sound the program makes
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "../firmware/main/basic/nb.h"
#include "../firmware/video/vchip.h"
#include "../firmware/video/vsound.h"
#include "host.h"

typedef struct {
    VChip video;
    VSound sound;
    FILE *wav;
    uint32_t wav_samples;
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
    Term *t = h->user;
    fwrite(s, 1, n, stdout);
    vchip_text(&t->video, s, (int)n);
}

/* advance the sound model by some 60 Hz frames, recording if asked */
static void sound_frames(Term *t, int frames) {
    int16_t buf[VSOUND_RATE / 60];
    while (frames-- > 0) {
        vsound_render(&t->sound, buf, VSOUND_RATE / 60);
        if (t->wav) {
            fwrite(buf, 2, VSOUND_RATE / 60, t->wav);
            t->wav_samples += VSOUND_RATE / 60;
        }
    }
}

static void wav_header(FILE *f, uint32_t samples) {
    uint32_t bytes = samples * 2;
    unsigned char h[44] = "RIFF....WAVEfmt ";
    uint32_t v[] = {36 + bytes, 16, 1 | (1u << 16), VSOUND_RATE, VSOUND_RATE * 2, 2 | (16u << 16)};
    memcpy(h + 4, &v[0], 4);
    memcpy(h + 16, &v[1], 4);
    memcpy(h + 20, &v[2], 4);
    memcpy(h + 24, &v[3], 4);
    memcpy(h + 28, &v[4], 4);
    memcpy(h + 32, &v[5], 4);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &bytes, 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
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
    vsound_command(&t->sound, cmd, a, n, s, ns);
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

static void t_lights(NbHal *h, uint8_t bits) {
    Term *t = h->user;
    if (t->trace) fprintf(stderr, "[lights] %d\n", bits);
}

static void t_wait(NbHal *h, int frames) {
    Term *t = h->user;
    fflush(stdout);
    t->video.frame += (uint32_t)frames;
    sound_frames(t, frames);
    struct timespec ts = {0, 16666667L};
    while (frames-- > 0) nanosleep(&ts, NULL);
}

static uint32_t t_millis(NbHal *h) {
    Term *t = h->user;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((now.tv_sec - t->start.tv_sec) * 1000 + (now.tv_nsec - t->start.tv_nsec) / 1000000);
}

/* the built-in ROM: drive, and a folder standing in for the SD card */
static NbDrives drives = {.rom = rom_files};

static char *t_read_file(NbHal *h, const char *name, size_t *len, char *why) {
    return nbdrive_read(&drives, name, len, why);
}

static bool t_write_file(NbHal *h, const char *name, const char *data, size_t len, char *why) {
    return nbdrive_write(&drives, name, data, len, why);
}

static void t_dir(NbHal *h, const char *drive) { nbdrive_dir(&drives, h, drive); }

static void usage(void) {
    fputs("usage: natebit [-i] [--trace] [--sd folder] [--screenshot file.ppm] [--wav file.wav] [program.bas]\n"
          "  --sd folder    use this folder as the SD card (default: the current folder)\n",
          stderr);
}

int main(int argc, char **argv) {
    static Term term;
    const char *file = NULL, *shot = NULL, *wavname = NULL, *sd = ".";
    bool interactive = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-i") == 0) interactive = true;
        else if (strcmp(argv[i], "--trace") == 0) term.trace = true;
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) shot = argv[++i];
        else if (strcmp(argv[i], "--wav") == 0 && i + 1 < argc) wavname = argv[++i];
        else if (strcmp(argv[i], "--sd") == 0 && i + 1 < argc) sd = argv[++i];
        else if (strcmp(argv[i], "--version") == 0) {
            puts("Nate-bit BASIC " NB_VERSION);
            return 0;
        } else if (argv[i][0] == '-') {
            usage();
            return 2;
        } else file = argv[i];
    }

    drives.sd = host_sd_disk(sd);
    term.tty_out = isatty(1);
    term.tty_in = isatty(0);
    clock_gettime(CLOCK_MONOTONIC, &term.start);
    vchip_init(&term.video);
    vsound_init(&term.sound);
    if (wavname) {
        term.wav = fopen(wavname, "wb");
        if (!term.wav) {
            fprintf(stderr, "natebit: can't write %s\n", wavname);
            return 2;
        }
        wav_header(term.wav, 0);
    }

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
        .lights = t_lights,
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
        char *src = host_read_file(file, &len);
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
            char *src = host_read_file(file, &len);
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
    if (term.wav) {
        /* let music that is still playing finish, up to a minute */
        for (int i = 0; i < 3600 && vsound_busy(&term.sound); i++) sound_frames(&term, 1);
        wav_header(term.wav, term.wav_samples);
        fclose(term.wav);
    }
    if (shot && !host_save_ppm(&term.video, shot)) {
        fprintf(stderr, "natebit: can't write %s\n", shot);
        status = 2;
    }
    nb_repl_free(repl);
    return status;
}
