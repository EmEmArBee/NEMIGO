/* SPDX-License-Identifier: MPL-2.0 */
/* NEMIGO SAMPLER: a lo-fi 8 bit sampler for the M-VAVE FM-1. Unity build: the platform, then this. */
#include <stddef.h>
#include "bank.h"
#include "engine.h"
#include "ui.h"

/* ---- settings ---- */
#define SET_MAGIC 0x344D4E53u                      /* "SNM4" */
#define SET_MAGIC3 0x334D4E53u                     /* 0.3's: no LFO, loop sequencer or fades */
#define SET_MAGIC2 0x324D4E53u                     /* 0.2's: no effects, sequencer or loop ends */
#define SET_MAGIC1 0x314D4E53u                     /* 0.1's: 5 slots, no theme */
typedef struct {                                   /* what was changed on the FM-1 for one sample */
    uint32_t sig, slice[NSLICE], loop_start;
    uint8_t loop, root, bars, rsv;
} edit_t;
typedef struct {
    uint32_t magic; param_t p; edit_t e[NSLOT];
    uint32_t loop_end[NSLOT];
    step_t pat[NPAT][NSTEP];
    cell_t lpat[NPAT][NSTEP];
    uint8_t fade[NSLOT];
} settings_t;
static settings_t cfg;
#define P2 offsetof(param_t, fx_amt)               /* 0.2's param_t: everything before the effects */
typedef struct { uint32_t magic; uint8_t p[P2 - 1u]; edit_t e[5]; } settings1_t;
typedef struct { uint32_t magic; uint8_t p[P2]; edit_t e[NSLOT]; } settings2_t;
#define P3 offsetof(param_t, lfo_wave)             /* 0.3's */
typedef struct { uint32_t magic; uint8_t p[P3]; edit_t e[NSLOT]; uint32_t loop_end[NSLOT]; step_t pat[NPAT][NSTEP]; } settings3_t;
_Static_assert(sizeof(settings_t) <= 3840u, "settings: more than one store object holds");

static int settings_load(void)                     /* prm holds the defaults: an old save fills its part */
{
    int n = plat_store_load(OBJ_SETTINGS, &cfg, sizeof cfg);
    if (n == (int)sizeof cfg && cfg.magic == SET_MAGIC) return 1;
    static union { settings1_t a; settings2_t b; settings3_t c; } o;
    uint32_t np = 0, ne = 0;
    const void *p = 0;
    const edit_t *e = 0;
    if (n == (int)sizeof(settings1_t) && cfg.magic == SET_MAGIC1) {
        memcpy(&o.a, &cfg, sizeof o.a);
        p = o.a.p; np = sizeof o.a.p; e = o.a.e; ne = 5;
    } else if (n == (int)sizeof(settings2_t) && cfg.magic == SET_MAGIC2) {
        memcpy(&o.b, &cfg, sizeof o.b);
        p = o.b.p; np = sizeof o.b.p; e = o.b.e; ne = NSLOT;
    } else if (n == (int)sizeof(settings3_t) && cfg.magic == SET_MAGIC3) {
        memcpy(&o.c, &cfg, sizeof o.c);
        p = o.c.p; np = sizeof o.c.p; e = o.c.e; ne = NSLOT;
    } else
        return 0;
    int three = cfg.magic == SET_MAGIC3;
    memset(&cfg, 0, sizeof cfg);
    cfg.magic = SET_MAGIC;
    cfg.p = prm;
    memcpy(&cfg.p, p, np);
    memcpy(cfg.e, e, ne * sizeof *e);
    memcpy(cfg.pat, pat, sizeof pat);
    memcpy(cfg.lpat, lpat, sizeof lpat);
    if (three) {
        memcpy(cfg.loop_end, o.c.loop_end, sizeof cfg.loop_end);
        memcpy(cfg.pat, o.c.pat, sizeof cfg.pat);
    }
    return 1;
}

