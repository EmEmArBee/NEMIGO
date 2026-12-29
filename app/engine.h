/* SPDX-License-Identifier: MPL-2.0 */
/* The sound. Everything here but ev_push() runs in the audio interrupt. */
#include "fastmath.h"

#define NVOICE 12
#define BASE_STEP ((float)SRC_RATE / 44100.0f)
#define GATE_KEY 0xFFu

enum { ST_LOOP, ST_NORMAL, ST_CHORD, NSTYLE };
enum { GL_OFF, GL_PORTA, GL_LEGATO };
enum { EV_DOWN = 1, EV_UP, EV_PLAY, EV_STOP, EV_STYLE };

/* what the player chose (saved by app.c) */
typedef struct {
    uint8_t style, slot, poly, glide_mode, slice_only, rel_stop, quant, interp;
    int8_t pitch, octave;
    uint8_t glide, attack, release;                /* 0..100 */
    uint8_t mem_n;                                 /* chord memory: notes (0: off), semitones over the key */
    int8_t mem[4];
    uint8_t theme;                                 /* the screen's colours */
} param_t;
static param_t prm;

/* ---- events: the main loop writes, the render reads ---- */
static volatile uint16_t evq[32];
static volatile uint32_t ev_w, ev_r;
static void ev_push(uint32_t type, uint32_t note)
{
    uint32_t w = ev_w;
    if (w - ev_r >= 32u) return;
    evq[w & 31u] = (uint16_t)(type << 8 | note);
    ev_w = w + 1u;
}

typedef struct {
    uint64_t pos;                                  /* 32.32, in source samples */
    uint32_t end, loop_start;                      /* loop_start == end: one shot */
    float semi, target;                            /* semitones from the recording's pitch */
    float env, fade;                               /* fade > 0: dying, by that much a sample */
    float level;                                   /* quieter the bigger the chord */
    uint8_t on, gate, note, order;                 /* note: the key that holds it (GATE_KEY: the chord's) */
} voice_t;
static voice_t vc[NVOICE];

static struct {                                    /* the loop-slices player */
    uint64_t pos, clk;                             /* clk: where the plain loop would be */
    uint32_t start, end;                           /* the region played (SOLO SLICE) */
    uint8_t running, sounding, note, key;          /* note: the key held, key: the white key shown (16: none) */
    int16_t pend;                                  /* a press waiting for the grid: the white key, -1 none */
    float env;
    uint64_t gpos;                                 /* the voice just left, fading out */
    float genv;
} deck;

static volatile uint8_t hold_on;                   /* chord style: the F# key */
static uint8_t held[128];                          /* keys down, by note */
static uint8_t last_minor = 0xFF, last_major = 0xFF;
static float glide_from[4];
static uint8_t have_from, chord_root_shown = 0xFF, chord_kind_shown;
static volatile uint8_t engine_mute;               /* the bank is being written */

#define NOTE_F3 53
#define KEY_HOLD (NOTE_F3 + 13)                    /* the middle F# */

static int white_of(int note)                      /* 0..15, or -1 */
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    for (int i = 0; i < 16; i++)
        if (WK[i] + NOTE_F3 == note) return i;
    return -1;
}

static float knob_time(uint32_t v, float lo, float hi) { return lo + (hi - lo) * (float)(v * v) * 0.0001f; }

static uint8_t stack[8], nstack;                   /* mono: the keys still held, the newest last */

static void voices_release(void)
{
    for (int i = 0; i < NVOICE; i++) vc[i].gate = 0;
}

static void silence(void)
{
    for (int i = 0; i < NVOICE; i++) vc[i].on = 0;
    deck.running = deck.sounding = 0;
    deck.pend = -1; deck.note = 0xFF; deck.key = 16; deck.env = deck.genv = 0;
    for (int i = 0; i < 128; i++) held[i] = 0;
    hold_on = 0; have_from = 0; nstack = 0; last_minor = last_major = 0xFF; chord_root_shown = 0xFF;
}

/* ---- loop slices ---- */
static void deck_jump(const slot_t *s, int k)
{
    if (deck.sounding) { deck.gpos = deck.pos; deck.genv = deck.env; }
    deck.start = 0;
    deck.end = s->len;
    if (prm.slice_only) {                          /* from this start to the next one along */
        deck.start = s->slice[k];
        for (uint32_t i = 0; i < NSLICE; i++)
            if (s->slice[i] > s->slice[k] && s->slice[i] < deck.end) deck.end = s->slice[i];
    }
    deck.pos = (uint64_t)s->slice[k] << 32;
    if (!deck.running) { deck.clk = deck.pos; deck.running = 1; }
    deck.sounding = 1;
    deck.env = 0;
    deck.key = (uint8_t)k;
    deck.pend = -1;
}

