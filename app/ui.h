/* SPDX-License-Identifier: MPL-2.0 */
/* Screen and controls. Main loop only. */
#include "font8.h"

/* ---- colour schemes ---- */
typedef struct {
    uint16_t bg, rule;                             /* the ground and its stripes */
    uint16_t acc, on_acc;                          /* highlighted blocks and the text on them */
    uint16_t frame, text, label;                   /* boxes' light edge; text and small labels on the ground */
    uint16_t strip, strip_text, dim;               /* the status line */
    uint16_t wave_bg, wave, slice, cursor;
} theme_t;
#define NTHEME 6
static const char *const THEME_N[NTHEME] = {"NEMIGO", "ASFALTO", "AMBER", "GAMEBOY", "WORKBENCH", "SYNTHWAVE"};
static const theme_t THEME[NTHEME] = {
    {RGB(170, 156, 248), RGB(132, 116, 224), RGB(34, 82, 236), RGB(252, 246, 232),
     RGB(252, 246, 232), RGB(22, 20, 40), RGB(34, 82, 236),
     RGB(252, 246, 232), RGB(34, 82, 236), RGB(132, 116, 224),
     RGB(22, 20, 40), RGB(184, 250, 104), RGB(255, 158, 24), RGB(255, 92, 160)},
    /* Jungle Breaker's ASFALTO: road yellow on asphalt grey */
    {RGB(52, 52, 52), RGB(70, 70, 70), RGB(254, 210, 2), RGB(24, 24, 26),
     RGB(142, 142, 142), RGB(245, 245, 240), RGB(223, 255, 24),
     RGB(24, 24, 26), RGB(254, 210, 2), RGB(142, 142, 142),
     RGB(24, 24, 26), RGB(254, 210, 2), RGB(142, 142, 142), RGB(223, 255, 24)},
    {RGB(24, 14, 0), RGB(48, 30, 0), RGB(255, 176, 0), RGB(24, 14, 0),
     RGB(150, 96, 0), RGB(255, 204, 96), RGB(255, 176, 0),
     RGB(48, 30, 0), RGB(255, 204, 96), RGB(150, 96, 0),
     RGB(10, 6, 0), RGB(255, 176, 0), RGB(150, 96, 0), RGB(255, 244, 200)},
    {RGB(155, 188, 15), RGB(139, 172, 15), RGB(48, 98, 48), RGB(215, 232, 140),
     RGB(215, 232, 140), RGB(15, 56, 15), RGB(15, 56, 15),
     RGB(215, 232, 140), RGB(15, 56, 15), RGB(100, 130, 40),
     RGB(15, 56, 15), RGB(155, 188, 15), RGB(90, 140, 50), RGB(215, 232, 140)},
    {RGB(0, 85, 170), RGB(0, 68, 140), RGB(255, 136, 0), RGB(0, 0, 0),
     RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 190, 90),
     RGB(255, 255, 255), RGB(0, 85, 170), RGB(120, 150, 190),
     RGB(0, 0, 34), RGB(255, 255, 255), RGB(255, 136, 0), RGB(90, 220, 255)},
    {RGB(44, 22, 82), RGB(64, 36, 112), RGB(255, 46, 170), RGB(20, 8, 44),
     RGB(186, 160, 226), RGB(255, 214, 236), RGB(40, 236, 255),
     RGB(20, 8, 44), RGB(40, 236, 255), RGB(130, 100, 180),
     RGB(20, 8, 44), RGB(40, 236, 255), RGB(150, 90, 200), RGB(255, 46, 170)},
};
#define TH (&THEME[prm.theme < NTHEME ? prm.theme : 0])

enum { SCR_MAIN, SCR_SLICE, SCR_MENU, SCR_FX, SCR_SEQ, SCR_LFO, SCR_LSEQ };
static struct {
    uint32_t keys, btn;
    uint8_t screen, redraw, menu, sel, rec, rec_n, dirty;
    uint8_t rec_notes[4];
    uint8_t note_of[NKEYS];                        /* the note each held key started */
    char msg[2][24];
    uint32_t msg_until, drawn_at;
    int8_t wave_slot;
    int8_t mn[232], mx[232];
    uint32_t sent;                                 /* the keys whose note went to the engine */
    uint16_t fx_held, fx_latched;
    uint8_t fx_sel, step, point;                   /* point: the loop point FINE moves (0 start, 1 end) */
    uint8_t sq_pending, sq_minor, sq_major;        /* the chord being written into a step */
    uint8_t page, cell;                            /* LOOP EDIT's page; the loop sequencer's cell */
} ui;