static void defaults(void)
{
    param_t z = {0};
    z.style = ST_LOOP; z.quant = 1; z.glide = 30; z.release = 10; z.poly = 0;
    for (int i = 0; i < NFX; i++) z.fx_amt[i] = 70;
    z.fx_rate = 1; z.fx_sweep = 2; z.bpm = 100;
    z.lfo_rate = 4; z.lfo_depth = 50;
    for (uint32_t i = 0; i < NPAT; i++) z.steps[i] = 4;
    prm = z;
    for (uint32_t i = 0; i < NPAT; i++)
        for (uint32_t k = 0; k < NSTEP; k++) {
            pat[i][k] = (step_t){0, 0, 3};
            lpat[i][k] = (cell_t){(uint8_t)k, 0, 0};  /* the loop as it is */
        }
}

static void edits_apply(void)
{
    for (uint32_t s = 0; s < NSLOT; s++) {
        const edit_t *e = &cfg.e[s];
        slot_t *o = &slots[s];
        if (!o->d || e->sig != o->sig) continue;
        for (uint32_t i = 0; i < NSLICE; i++)
            if (e->slice[i] < o->len) o->slice[i] = e->slice[i];
        if (e->loop_start < o->len - 16u) o->loop_start = e->loop_start;
        uint32_t end = cfg.loop_end[s];
        o->loop_end = end > o->loop_start + 16u && end <= o->len ? end : o->len;
        o->loop = e->loop & 1u;
        o->root = (uint8_t)clamp(e->root, 24, 96);
        o->bars = (uint8_t)clamp(e->bars, 1, 16);
        o->fade = cfg.fade[s] <= 100u ? cfg.fade[s] : 0;
    }
}

static int settings_save(void)
{
    cfg.magic = SET_MAGIC;
    cfg.p = prm;
    for (uint32_t s = 0; s < NSLOT; s++) {
        edit_t *e = &cfg.e[s];
        const slot_t *o = &slots[s];
        e->sig = o->sig;
        for (uint32_t i = 0; i < NSLICE; i++) e->slice[i] = o->slice[i];
        cfg.loop_end[s] = o->loop_end;
        cfg.fade[s] = o->fade;
        e->loop_start = o->loop_start; e->loop = o->loop; e->root = o->root; e->bars = o->bars; e->rsv = 0;
    }
    memcpy(cfg.pat, pat, sizeof pat);
    memcpy(cfg.lpat, lpat, sizeof lpat);
    return plat_store_save(OBJ_SETTINGS, &cfg, sizeof cfg);
}

void app_init(void)
{
    defaults();
    fx_reset();                                    /* (the pool is not cleared at boot) */
    const param_t *q = &cfg.p;
    int ok = settings_load() && q->style < NSTYLE && q->slot < NSLOT && q->quant < 4u && q->glide_mode < 3u
             && q->mem_n <= 4u && q->theme < NTHEME && q->fx_rate < 4u && q->fx_sweep < 4u && q->pat < NPAT
             && q->bpm >= 40u && q->bpm <= 220u && q->lfo_wave < 6u && q->lfo_rate < NLFO_RATE && q->lfo_depth <= 100u
             && q->lfo_dest < 3u && q->lpat < NPAT;
    for (uint32_t i = 0; ok && i < NPAT; i++) ok = q->steps[i] >= 1u && q->steps[i] <= NSTEP;
    if (ok) {
        prm = cfg.p;
        memcpy(pat, cfg.pat, sizeof pat);
        memcpy(lpat, cfg.lpat, sizeof lpat);
    } else
        cfg.magic = 0;
    bank_load();
    if (cfg.magic == SET_MAGIC) edits_apply();
    silence();
}

void app_ui_init(void) { ui.wave_slot = -1; ui.redraw = 1; }

void app_panic(void) { ev_push(EV_STOP, 0); }

/* ---- controls ---- */
static void slot_mode(void)                        /* the style the slot's type asks for */
{
    const slot_t *s = &slots[prm.slot];
    if (s->type == SLOT_LOOP && prm.style != ST_LOOP) set_style(ST_LOOP);
    else if (s->type == SLOT_SAMPLE && prm.style == ST_LOOP) set_style(ST_NORMAL);
}

