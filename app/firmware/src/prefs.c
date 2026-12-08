/* SPDX-License-Identifier: GPL-3.0-only */
/* prefs.c: each piece's choices (a sound per channel, mutes, tempo) by piece id; 200 pieces' worth, one blob.
 * A piece saved when all 200 are taken replaces the one saved longest ago. The FM-1's own settings (US-69: MIDI OUT)
 * in a blob of their own. */
#define PREF_MAGIC 0x31464550u                  /* "PEF1" */
#define NPREF 200u
typedef struct { uint32_t id, stamp; uint16_t tempo_x10; uint8_t sound[PIECE_MAX_CH], mute, used; } pref_t;
static struct { uint32_t magic, stamp; pref_t p[NPREF]; } prefs;

static void prefs_reset(void)
{
    __builtin_memset(&prefs, 0, sizeof prefs);
    prefs.magic = PREF_MAGIC;
}

static const pref_t *pref_find(uint32_t id)
{
    uint32_t i;
    for (i = 0; i < NPREF; i++)
        if (prefs.p[i].used && prefs.p[i].id == id) return &prefs.p[i];
    return 0;
}

/* keep this piece's choices: its slot, else a free one, else the one saved longest ago */
static void pref_put(uint32_t id, uint32_t tempo_x10, const uint8_t *sound, uint32_t mute)
{
    pref_t *p = (pref_t *)pref_find(id);
    uint32_t i, ch;
    if (!p) {
        p = &prefs.p[0];
        for (i = 0; i < NPREF; i++) {
            if (!prefs.p[i].used) { p = &prefs.p[i]; break; }
            if (prefs.p[i].stamp < p->stamp) p = &prefs.p[i];
        }
    }
    if (!p->used || p->id != id || p->stamp != prefs.stamp) p->stamp = ++prefs.stamp;   /* (hotfix 2.0.1: the newest
                                                 * already keeps its stamp: a SAVE that changes nothing writes nothing) */
    p->id = id;
    p->used = 1;
    p->tempo_x10 = (uint16_t)tempo_x10;
    p->mute = (uint8_t)mute;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) p->sound[ch] = sound[ch];
    prefs.magic = PREF_MAGIC;
}

/* each piece's effects (fx.c: REVERB .. DRIVE, US-89 BASS, TREBLE per channel), by piece id, in blob 1: more entries
 * than the library can hold pieces (73 of 4 KB at most); the one saved longest ago gives way. A value out of range
 * reads as its maximum (BASS / TREBLE: +-12 dB). (US-89) "FXP2": BASS and TREBLE (-12..+12 dB, 5 bits each, two's
 * complement: 0 dB is no bit set) packed into the bits the six never use: BASS in bit 7 of REVERB, DELAY, CHORUS,
 * FILTER, DRIVE (low bit first), TREBLE in RESO's top nibble (RESO 0..10) and bit ch of the entry's one more byte;
 * 74 entries of 55 B. v4..v38's "FXP1" (6 a channel, 54 B, 75 entries) is read once: its 74 newest kept, a value
 * past its range as its maximum, BASS / TREBLE 0 dB */
#define FXP_MAGIC 0x32505846u                   /* "FXP2" */
#define FXP1_MAGIC 0x31505846u                  /* "FXP1" */
#define NFXP 74u
#define NFXP1 75u
#define PREF_FX 6u                              /* bytes a channel; PREF_FXN effects (fx.c FX_N) */
#define PREF_FXN 8u
typedef struct { uint32_t id; uint16_t stamp; uint8_t v[PIECE_MAX_CH][PREF_FX], tb; } __attribute__((packed)) fxpref_t;
static struct { uint32_t magic, stamp; fxpref_t p[NFXP]; } fxprefs;

static void fxprefs_reset(void)
{
    __builtin_memset(&fxprefs, 0, sizeof fxprefs);
    fxprefs.magic = FXP_MAGIC;
}

/* (US-89) channel ch's eight effects out of an entry (BASS, TREBLE as int8 in a byte; fx_clamp them after) */
static void fxpref_get(const fxpref_t *p, uint32_t ch, uint8_t *u)
{
    const uint8_t *v = p->v[ch];
    uint32_t bs = (uint32_t)(v[0] >> 7 | (v[1] >> 7) << 1 | (v[2] >> 7) << 2 | (v[3] >> 7) << 3 | (v[5] >> 7) << 4);
    uint32_t tr = (uint32_t)(v[4] >> 4) | ((uint32_t)(p->tb >> ch) & 1u) << 4;
    u[0] = v[0] & 127u, u[1] = v[1] & 127u, u[2] = v[2] & 127u, u[3] = v[3] & 127u, u[4] = v[4] & 15u, u[5] = v[5] & 127u;
    u[6] = (uint8_t)(int8_t)((int32_t)bs - (bs & 16u ? 32 : 0));
    u[7] = (uint8_t)(int8_t)((int32_t)tr - (tr & 16u ? 32 : 0));
}

/* (US-89) blob 1 as FXP2; an FXP1 one made over in place: its entries in use packed down, the oldest dropped past
 * NFXP, each widened from the top (a wider entry never reaches below its own old place) */