/* ---- small text tools ---- */
static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void cat_int(char *d, int32_t v)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    while (*d) d++;
    if (v < 0) *d++ = '-';
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    while (n) *d++ = t[--n];
    *d = 0;
}
static const char *const NOTE_N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static void cat_note(char *d, int32_t n) { cat(d, NOTE_N[n % 12]); cat_int(d, n / 12 - 1); }

void app_say(const char *a, const char *b)
{
    for (int k = 0; k < 2; k++) {
        const char *s = k ? b : a;
        uint32_t i = 0;
        for (; i < 23u && s && s[i]; i++) ui.msg[k][i] = s[i];
        ui.msg[k][i] = 0;
    }
    ui.msg_until = plat_ms() + 1100u;
    ui.redraw = 1;
}

/* ---- the menu ---- */
enum { M_STYLE, M_VOICES, M_GLMODE, M_GLIDE, M_KEYMODE, M_RELKEY, M_QUANT, M_ATTACK, M_RELEASE, M_LOOP, M_LOOPAT,
       M_ROOT, M_BARS, M_INTERP, M_THEME, NMENU };
static const char *const M_NAME[NMENU] = {"STYLE", "VOICES", "SLIDE", "SLIDE TIME", "LOOP KEYS", "ON RELEASE",
    "QUANTIZE", "ATTACK", "RELEASE", "SAMPLE LOOP", "LOOP POINT", "ROOT", "BARS", "INTERPOLATE", "COLORS"};
static const char *const STYLE_N[NSTYLE] = {"LOOP", "NORMAL", "CHORDS"};

static void menu_value(uint32_t m, char *t)
{
    static const char *const GL[3] = {"OFF", "PORTAMENTO", "GLIDE"};
    static const char *const Q[4] = {"OFF", "1/16", "1/8", "1/4"};
    const slot_t *s = &slots[prm.slot];
    t[0] = 0;
    switch (m) {
    case M_STYLE: cat(t, STYLE_N[prm.style]); break;
    case M_VOICES: cat(t, prm.poly ? "POLY" : "MONO"); break;
    case M_GLMODE: cat(t, GL[prm.glide_mode]); break;
    case M_GLIDE: cat_int(t, prm.glide); break;
    case M_KEYMODE: cat(t, prm.slice_only ? "SLICE ONLY" : "FROM HERE"); break;
    case M_RELKEY: cat(t, prm.rel_stop ? "STOP" : "KEEP"); break;
    case M_QUANT: cat(t, Q[prm.quant]); break;
    case M_ATTACK: cat_int(t, prm.attack); break;
    case M_RELEASE: cat_int(t, prm.release); break;
    case M_LOOP: cat(t, s->loop ? "ON" : "OFF"); break;
    case M_LOOPAT: cat_int(t, s->len ? (int32_t)(s->loop_start * 100u / s->len) : 0); cat(t, "%"); break;
    case M_ROOT: cat_note(t, s->root); break;
    case M_BARS: cat_int(t, s->bars); break;
    case M_INTERP: cat(t, prm.interp ? "ON" : "OFF"); break;
    case M_THEME: cat(t, THEME_N[prm.theme]); break;
    }
}

static const char *const FX_N[NFX] = {"DIVE", "RISE", "RADIO", "CRUSH", "LO-FI", "DIST", "RING", "CHOP", "GATE",
    "DUCK", "PAN", "BOOM", "JET", "METAL", "GLITCH", "SHIMMER"};

static int sample_edit(void)                       /* EDIT shows loop points, not cue points */
{
    const slot_t *s = &slots[prm.slot];
    return s->type == SLOT_SAMPLE || (s->type == SLOT_ANY && prm.style != ST_LOOP);
}

/* ---- the loop points ---- */
#define ZC_REACH 4000                              /* AUTOLOOP looks this far (0.18 s) */
static int rising(const slot_t *s, int32_t i)      /* the wave crosses zero upwards just before sample i */
{
    return i > 0 && i < (int32_t)s->len && s->d[i - 1] < 0 && s->d[i] >= 0;
}

/* the crossing nearest to `at` inside lo..hi: dir 0 looks both ways, else only that way. -1: none */
static int32_t crossing(const slot_t *s, int32_t at, int32_t dir, int32_t lo, int32_t hi)
{
    for (int32_t k = 0; k <= ZC_REACH; k++) {
        if (dir >= 0 && at + k >= lo && at + k <= hi && rising(s, at + k)) return at + k;
        if (dir <= 0 && at - k >= lo && at - k <= hi && rising(s, at - k)) return at - k;
    }
    return -1;
}

