/*
 * Nate-bit sound model
 * Copyright (C) 2026 The Nate-bit authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * MML ("music macro language") as in PLAY "T120 O4 L8 C D E F G":
 *   C D E F G A B   notes; add # or + for sharp, - for flat, then an
 *                   optional length (4 = quarter) and dots
 *   R or P          rest, with an optional length
 *   O n  < >        set the octave, or go down / up one
 *   L n             default length
 *   T n             tempo in quarter notes per minute
 *   V n             volume 0-15
 *   @ n             sound: 0 square, 1 triangle, 2 saw, 3 noise, 4 sine
 */
#include "vsound.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../main/basic/nb.h"

static const int default_wave[VSOUND_PARTS] = {WAVE_SQUARE, WAVE_TRIANGLE, WAVE_NOISE, WAVE_SQUARE};

void vsound_init(VSound *s) {
    memset(s, 0, sizeof *s);
    s->volume = 15;
    for (int i = 0; i < VSOUND_PARTS; i++) s->music[i].noise = 0x1234567u + (uint32_t)i;
    s->sfx[0].noise = s->sfx[1].noise = s->tone.noise = 0x2545F491u;
}

static void start(VVoice *v, int wave, float f0, float f1, float level, int len, int release) {
    v->on = len > 0;
    v->wave = wave;
    v->freq = f0;
    v->freq_end = f1;
    v->level = level;
    v->length = len;
    v->pos = 0;
    v->release = release > len ? len : release;
    if (!v->noise) v->noise = 1;
}

static int secs(float t) { return (int)(t * VSOUND_RATE); }

static VVoice *sfx_voice(VSound *s) {
    VVoice *v = &s->sfx[s->next_sfx];
    s->next_sfx = (s->next_sfx + 1) % 2;
    return v;
}

static void play_sfx(VSound *s, int id) {
    VVoice *v = sfx_voice(s);
    switch (id) {
    case NB_SFX_BOING: start(v, WAVE_TRIANGLE, 600, 150, 0.9f, secs(0.35f), secs(0.1f)); break;
    case NB_SFX_JUMP: start(v, WAVE_SQUARE, 250, 700, 0.6f, secs(0.18f), secs(0.05f)); break;
    case NB_SFX_COIN:
        start(v, WAVE_SQUARE, 988, 988, 0.6f, secs(0.07f), secs(0.01f));
        s->sfx2_delay = secs(0.07f);
        s->sfx2_voice = (int)(v - s->sfx);
        s->sfx2_freq = 1319;
        break;
    case NB_SFX_ZAP: start(v, WAVE_SAW, 1500, 100, 0.6f, secs(0.2f), secs(0.05f)); break;
    case NB_SFX_CRASH: start(v, WAVE_NOISE, 4000, 500, 0.9f, secs(0.6f), secs(0.45f)); break;
    default: break;
    }
}

static void play_music(VSound *s, const char *const *strs, int n) {
    for (int i = 0; i < VSOUND_PARTS; i++) {
        VPart *p = &s->parts[i];
        memset(p, 0, sizeof *p);
        s->music[i].on = false;
        if (i >= n) continue;
        strncpy(p->mml, strs[i], VSOUND_MML_MAX - 1);
        p->playing = true;
        p->tempo = 120;
        p->octave = 4;
        p->length = 4;
        p->volume = 12;
        p->wave = default_wave[i];
    }
}

void vsound_command(VSound *s, int cmd, const int32_t *a, int n, const char *const *strs, int nstr) {
    switch (cmd) {
    case NB_S_SFX: play_sfx(s, a[0]); break;
    case NB_S_SOUND: {
        int len = a[1] * VSOUND_RATE / 60;
        start(&s->tone, WAVE_SQUARE, (float)a[0], (float)a[0], 0.5f, len, secs(0.01f));
        break;
    }
    case NB_S_PLAY: play_music(s, strs, nstr); break;
    case NB_S_VOLUME: s->volume = a[0] < 0 ? 0 : a[0] > 15 ? 15 : a[0]; break;
    case NB_S_STOP:
        for (int i = 0; i < VSOUND_PARTS; i++) {
            s->parts[i].playing = false;
            s->music[i].on = false;
        }
        break;
    }
    (void)n;
}

/* read a number in the MML string; def if there is none */
static int mml_num(VPart *p, int def) {
    const char *m = p->mml;
    while (m[p->at] == ' ') p->at++;
    if (!isdigit((unsigned char)m[p->at])) return def;
    int v = 0;
    while (isdigit((unsigned char)m[p->at]) && v < 100000) v = v * 10 + (m[p->at++] - '0');
    return v;
}

static int note_samples(VPart *p) {
    int len = mml_num(p, p->length);
    if (len < 1) len = 1;
    if (len > 64) len = 64;
    float d = (float)VSOUND_RATE * 60.0f / (float)p->tempo * 4.0f / (float)len;
    float add = d / 2;
    while (p->mml[p->at] == '.') {
        d += add;
        add /= 2;
        p->at++;
    }
    return (int)d;
}

