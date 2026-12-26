/*
 * Nate-bit desktop emulator: SDL front end
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A window showing the 320x240 screen, with sound and controllers, and the
 * eight program lights below it (not in full screen). BASIC
 * runs on its own thread, the way it runs on its own chip on the real
 * machine; this thread plays the part of the video chip, drawing 60 frames
 * a second and reading the keyboard and gamepads.
 *
 *   natebit-sdl                  the READY prompt in a window
 *   natebit-sdl game.bas         run a program, then stay at READY
 *
 * Keys: ESC stops a running program, F11 or Alt+Enter toggles full screen.
 * F1 to F4 are the START, SELECT, OPTION and HELP keys.
 * Arrow keys and Space (or Z) act as joystick 1, so games work without a pad.
 */
#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../firmware/main/basic/nb.h"
#include "../firmware/main/keyboard/keyboard.h"
#include "../firmware/video/vchip.h"
#include "../firmware/video/vsound.h"
#include "host.h"

#define KEYQ 256
#define MAX_PADS 4
#define SCALE 3
#define LIGHTS_H 12 /* the strip under the screen with the program lights */

typedef struct {
    SDL_mutex *lock;
    SDL_cond *tick; /* signalled every frame and on every key */
    VChip video;
    VSound sound;
    SDL_AudioDeviceID audio;
    int keyq[KEYQ];
    int khead, ktail;
    bool held[256];
    uint8_t pad[MAX_PADS]; /* JOY bits per port */
    SDL_GameController *pads[MAX_PADS];
    uint8_t lights; /* bit 7 is the leftmost */
    bool brk, quit;
    uint32_t frame;
    Uint32 start;
    bool echo;
    const char *file;
    const char *type; /* keys to type at start, for testing */
} Emu;

/* ------------------------------------------------------------------ */
/* BASIC's side: the platform hooks, called on the BASIC thread        */
/* ------------------------------------------------------------------ */

static void e_write(NbHal *h, const char *s, size_t n) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    vchip_text(&e->video, s, (int)n);
    SDL_UnlockMutex(e->lock);
    if (e->echo) fwrite(s, 1, n, stdout);
}

static int pop_key(Emu *e) {
    if (e->khead == e->ktail) return -1;
    int k = e->keyq[e->ktail];
    e->ktail = (e->ktail + 1) % KEYQ;
    return k;
}

static bool e_read_line(NbHal *h, char *buf, size_t cap) {
    Emu *e = h->user;
    size_t len = 0;
    SDL_LockMutex(e->lock);
    e->video.cursor_on = true;
    for (;;) {
        if (e->quit) {
            e->video.cursor_on = false;
            SDL_UnlockMutex(e->lock);
            return false;
        }
        int k = pop_key(e);
        if (k < 0) {
            SDL_CondWait(e->tick, e->lock);
            continue;
        }
        if (k == '\r' || k == '\n') {
            vchip_text(&e->video, "\n", 1);
            break;
        }
        if (k == 8) {
            if (len > 0) {
                len--;
                vchip_text(&e->video, "\b", 1);
            }
        } else if (k >= 32 && k < 127 && len + 1 < cap) {
            char c = (char)k;
            buf[len++] = c;
            vchip_text(&e->video, &c, 1);
        }
    }
    e->video.cursor_on = false;
    e->brk = false; /* ESC while typing isn't a break */
    SDL_UnlockMutex(e->lock);
    buf[len] = 0;
    if (e->echo) printf("%s\n", buf);
    return true;
}

static int e_inkey(NbHal *h) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    int k = pop_key(e);
    SDL_UnlockMutex(e->lock);
    return k;
}

static bool e_break(NbHal *h) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    bool b = e->brk || e->quit;
    e->brk = false;
    SDL_UnlockMutex(e->lock);
    return b;
}

static void e_video(NbHal *h, int cmd, const int32_t *a, int n) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    vchip_command(&e->video, cmd, a, n);
    SDL_UnlockMutex(e->lock);
}

static int32_t e_query(NbHal *h, int cmd, const int32_t *a, int n) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    int32_t r = vchip_query(&e->video, cmd, a, n);
    SDL_UnlockMutex(e->lock);
    return r;
}

static void e_sound(NbHal *h, int cmd, const int32_t *a, int n, const char *const *s, int ns) {
    Emu *e = h->user;
    if (e->audio) SDL_LockAudioDevice(e->audio);
    vsound_command(&e->sound, cmd, a, n, s, ns);
    if (e->audio) SDL_UnlockAudioDevice(e->audio);
}