static void slot_go(int32_t d)                     /* to the next slot that holds something */
{
    int32_t at = prm.slot, step = d > 0 ? 1 : -1;
    for (int32_t n = d * step; n; n--) {
        int32_t i = at + step;
        while (i >= 0 && i < (int32_t)NSLOT && !slots[i].d) i += step;
        if (i < 0 || i >= (int32_t)NSLOT) break;
        at = i;
    }
    if (at == prm.slot) return;
    ev_push(EV_STOP, 0);
    prm.slot = (uint8_t)at;
    slot_mode();
    ui.dirty = 1;
}

static void chord_learn_end(void)
{
    ui.rec = 0;
    if (ui.rec_n < 2u) {
        prm.mem_n = 0;
        app_say("CHORD MEMORY", "OFF");
    } else {
        uint8_t lo = 127;
        for (uint32_t i = 0; i < ui.rec_n; i++)
            if (ui.rec_notes[i] < lo) lo = ui.rec_notes[i];
        for (uint32_t i = 0; i < ui.rec_n; i++) prm.mem[i] = (int8_t)(ui.rec_notes[i] - lo);
        prm.mem_n = ui.rec_n;
        app_say("CHORD", "STORED");
    }
    ui.dirty = 1;
}

static void button(uint32_t b)
{
    switch (b) {
    case B_SEL:
        ui.screen = SCR_MAIN;
        set_style((prm.style + 1) % NSTYLE);
        ui.dirty = 1;
        break;
    case B_FX: ui.screen = ui.screen == SCR_FX ? SCR_MAIN : SCR_FX; break;
    case B_LFO: ui.screen = ui.screen == SCR_LFO ? SCR_MAIN : SCR_LFO; break;
    case B_SEQ:
        if (ui.screen == SCR_SEQ || ui.screen == SCR_LSEQ) { ui.screen = SCR_MAIN; break; }
        if (prm.style == ST_LOOP) { ui.screen = SCR_LSEQ; break; }   /* loops: the slices; else the chords */
        ui.screen = SCR_SEQ;
        ui.sq_pending = 0;
        if (prm.style != ST_CHORD) set_style(ST_CHORD);
        break;
    case B_PLAY: ev_push(EV_PLAY, 0); break;
    case B_HOME: ui.screen = SCR_MAIN; break;
    case B_EDIT:
        if (ui.screen != SCR_SLICE) { ui.screen = SCR_SLICE; ui.page = 0; }
        else if (sample_edit() && !ui.page) ui.page = 1;
        else ui.screen = SCR_MAIN;
        break;
    case B_GLO: ui.screen = ui.screen == SCR_MENU ? SCR_MAIN : SCR_MENU; break;
    case B_SAVE:
        if (settings_save() == 0) { ui.dirty = 0; app_say("SAVED", ""); }
        else app_say("SAVE", "FAILED");
        break;
    case B_REC:
        if (ui.screen == SCR_LSEQ) {
            prm.lseq_on = !prm.lseq_on;
            ui.dirty = 1;
        } else if (ui.screen == SCR_SEQ) {                /* a rest */
            pat[prm.pat][ui.step].note = 0;
            ui.step = (uint8_t)((ui.step + 1u) % prm.steps[prm.pat]);
            ui.dirty = 1;
        } else if (prm.style == ST_NORMAL) { ui.rec = 1; ui.rec_n = 0; }
        else app_say("REC: NORMAL", "ONLY");
        break;
    case B_OCTDN: case B_OCTUP:
        prm.octave = (int8_t)clamp(prm.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
        { char t[8] = ""; cat_int(t, prm.octave); app_say("OCTAVE", t); }
        ui.dirty = 1;
        break;
    default: break;
    }
}

static void encoder(uint32_t k, int32_t d)
{
    slot_t *s = &slots[prm.slot];
    if (k == EN_PRESET) { slot_go(d); return; }
    if (ui.screen == SCR_MENU) {
        if (k == EN_SELECT) ui.menu = (uint8_t)clamp(ui.menu + d, 0, NMENU - 1);
        else if (k == EN_K1) menu_turn(ui.menu, d);
        return;
    }
    if (ui.screen == SCR_FX) {
        if (k == EN_SELECT) ui.fx_sel = (uint8_t)clamp(ui.fx_sel + d, 0, NFX - 1);
        else if (k == EN_K1) prm.fx_amt[ui.fx_sel] = (uint8_t)clamp(prm.fx_amt[ui.fx_sel] + 5 * d, 0, 100);
        else if (k == EN_K2) prm.fx_rate = (uint8_t)clamp(prm.fx_rate + d, 0, 3);
        else if (k == EN_K3) prm.fx_sweep = (uint8_t)clamp(prm.fx_sweep + d, 0, 3);
        else if (k == EN_K4) { prm.fx_latch = d > 0; if (!prm.fx_latch) ui.fx_latched = 0; }
        else return;
        ui.dirty = 1;
        return;
    }
    if (ui.screen == SCR_SEQ) {
        uint32_t n = prm.steps[prm.pat];
        if (k == EN_SELECT || k == EN_K1) { ui.step = (uint8_t)clamp(ui.step + d, 0, (int32_t)n - 1); return; }
        if (k == EN_K2) pat[prm.pat][ui.step].len = (uint8_t)clamp(pat[prm.pat][ui.step].len + d, 0, 7);
        else if (k == EN_K3) prm.steps[prm.pat] = (uint8_t)clamp((int32_t)n + d, 1, NSTEP);
        else if (k == EN_K4) prm.pat = (uint8_t)clamp(prm.pat + d, 0, NPAT - 1);
        else if (k == EN_ALGO) prm.bpm = (uint8_t)clamp(prm.bpm + d, 40, 220);
        else return;
        if (ui.step >= prm.steps[prm.pat]) ui.step = (uint8_t)(prm.steps[prm.pat] - 1u);
        ui.dirty = 1;
        return;
    }
    if (ui.screen == SCR_LFO) {
        if (k == EN_K1) prm.lfo_wave = (uint8_t)clamp(prm.lfo_wave + d, 0, 5);
        else if (k == EN_K2) prm.lfo_rate = (uint8_t)clamp(prm.lfo_rate + d, 0, NLFO_RATE - 1);
        else if (k == EN_K3) prm.lfo_depth = (uint8_t)clamp(prm.lfo_depth + 5 * d, 0, 100);
        else if (k == EN_K4) prm.lfo_dest = (uint8_t)clamp(prm.lfo_dest + d, 0, 2);
        else return;
        ui.dirty = 1;
        return;
    }
    if (ui.screen == SCR_LSEQ) {
        if (k == EN_SELECT || k == EN_K1) { ui.cell = (uint8_t)clamp(ui.cell + d, 0, NSTEP - 1); return; }
        cell_t *c = &lpat[prm.lpat][ui.cell];
        if (k == EN_ALGO) prm.lpat = (uint8_t)clamp(prm.lpat + d, 0, NPAT - 1);
        else {
            if (k == EN_K2) c->slice = (uint8_t)clamp(c->slice + d, 0, CELL_REST);
            else if (k == EN_K3) c->rev = d > 0;
            else if (k == EN_K4) c->pitch = (int8_t)clamp(c->pitch + d, -24, 24);
            else return;
            prm.lseq_on = 1;                       /* a cell changed: the sequencer is wanted */
        }
        ui.dirty = 1;
        return;
    }
    if (ui.screen == SCR_SLICE && sample_edit()) {
        if (!s->d || k < EN_K1) return;
        int32_t dir = d > 0 ? 1 : -1, big = d * ((int32_t)(s->len / 200u) + 1);
        if (!ui.page) {
            if (k == EN_K1) { ui.point = 0; set_point(s, 0, (int32_t)s->loop_start + big, dir); s->loop = 1; }
            else if (k == EN_K2) { ui.point = 1; set_point(s, 1, (int32_t)s->loop_end + big, dir); s->loop = 1; }
            else if (k == EN_K3) s->fade = (uint8_t)clamp(s->fade + 5 * d, 0, 100);
            else s->loop = d > 0;
        } else {
            if (k == EN_K1) {
                int32_t at = (int32_t)(ui.point ? s->loop_end : s->loop_start);
                for (int32_t n = d * dir; n; n--) {           /* a sample, or under AUTOLOOP a crossing, per click */
                    set_point(s, ui.point, at + dir, dir);
                    at = (int32_t)(ui.point ? s->loop_end : s->loop_start);
                }
                s->loop = 1;
            } else if (k == EN_K2) {
                prm.autoloop = d > 0;
                if (prm.autoloop) {
                    set_point(s, 0, (int32_t)s->loop_start, 0);
                    set_point(s, 1, (int32_t)s->loop_end, 0);
                }
            } else if (k == EN_K3) ui.point = d > 0;
            else return;
        }
        ui.dirty = 1;
        return;
    }
    if (ui.screen == SCR_SLICE) {
        if (k == EN_SELECT) ui.sel = (uint8_t)clamp(ui.sel + d, 0, (int32_t)NSLICE - 1);
        if (!s->d) return;
        if (k == EN_K1 || k == EN_K2) {
            int32_t step = k == EN_K1 ? (int32_t)(s->len / 200u) + 1 : 16;
            s->slice[ui.sel] = (uint32_t)clamp((int32_t)s->slice[ui.sel] + d * step, 0, (int32_t)s->len - 16);
            ui.dirty = 1;
        }
        if (k == EN_K4) {
            if (d > 0) { slice_auto(prm.slot); app_say("AUTOSLICE", "ON HITS"); }
            else { slice_equal(prm.slot); app_say("AUTOSLICE", "16 EQUAL"); }
            ui.dirty = 1;
        }
        return;
    }
    if (k == EN_K1) prm.pitch = (int8_t)clamp(prm.pitch + d, -24, 24);
    else if (k == EN_K2) prm.attack = (uint8_t)clamp(prm.attack + 2 * d, 0, 100);
    else if (k == EN_K3) prm.release = (uint8_t)clamp(prm.release + 2 * d, 0, 100);
    else if (k == EN_K4) {
        if (prm.glide_mode == GL_OFF && d > 0) prm.glide_mode = GL_PORTA;
        else prm.glide = (uint8_t)clamp(prm.glide + 2 * d, 0, 100);
    } else
        return;
    ui.dirty = 1;
}

static void input(void)
{
    uint32_t keys = plat_keys(), btn = plat_buttons();
    uint32_t kd = keys & ~ui.keys, ku = ui.keys & ~keys, bd = btn & ~ui.btn;
    for (uint32_t k = 0; k < NKEYS; k++) {
        int w = white_of(NOTE_F3 + (int32_t)k);
        if (ku >> k & 1u) {
            if (ui.sent >> k & 1u) ev_push(EV_UP, ui.note_of[k]);
            ui.sent &= ~(1u << k);
            if (w >= 0) ui.fx_held &= (uint16_t)~(1u << w);
        }
        if (!(kd >> k & 1u)) continue;
        ui.redraw = 1;
        if (ui.screen == SCR_FX && w >= 0) {       /* a white key: its effect */
            ui.fx_sel = (uint8_t)w;
            if (prm.fx_latch) ui.fx_latched ^= (uint16_t)(1u << w);
            else ui.fx_held |= (uint16_t)(1u << w);
            continue;
        }
        if (ui.screen == SCR_LSEQ && w >= 0) { ui.cell = (uint8_t)w; continue; }   /* a white key: its cell */
        int32_t note = NOTE_F3 + (int32_t)k + (prm.style == ST_NORMAL ? 12 * prm.octave : 0);
        ui.note_of[k] = (uint8_t)note;
        ui.sent |= 1u << k;
        ev_push(EV_DOWN, (uint32_t)note);
        if (ui.screen == SCR_SLICE && w >= 0) ui.sel = (uint8_t)w;
        if (ui.screen == SCR_SEQ && k != 13u) {    /* (13: HOLD) */
            if (!ui.sq_pending) ui.sq_minor = ui.sq_major = 0;
            ui.sq_pending = 1;
            if (k < 13u) ui.sq_minor = (uint8_t)note; else ui.sq_major = (uint8_t)note;
        }
        if (ui.rec && ui.rec_n < 4u) ui.rec_notes[ui.rec_n++] = (uint8_t)note;
    }
    if (ui.sq_pending && !keys && ui.screen == SCR_SEQ) {   /* all let go: into the step, on to the next */
        step_t *p = &pat[prm.pat][ui.step];
        p->note = ui.sq_minor ? ui.sq_minor : ui.sq_major;
        p->kind = ui.sq_minor && ui.sq_major ? 2 : ui.sq_minor ? 0 : 1;
        ui.step = (uint8_t)((ui.step + 1u) % prm.steps[prm.pat]);
        ui.sq_pending = 0;
        ui.dirty = 1;
        ui.redraw = 1;
    }
    for (uint32_t b = 0; b < NB; b++)
        if (bd >> b & 1u) { button(b); ui.redraw = 1; }
    if (ui.rec && !(btn >> B_REC & 1u)) { chord_learn_end(); ui.redraw = 1; }
    for (uint32_t k = 0; k < NE; k++) {
        int32_t d = plat_enc((int)k);
        if (d) { encoder(k, d); ui.redraw = 1; }
    }
    if (ku) ui.redraw = 1;
    if (ui.screen == SCR_LSEQ && prm.style != ST_LOOP) ui.screen = SCR_MAIN;
    loop_play = ui.screen == SCR_SLICE && sample_edit();
    if (ui.screen != SCR_FX) ui.fx_held = 0;
    fx_on = (uint32_t)(ui.fx_held | ui.fx_latched);
    ui.keys = keys;
    ui.btn = btn;
}

static void lights(void)
{
    uint32_t lit = ui.keys, dim = 0, b = 0;
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    if (ui.screen == SCR_FX) {
        lit = 0;
        for (int i = 0; i < 16; i++) { dim |= 1u << WK[i]; if (fx_on >> i & 1u) lit |= 1u << WK[i]; }
    } else if (ui.screen == SCR_LSEQ) {
        lit = ui.keys | 1u << WK[ui.cell];
        for (int i = 0; i < 16; i++) dim |= 1u << WK[i];
        if (prm.lseq_on && deck.running) lit |= 1u << WK[lsq.at];
    } else if (prm.style == ST_LOOP || ui.screen == SCR_SLICE) {
        for (int i = 0; i < 16; i++) dim |= 1u << WK[i];
        if (deck.sounding && deck.key < 16) lit |= 1u << WK[deck.key];
    } else if (prm.style == ST_CHORD) {
        dim = 1u << 13;
        if (hold_on) lit |= 1u << 13;
    }
    if (deck.running || seq.run) b |= 1u << B_PLAY;
    if (fx_on || ui.screen == SCR_FX) b |= 1u << B_FX;
    if (ui.screen == SCR_SEQ || ui.screen == SCR_LSEQ) b |= 1u << B_SEQ;
    if (ui.screen == SCR_LFO || prm.lfo_dest) b |= 1u << B_LFO;
    if (ui.dirty) b |= 1u << B_SAVE;
    if (ui.screen == SCR_SLICE) b |= 1u << B_EDIT;
    if (ui.screen == SCR_MENU) b |= 1u << B_GLO;
    if (ui.rec || prm.mem_n) b |= 1u << B_REC;
    plat_glow(1);
    plat_lights(b, lit, ~b & ((1u << NB) - 1u), dim, 1);
}

void app_frame(void)
{
    static uint32_t was_msg, last_sig;
    input();
    lights();
    uint32_t now = plat_ms(), moving = deck.sounding, msg = now < ui.msg_until;
    for (int i = 0; i < NVOICE; i++) moving |= vc[i].on;
    uint32_t sig = moving | (uint32_t)hold_on << 1 | (uint32_t)deck.running << 2 | (uint32_t)chord_root_shown << 3
                   | (uint32_t)deck.key << 11 | (uint32_t)seq.at << 17 | (uint32_t)seq.run << 21;
    sig ^= (uint32_t)pads << 16 ^ fx_on << 8;
    if (ui.screen == SCR_LSEQ) sig ^= (uint32_t)lsq.at << 24;
    if (ui.redraw || msg != was_msg || sig != last_sig
        || (moving && (ui.screen == SCR_MAIN || ui.screen == SCR_SLICE) && now - ui.drawn_at >= 40u)) {
        ui.redraw = 0;
        was_msg = msg;
        last_sig = sig;
        ui.drawn_at = now;
        draw();
    }
}

void app_input_only(void) { input(); }

/* ---- the bank over USB (fm1-base's companion services) ---- */
static struct { uint8_t head[BANK_HEAD]; uint32_t erased; } up;   /* head: held back to the end */

static uint32_t crc_add(uint32_t c, const uint8_t *p, uint32_t n)
{
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

static void bank_off(void)
{
    engine_mute = 1;
    ev_push(EV_STOP, 0);
    for (uint32_t s = 0; s < NSLOT; s++) { slots[s].d = 0; slots[s].len = 0; slots[s].name[0] = 0; }
    ui.wave_slot = -1;
    ui.redraw = 1;
}

static void bank_on(void)
{
    bank_load();
    if (cfg.magic == SET_MAGIC) edits_apply();
    if (!slots[prm.slot].d)                        /* the slot in view is gone: the first that holds something */
        for (uint32_t i = 0; i < NSLOT; i++)
            if (slots[i].d) { prm.slot = (uint8_t)i; break; }
    slot_mode();
    engine_mute = 0;
    ui.wave_slot = -1;
    ui.redraw = 1;
}

int app_file_busy(void)
{
    if (deck.running || seq.run) return 1;
    for (int i = 0; i < NVOICE; i++)
        if (vc[i].on) return 1;
    return 0;
}

int app_file(uint32_t i, plat_file_info_t *f)
{
    if (i) return -1;
    f->name = "BANK";
    f->kind = PLAT_FK_SAMPLE;
    f->flags = PLAT_FF_READ | PLAT_FF_WRITE | PLAT_FF_DELETE;
    f->size = bank_total();
    f->room = BANK_BYTES;
    return 0;
}

int app_file_read(uint32_t i, uint32_t off, void *dst, uint32_t n)
{
    const uint8_t *p = plat_data(BANK_BASE);
    if (i || !p || off > BANK_BYTES || n > BANK_BYTES - off) return -1;
    for (uint32_t k = 0; k < n; k++) ((uint8_t *)dst)[k] = p[off + k];
    return 0;
}

int app_file_begin(uint32_t i, uint32_t size)
{
    if (i || size < BANK_HEAD1 || size > BANK_BYTES) return -1;
    bank_off();
    for (uint32_t k = 0; k < BANK_HEAD; k++) up.head[k] = 0xFF;
    if (plat_data_erase(BANK_BASE)) return -1;
    up.erased = 0x1000u;
    return 0;
}

int app_file_write(uint32_t i, uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    if (i || off > BANK_BYTES || n > BANK_BYTES - off) return -1;
    while (up.erased < off + n) {
        if (plat_data_erase(BANK_BASE + up.erased)) return -1;
        up.erased += 0x1000u;
    }
    while (n && off < BANK_HEAD) { up.head[off++] = *s++; n--; }
    return n ? plat_data_write(BANK_BASE + off, s, n) : 0;
}

int app_file_commit(uint32_t i, uint32_t size, uint32_t crc)
{
    const uint8_t *p = plat_data(BANK_BASE);
    if (i || !p || size < BANK_HEAD1 || size > BANK_BYTES) return -1;
    uint32_t h = size < BANK_HEAD ? size : BANK_HEAD;
    uint32_t c = crc_add(0xFFFFFFFFu, up.head, h);
    if ((crc_add(c, p + h, size - h) ^ 0xFFFFFFFFu) != crc) return -2;
    uint32_t magic = nm_rd32(up.head);
    if ((magic != BANK_MAGIC && magic != BANK_MAGIC1) || nm_rd32(up.head + 4) != size) return -1;
    if (plat_data_write(BANK_BASE, up.head, h)) return -1;
    bank_on();
    app_say("SAMPLES", "LOADED");
    return 0;
}

int app_file_delete(uint32_t i)
{
    if (i) return -1;
    bank_off();
    int r = plat_data_erase(BANK_BASE);
    bank_on();
    return r;
}

#ifdef PLAT_HOST
/* for tests: "bank load FILE" takes the same steps as the computer */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)c; (void)d;
    if (strcmp(cmd, "bank") || strcmp(a, "load")) return 0;
    static uint8_t buf[BANK_BYTES + 1];
    FILE *fp = fopen(b, "rb");
    uint32_t n = fp ? (uint32_t)fread(buf, 1, sizeof buf, fp) : 0;
    if (fp) fclose(fp);
    int r = app_file_begin(0, n);
    for (uint32_t off = 0; !r && off < n; off += 512u)
        r = app_file_write(0, off, buf + off, n - off < 512u ? n - off : 512u);
    if (!r) r = app_file_commit(0, n, crc_add(0xFFFFFFFFu, buf, n) ^ 0xFFFFFFFFu);
    printf("  bank load: %s (%u bytes)\n", r ? "FAILED" : "ok", n);
    return 1;
}

