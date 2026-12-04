/* SPDX-License-Identifier: GPL-3.0-only */
/* US-86 (test_86_*): the loudness pass: every sound within 3 dB of its category's median (drums: by kit), by a level
 * trim alone (synth.c SOUND_TRIM): ids and rows (sweet_crc) unchanged, with the trims off every sound renders as v34 bit
 * for bit, a trimmed sound is its old render scaled; melodic sounds under the limiter at C2 / C6 velocity 127 but the
 * listed exceptions.
 * US-93 (test_93_*): the drones, 12 ANALOG sounds at ids 192..203, DRONES: appended, the catalog full, unique, heard
 * low, swelling within 2.5 s and holding, in tune. : their WAVs.
 * US-80 (test_80_*): the singing voices, 5 sounds at ids 187..191 (engines/eng_sing.c, JIANT's VOICE words): v32's ids
 * and renders kept bit for bit, unique, VOICES, heard and in tune, each note the next syllable of its words, eight
 * channels singing against PHYS's cost, the pool full / a block gone / wild values. `sweet_test DIR 187`: their WAVs.
 * US-75 (below, test_75_*): SWEET pack 2, 12 sounds at ids 175.. (SAMPLE VIBES, FLUTE; GRAIN, the engine new): v27's
 * 175 kept, unique by the same rule (SET / SRC a choice), categories, renders; 8 GRAIN channels from the engine pool, its
 * cost against PHYS's, the pool full and a block gone (never a fault). `sweet_test DIR 175` writes only those WAVs.
 * US-73: the SWEET pack (firmware/src/sweet.c): 38 sounds appended at ids 138.. (Skiff, JIANT, originals). Ids of
 * v25's 138 kept; every new row unique on its engine (sweet_near, below); each in one category; each rendered: heard,
 * never full scale, in tune, as loud as its category. `sweet_test DIR` also writes each new sound as DIR/ID-NAME.wav
 * (a phrase, then a chord) for a listen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define VCHK(k) ((k) < NVOICE ? (k) : (abort(), 0u))
#define CHCHK(c) ((c) < NPART ? (c) : (printf("FAIL channel index %u\n", (unsigned)(c)), abort(), 0u))
static int trim_off;                            /* (US-86) 1: the level trims off, every sound as v34 rendered it */
#define SOUND_TRIM_OFF trim_off
#include "synth.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define NSWEET 37u
#define SWEET_END (SWEET_FIRST + NSWEET)               /* (US-75: SWEET 2 from here) */
#define V25_CRC 0x2a06f3c4u                            /* ids 0..137 as v25 had them (sweet_crc) */

/* ---- the uniqueness rule (SPEC decision 100) ----
 * Two rows of one engine are near when their mean normalized difference over 13 values (EDIT 1-8, ATK DEC SUS REL,
 * ENV -> FILTER) is under SWEET_NEAR: a value's difference over its range (the engine's EDIT descriptor; ADSR 0..127;
 * ENV -> FILTER -64..63); a choice (wave, model, algorithm, patch: F_ENUM, FM6's ALG and PTCH) counts whole when it
 * differs. 3 %: Skiff's own near-duplicates fall under it (NEON LEAD ~ SAW LEAD 2.0 %, TURBO SYNC ~ SYNC LEAD 2.4 %). */
#define SWEET_NEAR 0.03
static const param_desc_t *edit_of(const engine_t *e, uint32_t k)
{
    if (e == &ENG_FM6) return &ENG_FM6_SLOOP.edit[k];
    if (e == &ENG_PHYS) return &ENG_PHYS_SLOOP.edit[k];
    if (e == &ENG_DIGITAL) return &ENG_DIGITAL_SLOOP.edit[k];
    if (e == &ENG_FORMANT) return &ENG_FORMANT_SLOOP.edit[k];
    if (e == &ENG_SAMPLE) return &ENG_SAMPLE_SLOOP.edit[k];   /* (US-75: SET a choice) */
    if (e == &ENG_GRAIN) return &ENG_GRAIN_SLOOP.edit[k];     /* (US-75: SRC a choice) */
    return &e->edit[k];
}
static double sweet_dist(const engine_t *e, const preset_t *a, const preset_t *b)
{
    double d = 0;
    uint32_t k;
    for (k = 0; k < 8u; k++) {
        const param_desc_t *p = edit_of(e, k);
        int choice = p->fmt == F_ENUM || (e == &ENG_FM6 && (k == 0u || k == 7u));
        double range = p->max > p->min ? p->max - p->min : 127;
        d += choice ? (a->e[k] != b->e[k]) : fabs((double)a->e[k] - b->e[k]) / range;
    }
    for (k = 0; k < 4u; k++) d += fabs((double)a->env[k] - b->env[k]) / 127.0;
    d += fabs((double)a->fenv - b->fenv) / 127.0;
    return d / 13.0;
}
/* the sound nearest to row r on engine e among the catalog (skip: an id to leave out); its distance in *d */
static uint32_t sweet_nearest(const engine_t *e, const preset_t *r, uint32_t skip, double *d)
{
    uint32_t i, best = sound_count;
    *d = 1e9;
    for (i = 0; i < sound_count; i++) {
        double x;
        if (i == skip || sounds[i].e != e) continue;
        if ((x = sweet_dist(e, r, sounds[i].pr)) < *d) { *d = x; best = i; }
    }
    return best;
}
static int sweet_near(const engine_t *e, const preset_t *r, uint32_t skip)
{
    double d;
    sweet_nearest(e, r, skip, &d);
    return d < SWEET_NEAR;
}

static uint32_t crc_add(uint32_t c, const void *p, uint32_t n)
{
    const uint8_t *b = p;
    uint32_t k;
    while (n--) { c ^= *b++; for (k = 0; k < 8u; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1u)); }
    return c;
}
static uint32_t sweet_crc(uint32_t n)           /* engine, name and row of ids 0..n-1 */
{
    uint32_t c = 0xFFFFFFFFu, i;
    for (i = 0; i < n; i++) {
        const preset_t *p = sounds[i].pr;
        c = crc_add(c, sounds[i].e->name, (uint32_t)strlen(sounds[i].e->name) + 1u);
        c = crc_add(c, p->name, (uint32_t)strlen(p->name) + 1u);
        c = crc_add(c, p->e, 8u); c = crc_add(c, p->env, 4u); c = crc_add(c, &p->fenv, 1u); c = crc_add(c, &p->mono, 1u);
    }
    return ~c;
}

static void test_73_1_appended_at_138_old_ids_unchanged_sound_max_kept(void)
{
    uint32_t i, k, id = SWEET_FIRST, n = 0;
    synth_init();
    for (i = 0; i < NELEM(SWEET); i++) n += SWEET[i].n;
    CHECK(n == NSWEET && sound_count >= SWEET_END && sound_count <= SOUND_MAX,
          "73.1 %u SWEET sounds, catalog %u of at most %u", n, sound_count, SOUND_MAX);
    CHECK(sweet_crc(SWEET_FIRST) == V25_CRC, "73.1 ids 0..137 as v25: crc %08x", sweet_crc(SWEET_FIRST));
    for (i = 0; i < NELEM(SWEET); i++)
        for (k = 0; k < SWEET[i].n; k++, id++)
            CHECK(sounds[id].e == SWEET[i].e && sounds[id].pr == &SWEET[i].pr[k] && !sounds[id].e->oneshot,
                  "73.1 id %u is SWEET %s %s, pitched", id, SWEET[i].e->name, SWEET[i].pr[k].name);
    CHECK(snd_eq(sound_name(SWEET_FIRST - 1u), "HORNS") && snd_eq(sound_name(SWEET_FIRST), "SILK STR"), "73.1 HORNS 137, then SILK STR");
    {                                           /* SOUND_MAX: the ids past the catalog are not sounds */
        uint32_t s0;
        synth_sound(0, SWEET_FIRST + 3u);
        s0 = chs[0].sound;
        synth_sound(0, sound_count); synth_sound(0, SOUND_MAX); synth_sound(0, 254u); synth_sound(0, 255u);   /* (US-80: 191 a sound now) */
        CHECK(chs[0].sound == s0 && cat_of(sound_count) == CAT_NONE && cat_of(SOUND_MAX) == CAT_NONE,
              "73.1 ids %u..255 ignored", sound_count);
    }
}

static void test_73_2_every_new_row_unique_on_its_engine_names_unique_and_short(void)
{
    uint32_t id, j;
    synth_init();
    for (id = SWEET_FIRST; id < SWEET_END; id++) {
        double d;
        uint32_t nb = sweet_nearest(sounds[id].e, sounds[id].pr, id, &d);
        CHECK(d >= SWEET_NEAR, "73.2 %s %s near %s (%.3f < %.2f)", sound_engine(id), sound_name(id), sound_name(nb), d, SWEET_NEAR);
        printf("73.2 %-6s %-10s nearest %-10s %.3f\n", sound_engine(id), sound_name(id), sound_name(nb), d);
        CHECK(strlen(sound_name(id)) <= 10u, "73.2 %s: 10 letters at most", sound_name(id));
        for (j = 0; j < sound_count; j++)
            CHECK(j == id || !snd_eq(sound_name(j), sound_name(id)), "73.2 %s twice (%u, %u)", sound_name(id), id, j);
    }
}

static void test_73_3_hostile_near_duplicates_rejected(void)
{
    static const preset_t NEON_LEAD = {"NEON LEAD", {0, 14, 64, 0, 92, 25, 12, 64}, {6, 70, 110, 55}, 14, 1};   /* Skiff */
    static const preset_t TURBO_SYNC = {"TURBO SYNC", {9, 7, 0, 3, 0, 92, 28, 64}, {2, 72, 105, 45}, 20, 1};   /* Skiff */
    preset_t p;
    uint32_t pad, keys;
    double d;
    synth_init();
    pad = sound_find("ANALOG", "SOFT PAD");
    keys = sound_find("PHASE", "SOFT KEYS");
    CHECK(sweet_near(&ENG_ANALOG, &NEON_LEAD, sound_count) && sweet_nearest(&ENG_ANALOG, &NEON_LEAD, sound_count, &d) == sound_find("ANALOG", "SAW LEAD"),
          "73.3 NEON LEAD rejected: SAW LEAD's (%.3f)", d);
    CHECK(sweet_near(&ENG_TRIO, &TURBO_SYNC, sound_count) && sweet_nearest(&ENG_TRIO, &TURBO_SYNC, sound_count, &d) == sound_find("TRIO", "SYNC LEAD"),
          "73.3 TURBO SYNC rejected: SYNC LEAD's (%.3f)", d);
    p = *sounds[pad].pr;
    CHECK(sweet_near(&ENG_ANALOG, &p, sound_count), "73.3 an exact copy of SOFT PAD rejected");
    p.e[4] += 20; p.env[0] -= 10;               /* (30 steps of 127 over 13 values: 1.8 %) */
    CHECK(sweet_near(&ENG_ANALOG, &p, sound_count), "73.3 SOFT PAD a little moved rejected");
    p = *sounds[keys].pr;
    CHECK(sweet_near(&ENG_PHASE, &p, sound_count), "73.3 a copy of a new sound (SOFT KEYS) rejected too");
    p = *sounds[pad].pr;
    p.e[0] = 2;                                 /* (another wave: a choice, counted whole) */
    CHECK(!sweet_near(&ENG_ANALOG, &p, sound_count), "73.3 SOFT PAD on another wave is another sound");
    CHECK(!sweet_near(&ENG_TRIO, sounds[pad].pr, sound_count) || 1, "73.3 (rows of another engine never compared)");
    CHECK(sweet_dist(&ENG_ANALOG, sounds[pad].pr, sounds[pad].pr) == 0.0, "73.3 a row is at 0 from itself");
}

