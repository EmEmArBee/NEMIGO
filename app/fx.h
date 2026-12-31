/* SPDX-License-Identifier: MPL-2.0 */
/* The effects, over everything that plays (the FX button: a white key each), and the two delay lines the black-key
 * pads share with them. Audio interrupt only. Mono in the voices' units (a sample byte: +-127); PAN alone is stereo. */
enum { FX_DIVE, FX_RISE, FX_RADIO, FX_CRUSH, FX_LOFI, FX_DIST, FX_RING, FX_CHOP, FX_GATE, FX_DUCK, FX_PAN, FX_BOOM,
       FX_JET, FX_METAL, FX_GLITCH, FX_SHIMMER, NFX };

#define RING_N 32768u                              /* the last 1.49 s at half the rate: CHOP, GLITCH */
#define JET_N 512u
#define DUB_N 32768u
#define SHIM_N 4096u
#define GRAIN 2048.0f
static int16_t ring[RING_N] PLAT_POOL, jet[JET_N] PLAT_POOL, dubline[DUB_N] PLAT_POOL;
static int16_t metal[256] PLAT_POOL;
static float comb0[1116] PLAT_POOL, comb1[1188] PLAT_POOL, comb2[1277] PLAT_POOL, comb3[1356] PLAT_POOL;
static float ap0[556] PLAT_POOL, ap1[441] PLAT_POOL, shim[SHIM_N] PLAT_POOL;

static struct {
    uint32_t was, w, seed;
    float lp_dive, lp_rise, rad_lp, rad_hp, boom, held, ring;
    uint32_t hold_n, mw, dub_lp_w;
    float dive_t, rise_t;                          /* the sweeps, 0..1 */
    uint32_t rw, st, since, bound, locked, lk_at, lk_len;  /* the grid: CHOP's frozen step */
    float odd;
    uint32_t gl_at, gl_len, gl_mode;
    float damp[4], sh_in, sh_out, sh_oct, grain, dc;
    uint32_t ci[4], ai[2], si, half, tail;
} fx;

static void fx_reset(void)
{
    for (uint32_t i = 0; i < RING_N; i++) ring[i] = 0;
    for (uint32_t i = 0; i < JET_N; i++) jet[i] = 0;
    for (uint32_t i = 0; i < DUB_N; i++) dubline[i] = 0;
    for (uint32_t i = 0; i < 256u; i++) metal[i] = 0;
    for (uint32_t i = 0; i < 1116u; i++) comb0[i] = 0;
    for (uint32_t i = 0; i < 1188u; i++) comb1[i] = 0;
    for (uint32_t i = 0; i < 1277u; i++) comb2[i] = 0;
    for (uint32_t i = 0; i < 1356u; i++) comb3[i] = 0;
    for (uint32_t i = 0; i < 556u; i++) ap0[i] = 0;
    for (uint32_t i = 0; i < 441u; i++) ap1[i] = 0;
    for (uint32_t i = 0; i < SHIM_N; i++) shim[i] = 0;
    uint32_t *p = (uint32_t *)&fx;
    for (uint32_t i = 0; i < sizeof fx / 4u; i++) p[i] = 0;
    fx.seed = 0x1234567u;
    fx.st = 0xFFFFFFFFu;
}

static uint32_t fx_rand(void) { fx.seed ^= fx.seed << 13; fx.seed ^= fx.seed >> 17; fx.seed ^= fx.seed << 5; return fx.seed; }
static int16_t fx_s16(float x) { float v = x * 64.0f; return (int16_t)(v > 32767.0f ? 32767.0f : v < -32767.0f ? -32767.0f : v); }
static float ring_at(uint32_t at) { return (float)ring[at & (RING_N - 1u)] * (1.0f / 64.0f); }
static float jet_at(uint32_t at) { return (float)jet[at & (JET_N - 1u)] * (1.0f / 64.0f); }
static float frac(float x) { return x - (float)(int32_t)x; }

static float comb_run(float *buf, uint32_t len, uint32_t *i, float *damp, float in, float back)
{
    float y = buf[*i];
    *damp += (y - *damp) * 0.6f;
    buf[*i] = in + *damp * back;
    if (++*i >= len) *i = 0;
    return y;
}

static float allpass(float *buf, uint32_t len, uint32_t *i, float in)
{
    float y = buf[*i] - in;
    buf[*i] = in + buf[*i] * 0.5f;
    if (++*i >= len) *i = 0;
    return y;
}