/* move the start (0) or the end (1) to `to`; under AUTOLOOP it lands on a rising crossing, so that both ends match */
static void set_point(slot_t *s, int end, int32_t to, int32_t dir)
{
    int32_t lo = end ? (int32_t)s->loop_start + 32 : 0, hi = end ? (int32_t)s->len : (int32_t)s->loop_end - 32;
    if (hi < lo) return;
    to = clamp(to, lo, hi);
    if (prm.autoloop) {
        to = crossing(s, to, dir, lo, hi);
        if (to < 0) return;
    }
    if (end) s->loop_end = (uint32_t)to;
    else s->loop_start = (uint32_t)to;
}

static void set_style(int32_t v)
{
    prm.style = (uint8_t)v;
    ev_push(EV_STYLE, 0);
}

static void menu_turn(uint32_t m, int32_t d)
{
    slot_t *s = &slots[prm.slot];
#define STEP(x, lo, hi) x = (__typeof__(x))clamp((int32_t)(x) + d, lo, hi)
    switch (m) {
    case M_STYLE: set_style(clamp(prm.style + d, 0, NSTYLE - 1)); break;
    case M_VOICES: STEP(prm.poly, 0, 1); ev_push(EV_STYLE, 0); break;
    case M_GLMODE: STEP(prm.glide_mode, 0, 2); break;
    case M_GLIDE: STEP(prm.glide, 0, 100); break;
    case M_KEYMODE: STEP(prm.slice_only, 0, 1); ev_push(EV_STOP, 0); break;
    case M_RELKEY: STEP(prm.rel_stop, 0, 1); break;
    case M_QUANT: STEP(prm.quant, 0, 3); break;
    case M_ATTACK: STEP(prm.attack, 0, 100); break;
    case M_RELEASE: STEP(prm.release, 0, 100); break;
    case M_LOOP: STEP(s->loop, 0, 1); break;
    case M_LOOPAT:
        if (s->len > 32u)
            s->loop_start = (uint32_t)clamp((int32_t)s->loop_start + d * (int32_t)(s->len / 100u), 0, (int32_t)s->loop_end - 32);
        break;
    case M_ROOT: STEP(s->root, 24, 96); break;
    case M_BARS: STEP(s->bars, 1, 16); break;
    case M_INTERP: STEP(prm.interp, 0, 1); break;
    case M_THEME: STEP(prm.theme, 0, NTHEME - 1); break;
    }
#undef STEP
    ui.dirty = 1;
}

/* ---- drawing: the screen in two halves ---- */
static int32_t top;                                /* the band being drawn starts at this screen row */
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { cv_rect(x, y - top, w, h, c); }
static void txt(int32_t x, int32_t y, const char *s, int32_t k, uint16_t c) { text8(x, y - top, s, k, c); }
static void txt_mid(int32_t x, int32_t w, int32_t y, const char *s, int32_t k, uint16_t c) { txt(x + (w - width8(s, k)) / 2, y, s, k, c); }
static void ui_box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t fill)
{
    box(x, y, w, h, TH->frame);
    box(x + 2, y + 2, w - 2, h - 2, TH->acc);
    box(x + 2, y + 2, w - 4, h - 4, fill);
}

static void floppy(int32_t x, int32_t y)           /* a 3.5" disk, 30 x 32 */
{
    box(x, y, 30, 32, TH->wave_bg);
    box(x + 2, y + 2, 26, 28, TH->acc);
    box(x + 7, y + 2, 16, 11, TH->frame);
    box(x + 16, y + 4, 4, 7, TH->wave_bg);
    box(x + 5, y + 17, 20, 13, TH->frame);
    for (int i = 0; i < 3; i++) box(x + 8, y + 20 + 3 * i, 14, 1, TH->wave_bg);
}

static void draw_logo(int32_t y)
{
    txt(12, y + 7, LOGO_TOP, 4, TH->wave_bg);
    txt(10, y + 5, LOGO_TOP, 4, TH->acc);
    txt(9, y + 4, LOGO_TOP, 4, TH->text == TH->wave_bg ? TH->frame : TH->text);
    box(8, y + 35, 148, 18, TH->acc);
    txt_mid(8, 148, y + 37, LOGO_SUB, 2, TH->on_acc);
    floppy(196, y + 12);
    for (int i = 0; i < 4; i++) box(164 + 6 * i, y + 40 - 7 * i, 4, 13 + 7 * i, i & 1 ? TH->cursor : TH->slice);
}

static void wave_cache(void)
{
    const slot_t *s = &slots[prm.slot];
    ui.wave_slot = (int8_t)prm.slot;
    for (uint32_t x = 0; x < 232u; x++) {
        int32_t lo = 0, hi = 0;
        if (s->d) {
            uint32_t a = s->len * x / 232u, b = s->len * (x + 1u) / 232u;       /* len < 2^19: 32 bit holds it */
            for (uint32_t i = a; i < b; i += 3u) {
                int32_t v = s->d[i];
                if (v < lo) lo = v;
                if (v > hi) hi = v;
            }
        }
        ui.mn[x] = (int8_t)lo;
        ui.mx[x] = (int8_t)hi;
    }
}