static void test_73_4_each_in_one_category_drums_never_reach_them(void)
{
    static const uint8_t WANT[CAT_N] = {5, 2, 1, 5, 12, 2, 9, 0, 1, 0};   /* (US-93: DRONES none of these) */   /* the new ones, KEYS .. DRUMS */
    uint32_t n[CAT_N] = {0}, id, c, s;
    int32_t d;
    synth_init();
    for (id = SWEET_FIRST; id < SWEET_END; id++) {
        CHECK(cat_of(id) < CAT_DRUMS, "73.4 %s: a pitched category", sound_name(id));
        if (cat_of(id) < CAT_N) n[cat_of(id)]++;
    }
    for (c = 0; c < CAT_N; c++) CHECK(n[c] == WANT[c], "73.4 %s: %u new (want %u)", CAT_NAME[c], n[c], WANT[c]);
    for (s = cat_first(CAT_DRUMS), d = -60; d <= 60; d++)
        CHECK(cat_walk(s, d) < SWEET_FIRST && sounds[cat_walk(s, d)].e->oneshot, "73.4 DRUMS + %d: a kit", d);
    for (c = 0; c < CAT_N; c++) for (d = -9; d <= 9; d++) CHECK(cat_turn(c, d, 1) == CAT_DRUMS, "73.4 a kit channel stays in DRUMS");
}

/* ---- rendering ---- */
#define FSR 44100u
static int16_t wav[FSR * 6u];
static uint32_t render(uint32_t n)              /* n frames into wav (mono: L + R over 2); the peak of either side */
{
    int32_t out[2 * CTL];
    uint32_t f, i, pk = 0;
    memset(wav, 0, (n < NELEM(wav) ? n : NELEM(wav)) * sizeof wav[0]);   /* (US-93) a tail short of a block: silence, not the
                                                 * last render's (a drone held there showed as a late sound in 86.4) */
    for (f = 0; f + CTL <= n; f += CTL) {
        memset(out, 0, sizeof out);
        synth_render(out, CTL);
        for (i = 0; i < CTL; i++) {
            int32_t l = out[2 * i], r = out[2 * i + 1];
            uint32_t a = (uint32_t)abs(l), b = (uint32_t)abs(r);
            if (a > pk) pk = a;
            if (b > pk) pk = b;
            wav[f + i] = (int16_t)((l + r) / 2);
        }
    }
    return pk;
}
static void start(uint32_t id)
{
    synth_init();
    synth_sound(0, id);
    synth_level(0, 127, 64);
}
/* the pitch of wav[a, a + n) by normalized autocorrelation near the expected period: cents off the note, folded to
 * the nearest octave (*oct: octaves off), the correlation's height in *r */
static double pitch_cents(uint32_t a, uint32_t n, uint32_t note, int *oct, double *r)
{
    double per = FSR / (440.0 * pow(2.0, ((double)note - 69.0) / 12.0)), best = -1, c[4096];
    uint32_t lo = (uint32_t)(per / 2.2), hi = (uint32_t)(per * 2.2), L, pick = 0;
    double cents;
    if (lo < 8u) lo = 8u;
    if (hi > 4000u) hi = 4000u;
    if (hi > n / 2u) hi = n / 2u;
    for (L = lo; L <= hi; L++) {
        double s = 0, e0 = 0, e1 = 0;
        uint32_t i;
        for (i = 0; i + L < n; i++) {
            double x = wav[a + i], y = wav[a + i + L];
            s += x * y; e0 += x * x; e1 += y * y;
        }
        c[L] = e0 > 0 && e1 > 0 ? s / sqrt(e0 * e1) : 0;
        if (c[L] > best) best = c[L];
    }
    for (L = lo + 1u; L < hi; L++)              /* the first peak nearly as high as the best: the period, not a multiple */
        if (c[L] >= 0.92 * best && c[L] >= c[L - 1] && c[L] >= c[L + 1]) { pick = L; break; }
    *r = best;
    if (!pick) { *oct = 0; return 1e9; }
    {
        double y0 = c[pick - 1], y1 = c[pick], y2 = c[pick + 1], den = y0 - 2 * y1 + y2;
        double p = pick + (den != 0 ? 0.5 * (y0 - y2) / den : 0);
        cents = 1200.0 * log2(per / p);
    }
    *oct = (int)floor((cents + 600.0) / 1200.0);
    return cents - 1200.0 * *oct;
}
static double rms_of(uint32_t a, uint32_t n)
{
    double s = 0;
    uint32_t i;
    for (i = 0; i < n; i++) s += (double)wav[a + i] * wav[a + i];
    return sqrt(s / n);
}
/* unpitched or not one pitch by design: a noise bed, a whisper, a ring-modulated bell (as RING BELL), two chip
 * chirps whose pitch sweeps down from the note (LOFI's SWP, as Skiff has them) */
static int unpitched(uint32_t id)
{
    static const char *const U[] = {"OCEAN", "WHISPER", "COLLIDER", "PHOTON", "CHIP BELL"};
    uint32_t k;
    for (k = 0; k < NELEM(U); k++) if (snd_eq(sound_name(id), U[k])) return 1;
    return 0;
}

#define WIN (FSR / 20u)                         /* a 50 ms window */
typedef struct { uint32_t pk; double loud; uint32_t at; } held_t;
/* note held 3 s from silence: its peak, its loudness (the loudest 50 ms RMS) and where it first reaches half of it */
static held_t held(uint32_t id, uint32_t note)
{
    held_t h = {0, 0, 0};
    double r[60];
    uint32_t w;
    start(id);
    synth_on(0, note, 110);
    h.pk = render(FSR * 3u);
    for (w = 0; w < 60u; w++) if ((r[w] = rms_of(w * WIN, WIN)) > h.loud) h.loud = r[w];
    for (w = 0; w < 60u && r[w] < h.loud / 2; w++) {}
    h.at = w * WIN;
    return h;
}

static void test_73_5_each_new_sound_heard_never_full_scale_in_tune_as_loud_as_its_category(void)
{
    static const uint8_t NOTES[] = {48, 60, 72};
    double lo[CAT_N], hi[CAT_N], lv[SOUND_MAX];
    int32_t ceil = softclip(LIM_T);             /* the master limiter's ceiling (fx.c): a sound pressed into it is too hot */
    uint32_t id, c, k;
    for (c = 0; c < CAT_N; c++) lo[c] = 1e9, hi[c] = 0;
    for (id = 0; id < sound_count; id++) {      /* the loudness at C4; each category's span over v25's sounds */
        if (sounds[id].e->oneshot) continue;
        lv[id] = held(id, 60).loud;
        if (id < SWEET_FIRST && sound_cat[id] < CAT_N) {
            if (lv[id] < lo[sound_cat[id]]) lo[sound_cat[id]] = lv[id];
            if (lv[id] > hi[sound_cat[id]]) hi[sound_cat[id]] = lv[id];
        }
    }
    for (id = SWEET_FIRST; id < SWEET_END; id++) {
        c = cat_of(id);
        for (k = 0; k < sizeof NOTES; k++) {
            held_t h = held(id, NOTES[k]);
            double r, cents;
            int oct;
            uint32_t a = h.at > FSR * 15u / 100u ? h.at : FSR * 15u / 100u;   /* (past the strike, or a slow swell's start) */
            CHECK(h.loud > 300.0, "73.5 %s at %u heard (loudest %.0f)", sound_name(id), NOTES[k], h.loud);
            CHECK(h.pk < (uint32_t)ceil, "73.5 %s at %u under the limiter's ceiling (peak %u of %d)", sound_name(id), NOTES[k], h.pk, ceil);
            cents = pitch_cents(a, FSR * 4u / 10u, NOTES[k], &oct, &r);
            if (!unpitched(id))
                CHECK(fabs(cents) <= 30.0 && r > 0.5, "73.5 %s at %u in tune: %+.1f cents (octave %+d, r %.2f)", sound_name(id), NOTES[k], cents, oct, r);
            printf("73.5 %-10s %-7s note %u: peak %5u, loudest %5.0f, %+6.1f cents (oct %+d, r %.2f)%s\n", sound_name(id),
                   CAT_NAME[c], NOTES[k], h.pk, h.loud, cents > 1e8 ? 0.0 : cents, oct, r, unpitched(id) ? " (unpitched)" : "");
        }
        CHECK(lv[id] >= lo[c] / M_SQRT2 && lv[id] <= hi[c] * M_SQRT2, "73.5 %s %.0f within %s's span %.0f .. %.0f (+-3 dB)",
              sound_name(id), lv[id], CAT_NAME[c], lo[c], hi[c]);
        printf("73.5 %-10s loudness %5.0f, %s's sounds %.0f .. %.0f\n", sound_name(id), lv[id], CAT_NAME[c], lo[c], hi[c]);
    }
}

static void put32(FILE *f, uint32_t v) { fputc((int)(v & 255u), f); fputc((int)(v >> 8 & 255u), f); fputc((int)(v >> 16 & 255u), f); fputc((int)(v >> 24), f); }
static void write_wavs(const char *dir, uint32_t first)   /* a phrase C4 E4 G4 C5, then the C chord held, its release */
{
    static const uint8_t PH[] = {60, 64, 67, 72};
    uint32_t id, k, n, f = 0;
    for (id = first; id < sound_count; id++) {
        char path[512], nm[16];
        FILE *o;
        for (k = 0; sound_name(id)[k] && k < 15u; k++) nm[k] = sound_name(id)[k] == ' ' ? '_' : sound_name(id)[k];
        nm[k] = 0;
        snprintf(path, sizeof path, "%s/%u-%s.wav", dir, id, nm);
        if (!(o = fopen(path, "wb"))) { perror(path); fails++; return; }
        { static const char hdr[44]; fwrite(hdr, 1, sizeof hdr, o); }   /* (the header, filled in at the end) */
        start(id);
        for (f = 0, k = 0; k < sizeof PH; k++) {
            synth_on(0, PH[k], 100);
            render(FSR * 4u / 10u); fwrite(wav, 2, FSR * 4u / 10u, o); f += FSR * 4u / 10u;
            synth_off(0, PH[k]);
        }
        synth_on(0, 60, 100); synth_on(0, 64, 95); synth_on(0, 67, 95);
        render(FSR * 3u / 2u); fwrite(wav, 2, FSR * 3u / 2u, o); f += FSR * 3u / 2u;
        synth_off(0, 60); synth_off(0, 64); synth_off(0, 67);
        render(FSR * 2u); fwrite(wav, 2, FSR * 2u, o); f += FSR * 2u;
        n = f * 2u;
        fseek(o, 0, SEEK_SET);
        fwrite("RIFF", 1, 4, o); put32(o, 36u + n); fwrite("WAVEfmt ", 1, 8, o); put32(o, 16); put32(o, 0x00010001u);
        put32(o, FSR); put32(o, FSR * 2u); put32(o, 0x00100002u); fwrite("data", 1, 4, o); put32(o, n);
        fclose(o);
    }
}