static void deck_whole(const slot_t *s)            /* back to the plain loop, in time */
{
    if (deck.sounding) { deck.gpos = deck.pos; deck.genv = deck.env; }
    deck.start = 0; deck.end = s->len; deck.pos = deck.clk; deck.env = 0; deck.key = 16; deck.pend = -1;
    deck.sounding = 1;
}

static void deck_key(const slot_t *s, int note, int down)
{
    int k = white_of(note);
    if (k < 0) return;
    if (down) {
        deck.note = (uint8_t)note;
        if (deck.running && prm.quant) deck.pend = (int16_t)k;
        else deck_jump(s, k);
    } else if (note == deck.note) {
        deck.note = 0xFF;
        if (prm.slice_only) {
            deck.pend = -1;
            deck_whole(s);
        } else if (prm.rel_stop) {
            if (deck.sounding) { deck.gpos = deck.pos; deck.genv = deck.env; }
            deck.running = deck.sounding = 0;
            deck.pend = -1; deck.key = 16;
        }
    }
}

/* ---- pitched voices ---- */
static int voice_free(void)
{
    int best = 0;
    float low = 1e9f;
    for (int i = 0; i < NVOICE; i++) {
        if (!vc[i].on) return i;
        float w = vc[i].env + (vc[i].gate ? 2.0f : 0.0f) - (vc[i].fade > 0 ? 2.0f : 0.0f);
        if (w < low) { low = w; best = i; }
    }
    return best;
}

static void group_start(const slot_t *s, const float *semi, int n, uint8_t owner, int legato)
{
    static const float LEVEL[4] = {0.9f, 0.6f, 0.45f, 0.36f};
    int got = 0;
    if (legato) {                                  /* slide the sounding notes, the sample goes on */
        for (int i = 0; i < NVOICE && got < n; i++)
            if (vc[i].on && vc[i].gate && vc[i].fade <= 0 && vc[i].order == got) {
                vc[i].target = semi[got]; vc[i].note = owner; got++; i = -1;
            }
        for (int i = 0; i < NVOICE; i++)           /* the new chord is smaller */
            if (vc[i].on && vc[i].gate && vc[i].order >= n) vc[i].gate = 0;
    }
    if (!prm.poly || prm.style == ST_CHORD)        /* one group at a time: the old one leaves quickly */
        for (int i = 0; i < NVOICE; i++)
            if (vc[i].on && !(vc[i].gate && vc[i].note == owner && vc[i].order < got)) {
                vc[i].gate = 0; vc[i].fade = 1.0f / 220.0f;
            }
    for (int k = got; k < n; k++) {
        voice_t *v = &vc[voice_free()];
        float from = semi[k];
        if (have_from && (prm.glide_mode == GL_PORTA || (legato && prm.glide_mode == GL_LEGATO))) from = glide_from[k];
        v->pos = 0;
        v->end = s->len;
        v->loop_start = s->loop ? s->loop_start : s->len;
        v->semi = from; v->target = semi[k];
        v->env = 0; v->fade = 0;
        v->level = LEVEL[n - 1];
        v->note = owner; v->order = (uint8_t)k; v->gate = 1; v->on = 1;
    }
    for (int k = 0; k < 4; k++) glide_from[k] = semi[k < n ? k : n - 1];
    have_from = 1;
}

static int any_other_held(int note)
{
    for (int i = 0; i < 128; i++)
        if (i != note && held[i]) return 1;
    return 0;
}

static void stack_drop(int note)
{
    uint32_t j = 0;
    for (uint32_t i = 0; i < nstack; i++)
        if (stack[i] != note) stack[j++] = stack[i];
    nstack = (uint8_t)j;
}

