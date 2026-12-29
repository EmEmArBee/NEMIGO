/* SPDX-License-Identifier: MPL-2.0 */
/* Screen and controls. Main loop only. */
#include "font8.h"

#define LILAC RGB(170, 156, 248)
#define LILAC_D RGB(132, 116, 224)
#define BLUE RGB(34, 82, 236)
#define CREAM RGB(252, 246, 232)
#define INK RGB(22, 20, 40)
#define LIME RGB(184, 250, 104)
#define ORANGE RGB(255, 158, 24)
#define PINK RGB(255, 92, 160)

enum { SCR_MAIN, SCR_SLICE, SCR_MENU };
static struct {
    uint32_t keys, btn;
    uint8_t screen, redraw, menu, sel, rec, rec_n, dirty;
    uint8_t rec_notes[4];
    uint8_t note_of[NKEYS];                        /* the note each held key started */
    char msg[2][24];
    uint32_t msg_until, drawn_at;
    int8_t wave_slot;
    int8_t mn[232], mx[232];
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
       M_ROOT, M_BARS, M_INTERP, NMENU };
static const char *const M_NAME[NMENU] = {"STYLE", "VOICES", "SLIDE", "SLIDE TIME", "LOOP KEYS", "ON RELEASE",
    "QUANTIZE", "ATTACK", "RELEASE", "SAMPLE LOOP", "LOOP POINT", "ROOT", "BARS", "INTERPOLATE"};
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
    }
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
            s->loop_start = (uint32_t)clamp((int32_t)s->loop_start + d * (int32_t)(s->len / 100u), 0, (int32_t)s->len - 16);
        break;
    case M_ROOT: STEP(s->root, 24, 96); break;
    case M_BARS: STEP(s->bars, 1, 16); break;
    case M_INTERP: STEP(prm.interp, 0, 1); break;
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
    box(x, y, w, h, CREAM);
    box(x + 2, y + 2, w - 2, h - 2, BLUE);
    box(x + 2, y + 2, w - 4, h - 4, fill);
}

static void floppy(int32_t x, int32_t y)           /* a 3.5" disk, 30 x 32 */
{
    box(x, y, 30, 32, INK);
    box(x + 2, y + 2, 26, 28, BLUE);
    box(x + 7, y + 2, 16, 11, CREAM);
    box(x + 16, y + 4, 4, 7, INK);
    box(x + 5, y + 17, 20, 13, CREAM);
    for (int i = 0; i < 3; i++) box(x + 8, y + 20 + 3 * i, 14, 1, LILAC_D);
}

static void draw_logo(int32_t y)
{
    txt(12, y + 7, LOGO_TOP, 4, INK);
    txt(10, y + 5, LOGO_TOP, 4, BLUE);
    txt(9, y + 4, LOGO_TOP, 4, CREAM);
    box(8, y + 35, 148, 18, BLUE);
    txt_mid(8, 148, y + 37, LOGO_SUB, 2, CREAM);
    floppy(196, y + 12);
    for (int i = 0; i < 4; i++) box(164 + 6 * i, y + 40 - 7 * i, 4, 13 + 7 * i, i & 1 ? PINK : ORANGE);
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
    ui_box(0, y, 240, h, INK);
    int32_t mid = y + h / 2, amp = h / 2 - 6;
    if (!s->d) {
        txt_mid(0, 240, mid - 14, "EMPTY SLOT", 2, LILAC);
        txt_mid(0, 240, mid + 8, "LOAD FROM THE WEB PAGE", 1, CREAM);
        return;
    }
    for (int32_t x = 0; x < 232; x++) {
        int32_t a = mid - ui.mx[x] * amp / 128, b = mid - ui.mn[x] * amp / 128;
        box(4 + x, a, 1, b - a + 1, LIME);
    }
    if (ui.screen == SCR_SLICE || prm.style == ST_LOOP) {
        for (uint32_t i = 0; i < NSLICE; i++) {
            int32_t x = wave_x(s->slice[i]), sel = ui.screen == SCR_SLICE && i == ui.sel;
            if (!sel) box(x, y + 4, 1, h - 8, ORANGE);
        }
        if (ui.screen == SCR_SLICE) {
            char t[4] = "";
            int32_t x = wave_x(s->slice[ui.sel]);
            box(x - 1, y + 4, 3, h - 8, PINK);
            cat_int(t, ui.sel + 1);
            box(x < 220 ? x + 2 : x - 16, y + 4, 14, 9, PINK);
            txt(x < 220 ? x + 3 : x - 15, y + 5, t, 1, INK);
        }
    } else if (s->loop) {
        box(wave_x(s->loop_start), y + 4, 2, h - 8, PINK);
    }
    int32_t at = -1;                               /* the playhead */
    if (deck.sounding) at = (int32_t)(deck.pos >> 32);
    for (int i = 0; i < NVOICE; i++)
        if (vc[i].on && vc[i].order == 0 && vc[i].fade <= 0) at = (int32_t)(vc[i].pos >> 32);
    if (at >= 0 && (uint32_t)at < s->len) box(wave_x((uint32_t)at), y + 3, 2, h - 6, CREAM);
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
    ui_box(0, y, 240, 20, LILAC);
    if (plat_ms() < ui.msg_until) {
        cat(t, ui.msg[0]); cat(t, " "); cat(t, ui.msg[1]);
        txt_mid(0, 240, y + 4, t, width8(t, 2) <= 232 ? 2 : 1, INK);
        return;
    }
    cat_int(t, prm.slot + 1); cat(t, ":"); cat(t, s->d ? s->name : "---");
    txt(6, y + 4, t, 2, INK);
    if (s->d) {
        t[0] = 0; cat_int(t, bpm_now()); cat(t, " BPM");
        txt(234 - width8(t, 1), y + 7, t, 1, BLUE);
    }
}