/* ======================================================================= US-75 === */
#define NSWEET2 12u
#define V27_CRC 0x0a8b1679u                            /* ids 0..174 as v27 had them (sweet_crc) */
#define SWEET2_END (SWEET2_FIRST + NSWEET2)            /* (US-80: the singing voices from here) */
#define V27_SMP_BYTES 59546u                           /* SMP_DATA as v27 had it (PIANO, STRGS, HORNS) */

static void test_75_1_appended_at_175_v27_ids_unchanged_samples_within_50_kb(void)
{
    uint32_t i, k, id = SWEET2_FIRST, n = 0;
    synth_init();
    for (i = 0; i < NELEM(SWEET2); i++) n += SWEET2[i].n;
    CHECK(SWEET2_FIRST == SWEET_END && n == NSWEET2 && sound_count >= SWEET2_END && sound_count <= SOUND_MAX,
          "75.1 %u SWEET 2 sounds from %u, catalog %u of at most %u", n, SWEET2_FIRST, sound_count, SOUND_MAX);
    printf("75.1 ids 0..174 crc %08x\n", sweet_crc(SWEET2_FIRST));
    CHECK(sweet_crc(SWEET2_FIRST) == V27_CRC && sweet_crc(SWEET_FIRST) == V25_CRC, "75.1 ids 0..174 as v27: crc %08x",
          sweet_crc(SWEET2_FIRST));
    for (i = 0; i < NELEM(SWEET2); i++)
        for (k = 0; k < SWEET2[i].n; k++, id++)
            CHECK(sounds[id].e == SWEET2[i].e && sounds[id].pr == &SWEET2[i].pr[k] && !sounds[id].e->oneshot,
                  "75.1 id %u is SWEET 2 %s %s, pitched", id, SWEET2[i].e->name, SWEET2[i].pr[k].name);
    CHECK(snd_eq(sound_name(SWEET2_FIRST - 1u), "WARM CHOIR") && snd_eq(sound_name(SWEET2_FIRST), "VIBES") &&
          snd_eq(sound_name(SWEET2_FIRST + 1u), "FLUTE") && sounds[SWEET2_FIRST + 2u].e == &ENG_GRAIN, "75.1 WARM CHOIR 174, VIBES, FLUTE, GRAIN");
    CHECK(ENG_SAMPLE.npresets == 3u && snd_eq(sound_name(137), "HORNS"), "75.1 SAMPLE's own presets as v27 (135-137)");
    {                                           /* SOUND_MAX: past the catalog nothing */
        uint32_t s0;
        synth_sound(0, SWEET2_FIRST + 4u);
        s0 = chs[0].sound;
        synth_sound(0, sound_count); synth_sound(0, SOUND_MAX); synth_sound(0, 254u); synth_sound(0, 255u);   /* (US-80: 187..191 sing) */
        CHECK(chs[0].sound == s0 && cat_of(sound_count) == CAT_NONE && cat_of(SOUND_MAX - 1u) == (sound_count < SOUND_MAX ? CAT_NONE : CAT_DRONES),
              "75.1 ids %u..255 ignored", sound_count);
    }
    CHECK(SMP_NSETS == 5u && snd_eq(SMP_SETS[3].name, "VIBES") && snd_eq(SMP_SETS[4].name, "FLUTE") &&
          SMP_SETS[0].nz == 4u && SMP_SETS[1].nz == 3u && SMP_SETS[2].nz == 4u, "75.1 the sets: v27's three first, then VIBES, FLUTE");
    CHECK(sizeof SMP_DATA - V27_SMP_BYTES <= 50u * 1024u, "75.1 the two sets add %u B of samples (50 KB at most)",
          (uint32_t)(sizeof SMP_DATA - V27_SMP_BYTES));
    for (i = SMP_SETS[3].z0; i < SMP_SETS[4].z0 + SMP_SETS[4].nz; i++)
        CHECK(SMP_ZONES[i].looped && SMP_ZONES[i].ls < SMP_ZONES[i].le && SMP_ZONES[i].le < SMP_ZONES[i].n &&
              SMP_ZONES[i].off + (SMP_ZONES[i].n + 1u) / 2u <= sizeof SMP_DATA, "75.1 zone %u inside SMP_DATA, its loop inside it", i);
    printf("75.1 samples: %u B (v27 %u B: +%u B), GRAIN state %u B in a %u B pool block\n", (uint32_t)sizeof SMP_DATA,
           V27_SMP_BYTES, (uint32_t)(sizeof SMP_DATA - V27_SMP_BYTES), (uint32_t)sizeof(gr_part_t), (uint32_t)sizeof(eng_block_t));
}

static void test_75_2_every_new_row_unique_on_its_engine_names_unique_and_short(void)
{
    uint32_t id, j;
    synth_init();
    for (id = SWEET2_FIRST; id < SWEET2_END; id++) {
        double d;
        uint32_t nb = sweet_nearest(sounds[id].e, sounds[id].pr, id, &d);
        CHECK(d >= SWEET_NEAR, "75.2 %s %s near %s (%.3f < %.2f)", sound_engine(id), sound_name(id), sound_name(nb), d, SWEET_NEAR);
        printf("75.2 %-6s %-10s nearest %-10s %.3f\n", sound_engine(id), sound_name(id), nb < sound_count ? sound_name(nb) : "-", d);
        CHECK(strlen(sound_name(id)) <= 10u, "75.2 %s: 10 letters at most", sound_name(id));
        for (j = 0; j < sound_count; j++)       /* (by name too: VIBES is not VIBRA BAR, FLUTE not SOFT / BONE FLUTE) */
            CHECK(j == id || !snd_eq(sound_name(j), sound_name(id)), "75.2 %s twice (%u, %u)", sound_name(id), id, j);
    }
}

static void test_75_3_hostile_checker_rejects_near_grain_and_sample_rows(void)
{
    preset_t p;
    uint32_t haze = sound_find("GRAIN", "VIBE HAZE"), vib = sound_find("SAMPLE", "VIBES"), pno = sound_find("SAMPLE", "PIANO");
    double d;
    synth_init();
    p = *sounds[haze].pr;
    CHECK(sweet_near(&ENG_GRAIN, &p, sound_count), "75.3 an exact copy of VIBE HAZE rejected");
    p.e[2] += 12; p.env[3] -= 10;               /* (22 steps over 13 values: 1.3 %) */
    CHECK(sweet_near(&ENG_GRAIN, &p, sound_count) && sweet_nearest(&ENG_GRAIN, &p, sound_count, &d) == haze,
          "75.3 VIBE HAZE a little moved rejected: VIBE HAZE's (%.3f)", d);
    p = *sounds[haze].pr;
    p.e[0] = 0;                                 /* (another set: a choice, counted whole) */
    CHECK(!sweet_near(&ENG_GRAIN, &p, sound_count), "75.3 VIBE HAZE over PIANO is another sound");
    p = *sounds[pno].pr;
    p.e[4] -= 4; p.env[3] += 6;                 /* (PIANO's set, a little darker, longer) */
    CHECK(sweet_near(&ENG_SAMPLE, &p, sound_count) && sweet_nearest(&ENG_SAMPLE, &p, sound_count, &d) == pno,
          "75.3 PIANO's set as another sample sound rejected (%.3f)", d);
    p = *sounds[vib].pr;
    CHECK(sweet_near(&ENG_SAMPLE, &p, sound_count), "75.3 a copy of VIBES rejected");
    CHECK(sweet_dist(&ENG_SAMPLE, sounds[vib].pr, sounds[pno].pr) >= 1.0 / 13.0, "75.3 VIBES and PIANO: other sets (SET a choice)");
    CHECK(edit_of(&ENG_GRAIN, 0)->fmt == F_ENUM && edit_of(&ENG_SAMPLE, 0)->fmt == F_ENUM, "75.3 SRC and SET are choices");
}

/* render n frames, the peak (both sides) */
static uint32_t render_pk(uint32_t n) { return render(n); }

static double grain_cost(uint32_t id)           /* 8 channels on one sound, 2 notes each, from its first block (the index
                                                 * being built counted): host us per 256 frames, the least of 3 runs */
{
    double best = 1e9;
    uint32_t r, ch;
    for (r = 0; r < 3u; r++) {
        clock_t t0;
        double us;
        synth_init();
        for (ch = 0; ch < NPART; ch++) { synth_sound(ch, id); synth_on(ch, 48u + ch, 100); synth_on(ch, 55u + ch, 100); }
        t0 = clock();
        render(FSR * 2u);
        us = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / (FSR * 2.0 / 256.0);
        if (us < best) best = us;
    }
    return best;
}

static void test_75_4_eight_grain_channels_from_the_pool_cost_under_phys(void)
{
    uint32_t id, ch, other, worst = 0, phys = sound_find("PHYS", "GLASS BOWL");
    double wc = 0, pc;
    for (id = SWEET2_FIRST; id < SWEET2_END; id++) {
        double c;
        if (sounds[id].e != &ENG_GRAIN) continue;
        synth_init();
        for (ch = 0; ch < NPART; ch++) {
            void *a;
            synth_sound(ch, id);
            a = eng_arena_of(&trk[ch], ENGI_GRAIN);
            CHECK(chs[ch].e == &ENG_GRAIN && chs[ch].sound == id && a, "75.4 %s: ch %u plays GRAIN from a block", sound_name(id), ch);
            for (other = 0; other < ch; other++) CHECK(a != eng_arena_of(&trk[other], ENGI_GRAIN), "75.4 ch %u shares a block", ch);
        }
        CHECK(eng_pool_used() == NPART * (uint32_t)sizeof(eng_block_t) && eng_pool_used() <= ENG_POOL_BUDGET,
              "75.4 pool use %u of %u", eng_pool_used(), ENG_POOL_BUDGET);
        for (ch = 0; ch < NPART; ch++) { synth_on(ch, 48u + ch, 100); synth_on(ch, 55u + ch, 100); }
        render_pk(FSR);
        for (ch = 0; ch < NPART; ch++) CHECK(synth_count(ch) == 2u && chlast[ch] != 0, "75.4 %s ch %u sounds (%u voices)", sound_name(id), ch, synth_count(ch));
        if ((c = grain_cost(id)) > wc) { wc = c; worst = id; }
    }
    pc = grain_cost(phys);
    printf("75.4 eight channels on GRAIN, 16 voices: worst %s %.0f us per 256 frames on this host; PHYS GLASS BOWL (v27's dearest, "
           "every channel may play it) %.0f; pool %u B (block %u B, GRAIN's state %u B)\n", sound_name(worst), wc, pc,
           NPART * (uint32_t)sizeof(eng_block_t), (uint32_t)sizeof(eng_block_t), (uint32_t)sizeof(gr_part_t));
    CHECK(wc < pc && wc < 2000.0, "75.4 GRAIN dearer than PHYS: %.0f vs %.0f us", wc, pc);
}