static void fxprefs_load(void)
{
    uint8_t *b = (uint8_t *)fxprefs.p, e[sizeof(fxpref_t)];
    const uint32_t E1 = 6u + PIECE_MAX_CH * PREF_FX, E2 = sizeof(fxpref_t);
    uint32_t i, j = 0, k, lo;
    uint16_t st, sm;
    if (!blob_load(1, &fxprefs, sizeof fxprefs) && fxprefs.magic == FXP_MAGIC) return;
    if (blob_load(1, &fxprefs, 8u + NFXP1 * E1) || fxprefs.magic != FXP1_MAGIC) { fxprefs_reset(); return; }
    for (i = 0; i < NFXP1; i++) {
        __builtin_memcpy(&st, b + i * E1 + 4u, 2);
        if (st) __builtin_memmove(b + j++ * E1, b + i * E1, E1);
    }
    while (j > NFXP) {                          /* (the oldest gives way, as fxpref_put) */
        for (i = 0, lo = 0, sm = 0xFFFFu; i < j; i++) {
            __builtin_memcpy(&st, b + i * E1 + 4u, 2);
            if (st < sm) sm = st, lo = i;
        }
        __builtin_memmove(b + lo * E1, b + (lo + 1u) * E1, (j - lo - 1u) * E1);
        j--;
    }
    for (i = j; i-- > 0;) {
        __builtin_memcpy(e, b + i * E1, E1);
        for (k = 6; k < E1; k++) {              /* (past its range: its maximum, as v4 read it; no EQ bit set) */
            uint32_t mx = (k - 6u) % PREF_FX == 4u ? 15u : 127u;
            if (e[k] > mx) e[k] = (uint8_t)mx;
        }
        e[E1] = 0;
        __builtin_memcpy(b + i * E2, e, E2);
    }
    __builtin_memset(b + j * E2, 0, (NFXP - j) * E2);
    fxprefs.magic = FXP_MAGIC;
}

static const fxpref_t *fxpref_find(uint32_t id)
{
    uint32_t i;
    for (i = 0; i < NFXP; i++)
        if (fxprefs.p[i].stamp && fxprefs.p[i].id == id) return &fxprefs.p[i];
    return 0;
}

/* v: each channel's eight effects (fx.c's order, BASS / TREBLE int8 in a byte), packed */
static void fxpref_put(uint32_t id, const uint8_t (*v)[PREF_FXN])
{
    fxpref_t *p = (fxpref_t *)fxpref_find(id);
    uint32_t i, ch;
    if (!p) {
        p = &fxprefs.p[0];
        for (i = 0; i < NFXP; i++) {
            if (!fxprefs.p[i].stamp) { p = &fxprefs.p[i]; break; }
            if (fxprefs.p[i].stamp < p->stamp) p = &fxprefs.p[i];
        }
    }
    if (fxprefs.stamp >= 0xFFFEu) {             /* (16-bit stamps: renumbered from 1, oldest first, before they wrap) */
        uint32_t lo = 0xFFFFu, k;
        for (k = 0; k < NFXP; k++) if (fxprefs.p[k].stamp && fxprefs.p[k].stamp < lo) lo = fxprefs.p[k].stamp;
        for (k = 0; k < NFXP; k++) if (fxprefs.p[k].stamp) fxprefs.p[k].stamp = (uint16_t)(fxprefs.p[k].stamp - lo + 1u);
        fxprefs.stamp = 0;
        for (k = 0; k < NFXP; k++) if (fxprefs.p[k].stamp > fxprefs.stamp) fxprefs.stamp = fxprefs.p[k].stamp;
    }
    if (!p->stamp || p->stamp != fxprefs.stamp || p->id != id) p->stamp = (uint16_t)++fxprefs.stamp;
    p->id = id;   /* (the newest already: kept) */
    p->tb = 0;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        const uint8_t *u = v[ch];
        uint8_t *o = p->v[ch];
        uint32_t bs = u[6] & 31u, tr = u[7] & 31u;
        o[0] = (uint8_t)((u[0] & 127u) | (bs & 1u) << 7);
        o[1] = (uint8_t)((u[1] & 127u) | (bs >> 1 & 1u) << 7);
        o[2] = (uint8_t)((u[2] & 127u) | (bs >> 2 & 1u) << 7);
        o[3] = (uint8_t)((u[3] & 127u) | (bs >> 3 & 1u) << 7);
        o[4] = (uint8_t)((u[4] > 15u ? 15u : u[4]) | (tr & 15u) << 4);
        o[5] = (uint8_t)((u[5] & 127u) | (bs >> 4 & 1u) << 7);
        p->tb |= (uint8_t)((tr >> 4) << ch);
    }
    fxprefs.magic = FXP_MAGIC;
}

/* (US-101) each piece's ENVELOPE page (ATTACK DECAY SUSTAIN RELEASE a part; 0: the sound's own, else value + 1), by
 * piece id, in blob 4 ("ENV1"): as the effects, more entries than the library holds pieces, the one saved longest ago
 * gives way; an entry or a blob that does not read as these: the sounds' own envelopes. 74 entries of 38 B */