static void normal_key(const slot_t *s, int note, int down)
{
    int back = 0;
    if (!down) {
        int top = nstack && stack[nstack - 1] == note;
        stack_drop(note);
        if (!prm.poly && top && nstack) {          /* let go of the newest: back to the one under it */
            note = stack[nstack - 1];
            back = 1;
        } else {
            for (int i = 0; i < NVOICE; i++)
                if (vc[i].note == note) vc[i].gate = 0;
            return;
        }
    } else {
        stack_drop(note);
        if (nstack == 8) stack_drop(stack[0]);
        stack[nstack++] = (uint8_t)note;
    }
    float semi[4], base = (float)(note - s->root);
    int n = 1;
    semi[0] = base;
    if (prm.mem_n) {
        n = prm.mem_n;
        for (int i = 0; i < n; i++) semi[i] = base + (float)prm.mem[i];
    }
    int legato = !prm.poly && (back || (prm.glide_mode == GL_LEGATO && any_other_held(note)));
    group_start(s, semi, n, (uint8_t)note, legato);
}

/* F3..F4 minor chords, G4..G5 major (sounding where G3..F4 do), one of each together: the minor key's root, fifth, minor seventh, octave */
static void chord_key(const slot_t *s, int note, int down)
{
    if (note == KEY_HOLD) {
        if (down) {
            hold_on = (uint8_t)!hold_on;
            if (!hold_on && last_minor == 0xFF && last_major == 0xFF) voices_release();
        }
        return;
    }
    int k = note - NOTE_F3;
    if (k < 0 || k > 26) return;
    if (!down) {
        if (note == last_minor) last_minor = 0xFF;
        if (note == last_major) last_major = 0xFF;
        if (last_minor == 0xFF && last_major == 0xFF && !hold_on) voices_release();
        return;
    }
    int legato = prm.glide_mode == GL_LEGATO && (last_minor != 0xFF || last_major != 0xFF);
    if (k < 13) last_minor = (uint8_t)note; else last_major = (uint8_t)note;
    float semi[4];
    int n, root;
    if (last_minor != 0xFF && last_major != 0xFF) {
        root = last_minor; n = 4; chord_kind_shown = 2;
        semi[0] = 0; semi[1] = 7; semi[2] = 10; semi[3] = 12;
    } else {
        root = note; n = 3; chord_kind_shown = k < 13 ? 0 : 1;
        semi[0] = 0; semi[1] = k < 13 ? 3.0f : 4.0f; semi[2] = 7;
    }
    chord_root_shown = (uint8_t)root;
    int at = root - NOTE_F3 > 13 ? root - 12 : root;   /* the upper keys: the lower keys' octave */
    for (int i = 0; i < n; i++) semi[i] += (float)(at - s->root);
    group_start(s, semi, n, GATE_KEY, legato);
}

static void on_key(int note, int down)
{
    const slot_t *s = &slots[prm.slot];
    if (note < 0 || note > 127) return;
    held[note] = (uint8_t)down;
    if (!s->d) return;
    if (prm.style == ST_LOOP) deck_key(s, note, down);
    else if (prm.style == ST_NORMAL) normal_key(s, note, down);
    else chord_key(s, note, down);
}

static void events(void)
{
    uint32_t pkt;
    int port;
    while (ev_r != ev_w) {
        uint32_t e = evq[ev_r & 31u], t = e >> 8, a = e & 255u;
        ev_r = ev_r + 1u;
        if (t == EV_DOWN || t == EV_UP) on_key((int)a, t == EV_DOWN);
        else if (t == EV_STOP) silence();
        else if (t == EV_STYLE) { voices_release(); nstack = 0; hold_on = 0; last_minor = last_major = 0xFF; deck.note = 0xFF; }
        else if (t == EV_PLAY) {
            const slot_t *s = &slots[prm.slot];
            if (deck.running) silence();
            else if (s->d) {
                deck.start = 0; deck.end = s->len; deck.pos = deck.clk = 0; deck.env = 0; deck.genv = 0;
                deck.key = 16; deck.pend = -1; deck.running = deck.sounding = 1;
            }
        }
    }
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st == 0x90u && d2) on_key((int)d1, 1);
        else if (st == 0x80u || st == 0x90u) on_key((int)d1, 0);
    }
}

static inline float read_at(const slot_t *s, uint64_t pos, uint32_t wrap)
{
    uint32_t i = (uint32_t)(pos >> 32);
    float a = (float)s->d[i];
    if (prm.interp) {
        uint32_t j = i + 1u < s->len ? i + 1u : wrap;
        a += ((float)s->d[j < s->len ? j : i] - a) * ((float)((uint32_t)pos >> 16) * (1.0f / 65536.0f));
    }
    return a;
}