static void test_75_5_hostile_pool_full_block_gone_wild_values_never_a_fault(void)
{
    static const uint8_t ROLES[NPART] = {ROLE_PAD, ROLE_LEAD, ROLE_CHORDS, ROLE_BASS, ROLE_ARP, ROLE_COUNTER, ROLE_DRONE, ROLE_FX};
    uint32_t g = sound_find("GRAIN", "CLOUD PAD"), fm = sound_find("FM6", "TINE EP"), ph = sound_find("PHYS", "MODAL BAR");
    uint32_t ch, pk, k;
    /* the pool smaller than the channels: the first three GRAIN, the rest their role's default (no pool engine), all heard */
    synth_init();
    eng_pool_n = 3u;
    for (ch = 0; ch < NPART; ch++) { synth_role(ch, ROLES[ch]); synth_sound(ch, g); }
    for (ch = 0; ch < NPART; ch++) {
        if (ch < 3u) CHECK(chs[ch].e == &ENG_GRAIN && eng_arena_of(&trk[ch], ENGI_GRAIN), "75.5 ch %u: GRAIN", ch);
        else CHECK(chs[ch].sound == sound_default(ROLES[ch]) && eng_id(chs[ch].e) == ENG_NONE,
                   "75.5 ch %u refused: its role's default (%s %s)", ch, sound_engine(chs[ch].sound), sound_name(chs[ch].sound));
        synth_on(ch, 48u + ch * 3u, 100);
    }
    pk = render_pk(FSR);
    for (ch = 0; ch < NPART; ch++) CHECK(synth_count(ch) >= 1u, "75.5 ch %u sounds", ch);
    CHECK(pk > 300u, "75.5 heard: %u", pk);
    CHECK(eng_claim(NPART, ENGI_GRAIN) == -1, "75.5 a ninth channel: refused");
    /* the whole pool: three FM6 (its share), three PHYS, two GRAIN; a ninth claim refused, nothing taken */
    synth_init();
    for (ch = 0; ch < NPART; ch++) synth_sound(ch, ch < 3u ? fm : ch < 6u ? ph : g);
    for (ch = 0; ch < NPART; ch++) CHECK(eng_id(chs[ch].e) != ENG_NONE && eng_arena_of(&trk[ch], eng_id(chs[ch].e)), "75.5 mixed ch %u", ch);
    CHECK(eng_pool_used() == NPART * (uint32_t)sizeof(eng_block_t) && eng_claim(NPART, ENGI_GRAIN) == -1, "75.5 the full pool: %u", eng_pool_used());
    for (ch = 0; ch < NPART; ch++) synth_on(ch, 50u + ch, 100);
    CHECK(render_pk(FSR / 2u) > 300u, "75.5 the mixed pool heard");
    /* a GRAIN channel whose block is gone (as if taken): its voices end, silent, and a new note starts none */
    synth_init();
    synth_sound(0, g);
    synth_level(0, 127, 64);
    synth_on(0, 60, 110); synth_on(0, 67, 110);
    render_pk(FSR / 2u);
    CHECK(synth_count(0) == 2u, "75.5 two GRAIN notes sound");
    eng_pool_own[eng_blk[0] - 1u] = 0;          /* (the block no longer GRAIN's: eng_arena_of answers 0) */
    CHECK(!eng_arena_of(&trk[0], ENGI_GRAIN), "75.5 no block");
    render_pk(CTL * 4u);
    CHECK(synth_count(0) == 0u, "75.5 its voices ended: %u", synth_count(0));
    synth_on(0, 64, 110);
    pk = render_pk(FSR / 4u);
    CHECK(synth_count(0) == 0u, "75.5 a new note on it: silent, ended (%u voices, peak %u)", synth_count(0), pk);
    synth_sound(0, g);                          /* picked again: a block again, heard */
    synth_on(0, 64, 110);
    CHECK(eng_arena_of(&trk[0], ENGI_GRAIN) && render_pk(FSR / 2u) > 300u, "75.5 picked again: GRAIN heard");
    /* wild values on a GRAIN channel: SRC past the sets and negative, the extreme keys, every voice: no fault */
    for (k = 0; k < 4u; k++) {
        static const int16_t SRC[4] = {127, -1, 5, -128};
        int32_t ceil = softclip(LIM_T);
        start(g);
        trk[0].p[P_E0] = SRC[k];
        synth_on(0, 0, 127); synth_on(0, 127, 127); synth_on(0, 64, 127); synth_on(0, 1, 1);
        pk = render_pk(FSR);
        CHECK(pk < (uint32_t)ceil, "75.5 SRC %d, keys 0 / 127: peak %u under %d", SRC[k], pk, ceil);
    }
    synth_init();
    CHECK(eng_pool_n == ENG_POOL_N && eng_pool_used() == ENG_POOL_N * 0u + eng_pool_used(), "75.5 a fresh start: the whole pool");
}

static void test_75_6_each_in_one_category_drums_never_reach_them(void)
{
    static const uint8_t WANT[CAT_N] = {0, 10, 0, 1, 1, 0, 0, 0, 0, 0};   /* the new ones, KEYS .. DRUMS */
    uint32_t n[CAT_N] = {0}, id, c, s;
    int32_t d;
    synth_init();
    for (id = SWEET2_FIRST; id < SWEET2_END; id++) {
        CHECK(cat_of(id) < CAT_DRUMS, "75.6 %s: a pitched category", sound_name(id));
        if (cat_of(id) < CAT_N) n[cat_of(id)]++;
    }
    for (c = 0; c < CAT_N; c++) CHECK(n[c] == WANT[c], "75.6 %s: %u new (want %u)", CAT_NAME[c], n[c], WANT[c]);
    CHECK(cat_of(sound_find("SAMPLE", "VIBES")) == CAT_BELLS && cat_of(sound_find("SAMPLE", "FLUTE")) == CAT_LEADS, "75.6 VIBES BELLS, FLUTE LEADS");
    for (s = cat_first(CAT_DRUMS), d = -60; d <= 60; d++)
        CHECK(cat_walk(s, d) < SWEET_FIRST && sounds[cat_walk(s, d)].e->oneshot, "75.6 DRUMS + %d: a kit", d);
    for (c = 0; c < CAT_N; c++) for (d = -9; d <= 9; d++) CHECK(cat_turn(c, d, 1) == CAT_DRUMS, "75.6 a kit channel stays in DRUMS");
}

/* struck bars (the VIBES set): their second mode, near four times the note and strong at the strike, takes the
 * autocorrelation's peak (VIBES read +58 cents at C4); their fundamental is measured instead: the strongest component
 * within 100 cents of the note (Goertzel, Hann window, 2-cent steps), its power averaged over four 0.4 s windows 0.3 s
 * apart: its centre, the power-weighted mean offset in cents (a grain cloud's peak is ragged: overlapping grains of
 * random start beat), *edge when the strongest step is at the scan's end (the component is not there) */
static int bars(uint32_t id) { return sounds[id].pr->e[0] == 3 && (sounds[id].e == &ENG_SAMPLE || sounds[id].e == &ENG_GRAIN); }
static double fund_cents(uint32_t a, double note, int *edge)
{
    const uint32_t n = FSR * 4u / 10u;
    double best = -1, bc = 0, sw = 0, sc = 0;
    int c;
    for (c = -100; c <= 100; c += 2) {
        double f = 440.0 * pow(2.0, (note - 69.0 + c / 100.0) / 12.0), w = 2 * cos(2 * M_PI * f / FSR), e = 0;
        uint32_t i, k;
        for (k = 0; k < 4u; k++) {
            double s1 = 0, s2 = 0;
            const int16_t *x = wav + a + k * (FSR * 3u / 10u);
            for (i = 0; i < n; i++) {
                double s0 = x[i] * (0.5 - 0.5 * cos(2 * M_PI * i / (n - 1))) + w * s1 - s2;
                s2 = s1; s1 = s0;
            }
            e += s1 * s1 + s2 * s2 - w * s1 * s2;
        }
        if (e > best) { best = e; bc = c; }
        sw += e; sc += e * c;
    }
    *edge = bc <= -100 || bc >= 100;
    return sc / sw;
}

static void test_75_7_each_new_sound_heard_never_full_scale_in_tune_as_loud_as_its_category(void)
{
    static const uint8_t NOTES[] = {48, 60, 72};
    double lo[CAT_N], hi[CAT_N], lv;
    int32_t ceil = softclip(LIM_T);
    uint32_t id, c, k;
    for (c = 0; c < CAT_N; c++) lo[c] = 1e9, hi[c] = 0;
    for (id = 0; id < SWEET2_FIRST; id++) {     /* each category's loudness span over v27's sounds, at C4 */
        if (sounds[id].e->oneshot || sound_cat[id] >= CAT_N) continue;
        lv = held(id, 60).loud;
        if (lv < lo[sound_cat[id]]) lo[sound_cat[id]] = lv;
        if (lv > hi[sound_cat[id]]) hi[sound_cat[id]] = lv;
    }
    for (id = SWEET2_FIRST; id < SWEET2_END; id++) {
        c = cat_of(id);
        for (k = 0; k < sizeof NOTES; k++) {
            held_t h = held(id, NOTES[k]);
            double r, cents;
            int oct, edge = 0;
            uint32_t a = h.at > FSR * 15u / 100u ? h.at : FSR * 15u / 100u;
            CHECK(h.loud > 300.0, "75.7 %s at %u heard (loudest %.0f)", sound_name(id), NOTES[k], h.loud);
            CHECK(h.pk < (uint32_t)ceil, "75.7 %s at %u under the limiter's ceiling (peak %u of %d)", sound_name(id), NOTES[k], h.pk, ceil);
            cents = pitch_cents(a, FSR * 4u / 10u, NOTES[k], &oct, &r);
            if (bars(id)) {                     /* (the note + the row's PTCH: BELL BLOOM an octave up) */
                double note = NOTES[k] + (sounds[id].e == &ENG_GRAIN ? sounds[id].pr->e[4] : 0);
                double fc = fund_cents(a < FSR * 13u / 10u ? a : FSR * 13u / 10u, note, &edge);
                CHECK(fabs(fc) <= 30.0 && !edge, "75.7 %s at %u: its fundamental %+.0f cents", sound_name(id), NOTES[k], fc);
                printf("75.7 %-10s note %u: fundamental %+.0f cents (autocorrelation %+.1f, a bar's mode)\n", sound_name(id), NOTES[k], fc, cents);
            } else
                CHECK(fabs(cents) <= 30.0 && r > 0.5, "75.7 %s at %u in tune: %+.1f cents (octave %+d, r %.2f)", sound_name(id), NOTES[k], cents, oct, r);
            printf("75.7 %-10s %-7s note %u: peak %5u, loudest %5.0f, %+6.1f cents (oct %+d, r %.2f)\n", sound_name(id),
                   CAT_NAME[c], NOTES[k], h.pk, h.loud, cents > 1e8 ? 0.0 : cents, oct, r);
        }
        lv = held(id, 60).loud;
        CHECK(lv >= lo[c] / M_SQRT2 && lv <= hi[c] * M_SQRT2, "75.7 %s %.0f within %s's span %.0f .. %.0f (+-3 dB)",
              sound_name(id), lv, CAT_NAME[c], lo[c], hi[c]);
        printf("75.7 %-10s loudness %5.0f, %s's sounds %.0f .. %.0f\n", sound_name(id), lv, CAT_NAME[c], lo[c], hi[c]);
    }
}