/* run commands until a note or rest sets a wait, or the tune ends */
static void step(VSound *s, int i) {
    VPart *p = &s->parts[i];
    const char *m = p->mml;
    while (p->playing && p->wait <= 0) {
        char c = (char)toupper((unsigned char)m[p->at]);
        if (!c) {
            p->playing = false;
            return;
        }
        p->at++;
        static const int semis[7] = {9, 11, 0, 2, 4, 5, 7}; /* A..G */
        if (c >= 'A' && c <= 'G') {
            int semi = semis[c - 'A'];
            if (m[p->at] == '#' || m[p->at] == '+') { semi++; p->at++; }
            else if (m[p->at] == '-') { semi--; p->at++; }
            int dur = note_samples(p);
            int midi = 12 * (p->octave + 1) + semi;
            float f = 440.0f * powf(2.0f, (float)(midi - 69) / 12.0f);
            int on = dur * 7 / 8;
            int rel = on / 4 < secs(0.03f) ? on / 4 : secs(0.03f);
            start(&s->music[i], p->wave, f, f, (float)p->volume / 15.0f, on, rel);
            p->wait = dur;
        } else if (c == 'R' || c == 'P') {
            p->wait = note_samples(p);
        } else if (c == 'O') {
            p->octave = mml_num(p, p->octave);
            if (p->octave > 8) p->octave = 8;
        } else if (c == '<') {
            if (p->octave > 0) p->octave--;
        } else if (c == '>') {
            if (p->octave < 8) p->octave++;
        } else if (c == 'L') {
            p->length = mml_num(p, p->length);
        } else if (c == 'T') {
            p->tempo = mml_num(p, p->tempo);
            if (p->tempo < 20) p->tempo = 20;
            if (p->tempo > 400) p->tempo = 400;
        } else if (c == 'V') {
            p->volume = mml_num(p, p->volume);
            if (p->volume > 15) p->volume = 15;
        } else if (c == '@') {
            p->wave = mml_num(p, p->wave) % 5;
        }
        /* anything else, like spaces, is skipped */
    }
}

static float voice_sample(VVoice *v) {
    if (!v->on) return 0;
    float t = v->length ? (float)v->pos / (float)v->length : 0;
    float f = v->freq + (v->freq_end - v->freq) * t;
    float old = v->phase;
    v->phase += f / VSOUND_RATE;
    if (v->phase >= 1) v->phase -= floorf(v->phase);
    float x;
    switch (v->wave) {
    case WAVE_TRIANGLE: x = 4 * fabsf(v->phase - 0.5f) - 1; break;
    case WAVE_SAW: x = 2 * v->phase - 1; break;
    case WAVE_SINE: x = sinf(v->phase * 6.2831853f); break;
    case WAVE_NOISE:
        if (v->phase < old) {
            uint32_t n = v->noise;
            n ^= n << 13;
            n ^= n >> 17;
            n ^= n << 5;
            v->noise = n;
        }
        x = (float)(v->noise & 0xffff) / 32768.0f - 1;
        break;
    default: x = v->phase < 0.5f ? 1 : -1; break;
    }
    /* short attack, fade over the release */
    float env = 1;
    int attack = VSOUND_RATE / 500;
    if (v->pos < attack) env = (float)v->pos / (float)attack;
    int left = v->length - v->pos;
    if (left < v->release) env *= (float)left / (float)v->release;
    if (++v->pos >= v->length) v->on = false;
    return x * env * v->level;
}

void vsound_render(VSound *s, int16_t *out, int n) {
    float master = (float)s->volume / 15.0f * 0.22f;
    for (int k = 0; k < n; k++) {
        if (s->sfx2_delay > 0 && --s->sfx2_delay == 0)
            start(&s->sfx[s->sfx2_voice], WAVE_SQUARE, s->sfx2_freq, s->sfx2_freq, 0.6f, secs(0.25f),
                  secs(0.15f));
        float mix = 0;
        for (int i = 0; i < VSOUND_PARTS; i++) {
            VPart *p = &s->parts[i];
            if (p->playing) {
                step(s, i);
                p->wait--;
            }
            mix += voice_sample(&s->music[i]);
        }
        mix += voice_sample(&s->sfx[0]) + voice_sample(&s->sfx[1]) + voice_sample(&s->tone);
        mix *= master;
        if (mix > 1) mix = 1;
        if (mix < -1) mix = -1;
        out[k] = (int16_t)(mix * 32767);
    }
}

bool vsound_busy(const VSound *s) {
    for (int i = 0; i < VSOUND_PARTS; i++)
        if (s->parts[i].playing || s->music[i].on) return true;
    return s->sfx[0].on || s->sfx[1].on || s->tone.on || s->sfx2_delay > 0;
}
