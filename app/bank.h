/* SPDX-License-Identifier: MPL-2.0 */
/* The sample bank: one block of flash shared freely by up to 32 slots. web/bank.js writes the same layout.
 *   0      "NMG2"
 *   4      u32 total bytes (header included)
 *   8      32 records of 96 bytes:
 *            +0 u32 offset from the bank's start   +4 u32 samples   +8 u8 bars   +9 u8 root (MIDI note)
 *            +10 u8 loop on   +11 u8 type (1 loop, 2 sample)   +12 u32 loop start   +16 u32 key start[16]
 *            +80 char name[12]   +92 u32 loop end (0: the sample's end)
 *   3584   the samples: signed 8 bit, mono, 22168 Hz
 * "NMG1" (NEMIGO 0.1: 5 records, samples at 512, no type) is still read.
 * The header is written last, so a transfer cut short leaves an empty bank. */
#define NSLOT 32u
#define NSLICE 16u
#define SRC_RATE 22168u
#define BANK_BASE 0x97000u
#define BANK_END 0xDC000u
#define BANK_BYTES (BANK_END - BANK_BASE)          /* 282,624 */
#define BANK_HEAD 3584u
#define BANK_HEAD1 512u
#define BANK_REC 96u
#define BANK_MAGIC 0x32474D4Eu                     /* "NMG2" */
#define BANK_MAGIC1 0x31474D4Eu                    /* "NMG1" */
enum { SLOT_ANY, SLOT_LOOP, SLOT_SAMPLE };

typedef struct {
    const int8_t *d;                               /* 0: empty */
    uint32_t len;
    uint32_t slice[NSLICE];                        /* where each white key starts */
    uint32_t loop_start, loop_end;
    uint32_t sig;                                  /* the record's digest: edits made on the FM-1 belong to it */
    uint8_t bars, root, loop, type, fade;           /* fade: the loop's crossfade, 0..100 % of half of it */
    char name[13];
} slot_t;

static slot_t slots[NSLOT];

static uint32_t nm_rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t bank_total(void)                   /* 0: no bank */
{
    const uint8_t *p = plat_data(BANK_BASE);
    if (!p || (nm_rd32(p) != BANK_MAGIC && nm_rd32(p) != BANK_MAGIC1)) return 0;
    uint32_t n = nm_rd32(p + 4);
    return n >= (nm_rd32(p) == BANK_MAGIC ? BANK_HEAD : BANK_HEAD1) && n <= BANK_BYTES ? n : 0;
}

static void bank_load(void)
{
    const uint8_t *p = plat_data(BANK_BASE);
    uint32_t total = bank_total();
    int old = total && nm_rd32(p) == BANK_MAGIC1;
    uint32_t recs = old ? 5u : NSLOT, data = old ? BANK_HEAD1 : BANK_HEAD;
    for (uint32_t s = 0; s < NSLOT; s++) {
        slot_t *o = &slots[s];
        o->d = 0;                                  /* first: the audio interrupt looks at d */
        o->len = 0;
        o->name[0] = 0;
        o->bars = 1; o->root = 60; o->loop = 0; o->fade = 0; o->loop_start = 0; o->loop_end = 0; o->sig = 0; o->type = SLOT_ANY;
        for (uint32_t i = 0; i < NSLICE; i++) o->slice[i] = 0;
        if (!total || s >= recs) continue;
        const uint8_t *r = p + 8u + s * BANK_REC;
        uint32_t off = nm_rd32(r), len = nm_rd32(r + 4);
        if (len < 32u || off < data || off > total || len > total - off) continue;
        o->bars = r[8] >= 1u && r[8] <= 16u ? r[8] : 1u;
        o->root = r[9] >= 24u && r[9] <= 96u ? r[9] : 60u;
        o->loop = r[10] & 1u;
        o->type = r[11] <= SLOT_SAMPLE ? r[11] : SLOT_ANY;
        o->loop_start = nm_rd32(r + 12) < len - 16u ? nm_rd32(r + 12) : 0u;
        for (uint32_t i = 0; i < NSLICE; i++) {
            uint32_t v = nm_rd32(r + 16u + 4u * i);
            o->slice[i] = v < len ? v : 0u;
        }
        uint32_t end = old ? 0u : nm_rd32(r + 92);
        o->loop_end = end > o->loop_start + 16u && end <= len ? end : len;
        for (uint32_t i = 0; i < 12u; i++) o->name[i] = (char)r[80u + i];
        o->name[12] = 0;
        uint32_t h = 2166136261u;
        for (uint32_t i = 4; i < BANK_REC; i++) h = (h ^ r[i]) * 16777619u;   /* (not the offset: it moves) */
        o->sig = h | 1u;
        o->len = len;
        o->d = (const int8_t *)(p + off);
    }
}

/* ---- slicing on the FM-1 ---- */
static void slice_equal(uint32_t s)
{
    for (uint32_t i = 0; i < NSLICE; i++) slots[s].slice[i] = slots[s].len / NSLICE * i;
}

#define ONSET_WIN 256u
static uint16_t onset[BANK_BYTES / ONSET_WIN + 2u] PLAT_POOL;

static void slice_auto(uint32_t s)                 /* the 15 sharpest rises in level, the start, in time order */
{
    slot_t *o = &slots[s];
    if (!o->d) return;
    uint32_t n = o->len / ONSET_WIN, prev = 0, found = 1, gap = o->len / 40u / ONSET_WIN + 1u;
    uint32_t pick[NSLICE];
    for (uint32_t w = 0; w < n; w++) {
        uint32_t e = 0;
        for (uint32_t i = 0; i < ONSET_WIN; i++) {
            int32_t v = o->d[w * ONSET_WIN + i];
            e += (uint32_t)(v < 0 ? -v : v);
        }
        onset[w] = (uint16_t)(e > prev ? e - prev : 0u);
        prev = e;
    }
    pick[0] = 0;
    while (found < NSLICE) {
        uint32_t best = 0, at = 0;
        for (uint32_t w = 1; w < n; w++) {
            if (onset[w] <= best) continue;
            uint32_t near = 0;
            for (uint32_t k = 0; k < found; k++) {
                uint32_t pw = pick[k] / ONSET_WIN;
                if ((w > pw ? w - pw : pw - w) < gap) { near = 1; break; }
            }
            if (!near) { best = onset[w]; at = w; }
        }
        if (best < ONSET_WIN) break;               /* nothing sharp left */
        pick[found++] = at * ONSET_WIN;
    }
    while (found < NSLICE) {                       /* fewer hits than keys: halve the longest piece */
        uint32_t long_len = 0, long_at = 0;
        for (uint32_t k = 0; k < found; k++) {
            uint32_t next = o->len;
            for (uint32_t j = 0; j < found; j++)
                if (pick[j] > pick[k] && pick[j] < next) next = pick[j];
            if (next - pick[k] > long_len) { long_len = next - pick[k]; long_at = pick[k]; }
        }
        pick[found++] = long_at + long_len / 2u;
    }
    for (uint32_t i = 1; i < NSLICE; i++) {
        uint32_t v = pick[i], j = i;
        for (; j && pick[j - 1] > v; j--) pick[j] = pick[j - 1];
        pick[j] = v;
    }
    for (uint32_t i = 0; i < NSLICE; i++) o->slice[i] = pick[i];
}