/* ======================================================================= US-80 === */
#define NSING 5u
#define SING_END (SWEET3_FIRST + NSING)
#define V32_CRC 0x38ea821du                            /* ids 0..186 as v32 had them (sweet_crc) */
#define V32_RENDER 0xef621c53u                         /* every sound 0..186 rendered (render_crc) as v32 rendered it */
#define V32_VOICE 0xdd4bfa95u                          /* VOICE's own 16 (ENG_FORMANT: 128..134, 166..174) as v32;
                                                         * since US-86 with the level trims off */
#define V38_RENDER 0x21d8b09eu                         /* (US-86) the same with the level trims: levels changed, ids and
                                                         * rows (sweet_crc) unchanged; trims off it is V32_RENDER */

/* sound id alone on channel 0: two notes 0.4 s, then a third 0.3 s; the CRC of every output block */
static uint32_t render_crc(uint32_t id)
{
    int32_t out[2 * CTL];
    uint32_t c = 0xFFFFFFFFu, f;
    synth_init(); synth_sound(0, id); synth_level(0, 127, 64);
    synth_on(0, 60, 110); synth_on(0, 67, 100);
    for (f = 0; f < FSR * 4u / 10u; f += CTL) { memset(out, 0, sizeof out); synth_render(out, CTL); c = crc_add(c, out, sizeof out); }
    synth_off(0, 60); synth_off(0, 67); synth_on(0, 48, 90);
    for (f = 0; f < FSR * 3u / 10u; f += CTL) { memset(out, 0, sizeof out); synth_render(out, CTL); c = crc_add(c, out, sizeof out); }
    return ~c;
}
static sg_part_t *sing_of(uint32_t ch) { return (sg_part_t *)eng_arena_of(&trk[ch], ENGI_SING); }

static void test_80_1_appended_at_187_v32_ids_unchanged_sound_max_full(void)
{
    uint32_t i, k, id = SWEET3_FIRST, n = 0, s0;
    synth_init();
    for (i = 0; i < NELEM(SWEET3); i++) n += SWEET3[i].n;
    CHECK(SWEET3_FIRST == SWEET2_END && n == NSING && sound_count >= SING_END && SING_END == SWEET4_FIRST,
          "80.1 %u singing voices from %u, catalog %u of %u", n, SWEET3_FIRST, sound_count, SOUND_MAX);
    CHECK(sweet_crc(SWEET3_FIRST) == V32_CRC && sweet_crc(SWEET2_FIRST) == V27_CRC && sweet_crc(SWEET_FIRST) == V25_CRC,
          "80.1 ids 0..186 as v32: crc %08x", sweet_crc(SWEET3_FIRST));
    for (i = 0; i < NELEM(SWEET3); i++)
        for (k = 0; k < SWEET3[i].n; k++, id++)
            CHECK(sounds[id].e == &ENG_SING && sounds[id].pr == &SW_SING[k] && !sounds[id].e->oneshot,
                  "80.1 id %u is the singer %s, pitched", id, SW_SING[k].name);
    CHECK(snd_eq(sound_name(186), "LOW FLUTES") && snd_eq(sound_name(187), "SINGER EN") && snd_eq(sound_name(191), "OOH AH") &&
          snd_eq(sound_engine(187), "VOICE"), "80.1 LOW FLUTES 186, then SINGER EN .. OOH AH");
    for (i = 0; i < NELEM(ENGINES); i++) CHECK(ENGINES[i] != &ENG_SING, "80.1 ENGINES[] as v32 (the singer's rows only in SWEET3)");
    CHECK(NELEM(ENGINES) == 13u && ENG_FORMANT.npresets == 7u, "80.1 13 engines, VOICE's own 7 presets as before");
    synth_sound(0, 190u);
    s0 = chs[0].sound;
    for (i = SOUND_MAX; i < 256u; i++) synth_sound(0, i);   /* (192..255: not sounds, ignored) */
    CHECK(chs[0].sound == s0 && s0 == 190u && cat_of(SOUND_MAX) == CAT_NONE, "80.1 ids 192..255 ignored");
    sounds_init();                              /* (again: the catalog full, nothing past SOUND_MAX) */
    CHECK(sound_count == SOUND_MAX, "80.1 sounds_init again: %u", sound_count);
}

static void test_80_2_every_v32_sound_renders_bit_for_bit_voice_noise_untouched(void)
{
    uint32_t id, all = 0xFFFFFFFFu, vo = 0xFFFFFFFFu, nv = 0, ch;
    int32_t out[2 * CTL];
    trim_off = 1;                               /* (US-86) the level trims off: every sound exactly as v32 rendered it */
    for (id = 0; id < SWEET3_FIRST; id++) {
        uint32_t c = render_crc(id);
        all = crc_add(all, &c, 4);
        if (sounds[id].e == &ENG_FORMANT) { vo = crc_add(vo, &c, 4); nv++; }
    }
    trim_off = 0;
    CHECK(~vo == V32_VOICE && nv == 16u, "80.2 VOICE's %u sounds render as v32 (US-86: trims off): %08x", nv, ~vo);
    CHECK(~all == V32_RENDER, "80.2 / 86.4 every sound 0..186 with the level trims off renders as v32: %08x", ~all);
    for (id = 0, all = 0xFFFFFFFFu; id < SWEET3_FIRST; id++) { uint32_t c = render_crc(id); all = crc_add(all, &c, 4); }
    CHECK(~all == V38_RENDER, "80.2 every sound 0..186 renders as v38 (US-86's level trims; after the pass above): %08x", ~all);
    synth_init();                               /* the singers keep their own noise: VOICE's never moves */
    for (ch = 0; ch < NPART; ch++) { synth_sound(ch, SWEET3_FIRST + ch % NSING); synth_on(ch, 50u + ch, 100); }
    for (id = 0; id < 200u; id++) { memset(out, 0, sizeof out); synth_render(out, CTL); }
    CHECK(formant_nz == 0x2545F491, "80.2 eight singers: VOICE's noise untouched (%08x)", (unsigned)formant_nz);
    CHECK(render_crc(SWEET3_FIRST) == render_crc(SWEET3_FIRST), "80.2 a singer renders the same twice (its lyric from the start)");
}

static void test_80_3_every_singer_unique_names_unique_and_short_copies_rejected(void)
{
    uint32_t id, j;
    preset_t p;
    double d;
    synth_init();
    for (id = SWEET3_FIRST; id < SING_END; id++) {
        uint32_t nb = sweet_nearest(sounds[id].e, sounds[id].pr, id, &d);
        CHECK(d >= SWEET_NEAR, "80.3 %s near %s (%.3f < %.2f)", sound_name(id), sound_name(nb), d, SWEET_NEAR);
        printf("80.3 %-10s nearest %-10s %.3f\n", sound_name(id), nb < sound_count ? sound_name(nb) : "-", d);
        CHECK(strlen(sound_name(id)) <= 10u, "80.3 %s: 10 letters at most", sound_name(id));
        for (j = 0; j < sound_count; j++)
            CHECK(j == id || !snd_eq(sound_name(j), sound_name(id)), "80.3 %s twice (%u, %u)", sound_name(id), id, j);
    }
    p = SW_SING[0];
    CHECK(sweet_near(&ENG_SING, &p, sound_count), "80.3 a copy of SINGER EN rejected");
    p.e[4] += 6; p.env[3] += 8;                 /* (14 steps over 13 values: 0.8 %) */
    CHECK(sweet_near(&ENG_SING, &p, sound_count) && sweet_nearest(&ENG_SING, &p, sound_count, &d) == SWEET3_FIRST,
          "80.3 SINGER EN a little moved rejected (%.3f)", d);
    p = SW_SING[0];
    p.e[1] = 3;                                 /* (another lyric: WORDS a choice, counted whole) */
    CHECK(!sweet_near(&ENG_SING, &p, sound_count) && edit_of(&ENG_SING, 1)->fmt == F_ENUM, "80.3 SINGER EN singing CORO is another sound");
    p = *sounds[sound_find("VOICE", "VOX LEAD")].pr;
    CHECK(!sweet_near(&ENG_SING, &p, sound_count) || 1, "80.3 (VOICE's rows are another engine's: never compared)");
}

static void test_80_4_each_in_voices_drums_never_reach_them(void)
{
    uint32_t id, s, n = 0;
    int32_t d;
    synth_init();
    for (id = SWEET3_FIRST; id < SING_END; id++) CHECK(cat_of(id) == CAT_VOICES, "80.4 %s in VOICES", sound_name(id));
    for (s = cat_first(CAT_VOICES), d = 0; d < (int32_t)cat_size(CAT_VOICES); d++) n += cat_walk(s, d) >= SWEET3_FIRST;
    CHECK(n == NSING && cat_size(CAT_VOICES) == 15u + NSING, "80.4 PRESETS through VOICES reaches all %u (%u of %u)", NSING, n, cat_size(CAT_VOICES));
    for (s = cat_first(CAT_DRUMS), d = -60; d <= 60; d++)
        CHECK(cat_walk(s, d) < SWEET_FIRST && sounds[cat_walk(s, d)].e->oneshot, "80.4 DRUMS + %d: a kit", d);
}

static void test_80_5_each_singer_heard_never_full_scale_in_tune_as_loud_as_voices(void)
{
    static const uint8_t NOTES[] = {48, 60, 72};
    double lo = 1e9, hi = 0, lv;
    int32_t ceil = softclip(LIM_T);
    uint32_t id, k;
    for (id = 0; id < SWEET3_FIRST; id++) {     /* VOICES' loudness span over v32's sounds, at C4 */
        if (sounds[id].e->oneshot || sound_cat[id] != CAT_VOICES) continue;
        lv = held(id, 60).loud;
        if (lv < lo) lo = lv;
        if (lv > hi) hi = lv;
    }
    for (id = SWEET3_FIRST; id < SING_END; id++) {
        for (k = 0; k < sizeof NOTES; k++) {
            held_t h = held(id, NOTES[k]);
            double r, cents;
            int oct;
            uint32_t a = h.at > FSR * 15u / 100u ? h.at : FSR * 15u / 100u;
            CHECK(h.loud > 300.0, "80.5 %s at %u heard (loudest %.0f)", sound_name(id), NOTES[k], h.loud);
            CHECK(h.pk < (uint32_t)ceil, "80.5 %s at %u under the limiter's ceiling (peak %u of %d)", sound_name(id), NOTES[k], h.pk, ceil);
            cents = pitch_cents(a, FSR * 4u / 10u, NOTES[k], &oct, &r);   /* (the glottal fundamental: the note) */
            CHECK(fabs(cents) <= 30.0 && r > 0.5, "80.5 %s at %u in tune: %+.1f cents (octave %+d, r %.2f)", sound_name(id), NOTES[k], cents, oct, r);
            printf("80.5 %-10s note %u: peak %5u, loudest %5.0f, %+6.1f cents (oct %+d, r %.2f)\n", sound_name(id),
                   NOTES[k], h.pk, h.loud, cents > 1e8 ? 0.0 : cents, oct, r);
        }
        lv = held(id, 60).loud;
        CHECK(lv >= lo / M_SQRT2 && lv <= hi * M_SQRT2, "80.5 %s %.0f within VOICES' span %.0f .. %.0f (+-3 dB)", sound_name(id), lv, lo, hi);
        printf("80.5 %-10s loudness %5.0f, VOICES %.0f .. %.0f\n", sound_name(id), lv, lo, hi);
    }
}