static int32_t e_input(NbHal *h, int cmd, int32_t arg) {
    Emu *e = h->user;
    int32_t r = 0;
    SDL_LockMutex(e->lock);
    if (cmd == NB_I_JOY || cmd == NB_I_BUTTON) {
        int port = arg < 1 ? 1 : arg;
        uint8_t bits = port <= MAX_PADS ? e->pad[port - 1] : 0;
        if (port == 1) {
            /* the keyboard is always joystick 1 too */
            if (e->held[KC_UP]) bits |= 1;
            if (e->held[KC_DOWN]) bits |= 2;
            if (e->held[KC_LEFT]) bits |= 4;
            if (e->held[KC_RIGHT]) bits |= 8;
            if (e->held[' '] || e->held['Z']) bits |= 16;
        }
        r = cmd == NB_I_JOY ? bits : (bits & 16) ? -1 : 0;
    } else if (cmd == NB_I_KEY) {
        int k = arg >= 'a' && arg <= 'z' ? arg - 32 : arg;
        r = k >= 0 && k < 256 && e->held[k] ? -1 : 0;
    }
    SDL_UnlockMutex(e->lock);
    return r;
}

static void e_lights(NbHal *h, uint8_t bits) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    e->lights = bits;
    SDL_UnlockMutex(e->lock);
}

static void e_wait(NbHal *h, int frames) {
    Emu *e = h->user;
    SDL_LockMutex(e->lock);
    uint32_t target = e->frame + (uint32_t)frames;
    while ((int32_t)(target - e->frame) > 0 && !e->brk && !e->quit) SDL_CondWait(e->tick, e->lock);
    SDL_UnlockMutex(e->lock);
}

static uint32_t e_millis(NbHal *h) {
    Emu *e = h->user;
    return SDL_GetTicks() - e->start;
}

/* the built-in ROM: drive, and a folder standing in for the SD card */
static NbDrives drives = {.rom = rom_files};

static char *e_read_file(NbHal *h, const char *name, size_t *len, char *why) {
    return nbdrive_read(&drives, name, len, why);
}

static bool e_write_file(NbHal *h, const char *name, const char *data, size_t len, char *why) {
    return nbdrive_write(&drives, name, data, len, why);
}

static void e_dir(NbHal *h, const char *drive) { nbdrive_dir(&drives, h, drive); }

static int basic_thread(void *arg) {
    Emu *e = arg;
    NbHal hal = {
        .user = e,
        .write = e_write,
        .read_line = e_read_line,
        .inkey = e_inkey,
        .break_requested = e_break,
        .video = e_video,
        .video_query = e_query,
        .sound = e_sound,
        .input = e_input,
        .lights = e_lights,
        .wait_frames = e_wait,
        .millis = e_millis,
        .read_file = e_read_file,
        .write_file = e_write_file,
        .dir = e_dir,
    };
    NbRepl *repl = nb_repl_new(&hal);
    nb_repl_banner(repl);
    if (e->file) {
        size_t len;
        char *src = host_read_file(e->file, &len);
        if (src) {
            nb_repl_run_source(repl, src, len);
            free(src);
            e_write(&hal, "READY.\n", 7);
        } else {
            char msg[300];
            snprintf(msg, sizeof msg, "Oops! I can't find the file %s.\nREADY.\n", e->file);
            e_write(&hal, msg, strlen(msg));
        }
    }
    char line[256];
    while (e_read_line(&hal, line, sizeof line))
        if (!nb_repl_line(repl, line)) break;
    nb_repl_free(repl);
    SDL_LockMutex(e->lock);
    e->quit = true;
    SDL_UnlockMutex(e->lock);
    SDL_Event q;
    q.type = SDL_QUIT;
    SDL_PushEvent(&q);
    return 0;
}

/* ------------------------------------------------------------------ */
/* the video chip's side: window, keys, pads, sound                    */
/* ------------------------------------------------------------------ */

static void audio_cb(void *user, Uint8 *stream, int len) {
    Emu *e = user;
    vsound_render(&e->sound, (int16_t *)stream, len / 2);
}

static void push_key(Emu *e, int k) {
    int next = (e->khead + 1) % KEYQ;
    if (next == e->ktail) return; /* full: drop it */
    e->keyq[e->khead] = k;
    e->khead = next;
}