static int32_t wave_x(uint32_t at)
{
    const slot_t *s = &slots[prm.slot];
    return s->len ? 4 + (int32_t)(at * 231u / s->len) : 4;
}

static void draw_wave(int32_t y, int32_t h)
{
    const slot_t *s = &slots[prm.slot];
    ui_box(0, y, 240, h, TH->wave_bg);
    int32_t mid = y + h / 2, amp = h / 2 - 6;
    if (!s->d) {
        txt_mid(0, 240, mid - 14, "EMPTY SLOT", 2, TH->wave);
        txt_mid(0, 240, mid + 8, "LOAD FROM THE WEB PAGE", 1, TH->wave);
        return;
    }
    for (int32_t x = 0; x < 232; x++) {
        int32_t a = mid - ui.mx[x] * amp / 128, b = mid - ui.mn[x] * amp / 128;
        box(4 + x, a, 1, b - a + 1, TH->wave);
    }
    int points = ui.screen == SCR_SLICE ? sample_edit() : prm.style != ST_LOOP;
    if (!points) {
        for (uint32_t i = 0; i < NSLICE; i++) {
            int32_t x = wave_x(s->slice[i]), sel = ui.screen == SCR_SLICE && i == ui.sel;
            if (!sel) box(x, y + 4, 1, h - 8, TH->slice);
        }
        if (ui.screen == SCR_SLICE) {
            char t[4] = "";
            int32_t x = wave_x(s->slice[ui.sel]);
            box(x - 1, y + 4, 3, h - 8, TH->cursor);
            cat_int(t, ui.sel + 1);
            box(x < 220 ? x + 2 : x - 16, y + 4, 14, 9, TH->cursor);
            txt(x < 220 ? x + 3 : x - 15, y + 5, t, 1, TH->wave_bg);
        }
    } else if (s->loop) {
        int32_t a = wave_x(s->loop_start), b = wave_x(s->loop_end - 1u);
        box(a, y + 4, 2, h - 8, TH->cursor);
        box(b - 1, y + 4, 2, h - 8, TH->slice);
        box(a, y + 4, b - a, 2, TH->cursor);
        if (s->fade) {                             /* the crossfade: dashes over the loop's tail */
            uint32_t n = (s->loop_end - s->loop_start) / 2u * s->fade / 100u;
            for (int32_t x = wave_x(s->loop_end - n); x < b - 1; x += 4) box(x, y + h - 6, 2, 2, TH->slice);
        }
        if (ui.screen == SCR_SLICE) {
            box(a, y + 4, 9, 9, TH->cursor); txt(a + 2, y + 5, "S", 1, TH->wave_bg);
            box(b - 9, y + h - 13, 9, 9, TH->slice); txt(b - 7, y + h - 12, "E", 1, TH->wave_bg);
        }
    }
    int32_t at = -1;                               /* the playhead */
    if (deck.sounding) at = (int32_t)(deck.pos >> 32);
    for (int i = 0; i < NVOICE; i++)
        if (vc[i].on && vc[i].order == 0 && vc[i].fade <= 0) at = (int32_t)(vc[i].pos >> 32);
    if (at >= 0 && (uint32_t)at < s->len) box(wave_x((uint32_t)at), y + 3, 2, h - 6, TH->frame);
}

static int32_t bpm_now(void)
{
    const slot_t *s = &slots[prm.slot];
    if (!s->len) return 0;
    float b = (float)s->bars * 240.0f * (float)SRC_RATE / (float)s->len * fm_exp2f((float)prm.pitch * (1.0f / 12.0f));
    return (int32_t)(b + 0.5f);
}

static void draw_slot_bar(int32_t y)
{
    const slot_t *s = &slots[prm.slot];
    char t[40] = "";
    ui_box(0, y, 240, 20, TH->bg);
    if (plat_ms() < ui.msg_until) {
        cat(t, ui.msg[0]); cat(t, " "); cat(t, ui.msg[1]);
        txt_mid(0, 240, y + 4, t, width8(t, 2) <= 232 ? 2 : 1, TH->text);
        return;
    }
    cat_int(t, prm.slot + 1); cat(t, ":"); cat(t, s->d ? s->name : "---");
    txt(6, y + 4, t, 2, TH->text);
    if (s->d && s->type != SLOT_SAMPLE) {
        t[0] = 0; cat_int(t, bpm_now()); cat(t, " BPM");
        txt(234 - width8(t, 1), y + 7, t, 1, TH->label);
    }
}