#define ENVP_MAGIC 0x31564E45u                  /* "ENV1" */
#define NENVP 74u
typedef struct { uint32_t id; uint16_t stamp; uint8_t v[PIECE_MAX_CH][4]; } __attribute__((packed)) envpref_t;
static struct { uint32_t magic, stamp; envpref_t p[NENVP]; } envprefs;

static void envprefs_load(void)
{
    if (blob_load(4, &envprefs, sizeof envprefs) || envprefs.magic != ENVP_MAGIC) {
        __builtin_memset(&envprefs, 0, sizeof envprefs);
        envprefs.magic = ENVP_MAGIC;
    }
}
/* piece id's part ch: its four values into u (0 each: none kept); a value past 128 reads as 128 (127, the most) */
static void envpref_get(uint32_t id, uint32_t ch, uint8_t *u)
{
    uint32_t i, k;
    for (k = 0; k < 4u; k++) u[k] = 0;
    if (ch >= PIECE_MAX_CH) return;
    for (i = 0; i < NENVP; i++)
        if (envprefs.p[i].stamp && envprefs.p[i].id == id)
            for (k = 0; k < 4u; k++) u[k] = envprefs.p[i].v[ch][k] > 128u ? 128u : envprefs.p[i].v[ch][k];
}
static void envpref_put(uint32_t id, const uint8_t (*v)[4])
{
    envpref_t *p = 0;
    uint32_t i, k, any = 0;
    for (i = 0; i < PIECE_MAX_CH * 4u; i++) any |= v[i / 4u][i % 4u];
    for (i = 0; i < NENVP && !p; i++) if (envprefs.p[i].stamp && envprefs.p[i].id == id) p = &envprefs.p[i];
    if (!any && !p) return;                     /* (nothing set and nothing kept: no entry spent) */
    if (!p) {
        p = &envprefs.p[0];
        for (i = 0; i < NENVP; i++) {
            if (!envprefs.p[i].stamp) { p = &envprefs.p[i]; break; }
            if (envprefs.p[i].stamp < p->stamp) p = &envprefs.p[i];
        }
    }
    if (envprefs.stamp >= 0xFFFEu) {            /* (16-bit stamps: renumbered from 1, oldest first, before they wrap) */
        uint32_t lo = 0xFFFFu;
        for (k = 0; k < NENVP; k++) if (envprefs.p[k].stamp && envprefs.p[k].stamp < lo) lo = envprefs.p[k].stamp;
        for (k = 0; k < NENVP; k++) if (envprefs.p[k].stamp) envprefs.p[k].stamp = (uint16_t)(envprefs.p[k].stamp - lo + 1u);
        envprefs.stamp = 0;
        for (k = 0; k < NENVP; k++) if (envprefs.p[k].stamp > envprefs.stamp) envprefs.stamp = envprefs.p[k].stamp;
    }
    if (!p->stamp || p->stamp != envprefs.stamp || p->id != id) p->stamp = (uint16_t)++envprefs.stamp;
    p->id = id;   /* (the newest already: kept) */
    for (i = 0; i < PIECE_MAX_CH; i++) for (k = 0; k < 4u; k++) p->v[i][k] = v[i][k] > 128u ? 128u : v[i][k];
    envprefs.magic = ENVP_MAGIC;
}

/* (US-69) the FM-1's own settings, not a piece's, in blob 3: MIDI OUT (off unless turned on). A blob that does not
 * read as these (none yet, another size, a value out of range) reads as the defaults */
#define DEV_MAGIC 0x31564544u                   /* "DEV1" */
static struct { uint32_t magic; uint8_t midi_out, spare[3]; } devprefs;

static void devprefs_reset(void)
{
    __builtin_memset(&devprefs, 0, sizeof devprefs);
    devprefs.magic = DEV_MAGIC;
}

static void devprefs_check(void) { if (devprefs.magic != DEV_MAGIC || devprefs.midi_out > 1u) devprefs_reset(); }

/* Song performance settings and streamed mixer levels in blob 5. Existing songs fall back to their defaults. */
#define MIX_STATE_MAGIC 0x3258494Du
#define N_MIX_STATE 74u                        /* 73 library sectors and room for a replacement entry */
typedef struct {
    uint32_t id;
    uint8_t levels[PIECE_MAX_CH][2];
    int8_t energy;
    uint8_t swing, solo;
} mix_state_t;
static struct { uint32_t magic; mix_state_t p[N_MIX_STATE]; } mix_states;

static void mix_states_load(void)
{
    uint32_t i;
    if (!blob_load(5, &mix_states, sizeof mix_states) && mix_states.magic == MIX_STATE_MAGIC) return;
    mix_states.magic = MIX_STATE_MAGIC;
    for (i = 0; i < N_MIX_STATE; i++) mix_states.p[i].id = UINT32_MAX;
}

static mix_state_t *mix_state_find(uint32_t id)
{
    uint32_t i;
    if (id == UINT32_MAX) return 0;
    for (i = 0; i < N_MIX_STATE; i++) if (mix_states.p[i].id == id) return &mix_states.p[i];
    return 0;
}