static int key_code(SDL_Keycode sym) {
    if (sym >= 'a' && sym <= 'z') return sym - 32;
    if (sym >= 32 && sym < 127) return sym;
    switch (sym) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return 13;
    case SDLK_ESCAPE: return 27;
    case SDLK_BACKSPACE: return 8;
    case SDLK_UP: return KC_UP;
    case SDLK_DOWN: return KC_DOWN;
    case SDLK_LEFT: return KC_LEFT;
    case SDLK_RIGHT: return KC_RIGHT;
    case SDLK_TAB: return KC_TAB;
    case SDLK_END: return KC_END;
    case SDLK_INSERT: return KC_INS;
    case SDLK_DELETE: return KC_DEL;
    case SDLK_F1: return KC_START;
    case SDLK_F2: return KC_SELECT;
    case SDLK_F3: return KC_OPTION;
    case SDLK_F4: return KC_HELP;
    case SDLK_LSHIFT:
    case SDLK_RSHIFT: return KC_SHIFT;
    case SDLK_LCTRL:
    case SDLK_RCTRL: return KC_CTRL;
    case SDLK_LALT:
    case SDLK_RALT: return KC_ALT;
    case SDLK_CAPSLOCK: return KC_CAPS;
    default: return -1;
    }
}

static void open_pad(Emu *e, int index) {
    if (!SDL_IsGameController(index)) return;
    for (int i = 0; i < MAX_PADS; i++)
        if (!e->pads[i]) {
            e->pads[i] = SDL_GameControllerOpen(index);
            return;
        }
}

static void close_pad(Emu *e, SDL_JoystickID id) {
    for (int i = 0; i < MAX_PADS; i++)
        if (e->pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(e->pads[i])) == id) {
            SDL_GameControllerClose(e->pads[i]);
            e->pads[i] = NULL;
        }
}