static void draw_cells(int32_t y, const char *const *name, char val[4][8])
{
    for (int i = 0; i < 4; i++) {
        ui_box(i * 60, y, 60, 30, LILAC);
        txt_mid(i * 60, 60, y + 4, name[i], 1, BLUE);
        txt_mid(i * 60, 60, y + 14, val[i], width8(val[i], 2) <= 56 ? 2 : 1, INK);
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
    cv_begin(240, 116, LILAC);
    for (int y = 3; y < 58; y += 6) box(0, y, 240, 1, LILAC_D);
    draw_logo(0);
    draw_slot_bar(58);
    for (int i = 0; i < NSTYLE; i++) {
        int on = i == prm.style;
        ui_box(i * 80, 80, 80, 18, on ? BLUE : LILAC);
        txt_mid(i * 80, 80, 85, STYLE_N[i], 1, on ? CREAM : INK);
    }
    t[0] = 0;
    if (prm.style == ST_CHORD) { chord_text(t); if (hold_on) cat(t, "  HOLD"); }
    else if (prm.style == ST_NORMAL) {
        if (ui.rec) cat(t, "PLAY THE CHORD...");
        else if (prm.mem_n) { cat(t, "CHORD MEMORY "); cat_int(t, prm.mem_n); }
        else cat(t, prm.poly ? "POLY" : "MONO");
    } else {
        cat(t, prm.slice_only ? "SLICE ONLY" : "FROM HERE");
        if (deck.key < 16) { cat(t, "  KEY "); cat_int(t, deck.key + 1); }
    }
    box(0, 99, 240, 17, CREAM);
    txt(6, 104, t, 1, BLUE);
    txt(204, 104, deck.running ? "PLAY" : "STOP", 1, deck.running ? PINK : LILAC_D);
    cv_blit(0, 0);
    /* lower half: rows 116..239 */
    top = 116;
    cv_begin(240, 124, LILAC);
    draw_wave(116, 92);
    cat_int(v[0], prm.pitch); cat_int(v[1], prm.attack); cat_int(v[2], prm.release);
    if (prm.glide_mode) cat_int(v[3], prm.glide); else cat(v[3], "OFF");
    draw_cells(209, KN, v);
    cv_blit(0, 116);
}

static void draw_slice(void)
{
    char v[4][8] = {"", "", "", ""}, t[32] = "";
    static const char *const KN[4] = {"MOVE", "FINE", "-", "AUTO"};
    const slot_t *s = &slots[prm.slot];
    top = 0;
    cv_begin(240, 56, LILAC);
    box(0, 0, 240, 32, BLUE);
    txt_mid(0, 240, 9, "SLICE EDIT", 2, CREAM);
    draw_slot_bar(34);
    cv_blit(0, 0);
    top = 56;
    cv_begin(240, 144, LILAC);
    draw_wave(56, 144);
    cv_blit(0, 56);
    top = 200;
    cv_begin(240, 40, LILAC);
    cat(t, "WHITE KEY "); cat_int(t, ui.sel + 1);
    txt(4, 200, t, 1, INK);
    if (s->len) { t[0] = 0; cat_int(t, (int32_t)(s->slice[ui.sel] * 1000u / SRC_RATE)); cat(t, " MS"); txt(236 - width8(t, 1), 200, t, 1, INK); }
    cat_int(v[0], ui.sel + 1); cat(v[1], "<>"); cat(v[3], "< >");
    draw_cells(209, KN, v);
    cv_blit(0, 200);
}

static void draw_menu(void)
{
    char t[24];
    int first = clamp(ui.menu - 4, 0, NMENU - 9);
    top = 0;
    cv_begin(240, 120, LILAC);
    box(0, 0, 240, 32, BLUE);
    txt_mid(0, 240, 9, "MENU", 2, CREAM);
    for (int half = 0; half < 2; half++) {
        if (half) { cv_blit(0, 0); top = 120; cv_begin(240, 120, LILAC); }
        for (int r = 0; r < 9; r++) {
            int m = first + r, y = 36 + 22 * r, on = m == ui.menu;
            if ((y < 120) == half && y + 22 <= 120) continue;
            if (on) box(2, y, 236, 20, CREAM);
            txt(8, y + 6, M_NAME[m], 1, on ? BLUE : INK);
            menu_value((uint32_t)m, t);
            txt(232 - width8(t, 2), y + 3, t, 2, on ? BLUE : INK);
        }
    }
    cv_blit(0, 120);
}

static void draw(void)
{
    if (ui.wave_slot != (int8_t)prm.slot) wave_cache();
    if (ui.screen == SCR_MENU) draw_menu();
    else if (ui.screen == SCR_SLICE) draw_slice();
    else draw_main();
}

void app_splash(void)
{
    top = 0;
    cv_begin(240, 120, LILAC);
    for (int y = 3; y < 120; y += 6) box(0, y, 240, 1, LILAC_D);
    txt_mid(3, 240, 63, LOGO_TOP, 6, INK);
    txt_mid(0, 240, 60, LOGO_TOP, 6, CREAM);
    cv_blit(0, 0);
    top = 120;
    cv_begin(240, 120, LILAC);
    for (int y = 123; y < 240; y += 6) box(0, y, 240, 1, LILAC_D);
    box(36, 120, 168, 26, BLUE);
    txt_mid(36, 168, 123, LOGO_SUB, 3, CREAM);
    floppy(105, 160);
    txt_mid(0, 240, 214, "BY DRAG0N - 0.1", 1, INK);
    cv_blit(0, 120);
}