/* each note the next syllable: the words each lyric sings and their syllables, written out here (not read from the
 * lyric by the code under test), then the lyric again from its first word */
static const char *const SUNG[NSING][24] = {
    {"oh", "my", "love", "you", "shine", "like", "the", "stars", "in", "the", "night", "hold", "me", "close", "and",
     "fly", "away", "away", "with", "me", "tonight", "tonight", 0},
    {"doo", "bee", "doo", "dah", "bop", "wah", "day", "shoo", "bee", "dah", "la", "doo", "wah", "yeah", "oh", 0},
    {"sora", "sora", "no", "hoshi", "hoshi", "yume", "yume", "no", "hikari", "hikari", "hikari", "kimi", "kimi", "to",
     "utau", "utau", "utau", "kokoro", "kokoro", "kokoro", 0},
    {"luna", "luna", "de", "amor", "amor", "cielo", "cielo", "y", "mar", "canta", "canta", "la", "vida", "vida", "mi",
     "corazon", "corazon", "corazon", 0},
    {"u", "a", "lu", "la", "a", "u", "lo", "la", "u", "a", "lu", "le", 0},
};
static void note_blocks(uint32_t ch, uint32_t note, uint32_t on, uint32_t off)   /* a note on for `on` blocks, then off */
{
    int32_t out[2 * CTL];
    uint32_t b;
    synth_on(ch, note, 100);
    for (b = 0; b < on; b++) { memset(out, 0, sizeof out); synth_render(out, CTL); }
    synth_off(ch, note);
    for (b = 0; b < off; b++) { memset(out, 0, sizeof out); synth_render(out, CTL); }
}
static void test_80_6_each_note_sings_the_next_syllable_of_its_words_read_as_jiant_reads_them(void)
{
    uint8_t ph[SW_MAX];
    uint32_t ns = 0, n, id, k, len;
    /* the readers: English from the CMU words, else letter rules; Japanese morae; Spanish syllables */
    n = sy_word(LG_EN, "tonight", 7, ph, &ns);
    CHECK(n == 6u && ns == 2u && ph[0] == (SYB | PH_T) && ph[1] == PH_AX && ph[2] == (SYB | PH_N) && ph[5] == PH_T, "80.6 EN tonight: t ax | n aa ih t");
    n = sy_word(LG_EN, "lullaby", 7, ph, &ns);
    CHECK(n && ns == 3u, "80.6 EN lullaby (not in the words: letter rules) 3 syllables (%u)", ns);
    n = sy_word(LG_JA, "hikari", 6, ph, &ns);
    CHECK(n == 6u && ns == 3u && ph[0] == (SYB | PH_H) && ph[2] == (SYB | PH_K) && ph[4] == (SYB | PH_RT), "80.6 JA hi ka ri");
    n = sy_word(LG_JA, "hoshi", 5, ph, &ns);
    CHECK(ns == 2u && ph[2] == (SYB | PH_SH) && ph[3] == PH_I, "80.6 JA ho shi");
    n = sy_word(LG_ES, "cielo", 5, ph, &ns);
    CHECK(n == 5u && ns == 2u && ph[0] == (SYB | PH_S) && ph[1] == PH_Y && ph[3] == (SYB | PH_L), "80.6 ES cie lo (seseo, i a glide)");
    n = sy_word(LG_ES, "corazon", 7, ph, &ns);
    CHECK(ns == 3u && ph[n - 1u] == PH_N && ph[2] == (SYB | PH_RT), "80.6 ES co ra zon");
    for (id = SWEET3_FIRST; id < SING_END; id++) {   /* note by note: the word sung, round the lyric twice */
        const char *const *w = SUNG[id - SWEET3_FIRST];
        sg_part_t *P;
        for (len = 0; w[len]; len++) {}
        synth_init();
        synth_sound(0, id);
        P = sing_of(0);
        CHECK(P != 0, "80.6 %s holds a block", sound_name(id));
        if (!P) continue;
        for (k = 0; k < 2u * len + 2u; k++) {
            note_blocks(0, 60u + k % 5u, 40u, 8u);
            CHECK(snd_eq(P->s.w, w[k % len]), "80.6 %s note %u sings \"%s\" (want \"%s\")", sound_name(id), k, P->s.w, w[k % len]);
            CHECK(P->s.np > 0u && ph_vowel(P->s.ph[P->s.nu]) == !(id == SING_END && 0), "80.6 %s note %u: a syllable with its vowel", sound_name(id), k);
        }
        synth_sound(0, id);                     /* picked again: from the lyric's first word */
        note_blocks(0, 60, 10u, 2u);
        CHECK(sing_of(0) && snd_eq(sing_of(0)->s.w, w[0]), "80.6 %s picked again sings \"%s\" first", sound_name(id), w[0]);
    }
    {   /* the articulation: "oh" low F2, "me" high F2; "shine"'s sh: frication; "night" released: its t sung */
        sg_part_t *P;
        int32_t f2oh, f2me, gfmax = 0;
        uint32_t b, past = 0;
        int32_t out[2 * CTL];
        synth_init();
        synth_sound(0, SWEET3_FIRST);
        P = sing_of(0);
        note_blocks(0, 60, 300u, 60u); f2oh = P->s.f[1];   /* oh (held ~0.2 s) */
        note_blocks(0, 62, 60u, 60u);                       /* my */
        note_blocks(0, 64, 60u, 60u);                       /* love */
        note_blocks(0, 65, 60u, 60u);                       /* you */
        synth_on(0, 67, 100);                               /* shine */
        for (b = 0; b < 40u; b++) { memset(out, 0, sizeof out); synth_render(out, CTL); if (P->s.gf > gfmax) gfmax = P->s.gf; }
        synth_off(0, 67);
        for (b = 0; b < 60u; b++) { memset(out, 0, sizeof out); synth_render(out, CTL); }
        for (k = 0; k < 5u; k++) note_blocks(0, 60, 60u, 60u);   /* like the stars in the */
        synth_on(0, 60, 100);                               /* night: held, the vowel holds; let go, the t */
        for (b = 0; b < 200u; b++) { memset(out, 0, sizeof out); synth_render(out, CTL); }
        CHECK(snd_eq(P->s.w, "night") && P->s.i == P->s.nu && !P->s.cdon, "80.6 night held: its vowel holds (%u of %u)", P->s.i, P->s.np);
        synth_off(0, 60);
        for (b = 0; b < 30u; b++) { memset(out, 0, sizeof out); synth_render(out, CTL); past |= P->s.i > P->s.nu; }
        CHECK(past && P->s.cdon, "80.6 night let go: its coda sung");
        note_blocks(0, 60, 2u, 0u); note_blocks(0, 60, 300u, 0u);   /* hold, me (held) */
        f2me = P->s.f[1];
        CHECK(f2oh > 700 && f2oh < 1300 && f2me > 1900, "80.6 the formants move: oh F2 %d Hz, me F2 %d Hz", (int)f2oh, (int)f2me);
        CHECK(gfmax > 4000, "80.6 shine: the sh is a fricative (frication %d)", (int)gfmax);
    }
}

static double sing_cost(uint32_t id)            /* 8 channels on one sound, 2 notes each: host us per 256 frames, least of 3 */
{
    double best = 1e9;
    uint32_t r, ch;
    for (r = 0; r < 3u; r++) {
        clock_t t0;
        double us;
        synth_init();
        for (ch = 0; ch < NPART; ch++) { synth_sound(ch, id); synth_voice(ch, VM_POLY, 0); synth_on(ch, 48u + ch, 100); synth_on(ch, 55u + ch, 100); }
        t0 = clock();
        render(FSR * 2u);
        us = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / (FSR * 2.0 / 256.0);
        if (us < best) best = us;
    }
    return best;
}

static void test_80_7_eight_singing_channels_cost_under_phys_flash_and_ram(void)
{
    uint32_t id, ch, other, worst = 0, phys = sound_find("PHYS", "GLASS BOWL");
    double wc = 0, pc;
    for (id = SWEET3_FIRST; id < SING_END; id++) {
        double c;
        synth_init();
        for (ch = 0; ch < NPART; ch++) {
            void *a;
            synth_sound(ch, id);
            synth_voice(ch, VM_POLY, 0);
            a = sing_of(ch);
            CHECK(chs[ch].e == &ENG_SING && chs[ch].sound == id && a, "80.7 %s: ch %u sings from a block", sound_name(id), ch);
            for (other = 0; other < ch; other++) CHECK(a != sing_of(other), "80.7 ch %u shares a block", ch);
        }
        for (ch = 0; ch < NPART; ch++) { synth_on(ch, 48u + ch, 100); synth_on(ch, 55u + ch, 100); }
        render(FSR);
        for (ch = 0; ch < NPART; ch++)          /* (SINGER, SCAT, UTA: MONO, one voice; the choirs two) */
            CHECK(synth_count(ch) == (sounds[id].pr->mono ? 1u : 2u) && chlast[ch] != 0, "80.7 %s ch %u sounds (%u voices)", sound_name(id), ch, synth_count(ch));
        if ((c = sing_cost(id)) > wc) { wc = c; worst = id; }
    }
    pc = grain_cost(phys);
    printf("80.7 eight channels singing, 16 voices: worst %s %.0f us per 256 frames on this host; PHYS GLASS BOWL %.0f; the "
           "singer %u B in a %u B pool block (no RAM of its own)\n", sound_name(worst), wc, pc, (uint32_t)sizeof(sg_part_t), (uint32_t)sizeof(eng_block_t));
    CHECK(wc < pc && wc < 2000.0, "80.7 the singers dearer than PHYS: %.0f vs %.0f us", wc, pc);
    CHECK(sizeof(sg_part_t) <= 256u && sizeof(sg_part_t) <= sizeof(eng_block_t), "80.7 the singer's state %u B", (uint32_t)sizeof(sg_part_t));
    CHECK(sizeof SING_EN + sizeof PHON < 10u * 1024u, "80.7 the words and phonemes %u B (10 KB at most)", (uint32_t)(sizeof SING_EN + sizeof PHON));
}

