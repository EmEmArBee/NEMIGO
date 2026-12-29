/* SPDX-License-Identifier: MPL-2.0 */
/* NEMIGO SAMPLER: a lo-fi 8 bit sampler for the M-VAVE FM-1. Unity build: the platform, then this. */
#include "bank.h"
#include "engine.h"
#include "ui.h"

/* ---- settings ---- */
#define SET_MAGIC 0x324D4E53u                      /* "SNM2" */
#define SET_MAGIC1 0x314D4E53u                     /* 0.1's: 5 slots, no theme */
typedef struct {                                   /* what was changed on the FM-1 for one sample */
    uint32_t sig, slice[NSLICE], loop_start;
    uint8_t loop, root, bars, rsv;
} edit_t;
typedef struct { uint32_t magic; param_t p; edit_t e[NSLOT]; } settings_t;
static settings_t cfg;
typedef struct { uint32_t magic; uint8_t p[sizeof(param_t) - 1u]; edit_t e[5]; } settings1_t;
_Static_assert(sizeof(settings_t) <= 3840u, "settings: more than one store object holds");

static int settings_load(void)
{
    int n = plat_store_load(OBJ_SETTINGS, &cfg, sizeof cfg);
    if (n == (int)sizeof cfg && cfg.magic == SET_MAGIC) return 1;
    if (n != (int)sizeof(settings1_t) || cfg.magic != SET_MAGIC1) return 0;
    static settings1_t o;                          /* keep what 0.1 saved */
    memcpy(&o, &cfg, sizeof o);
    memset(&cfg, 0, sizeof cfg);
    cfg.magic = SET_MAGIC;
    memcpy(&cfg.p, o.p, sizeof o.p);
    memcpy(cfg.e, o.e, sizeof o.e);
    return 1;
}

static void defaults(void)
{
    param_t z = {0};
    z.style = ST_LOOP; z.quant = 1; z.glide = 30; z.release = 10; z.poly = 0;
    prm = z;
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
        o->loop = e->loop & 1u;
        o->root = (uint8_t)clamp(e->root, 24, 96);
        o->bars = (uint8_t)clamp(e->bars, 1, 16);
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
        e->loop_start = o->loop_start; e->loop = o->loop; e->root = o->root; e->bars = o->bars; e->rsv = 0;
    }
    return plat_store_save(OBJ_SETTINGS, &cfg, sizeof cfg);
}

void app_init(void)
{
    defaults();
    if (settings_load() && cfg.p.style < NSTYLE && cfg.p.slot < NSLOT && cfg.p.quant < 4u && cfg.p.glide_mode < 3u
        && cfg.p.mem_n <= 4u && cfg.p.theme < NTHEME)
        prm = cfg.p;
    else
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
    case B_PLAY: ev_push(EV_PLAY, 0); break;
    case B_HOME:
        ui.screen = SCR_MAIN;

        break;
    case B_EDIT: ui.screen = ui.screen == SCR_SLICE ? SCR_MAIN : SCR_SLICE; break;
    case B_GLO: ui.screen = ui.screen == SCR_MENU ? SCR_MAIN : SCR_MENU; break;
    case B_SAVE:
        if (settings_save() == 0) { ui.dirty = 0; app_say("SAVED", ""); }
        else app_say("SAVE", "FAILED");
        break;
    case B_REC:
        if (prm.style == ST_NORMAL) { ui.rec = 1; ui.rec_n = 0; }
        else app_say("REC: NORMAL", "ONLY");
        break;
    case B_OCTDN: case B_OCTUP:
        prm.octave = (int8_t)clamp(prm.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
        { char t[8] = ""; cat_int(t, prm.octave); app_say("OCTAVE", t); }
        ui.dirty = 1;
        break;
    case B_FX: case B_SEQ: app_say("COMING", "SOON"); break;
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
    if (k == EN_SELECT) {
        int32_t v = clamp(prm.style + d, 0, NSTYLE - 1);
        if (v == prm.style) return;
        set_style(v);
    } else if (k == EN_K1) prm.pitch = (int8_t)clamp(prm.pitch + d, -24, 24);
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
        if (ku >> k & 1u) ev_push(EV_UP, ui.note_of[k]);
        if (!(kd >> k & 1u)) continue;
        int32_t note = NOTE_F3 + (int32_t)k + (prm.style == ST_NORMAL ? 12 * prm.octave : 0);
        ui.note_of[k] = (uint8_t)note;
        ev_push(EV_DOWN, (uint32_t)note);
        if (ui.screen == SCR_SLICE && white_of(note) >= 0) ui.sel = (uint8_t)white_of(note);
        if (ui.rec && ui.rec_n < 4u) ui.rec_notes[ui.rec_n++] = (uint8_t)note;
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
    ui.keys = keys;
    ui.btn = btn;
}

static void lights(void)
{
    uint32_t lit = ui.keys, dim = 0, b = 0;
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    if (prm.style == ST_LOOP || ui.screen == SCR_SLICE) {
        for (int i = 0; i < 16; i++) dim |= 1u << WK[i];
        if (deck.sounding && deck.key < 16) lit |= 1u << WK[deck.key];
    } else if (prm.style == ST_CHORD) {
        dim = 1u << 13;
        if (hold_on) lit |= 1u << 13;
    }
    if (deck.running) b |= 1u << B_PLAY;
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
                   | (uint32_t)deck.key << 11;
    if (ui.redraw || msg != was_msg || sig != last_sig
        || (moving && ui.screen != SCR_MENU && now - ui.drawn_at >= 40u)) {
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
    if (deck.running) return 1;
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
    else if (!strcmp(what, "len")) *got = (int)slots[prm.slot].len;
    else if (!strcmp(what, "slice1")) *got = (int)slots[prm.slot].slice[1];
    else if (!strcmp(what, "hold")) *got = hold_on;
    else if (!strcmp(what, "mem")) *got = prm.mem_n;
    else if (!strcmp(what, "style")) *got = prm.style;
    else return 0;
    return 1;
}
#endif