/* a reverb at half the rate whose tail goes round again an octave up */
static float shimmer(float in, float amt)
{
    if ((fx.half ^= 1u)) { fx.sh_in = in; return fx.sh_out; }
    /* round the loop the gain stays under one: the four combs give up to 25 times, the heads 0.45 */
    float x = (fx.sh_in + in) * 0.09f + fx.sh_oct * 0.075f * amt;
    float y = comb_run(comb0, 1116u, &fx.ci[0], &fx.damp[0], x, 0.84f) + comb_run(comb1, 1188u, &fx.ci[1], &fx.damp[1], x, 0.84f)
            + comb_run(comb2, 1277u, &fx.ci[2], &fx.damp[2], x, 0.84f) + comb_run(comb3, 1356u, &fx.ci[3], &fx.damp[3], x, 0.84f);
    y = allpass(ap1, 441u, &fx.ai[1], allpass(ap0, 556u, &fx.ai[0], y));
    fx.dc += (y - fx.dc) * 0.01f;                 /* nothing below the notes may go round */
    float wet = (y - fx.dc) * 0.9f;
    if (wet > 250.0f) wet = 250.0f;
    if (wet < -250.0f) wet = -250.0f;
    shim[fx.si & (SHIM_N - 1u)] = wet * 0.5f;      /* two heads reading at twice the speed, cross-faded */
    fx.grain += 1.0f;
    if (fx.grain >= GRAIN) fx.grain -= GRAIN;
    float oct = 0;
    for (int h = 0; h < 2; h++) {
        float g = fx.grain + (float)h * GRAIN * 0.5f;
        if (g >= GRAIN) g -= GRAIN;
        float win = g < GRAIN * 0.5f ? g / (GRAIN * 0.5f) : (GRAIN - g) / (GRAIN * 0.5f);
        oct += shim[(fx.si - (uint32_t)(GRAIN - g)) & (SHIM_N - 1u)] * win;
    }
    fx.sh_oct = oct;
    fx.si++;
    fx.sh_out = wet;
    return wet;
}