static uint64_t step_of(float semi)
{
    float r = BASE_STEP * fm_exp2f(semi * (1.0f / 12.0f));
    return (uint64_t)(uint32_t)(r * 65536.0f) << 16;   /* (no float to 64 bit call) */
}

static float out_gain;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float mix[APP_BLOCK];
    if (n > APP_BLOCK) n = APP_BLOCK;
    events();
    const slot_t *s = &slots[prm.slot];
    for (uint32_t i = 0; i < n; i++) mix[i] = 0;
    if (engine_mute || !s->d) {
        silence();
    } else {
        float att = 1.0f / (44.1f * knob_time(prm.attack, 0.7f, 1000.0f));
        float rel = 1.0f / (44.1f * knob_time(prm.release, 5.0f, 2000.0f));
        float gl = prm.glide_mode == GL_OFF ? 1.0f : 5.8f / knob_time(prm.glide, 8.0f, 900.0f);
        if (gl > 1.0f) gl = 1.0f;
        for (int k = 0; k < NVOICE; k++) {
            voice_t *v = &vc[k];
            if (!v->on) continue;
            v->semi += (v->target - v->semi) * gl;
            uint64_t step = step_of(v->semi + (float)prm.pitch);
            for (uint32_t i = 0; i < n; i++) {
                if (v->fade > 0) v->env -= v->fade;
                else if (!v->gate) v->env -= rel;
                else if (v->env < 1.0f) v->env += att;
                if (v->env > 1.0f) v->env = 1.0f;
                if (v->env <= 0.0f && (!v->gate || v->fade > 0)) { v->on = 0; break; }
                if ((uint32_t)(v->pos >> 32) >= v->end) {
                    if (v->loop_start >= v->end) { v->on = 0; break; }
                    v->pos -= (uint64_t)(v->end - v->loop_start) << 32;
                }
                mix[i] += read_at(s, v->pos, v->loop_start) * v->env * v->level;
                v->pos += step;
            }
        }
        if (deck.running || deck.genv > 0) {
            uint64_t step = step_of((float)prm.pitch);
            uint64_t len = (uint64_t)s->len << 32;
            uint32_t grid = s->len / ((uint32_t)s->bars * 16u);        /* a sixteenth */
            if (!grid) grid = 1;
            if (prm.quant > 1) grid <<= prm.quant - 1;                 /* 1/8, 1/4 */
            for (uint32_t i = 0; i < n; i++) {
                if (deck.genv > 0) {
                    if ((uint32_t)(deck.gpos >> 32) < s->len) mix[i] += read_at(s, deck.gpos, 0) * deck.genv;
                    deck.gpos += step;
                    deck.genv -= 1.0f / 128.0f;
                }
                if (!deck.running) continue;
                if (deck.sounding) {
                    if ((uint32_t)(deck.pos >> 32) >= deck.end) {
                        if (prm.slice_only && deck.start) deck.pos = (uint64_t)deck.start << 32;
                        else if (prm.slice_only && deck.end < s->len) deck.pos = (uint64_t)deck.start << 32;
                        else { deck.pos = deck.clk; deck.key = 16; }   /* the sample's end: the loop, in time */
                        if ((uint32_t)(deck.pos >> 32) >= deck.end) deck.pos = (uint64_t)deck.start << 32;
                    }
                    if (deck.env < 1.0f) deck.env += 1.0f / 64.0f;
                    mix[i] += read_at(s, deck.pos, deck.start) * deck.env;
                    deck.pos += step;
                }
                uint32_t before = (uint32_t)(deck.clk >> 32) / grid;
                deck.clk += step;
                uint32_t wrapped = 0;
                if (deck.clk >= len) { deck.clk -= len; wrapped = 1; }
                if (deck.pend >= 0 && (wrapped || (uint32_t)(deck.clk >> 32) / grid != before))
                    deck_jump(s, deck.pend);
            }
        }
    }
    float target = (float)master_q12 * (1.0f / 4096.0f) * 50000.0f;    /* a full-scale byte at about three quarters */
    for (uint32_t i = 0; i < n; i++) {
        out_gain += (target - out_gain) * 0.004f;
        float x = mix[i] * out_gain;
        if (x > 8300000.0f) x = 8300000.0f;
        if (x < -8300000.0f) x = -8300000.0f;
        lr[2 * i] = lr[2 * i + 1] = (int32_t)x;
    }
}