static uint8_t read_pad(SDL_GameController *p) {
    if (!p) return 0;
    const int dead = 12000;
    int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
    int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
    uint8_t b = 0;
    if (ay < -dead || SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= 1;
    if (ay > dead || SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= 2;
    if (ax < -dead || SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= 4;
    if (ax > dead || SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= 8;
    if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_A) ||
        SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_B))
        b |= 16;
    return b;
}

static void usage(void) {
    fputs("usage: natebit-sdl [--echo] [--frames N] [--sd folder] [--screenshot file.ppm] [--type TEXT] [program.bas]\n"
          "  --sd folder    use this folder as the SD card (default: the current folder)\n"
          "  --echo         also print the screen's text to the terminal\n"
          "  --frames N     quit after N frames (for tests)\n"
          "  --screenshot   save the screen when quitting\n"
          "  --type TEXT    type these keys at start; \\n is Enter\n",
          stderr);
}

int main(int argc, char **argv) {
    static Emu emu;
    Emu *e = &emu;
    const char *shot = NULL, *sd = ".";
    long max_frames = -1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--echo") == 0) e->echo = true;
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) shot = argv[++i];
        else if (strcmp(argv[i], "--type") == 0 && i + 1 < argc) e->type = argv[++i];
        else if (strcmp(argv[i], "--sd") == 0 && i + 1 < argc) sd = argv[++i];
        else if (argv[i][0] == '-') {
            usage();
            return 2;
        } else e->file = argv[i];
    }

    drives.sd = host_sd_disk(sd);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        /* sound or controllers missing is fine; no video is not */
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            fprintf(stderr, "natebit-sdl: %s\n", SDL_GetError());
            return 1;
        }
    }
    vchip_init(&e->video);
    vsound_init(&e->sound);
    e->lock = SDL_CreateMutex();
    e->tick = SDL_CreateCond();
    e->start = SDL_GetTicks();

    SDL_Window *win = SDL_CreateWindow("Nate-bit", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       VCHIP_W * SCALE, (VCHIP_H + LIGHTS_H) * SCALE, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture *tex = NULL;
    if (ren) {
        SDL_RenderSetLogicalSize(ren, VCHIP_W, VCHIP_H + LIGHTS_H);
        SDL_RenderSetIntegerScale(ren, SDL_TRUE);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, VCHIP_W, VCHIP_H);
    } else {
        fprintf(stderr, "natebit-sdl: no window (%s); running without a display\n", SDL_GetError());
    }

    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = VSOUND_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audio_cb;
    want.userdata = e;
    e->audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (e->audio) SDL_PauseAudioDevice(e->audio, 0);
    else fprintf(stderr, "natebit-sdl: no sound (%s)\n", SDL_GetError());

    for (int i = 0; i < SDL_NumJoysticks(); i++) open_pad(e, i);

    if (e->type) {
        for (const char *p = e->type; *p; p++) {
            if (p[0] == '\\' && p[1] == 'n') {
                push_key(e, 13);
                p++;
            } else {
                push_key(e, (unsigned char)*p);
            }
        }
    }

    SDL_StartTextInput();
    SDL_Thread *basic = SDL_CreateThread(basic_thread, "basic", e);
    static uint32_t pixels[VCHIP_W * VCHIP_H];
    Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 next = SDL_GetPerformanceCounter();
    bool running = true;
    long frames = 0;

    while (running) {
        SDL_Event ev;
        SDL_LockMutex(e->lock);
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_QUIT:
                running = false;
                e->quit = true;
                break;
            case SDL_TEXTINPUT:
                for (const char *p = ev.text.text; *p; p++)
                    if ((unsigned char)*p < 128) push_key(e, (unsigned char)*p);
                break;
            case SDL_KEYDOWN: {
                SDL_Keycode sym = ev.key.keysym.sym;
                if (sym == SDLK_F11 || (sym == SDLK_RETURN && (ev.key.keysym.mod & KMOD_ALT))) {
                    if (win && !ev.key.repeat) {
                        bool fs = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                        SDL_SetWindowFullscreen(win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                        /* full screen has no lights, so the picture can be bigger */
                        if (ren) SDL_RenderSetLogicalSize(ren, VCHIP_W, VCHIP_H + (fs ? LIGHTS_H : 0));
                    }
                    break;
                }
                int k = key_code(sym);
                if (k >= 0 && k < 256) e->held[k] = true;
                if (sym == SDLK_ESCAPE) e->brk = true;
                /* printable keys arrive as SDL_TEXTINPUT; the rest go here */
                if ((k > 0 && k < 32) || (k >= KC_UP && k < KC_SHIFT)) push_key(e, k);
                break;
            }
            case SDL_KEYUP: {
                int k = key_code(ev.key.keysym.sym);
                if (k >= 0 && k < 256) e->held[k] = false;
                break;
            }
            case SDL_CONTROLLERDEVICEADDED: open_pad(e, ev.cdevice.which); break;
            case SDL_CONTROLLERDEVICEREMOVED: close_pad(e, ev.cdevice.which); break;
            default: break;
            }
        }
        for (int i = 0; i < MAX_PADS; i++) e->pad[i] = read_pad(e->pads[i]);
        e->frame++;
        e->video.frame++;
        vchip_render(&e->video, pixels);
        uint8_t lights = e->lights;
        SDL_CondBroadcast(e->tick);
        SDL_UnlockMutex(e->lock);

        if (ren) {
            SDL_UpdateTexture(tex, NULL, pixels, VCHIP_W * 4);
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            SDL_Rect screen = {0, 0, VCHIP_W, VCHIP_H};
            SDL_RenderCopy(ren, tex, NULL, &screen);
            /* in full screen these fall below the picture and don't show */
            for (int i = 0; i < 8; i++) {
                SDL_Rect light = {VCHIP_W / 2 - 60 + i * 16, VCHIP_H + 3, 8, 6};
                if (lights >> (7 - i) & 1) SDL_SetRenderDrawColor(ren, 255, 60, 40, 255);
                else SDL_SetRenderDrawColor(ren, 60, 20, 20, 255);
                SDL_RenderFillRect(ren, &light);
            }
            SDL_RenderPresent(ren);
        }
        if (max_frames >= 0 && ++frames >= max_frames) {
            SDL_LockMutex(e->lock);
            e->quit = true;
            SDL_CondBroadcast(e->tick);
            SDL_UnlockMutex(e->lock);
            running = false;
        }
        /* keep to 60 frames a second even without vsync */
        next += freq / 60;
        Uint64 now = SDL_GetPerformanceCounter();
        if (next > now) SDL_Delay((Uint32)((next - now) * 1000 / freq));
        else next = now;
    }

    SDL_LockMutex(e->lock);
    e->quit = true;
    SDL_CondBroadcast(e->tick);
    SDL_UnlockMutex(e->lock);
    SDL_WaitThread(basic, NULL);
    if (shot && !host_save_ppm(&e->video, shot)) fprintf(stderr, "natebit-sdl: can't write %s\n", shot);
    if (e->audio) SDL_CloseAudioDevice(e->audio);
    for (int i = 0; i < MAX_PADS; i++)
        if (e->pads[i]) SDL_GameControllerClose(e->pads[i]);
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_DestroyCond(e->tick);
    SDL_DestroyMutex(e->lock);
    SDL_Quit();
    return 0;
}