/* on: the effects' bits. beat: where the block starts, in beats; per: beats a sample. rate 0..3: 1/4, 1/8, 1/16, 1/32 */
static void fx_run(float *mix, float *side, uint32_t n, uint32_t on, float beat, float per)
{
    uint32_t pressed = on & ~fx.was;
    fx.was = on;
    float a[NFX];
    for (int k = 0; k < NFX; k++) a[k] = (float)prm.fx_amt[k] * 0.01f;
    float div = (float)(1u << prm.fx_rate);        /* steps a beat */
    float spb = 1.0f / per;                        /* samples a beat */
    float sweep = 1.0f / (spb * (float)(1u << prm.fx_sweep));   /* 1, 2, 4, 8 beats */
    float cdiv = div;                              /* CHOP, GLITCH: a long step is halved until it fits, on the grid */
    while (spb / cdiv > 32000.0f) cdiv *= 2.0f;
    uint32_t half = (uint32_t)(spb / cdiv * 0.5f);   /* a step, in the ring's samples */
    if (half < 64u) half = 64u;
    if (pressed >> FX_DIVE & 1u) { fx.dive_t = 0; fx.lp_dive = 0; }
    if (pressed >> FX_RISE & 1u) { fx.rise_t = 0; fx.lp_rise = 0; }
    if (!(on >> FX_CHOP & 1u)) fx.locked = 0;
    else if (pressed >> FX_CHOP & 1u && frac(beat * cdiv) < 0.2f) {   /* pressed on the step: the one just gone */
        fx.locked = 1; fx.lk_len = half; fx.lk_at = fx.bound - half;
    }
    if (pressed >> FX_GLITCH & 1u) fx.gl_mode = 0;
    if (on >> FX_SHIMMER & 1u) fx.tail = 44100u * 5u;
    for (uint32_t i = 0; i < n; i++) {
        float x = mix[i], b = beat + (float)i * per, ph = frac(b * div);
        side[i] = 0;
        uint32_t st = (uint32_t)(b * cdiv);
        if (st != fx.st) {                         /* a new step of the grid */
            fx.st = st;
            fx.since = 0;
            fx.bound = fx.rw;
            if (on >> FX_CHOP & 1u && !fx.locked) { fx.locked = 1; fx.lk_len = half; fx.lk_at = fx.rw - half; }
            fx.gl_mode = on >> FX_GLITCH & 1u && (fx_rand() & 127u) < (uint32_t)prm.fx_amt[FX_GLITCH] ? 1u + fx_rand() % 3u : 0u;
            fx.gl_len = half >> (fx.gl_mode == 1u ? 1 : fx.gl_mode == 2u ? 2 : 0);
            fx.gl_at = fx.rw - fx.gl_len;
        }
        if (!fx.locked) {                          /* (frozen while CHOP repeats it) */
            if (fx.w & 1u) ring[fx.rw++ & (RING_N - 1u)] = fx_s16((fx.odd + x) * 0.5f);
            else fx.odd = x;
        }
        jet[fx.w & (JET_N - 1u)] = fx_s16(x);
        if (fx.locked) x = x * (1.0f - a[FX_CHOP]) + ring_at(fx.lk_at + (fx.since >> 1) % fx.lk_len) * a[FX_CHOP];
        if (on >> FX_GLITCH & 1u && fx.gl_mode) {   /* this step: stutter a half or a quarter, or run back */
            uint32_t i2 = (fx.since >> 1) % fx.gl_len;
            x = ring_at(fx.gl_at + (fx.gl_mode == 3u ? fx.gl_len - 1u - i2 : i2));
        }
        fx.since++;
        if (on >> FX_JET & 1u) {
            float d = 8.0f + 200.0f * (0.5f + 0.5f * (frac(b * 0.125f) < 0.5f ? 4.0f * frac(b * 0.125f) - 1.0f : 3.0f - 4.0f * frac(b * 0.125f)));
            uint32_t di = (uint32_t)d;
            float f = d - (float)di, y = jet_at(fx.w - di) * (1.0f - f) + jet_at(fx.w - di - 1u) * f;
            x = (x + y * a[FX_JET]) * 0.75f;
        }
        fx.w++;
        if (on >> FX_METAL & 1u) {
            float y = (float)metal[(fx.mw - 97u) & 255u] * (1.0f / 64.0f);
            float v = x + y * (0.55f + 0.4f * a[FX_METAL]);
            metal[fx.mw & 255u] = fx_s16(v);
            x = v * 0.45f;
        }
        fx.mw++;
        if (on >> FX_RING & 1u) {
            fx.ring += (90.0f + 1400.0f * a[FX_RING]) * (1.0f / 44100.0f);
            if (fx.ring >= 1.0f) fx.ring -= 1.0f;
            float s = 4.0f * fx.ring - 2.0f;       /* a parabola: near enough a sine */
            x *= s * (2.0f - (s < 0 ? -s : s));
        }
        if (on >> FX_LOFI & 1u) {
            if (!fx.hold_n) { fx.held = x; fx.hold_n = 2u + (uint32_t)(14.0f * a[FX_LOFI]); }
            fx.hold_n--;
            x = fx.held;
        }
        if (on >> FX_CRUSH & 1u) {
            float q = 2.0f + 30.0f * a[FX_CRUSH];
            x = (float)(int32_t)(x / q) * q;
        }
        if (on >> FX_DIST & 1u) {
            float d = x * (1.0f + 8.0f * a[FX_DIST]) * (1.0f / 90.0f);
            x = 90.0f * d / (1.0f + (d < 0 ? -d : d));
        }
        if (on >> FX_RADIO & 1u) {
            fx.rad_lp += (x - fx.rad_lp) * 0.32f;
            fx.rad_hp += (fx.rad_lp - fx.rad_hp) * 0.08f;
            x = x * (1.0f - a[FX_RADIO]) + (fx.rad_lp - fx.rad_hp) * 1.8f * a[FX_RADIO];
        }
        if (on >> FX_BOOM & 1u) {
            fx.boom += (x - fx.boom) * 0.018f;
            x += fx.boom * 2.2f * a[FX_BOOM];
        }
        if (on >> FX_DIVE & 1u) {                  /* a low pass closing */
            if (fx.dive_t < 1.0f) fx.dive_t += sweep;
            float c = 1.0f - fx.dive_t * a[FX_DIVE];
            c = c * c * c * 0.9f + 0.008f;
            fx.lp_dive += (x - fx.lp_dive) * c;
            x = fx.lp_dive;
        }
        if (on >> FX_RISE & 1u) {                  /* a high pass opening */
            if (fx.rise_t < 1.0f) fx.rise_t += sweep;
            float c = fx.rise_t * a[FX_RISE];
            c = c * c * 0.55f + 0.002f;
            fx.lp_rise += (x - fx.lp_rise) * c;
            x -= fx.lp_rise;
        }
        if (on >> FX_GATE & 1u) x *= ph < 0.55f ? 1.0f : 1.0f - a[FX_GATE];
        if (on >> FX_DUCK & 1u) {
            float p = frac(b), g = p < 0.6f ? p / 0.6f : 1.0f;
            x *= 1.0f - a[FX_DUCK] * (1.0f - g * g);
        }
        if (fx.tail) {
            fx.tail--;
            float end = fx.tail < 44100u ? (float)fx.tail * (1.0f / 44100.0f) : 1.0f;
            x += shimmer(on >> FX_SHIMMER & 1u ? x : 0.0f, a[FX_SHIMMER]) * (0.35f + 0.65f * a[FX_SHIMMER]) * end;
        }
        if (on >> FX_PAN & 1u) {
            float p = frac(b * div * 0.5f);
            side[i] = x * a[FX_PAN] * (p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p);
        }
        mix[i] = x;
    }
}
