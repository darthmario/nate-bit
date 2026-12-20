/*
 * Nate-bit sound model
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Portable C model of the sound side of the video chip: synth voices, the
 * built-in sound effects and the MML music player. It runs on its own once
 * told what to play, so music keeps going while BASIC is busy. The desktop
 * build pulls samples from it in the audio callback; the real firmware will
 * feed the I2S DAC the same way.
 */
#ifndef NATEBIT_VSOUND_H
#define NATEBIT_VSOUND_H

#include <stdbool.h>
#include <stdint.h>

#define VSOUND_RATE 44100
#define VSOUND_PARTS 4
#define VSOUND_MML_MAX 1024

enum { WAVE_SQUARE, WAVE_TRIANGLE, WAVE_SAW, WAVE_NOISE, WAVE_SINE };

typedef struct {
    bool on;
    int wave;
    float freq, freq_end; /* a slide when they differ */
    float phase;
    float level;          /* 0..1 */
    float env;            /* current envelope */
    int length, pos;      /* in samples */
    int release;          /* samples of fade at the end */
    uint32_t noise;
} VVoice;

typedef struct {
    char mml[VSOUND_MML_MAX];
    int at;
    bool playing;
    int tempo, octave, length, volume, wave;
    int wait; /* samples until the next note */
} VPart;

typedef struct {
    VVoice music[VSOUND_PARTS];
    VVoice sfx[2];
    VVoice tone;
    VPart parts[VSOUND_PARTS];
    int next_sfx;
    int volume; /* 0..15 */
    /* a second note queued for two-note effects like COIN */
    int sfx2_delay, sfx2_voice;
    float sfx2_freq;
} VSound;

void vsound_init(VSound *s);
void vsound_command(VSound *s, int cmd, const int32_t *args, int n, const char *const *strs, int nstr);
/* mix n mono samples */
void vsound_render(VSound *s, int16_t *out, int n);
/* true while anything is still sounding */
bool vsound_busy(const VSound *s);

#endif