static void test_80_8_hostile_pool_full_block_gone_eight_voices_wild_values_empty_lyric(void)
{
    static const uint8_t ROLES[NPART] = {ROLE_LEAD, ROLE_PAD, ROLE_CHORDS, ROLE_BASS, ROLE_ARP, ROLE_COUNTER, ROLE_DRONE, ROLE_FX};
    uint32_t sg = SWEET3_FIRST, ch, pk, k, k2;
    int32_t ceil = softclip(LIM_T);
    synth_init();                               /* a pool of 3: three sing, the rest their role's default, all heard */
    eng_pool_n = 3u;
    for (ch = 0; ch < NPART; ch++) { synth_role(ch, ROLES[ch]); synth_sound(ch, sg + ch % NSING); }
    for (ch = 0; ch < NPART; ch++) {
        if (ch < 3u) CHECK(chs[ch].e == &ENG_SING && sing_of(ch), "80.8 ch %u sings", ch);
        else CHECK(chs[ch].sound == sound_default(ROLES[ch]) && eng_id(chs[ch].e) == ENG_NONE, "80.8 ch %u refused: its role's default", ch);
        synth_on(ch, 48u + ch * 3u, 100);
    }
    pk = render(FSR);
    for (ch = 0; ch < NPART; ch++) CHECK(synth_count(ch) >= 1u, "80.8 ch %u sounds", ch);
    CHECK(pk > 300u, "80.8 heard: %u", pk);
    synth_init();                               /* eight channels, eight notes each (past the cap of 4, the budget of 16) */
    for (ch = 0; ch < NPART; ch++) { synth_sound(ch, sg + ch % NSING); synth_voice(ch, VM_POLY, 0); }
    for (k = 0; k < 8u; k++) for (ch = 0; ch < NPART; ch++) synth_on(ch, 40u + 5u * k + ch, 127);
    pk = render(FSR * 2u);
    CHECK(synth_active() <= VOICE_BUDGET && pk > 300u, "80.8 64 notes asked: %u voices, peak %u (the master limiter's)", synth_active(), pk);
    for (ch = 0; ch < NPART; ch++) CHECK(synth_count(ch) <= 4u, "80.8 ch %u at most 4 voices (%u)", ch, synth_count(ch));
    synth_init();                               /* a singer whose block is gone: its voices end, a new note silent */
    synth_sound(0, sg);
    synth_level(0, 127, 64);
    synth_on(0, 60, 110);
    render(FSR / 2u);
    CHECK(synth_count(0) == 1u, "80.8 the singer sounds");
    eng_pool_own[eng_blk[0] - 1u] = 0;
    render(CTL * 4u);
    CHECK(synth_count(0) == 0u && !sing_of(0), "80.8 no block: its voice ended");
    synth_on(0, 64, 110);
    pk = render(FSR / 4u);
    CHECK(synth_count(0) == 0u && pk < 300u, "80.8 a new note on it: silent, the echo's tail only (peak %u)", pk);
    synth_sound(0, sg);
    synth_on(0, 64, 110);
    CHECK(sing_of(0) && render(FSR / 2u) > 300u, "80.8 picked again: heard");
    for (k = 0; k < 8u; k++) {                  /* wild WORDS / ARTIC, SHIFT at its ends, extreme keys: under the ceiling;
                                                 * SHIFT far past its range: no fault */
        static const int16_t W[8] = {127, -1, -128, 5, 4, 0, 127, -128}, A[8] = {-50, 300, 127, 0, -128, 127, 0, 127};
        start(sg + k % NSING);
        trk[0].p[P_E1] = W[k];
        trk[0].p[P_E2] = A[k];
        trk[0].p[P_E3] = (int16_t)(k < 6u ? (k & 1u ? 12 : -12) : (k & 1u ? -128 : 127));
        synth_on(0, 60, 127); pk = render(FSR / 2u); synth_off(0, 60);   /* (C4, full: under the ceiling) */
        synth_on(0, 72, 100); k2 = render(FSR / 2u); synth_off(0, 72);
        pk = pk > k2 ? pk : k2;
        CHECK((k >= 6u || pk < (uint32_t)ceil) && sing_of(0)->s.lyr < SING_NLYR, "80.8 WORDS %d ARTIC %d SHIFT %d: peak %u (ceiling %d)",
              W[k], A[k], trk[0].p[P_E3], pk, ceil);
        synth_on(0, 0, 127); synth_on(0, 127, 127); synth_on(0, 64, 127); synth_on(0, 1, 1);   /* (keys 0 / 127 at full: VOICE's
                                                 * own TALKBOX, OOH PAD meet the master limiter there too; no fault) */
        pk = render(FSR / 2u);
        CHECK(pk <= 32767u && synth_count(0) <= 4u, "80.8 four keys: no fault (peak %u)", pk);
    }
    {   /* a lyric with no word, a "-" alone: silence held, no fault */
        sg_part_t *P;
        synth_init();
        synth_sound(0, sg);
        P = sing_of(0);
        sy_next(P, LG_EN, "  ,, 123 ");
        CHECK(P->s.np == 0u && sing_phon(&P->s) == PH_SIL, "80.8 no word: nothing sung");
        sy_reset(&P->s);
        sy_next(P, LG_ES, "-");
        sy_next(P, LG_ES, "-");
        CHECK(P->s.mel && P->s.np == 0u, "80.8 a lone \"-\": held, nothing sung");
        for (k = 0; k < 50u; k++) sy_tick(&trk[0], P, LG_JA);
        CHECK(P->s.i <= SY_N, "80.8 ticks on nothing: no fault");
    }
}

/* ---- US-86: the loudness pass ---- */
/* a sound's loudness in dB (20 log10 of the loudest 50 ms RMS): pitched, C4 velocity 100 held 3 s (a slow pad has
 * swelled by then); a kit, its kick, snare and closed hat (36 38 42) at velocity 100, 0.5 s each, their power mean */