static void draw_cells(int32_t y, const char *const *name, char val[4][8])
{
    for (int i = 0; i < 4; i++) {
        ui_box(i * 60, y, 60, 30, TH->bg);
        txt_mid(i * 60, 60, y + 4, name[i], 1, TH->label);
        txt_mid(i * 60, 60, y + 14, val[i], width8(val[i], 2) <= 56 ? 2 : 1, TH->text);
    }
}

static void chord_text(char *t)
{
    static const char *const K[3] = {" MIN", " MAJ", " PWR7"};
    t[0] = 0;
    if (chord_root_shown == 0xFF) return;
    cat(t, NOTE_N[chord_root_shown % 12]);
    cat(t, K[chord_kind_shown]);
}

static void draw_main(void)
{
    char t[40], v[4][8] = {"", "", "", ""};
    static const char *const KN[4] = {"PITCH", "ATTACK", "RELEASE", "GLIDE"};
    /* upper half: rows 0..115 */
    top = 0;
    cv_begin(240, 116, TH->bg);
    for (int y = 3; y < 58; y += 6) box(0, y, 240, 1, TH->rule);
    draw_logo(0);
    draw_slot_bar(58);
    for (int i = 0; i < NSTYLE; i++) {
        int on = i == prm.style;
        ui_box(i * 80, 80, 80, 18, on ? TH->acc : TH->bg);
        txt_mid(i * 80, 80, 85, STYLE_N[i], 1, on ? TH->on_acc : TH->text);
    }
    t[0] = 0;
    if (prm.style == ST_CHORD) {
        chord_text(t);
        if (hold_on) cat(t, "  HOLD");
        if (seq.run) { cat(t, "  SEQ "); cat_int(t, seq.at + 1); cat(t, "/"); cat_int(t, prm.steps[prm.pat]); }
    }
    else if (prm.style == ST_NORMAL) {
        if (ui.rec) cat(t, "PLAY THE CHORD...");
        else if (prm.mem_n) { cat(t, "CHORD MEMORY "); cat_int(t, prm.mem_n); }
        else cat(t, prm.poly ? "POLY" : "MONO");
    } else {
        cat(t, prm.slice_only ? "SLICE ONLY" : "FROM HERE");
        if (pads) {
            for (int i = 0; i < NPAD; i++)
                if (pads >> i & 1u) { t[0] = 0; cat(t, PAD_N[i]); break; }
        } else if (deck.key < 16) { cat(t, "  KEY "); cat_int(t, deck.key + 1); }
    }
    box(0, 99, 240, 17, TH->strip);
    txt(6, 104, t, 1, TH->strip_text);
    if (prm.lfo_dest) txt(168, 104, "LFO", 1, TH->cursor);
    txt(204, 104, deck.running ? "PLAY" : "STOP", 1, deck.running ? TH->cursor : TH->dim);
    cv_blit(0, 0);
    /* lower half: rows 116..239 */
    top = 116;
    cv_begin(240, 124, TH->bg);
    draw_wave(116, 92);
    cat_int(v[0], prm.pitch); cat_int(v[1], prm.attack); cat_int(v[2], prm.release);
    if (prm.glide_mode) cat_int(v[3], prm.glide); else cat(v[3], "OFF");
    draw_cells(209, KN, v);
    cv_blit(0, 116);
}