int app_expect(const char *what, int *got)
{
    int voices = 0;
    float low = 999, high = -999;
    for (int i = 0; i < NVOICE; i++)
        if (vc[i].on && vc[i].gate) {
            voices++;
            if (vc[i].target < low) low = vc[i].target;
            if (vc[i].target > high) high = vc[i].target;
        }
    if (!strcmp(what, "voices")) *got = voices;
    else if (!strcmp(what, "lowest")) *got = voices ? (int)low : 0;
    else if (!strcmp(what, "highest")) *got = voices ? (int)high : 0;
    else if (!strcmp(what, "running")) *got = deck.running;
    else if (!strcmp(what, "deckkey")) *got = deck.key;
    else if (!strcmp(what, "deckpct")) *got = slots[prm.slot].len ? (int)((deck.pos >> 32) * 100 / slots[prm.slot].len) : -1;
    else if (!strcmp(what, "clockpct")) *got = slots[prm.slot].len ? (int)((deck.clk >> 32) * 100 / slots[prm.slot].len) : -1;
    else if (!strcmp(what, "slot")) *got = prm.slot;
    else if (!strcmp(what, "theme")) *got = prm.theme;
    else if (!strcmp(what, "fx")) *got = (int)fx_on;
    else if (!strcmp(what, "pads")) *got = pads;
    else if (!strcmp(what, "seqrun")) *got = seq.run;
    else if (!strcmp(what, "seqat")) *got = seq.at;
    else if (!strcmp(what, "screen")) *got = ui.screen;
    else if (!strcmp(what, "loop")) *got = slots[prm.slot].loop;
    else if (!strcmp(what, "loopstart")) *got = (int)slots[prm.slot].loop_start;
    else if (!strcmp(what, "loopend")) *got = (int)slots[prm.slot].loop_end;
    else if (!strcmp(what, "len")) *got = (int)slots[prm.slot].len;
    else if (!strcmp(what, "slice1")) *got = (int)slots[prm.slot].slice[1];
    else if (!strcmp(what, "hold")) *got = hold_on;
    else if (!strcmp(what, "mem")) *got = prm.mem_n;
    else if (!strcmp(what, "style")) *got = prm.style;
    else if (!strcmp(what, "page")) *got = ui.page;
    else if (!strcmp(what, "fade")) *got = slots[prm.slot].fade;
    else if (!strcmp(what, "auto")) *got = prm.autoloop;
    else if (!strcmp(what, "seamless")) *got = rising(&slots[prm.slot], (int32_t)slots[prm.slot].loop_start)
                                             && rising(&slots[prm.slot], (int32_t)slots[prm.slot].loop_end);
    else if (!strcmp(what, "lfo")) *got = prm.lfo_dest;
    else if (!strcmp(what, "lseq")) *got = prm.lseq_on;
    else if (!strcmp(what, "cell")) *got = ui.cell;
    else if (!strcmp(what, "cellslice")) *got = lpat[prm.lpat][ui.cell].slice;
    else if (!strcmp(what, "cellat")) *got = lsq.at;
    else return 0;
    return 1;
}
#endif