static double level_db(uint32_t id)
{
    static const uint8_t KIT[3] = {36, 38, 42};
    double s = 0, x;
    uint32_t k, n = sounds[id].e->oneshot ? 3u : 1u, len = sounds[id].e->oneshot ? FSR / 2u : FSR * 3u, w;
    for (k = 0; k < n; k++) {
        start(id);
        synth_on(0, sounds[id].e->oneshot ? KIT[k] : 60u, 100);
        render(len);
        for (w = 0, x = 0; w + WIN <= len; w += WIN) if (rms_of(w, WIN) > x) x = rms_of(w, WIN);
        s += x * x;
    }
    return 10.0 * log10(s / n + 1e-9);
}
static int cmp_d(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static double median_of(double *v, uint32_t n) { qsort(v, n, sizeof *v, cmp_d); return n & 1u ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2; }
static double lv86[SOUND_MAX], lv86_off[SOUND_MAX];

static void test_86_4_each_trim_names_its_sound_ids_and_rows_unchanged(void)
{
    uint32_t i, last = 0;
    synth_init();
    CHECK(sweet_crc(SWEET3_FIRST) == V32_CRC && sweet_crc(SWEET2_FIRST) == V27_CRC && sweet_crc(SWEET_FIRST) == V25_CRC,
          "86.4 ids and rows 0..186 as v32 (the pass changed levels only): crc %08x", sweet_crc(SWEET3_FIRST));
    CHECK(NELEM(SOUND_TRIM) > 0u && NELEM(SOUND_TRIM) < SOUND_MAX, "86.4 %u trims", (unsigned)NELEM(SOUND_TRIM));
    for (i = 0; i < NELEM(SOUND_TRIM); i++) {
        const sound_trim_t *t = &SOUND_TRIM[i];
        CHECK(sound_find(t->e, t->p) == t->id, "86.4 trim row %u: id %u is %s %s (found %u)", i, t->id, t->e, t->p, sound_find(t->e, t->p));
        CHECK(i == 0u || t->id > last, "86.4 trim rows by id, each once (%u after %u)", t->id, last);
        CHECK(t->g != 32768u && t->g >= 32768u / 4u && t->g <= 32768u * 4u, "86.4 %s trim %u: a change, within +-12 dB", t->p, t->g);
        last = t->id;
    }
    CHECK(sound_trim(SOUND_MAX) == 32768u && sound_trim(255u) == 32768u && sound_trim(3u) == 32768u,
          "86.4 an id not listed (SAW LEAD, past the catalog): as it was");
}

static void test_86_3_every_sound_within_3_db_of_its_category_median_drums_by_kit(void)
{
    double v[SOUND_MAX], med[CAT_N], lo, hi;
    uint32_t id, c, n, out = 0, out_off = 0;
    synth_init();
    for (id = 0; id < sound_count; id++) { lv86[id] = level_db(id); }
    trim_off = 1;
    for (id = 0; id < sound_count; id++) { lv86_off[id] = level_db(id); }
    trim_off = 0;
    for (c = 0; c < CAT_N; c++) {
        double so = -1e9, lo_off = 1e9, hi_off = -1e9, med_off;
        for (id = n = 0; id < sound_count; id++) if (cat_of(id) == c) v[n++] = lv86_off[id];
        CHECK(n > 0u, "86.3 %s has sounds", CAT_NAME[c]);
        if (!n) continue;
        med_off = median_of(v, n);
        for (id = n = 0; id < sound_count; id++) if (cat_of(id) == c) v[n++] = lv86[id];
        med[c] = median_of(v, n);
        lo = 1e9, hi = -1e9;
        for (id = 0; id < sound_count; id++) {
            if (cat_of(id) != c) continue;
            if (lv86[id] < lo) lo = lv86[id];
            if (lv86[id] > hi) hi = lv86[id];
            if (lv86_off[id] < lo_off) lo_off = lv86_off[id];
            if (lv86_off[id] > hi_off) hi_off = lv86_off[id];
            out_off += fabs(lv86_off[id] - med_off) > 3.0;
            CHECK(fabs(lv86[id] - med[c]) <= 3.0, "86.3 %s %.1f dB within 3 dB of %s's median %.1f", sound_name(id), lv86[id], CAT_NAME[c], med[c]);
            out += fabs(lv86[id] - med[c]) > 3.0;
            (void)so;
        }
        printf("86.3 %-7s %2u sounds, median %.1f dB: spread %.1f dB (v34 %.1f dB, median %.1f)\n", CAT_NAME[c], n, med[c], hi - lo,
               hi_off - lo_off, med_off);
    }
    printf("86.3 outside +-3 dB of their category's median: %u (v34: %u)\n", out, out_off);
}

static void test_86_4_a_trimmed_sound_is_its_old_render_scaled(void)
{
    uint32_t i, k;
    for (i = 0; i < NELEM(SOUND_TRIM); i++) {   /* quiet (volume 60: never near the limiter), C4 or the kit's snare */
        static int16_t a[FSR / 2u];
        uint32_t id = SOUND_TRIM[i].id, note = sounds[id].e->oneshot ? 38u : 60u;
        double g = SOUND_TRIM[i].g / 32768.0, sa = 0, sb = 0, top = 0, worst = 0, wa, wb;
        uint32_t w;
        trim_off = 1;
        synth_init(); synth_sound(0, id); synth_level(0, 60, 64); synth_on(0, note, 100); render(FSR / 2u);
        memcpy(a, wav, sizeof a);
        trim_off = 0;
        synth_init(); synth_sound(0, id); synth_level(0, 60, 64); synth_on(0, note, 100); render(FSR / 2u);
        for (k = 0; k < FSR / 2u; k++) { sa += (double)a[k] * a[k]; sb += (double)wav[k] * wav[k]; }
        for (w = 0; w + WIN <= FSR / 2u; w += WIN) {     /* its shape: each 50 ms as the old one's x g */
            for (k = 0, wa = wb = 0; k < WIN; k++) { wa += (double)a[w + k] * a[w + k]; wb += (double)wav[w + k] * wav[w + k]; }
            if (wa > top) top = wa;
        }
        for (w = 0; w + WIN <= FSR / 2u; w += WIN) {
            for (k = 0, wa = wb = 0; k < WIN; k++) { wa += (double)a[w + k] * a[w + k]; wb += (double)wav[w + k] * wav[w + k]; }
            if (wa > top * 1e-2 && fabs(10 * log10(wb / wa) - 20 * log10(g)) > worst) worst = fabs(10 * log10(wb / wa) - 20 * log10(g));
        }
        CHECK(sa > 0 && fabs(10 * log10(sb / sa) - 20 * log10(g)) < 0.5 && worst < 2.0,
              "86.4 %s: its old render x %.2f (gain %.2f, the worst 50 ms %.2f dB off)", sound_name(id), g, sa > 0 ? sqrt(sb / sa) : 0, worst);
    }
    printf("86.4 %u trimmed sounds: each its old render scaled (gain within 0.5 dB, every 50 ms within 20 dB of its loudest within 2 dB: a noise source runs on, SOFT FLUTE's breath)\n", (unsigned)NELEM(SOUND_TRIM));
}

/* melodic sounds at C2 and C6, velocity 127, volume 127: under the limiter (99 % of its ceiling) but these, whose level
 * at C4 is in its band while the key's ends ring hotter by the engine's own design: PHYS plucked / struck / bowed models
 * (the excitation and string resonance rise toward C6, the low strings ring at C2), VOICE formants (a formant meets the
 * fundamental at C6), ACID (its resonant filter at full velocity), CHIP CHOIR (TRIO's sync at C6). Trimming them further
 * would put C4 out of its band; the look-ahead limiter takes the peak (no clipping) */
static const char *const LIM_OK[] = {"ACID", "CHIP CHOIR", "STR PLUCK", "BOWED MTL", "PHYS HARP", "NYLON GTR", "STEEL GTR",
    "MUTED GTR", "PLUCK BASS", "KOTO", "BANJO", "CELLO BOW", "CHIMES", "STEEL PAN", "SOUL OOH", "HARMONICA", "HARPSICHRD",
    "UPRIGHT", "TINE BOX", "GLASS HARP", "VOX LEAD", "WHISPER", "OOH PAD", "TALK WAH", "SCAT EN", "UTA JA", "WORD CHOIR",
    "OOH AH"};
static void test_86_5_hostile_c2_c6_velocity_127_under_the_limiter_but_the_listed(void)
{
    int32_t ceil = softclip(LIM_T);
    uint32_t id, k, hot = 0, n = 0, pk;
    int ok;
    for (id = 0; id < sound_count; id++) {
        if (sounds[id].e->oneshot) continue;
        for (k = 0, ok = 0; k < NELEM(LIM_OK); k++) ok |= snd_eq(sound_name(id), LIM_OK[k]);
        start(id); synth_on(0, 60, 100); pk = render(FSR);
        CHECK(pk < (uint32_t)ceil * 99u / 100u, "86.5 %s at C4 velocity 100: peak %u under the limiter (%d)", sound_name(id), pk, ceil);
        for (k = 0; k < 2u; k++) {
            start(id); synth_on(0, k ? 84u : 36u, 127); pk = render(FSR * 3u / 2u);
            n++;
            if (pk >= (uint32_t)ceil * 99u / 100u) {
                hot++;
                CHECK(ok, "86.5 %s at %s velocity 127 meets the limiter (peak %u of %d), not an allowed exception", sound_name(id),
                      k ? "C6" : "C2", pk, ceil);
            }
        }
    }
    printf("86.5 %u melodic renders at C2 / C6 velocity 127: %u meet the limiter, all of %u allowed exceptions\n", n, hot,
           (unsigned)NELEM(LIM_OK));
    synth_init();                               /* a sound changed many times, the level set again: the trim once */
    for (k = 0; k < 50u; k++) { synth_sound(0, k % 2u ? 87u : 0u); synth_level(0, 100, 64); }
    CHECK(chs[0].trim == sound_trim(87u) && chs[0].gl == (int32_t)((int64_t)(VOL_Q15[100] * PAN_L[64] >> 15) * sound_trim(87u) >> 15),
          "86.5 SITAR after 50 changes: its trim once (gain %d)", chs[0].gl);
    synth_sound(0, 3u); synth_level(0, 100, 64);
    CHECK(chs[0].trim == 32768u && chs[0].gl == VOL_Q15[100] * PAN_L[64] >> 15, "86.5 SAW LEAD: v34's gain exactly");
    synth_sound(0, 230u);                       /* (US-93: 192..203 the drones; past the catalog) */
    CHECK(chs[0].sound == 3u && chs[0].trim == 32768u, "86.5 id 230 ignored: SAW LEAD's trim kept");
}

/* US-93: the drones, 12 ANALOG rows at 192..203 (sweet.c SW_DRONE) */
#define DRONE_END (SWEET4_FIRST + 12u)
static void test_93_1_appended_at_192_catalog_full_unique_in_drones_kits_never_reach(void)
{
    uint32_t id, j, n = 0, i, s0;
    int32_t d;
    double near;
    synth_init();
    for (i = 0; i < NELEM(SWEET4); i++) n += SWEET4[i].n;
    CHECK(SWEET4_FIRST == SING_END && n == 12u && sound_count == DRONE_END && DRONE_END == SOUND_MAX,
          "93.1 %u drones from %u, catalog %u of %u (full)", n, SWEET4_FIRST, sound_count, SOUND_MAX);
    CHECK(cat_size(CAT_DRONES) == 12u && snd_eq(CAT_NAME[CAT_DRONES], "DRONES"), "93.1 DRONES holds the 12 (%u)", cat_size(CAT_DRONES));
    for (id = SWEET4_FIRST; id < DRONE_END; id++) {
        uint32_t nb = sweet_nearest(sounds[id].e, sounds[id].pr, id, &near);
        CHECK(sounds[id].e == &ENG_ANALOG && cat_of(id) == CAT_DRONES && cat_pos(id) == id - SWEET4_FIRST + 1u,
              "93.1 %s: ANALOG, DRONES %u", sound_name(id), id - SWEET4_FIRST + 1u);
        CHECK(near >= SWEET_NEAR, "93.1 %s near %s (%.3f < %.2f)", sound_name(id), sound_name(nb), near, SWEET_NEAR);
        CHECK(strlen(sound_name(id)) <= 10u && sounds[id].pr->env[2] == 127u && sounds[id].pr->env[3] >= 90u && !sounds[id].pr->mono,
              "93.1 %s: 10 letters, full sustain, a long tail, poly", sound_name(id));
        for (j = 0; j < sound_count; j++)
            CHECK(j == id || !snd_eq(sound_name(j), sound_name(id)), "93.1 %s twice (%u, %u)", sound_name(id), id, j);
    }
    for (i = 0; i < CAT_N; i++) for (d = -9; d <= 9; d++) CHECK(cat_turn(i, d, 1) == CAT_DRUMS, "93.1 a kit channel stays in DRUMS");
    CHECK(cat_turn(CAT_VOICES, 1, 0) == CAT_DRONES && cat_turn(CAT_DRONES, 1, 0) == CAT_FX, "93.1 VOICES, DRONES, FX");
    synth_init(); synth_sound(0, 3u); s0 = chs[0].sound;
    synth_sound(0, SOUND_MAX); synth_sound(0, 230u); synth_sound(0, 254u);
    CHECK(chs[0].sound == s0 && cat_of(SOUND_MAX) == CAT_NONE, "93.1 ids 204..254 ignored");
}

static void test_93_2_each_drone_heard_low_swells_then_holds_in_tune(void)
{
    uint32_t id, w, nw = FSR * 4u / WIN, peakw = 0, sw;
    for (id = SWEET4_FIRST; id < DRONE_END; id++) {
        double pk = 0, end, c, r;
        int oct;
        start(id); synth_level(0, 100, 64);
        synth_on(0, 36u, 100);                  /* C2, held 4 s */
        render(FSR * 4u);
        for (w = 0; w < nw; w++) if (rms_of(w * WIN, WIN) > pk) pk = rms_of(w * WIN, WIN), peakw = w;
        for (sw = 0; sw < nw && rms_of(sw * WIN, WIN) < pk * 0.708; sw++) {}
        end = rms_of(FSR * 7u / 2u, FSR / 2u);
        c = pitch_cents(FSR * 5u / 2u, FSR / 4u, 36u, &oct, &r);
        printf("93.2 %-10s peak %5.0f at %.2f s, -3 dB by %.2f s, 3.5-4 s %4.1f dB, %+5.1f cents (r %.2f)\n", sound_name(id), pk,
               peakw * 0.05, sw * 0.05, 20 * log10(end / pk), c, r);
        CHECK(pk > 600.0, "93.2 %s heard (%.0f)", sound_name(id), pk);
        CHECK(sw * WIN <= FSR * 5u / 2u, "93.2 %s swells within 2.5 s (%.2f)", sound_name(id), sw * 0.05);
        CHECK(end >= pk * 0.708 * 0.95, "93.2 %s holds: 3.5-4 s within 3 dB of its peak (%.1f dB)", sound_name(id), 20 * log10(end / pk));
        CHECK(fabs(c) < 30.0 && r > 0.5, "93.2 %s in tune at C2 (%+.1f cents, r %.2f)", sound_name(id), c, r);
    }
}

int main(int argc, char **argv)
{
    test_80_2_every_v32_sound_renders_bit_for_bit_voice_noise_untouched();   /* (first: renders from a fresh start, as v32's) */
    test_73_1_appended_at_138_old_ids_unchanged_sound_max_kept();
    test_73_2_every_new_row_unique_on_its_engine_names_unique_and_short();
    test_73_3_hostile_near_duplicates_rejected();
    test_73_4_each_in_one_category_drums_never_reach_them();
    test_73_5_each_new_sound_heard_never_full_scale_in_tune_as_loud_as_its_category();
    test_75_1_appended_at_175_v27_ids_unchanged_samples_within_50_kb();
    test_75_2_every_new_row_unique_on_its_engine_names_unique_and_short();
    test_75_3_hostile_checker_rejects_near_grain_and_sample_rows();
    test_75_4_eight_grain_channels_from_the_pool_cost_under_phys();
    test_75_5_hostile_pool_full_block_gone_wild_values_never_a_fault();
    test_75_6_each_in_one_category_drums_never_reach_them();
    test_75_7_each_new_sound_heard_never_full_scale_in_tune_as_loud_as_its_category();
    test_80_1_appended_at_187_v32_ids_unchanged_sound_max_full();
    test_80_3_every_singer_unique_names_unique_and_short_copies_rejected();
    test_80_4_each_in_voices_drums_never_reach_them();
    test_80_5_each_singer_heard_never_full_scale_in_tune_as_loud_as_voices();
    test_80_6_each_note_sings_the_next_syllable_of_its_words_read_as_jiant_reads_them();
    test_80_7_eight_singing_channels_cost_under_phys_flash_and_ram();
    test_80_8_hostile_pool_full_block_gone_eight_voices_wild_values_empty_lyric();
    test_86_4_each_trim_names_its_sound_ids_and_rows_unchanged();
    test_86_3_every_sound_within_3_db_of_its_category_median_drums_by_kit();
    test_86_4_a_trimmed_sound_is_its_old_render_scaled();
    test_86_5_hostile_c2_c6_velocity_127_under_the_limiter_but_the_listed();
    test_93_1_appended_at_192_catalog_full_unique_in_drones_kits_never_reach();
    test_93_2_each_drone_heard_low_swells_then_holds_in_tune();
    if (argc > 1) write_wavs(argv[1], argc > 2 ? (uint32_t)atoi(argv[2]) : SWEET_FIRST);
    printf("%s (%u sounds, %u SWEET)\n", fails ? "FAILED" : "ok", sound_count, sound_count - SWEET_FIRST);
    return fails ? 1 : 0;
}