static void draw_points(void)                      /* EDIT on a sample: where it loops, two pages */
{
    char v[4][8] = {"", "", "", ""}, t[40] = "";
    static const char *const KN[2][4] = {{"START", "END", "FADE", "LOOP"}, {"FINE", "AUTOLOOP", "POINT", "-"}};
    const slot_t *s = &slots[prm.slot];
    top = 0;
    cv_begin(240, 56, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt(8, 9, "LOOP EDIT", 2, TH->on_acc);
    txt(232 - width8("2/2", 2), 9, ui.page ? "2/2" : "1/2", 2, TH->on_acc);
    draw_slot_bar(34);
    cv_blit(0, 0);
    top = 56;
    cv_begin(240, 144, TH->bg);
    draw_wave(56, 144);
    cv_blit(0, 56);
    top = 200;
    cv_begin(240, 40, TH->bg);
    if (s->len) {
        cat_int(t, (int32_t)(s->loop_start * 1000u / SRC_RATE)); cat(t, " - ");
        cat_int(t, (int32_t)(s->loop_end * 1000u / SRC_RATE)); cat(t, " MS");
        txt(4, 200, t, 1, TH->text);
    }
    const char *r = !ui.page ? "EDIT: PAGE 2" : prm.autoloop ? "SEAMLESS ON" : "EDIT: CLOSE";
    txt(236 - width8(r, 1), 200, r, 1, TH->text);
    if (!ui.page) {
        if (s->len) {
            cat_int(v[0], (int32_t)(s->loop_start * 100u / s->len)); cat(v[0], "%");
            cat_int(v[1], (int32_t)(s->loop_end * 100u / s->len)); cat(v[1], "%");
        }
        cat_int(v[2], s->fade); cat(v[3], s->loop ? "ON" : "OFF");
    } else {
        cat(v[0], "<>"); cat(v[1], prm.autoloop ? "ON" : "OFF"); cat(v[2], ui.point ? "END" : "START");
    }
    draw_cells(209, KN[ui.page], v);
    cv_blit(0, 200);
}

/* ---- the LFO ---- */
static const char *const WAVE_N[6] = {"SINE", "SQUARE", "SAW", "INV SAW", "TRIANGLE", "RANDOM"};
static const char *const DEST_N[3] = {"OFF", "VOLUME", "PITCH"};
static const char *const LRATE_N[NLFO_RATE] = {"4BAR", "2BAR", "1BAR", "1/2", "1/4", "1/8", "1/16", "1/32",
    "0.1HZ", ".25HZ", "0.5HZ", "1HZ", "2HZ", "3HZ", "4HZ", "6HZ", "8HZ", "12HZ", "16HZ", "20HZ"};

static void draw_lfo(void)
{
    static const int8_t RND[8] = {20, -70, 90, -15, 55, -95, 5, -40};
    static const char *const KN[4] = {"WAVE", "SPEED", "DEPTH", "DEST"};
    static const char *const SHORT_W[6] = {"SINE", "SQR", "SAW", "ISAW", "TRI", "RND"};
    static const char *const SHORT_D[3] = {"OFF", "VOL", "PITCH"};
    char v[4][8] = {"", "", "", ""}, t[40] = "";
    top = 0;
    cv_begin(240, 56, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt_mid(0, 240, 9, "LFO", 2, TH->on_acc);
    cat(t, WAVE_N[prm.lfo_wave]); cat(t, "  >  "); cat(t, DEST_N[prm.lfo_dest]);
    txt_mid(0, 240, 38, t, 2, TH->text);
    cv_blit(0, 0);
    top = 56;
    cv_begin(240, 144, TH->bg);
    ui_box(0, 56, 240, 144, TH->wave_bg);
    int32_t mid = 128, amp = 4 + (int32_t)prm.lfo_depth * 58 / 100, was = 0;
    box(4, mid, 232, 1, TH->slice);
    for (int32_t x = 0; x < 232; x++) {            /* two turns */
        float p = (float)(x % 116) / 116.0f;
        float w = prm.lfo_wave == 5u ? (float)RND[x / 29] * 0.01f : lfo_shape(prm.lfo_wave, p);
        int32_t y = mid - (int32_t)(w * (float)amp);
        if (!x) was = y;
        box(4 + x, y < was ? y : was, 2, (y < was ? was - y : y - was) + 2, prm.lfo_dest ? TH->wave : TH->slice);
        was = y;
    }
    cv_blit(0, 56);
    top = 200;
    cv_begin(240, 40, TH->bg);
    txt(4, 200, prm.lfo_rate < 8u ? "SYNCED TO THE BPM" : "FREE RUNNING", 1, TH->text);
    cat(v[0], SHORT_W[prm.lfo_wave]); cat(v[1], LRATE_N[prm.lfo_rate]);
    cat_int(v[2], prm.lfo_depth); cat(v[3], SHORT_D[prm.lfo_dest]);
    draw_cells(209, KN, v);
    cv_blit(0, 200);
}

/* ---- the loop sequencer: a bar of sixteenths ---- */
static void cell_text(const cell_t *c, char *t)
{
    t[0] = 0;
    if (c->slice == CELL_HOLD) cat(t, "->");
    else if (c->slice == CELL_REST) cat(t, "--");
    else cat_int(t, c->slice + 1);
}

static void draw_lseq_row(int i)
{
    int x = (i % 4) * 60, y = 36 + (i / 4) * 43;
    const cell_t *c = &lpat[prm.lpat][i];
    int playing = prm.lseq_on && deck.running && lsq.at == i, cur = ui.cell == i;
    char t[12];
    if (cur) box(x, y, 60, 42, TH->cursor);
    box(x + 2, y + 2, 56, 38, playing ? TH->acc : TH->wave_bg);
    uint16_t col = playing ? TH->on_acc : TH->wave;
    cell_text(c, t);
    txt_mid(x, 60, y + 9, t, 2, col);
    if (c->slice >= NSLICE) return;
    t[0] = 0;
    if (c->rev) cat(t, "REV");
    if (c->pitch) {
        if (c->rev) cat(t, " ");
        if (c->pitch > 0) cat(t, "+");
        cat_int(t, c->pitch);
    }
    txt_mid(x, 60, y + 28, t, 1, col);
}

static void draw_lseq(void)
{
    char v[4][8] = {"", "", "", ""}, t[32] = "";
    static const char *const KN[4] = {"CELL", "SLICE", "DIR", "PITCH"};
    const cell_t *c = &lpat[prm.lpat][ui.cell];
    top = 0;
    cv_begin(240, 120, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt(8, 9, "LOOP SEQ", 2, TH->on_acc);
    cat(t, "PATTERN "); cat_int(t, prm.lpat + 1); cat(t, prm.lseq_on ? "  ON" : "  OFF");
    txt(232 - width8(t, 1), 12, t, 1, TH->on_acc);
    for (int i = 0; i < 8; i++) draw_lseq_row(i);
    cv_blit(0, 0);
    top = 120;
    cv_begin(240, 120, TH->bg);
    for (int i = 4; i < 16; i++) draw_lseq_row(i);
    cat_int(v[0], ui.cell + 1);
    if (c->slice == CELL_HOLD) cat(v[1], "HOLD");
    else if (c->slice == CELL_REST) cat(v[1], "REST");
    else cat_int(v[1], c->slice + 1);
    cat(v[2], c->rev ? "REV" : "FWD");
    cat_int(v[3], c->pitch);
    draw_cells(209, KN, v);
    cv_blit(0, 120);
}

static void draw_fx(void)
{
    char v[4][8] = {"", "", "", ""}, t[32] = "";
    static const char *const KN[4] = {"AMOUNT", "RATE", "SWEEP", "LATCH"};
    static const char *const RATE_N[4] = {"1/4", "1/8", "1/16", "1/32"}, *const SWEEP_N[4] = {"1BT", "2BT", "1BAR", "2BAR"};
    uint32_t on = fx_on;
    top = 0;
    cv_begin(240, 116, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt_mid(0, 240, 9, "EFFECTS", 2, TH->on_acc);
    cat(t, "WHITE KEYS  -  "); cat(t, FX_N[ui.fx_sel]);
    txt(6, 38, t, 1, TH->label);
    for (int i = 0; i < NFX; i++) {
        int x = (i % 4) * 60, y = 50 + (i / 4) * 40, lit = (int)(on >> i & 1u);
        if (y >= 116) continue;
        ui_box(x, y, 60, 38, lit ? TH->acc : TH->bg);
        txt_mid(x, 60, y + 15, FX_N[i], 1, lit ? TH->on_acc : TH->text);
    }
    cv_blit(0, 0);
    top = 116;
    cv_begin(240, 124, TH->bg);
    for (int i = 0; i < NFX; i++) {
        int x = (i % 4) * 60, y = 50 + (i / 4) * 40, lit = (int)(on >> i & 1u);
        if (y + 38 <= 116) continue;
        ui_box(x, y, 60, 38, lit ? TH->acc : TH->bg);
        txt_mid(x, 60, y + 15, FX_N[i], 1, lit ? TH->on_acc : TH->text);
    }
    cat_int(v[0], prm.fx_amt[ui.fx_sel]); cat(v[1], RATE_N[prm.fx_rate]); cat(v[2], SWEEP_N[prm.fx_sweep]);
    cat(v[3], prm.fx_latch ? "ON" : "OFF");
    draw_cells(209, KN, v);
    cv_blit(0, 116);
}

static void step_text(const step_t *p, char *t)
{
    t[0] = 0;
    if (!p->note) { cat(t, "--"); return; }
    cat(t, NOTE_N[p->note % 12]);
    cat(t, p->kind == 0 ? "m" : p->kind == 2 ? "p7" : "");
}

static void draw_seq_row(int i)
{
    int x = (i % 4) * 60, y = 36 + (i / 4) * 43;
    const step_t *p = &pat[prm.pat][i];
    char t[12];
    int used = i < prm.steps[prm.pat], playing = seq.run && seq.at == i, cur = ui.step == i;
    if (cur) box(x, y, 60, 42, TH->cursor);
    box(x + 2, y + 2, 56, 38, playing ? TH->acc : TH->wave_bg);
    if (!used) return;
    uint16_t c = playing ? TH->on_acc : TH->wave;
    step_text(p, t);
    txt_mid(x, 60, y + 9, t, 2, c);
    t[0] = 0; cat_int(t, SEQ_BEATS[p->len & 7u]); cat(t, " BT");
    txt_mid(x, 60, y + 28, t, 1, c);
}

static void draw_seq(void)
{
    char v[4][8] = {"", "", "", ""}, t[32] = "";
    static const char *const KN[4] = {"STEP", "BEATS", "STEPS", "PATTERN"};
    top = 0;
    cv_begin(240, 120, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt(8, 9, "SEQUENCER", 2, TH->on_acc);
    cat_int(t, prm.bpm); cat(t, " BPM");
    txt(232 - width8(t, 1), 12, t, 1, TH->on_acc);
    for (int i = 0; i < 8; i++) draw_seq_row(i);
    cv_blit(0, 0);
    top = 120;
    cv_begin(240, 120, TH->bg);
    for (int i = 4; i < 16; i++) draw_seq_row(i);
    cat_int(v[0], ui.step + 1); cat_int(v[1], SEQ_BEATS[pat[prm.pat][ui.step].len & 7u]);
    cat_int(v[2], prm.steps[prm.pat]); cat_int(v[3], prm.pat + 1);
    draw_cells(209, KN, v);
    cv_blit(0, 120);
}

static void draw_slice(void)
{
    char v[4][8] = {"", "", "", ""}, t[32] = "";
    static const char *const KN[4] = {"MOVE", "FINE", "-", "AUTO"};
    const slot_t *s = &slots[prm.slot];
    top = 0;
    cv_begin(240, 56, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt_mid(0, 240, 9, "SLICE EDIT", 2, TH->on_acc);
    draw_slot_bar(34);
    cv_blit(0, 0);
    top = 56;
    cv_begin(240, 144, TH->bg);
    draw_wave(56, 144);
    cv_blit(0, 56);
    top = 200;
    cv_begin(240, 40, TH->bg);
    cat(t, "WHITE KEY "); cat_int(t, ui.sel + 1);
    txt(4, 200, t, 1, TH->text);
    if (s->len) { t[0] = 0; cat_int(t, (int32_t)(s->slice[ui.sel] * 1000u / SRC_RATE)); cat(t, " MS"); txt(236 - width8(t, 1), 200, t, 1, TH->text); }
    cat_int(v[0], ui.sel + 1); cat(v[1], "<>"); cat(v[3], "< >");
    draw_cells(209, KN, v);
    cv_blit(0, 200);
}

static void draw_menu(void)
{
    char t[24];
    int first = clamp(ui.menu - 4, 0, NMENU - 9);
    top = 0;
    cv_begin(240, 120, TH->bg);
    box(0, 0, 240, 32, TH->acc);
    txt_mid(0, 240, 9, "MENU", 2, TH->on_acc);
    for (int half = 0; half < 2; half++) {
        if (half) { cv_blit(0, 0); top = 120; cv_begin(240, 120, TH->bg); }
        for (int r = 0; r < 9; r++) {
            int m = first + r, y = 36 + 22 * r, on = m == ui.menu;
            if ((y < 120) == half && y + 22 <= 120) continue;
            if (on) box(2, y, 236, 20, TH->strip);
            txt(8, y + 6, M_NAME[m], 1, on ? TH->strip_text : TH->text);
            menu_value((uint32_t)m, t);
            txt(232 - width8(t, 2), y + 3, t, 2, on ? TH->strip_text : TH->text);
        }
    }
    cv_blit(0, 120);
}

static void draw(void)
{
    if (ui.wave_slot != (int8_t)prm.slot) wave_cache();
    if (ui.screen == SCR_MENU) draw_menu();
    else if (ui.screen == SCR_FX) draw_fx();
    else if (ui.screen == SCR_SEQ) draw_seq();
    else if (ui.screen == SCR_LFO) draw_lfo();
    else if (ui.screen == SCR_LSEQ) draw_lseq();
    else if (ui.screen == SCR_SLICE && sample_edit()) draw_points();
    else if (ui.screen == SCR_SLICE) draw_slice();
    else draw_main();
}

void app_splash(void)
{
    top = 0;
    cv_begin(240, 120, TH->bg);
    for (int y = 3; y < 120; y += 6) box(0, y, 240, 1, TH->rule);
    txt_mid(3, 240, 63, LOGO_TOP, 6, TH->wave_bg);
    txt_mid(0, 240, 60, LOGO_TOP, 6, TH->text == TH->wave_bg ? TH->frame : TH->text);
    cv_blit(0, 0);
    top = 120;
    cv_begin(240, 120, TH->bg);
    for (int y = 123; y < 240; y += 6) box(0, y, 240, 1, TH->rule);
    box(36, 120, 168, 26, TH->acc);
    txt_mid(36, 168, 123, LOGO_SUB, 3, TH->on_acc);
    floppy(105, 160);
    txt_mid(0, 240, 214, "BY DRAG0N - 0.4", 1, TH->text);
    cv_blit(0, 120);
}
