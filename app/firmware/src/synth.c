/* SPDX-License-Identifier: GPL-3.0-only */
/* synth.c: COMPOSER's sound. Eight channels, each a Felucca-Engines part (track_t) with up to NVOICE voices; at
 * most VOICE_BUDGET voices sound at once across all channels (the chip's audio budget), the rest are stolen:
 * first a released voice anywhere, then the oldest voice of the same channel, then the oldest anywhere. A stolen
 * voice fades out over a few blocks (no click). A channel plays POLY, MONO or LEGATO with glide (US-30: SLOOP's voice code;
 * synth_voice: the piece's mode, AUTO = the sound's SLOOP mode + glide); POLY is v8's allocation as it was. (US-60)
 * UNISON stacks UNI_VOICES detuned voices on one note (SLOOP's DETUNE 40); MONO / LEGATO / UNISON pick the held note
 * LAST, LOW or HIGH (SLOOP's PRIO). UNISON's extra voices only take room that is free, released or another UNISON's
 * extra (SLOOP's soft rule): they never cut a held note, and the budget is never passed.
 * Live notes (US-24: the keys in KEYS mode, MIDI IN; synth_live_on / _off)
 * take at most LIVE_VOICES voices; while one sounds the piece keeps to VOICE_BUDGET - LIVE_VOICES and never takes a live
 * voice, nor ends one (synth_off, synth_ch_off: the piece's notes only). Sounds: every preset of the six Felucca engines plus the drum
 * kits (drums.c), then SLOOP's FM6, PHYS, DIGITAL and VOICE presets (sloop_glue.c: appended, so ids 0-39 keep their v4
 * meaning), then (US-73) the SWEET pack's rows of those engines (sweet.c, ids 138 on; US-75 SWEET 2 175 on; US-80 the
 * singing voices, eng_sing.c, 187 on); each
 * text2midi role has a default sound.
 *
 * Interface (synth_*): the audio interrupt calls synth_render(); notes come from the player in the same
 * interrupt. The main loop changes sounds and levels through synth_post() (a single-producer queue the next
 * render applies), never directly. Host tests call the direct functions.
 * Integers only (docs/RULES.md). */
#ifdef FS
#undef FS                                       /* (the host defines it too; same value) */
#endif
#define NVOICE 8
#define NPART 8
#ifndef VOICE_BUDGET
#define VOICE_BUDGET 16
#endif
#include "fe_tables.h"
#include "felucca_engine.h"
#define pitch_frac mrnd                         /* (US-30) SLOOP's glide fraction (voice_t: Felucca's layout kept; mrnd is unused) */
enum { P_ATK, P_REL, P_FTYPE, P_E0, P_E1, P_E2, P_E3, P_E4, P_E5, P_E6, P_E7, P_VOICE, P_ROOT,
       P_GLIDE, P_GLMODE, P_PRIO, P_DETUNE, P_COUNT };   /* (P_VOICE, P_ROOT: SLOOP's, 0: POLY, C; PHYS SYMP's ROOT chord
                                                 * reads it. US-30: P_VOICE (V_POLY..), P_GLIDE, P_GLMODE as SLOOP's; US-60:
                                                 * P_PRIO 0 LAST / 1 LOW / 2 HIGH, P_DETUNE UNISON's spread) */
typedef struct track {
    int16_t p[P_COUNT];
    voice_t v[NVOICE];
    uint8_t eng_req, pold, xf_on, xf;           /* SLOOP's engine of the part and its fade (eng_fm6.c reads them; sloop_glue.c) */
    uint8_t mono_stack[8], nmono, mono_note;    /* (US-30) SLOOP core.h: MONO / LEGATO's held keys, the note sounding */
    uint8_t slide_glide, slide_next;            /* the next note glides (SLOOP's); a SLIDE note sounds: the next one will */
    uint8_t slide_vk, slide_note, slide_arm;    /* (v9, SPEC 54) POLY: the SLIDE note's voice (+1), its note; armed after a
                                                 * block (a chord's other notes, due the same tick, do not take it) */
} track_t;
static track_t trk[NPART];
#include "dsp.c"
#include "eng_analog.c"
#include "eng_phase.c"
#include "eng_lofi.c"
#include "eng_trio.c"
#include "eng_wheel.c"
#include "eng_noise.c"
#include "drums.c"
#include "sloop_glue.c"                        /* SLOOP's FM6, PHYS, DIGITAL, VOICE and the engine pool */

/* (US-35) SLOOP's SAMPLE engine (engines/eng_sample.c: IMA ADPCM sets in felucca_samples.h, which tools/gen_samples.py
 * makes from the CC0 WAVs in assets/samples-cc0): compiled as it is with SLOOP's engine_t layout under another name;
 * COMPOSER's ENG_SAMPLE points at the same functions and presets (written in COMPOSER's preset_t). No pool block: a
 * voice keeps its state in voice_t, the sets are constants in flash. */
#define engine_t sloop_engine_t
#define ENG_SAMPLE ENG_SAMPLE_SLOOP
#include "eng_sample.c"
#undef ENG_SAMPLE
#undef engine_t

/* a held note of a set at sustain 0 (PIANO) ends once its decay has faded out, as a release does (env_tick) */
static int32_t sample_amp(struct track *t, voice_t *v, int32_t adsr)
{
    (void)t;
    if (v->stage == 2u && adsr < 16) { v->active = 0; v->gate = 0; v->stage = 0; v->env = 0; return 0; }
    return adsr;
}

static const engine_t ENG_SAMPLE = {
    .name = "SAMPLE", .page_title = {"SET", "TONE"},
    .presets = SMP_PRESET_TABLE, .npresets = NELEM(SMP_PRESET_TABLE),
    .knob = {P_E0, P_E4, P_ATK, P_REL}, .sampled = 1,
    .note_on = sample_note_on, .render = sample_render, .amp = sample_amp,
};

/* (US-75) SLOOP's GRAIN engine (engines/eng_grain.c: grains over the same sets, decoded on demand from a seek index):
 * compiled as it is with SLOOP's engine_t under another name, as SAMPLE. Its state (12 grains, their reverse windows,
 * the index) is the channel's engine pool block (sloop_glue.c eng_claim: refused when the pool is full; synth_sound
 * then plays the role's default). Its sounds are sweet.c's SW_GRAIN rows (ids 177 on); SLOOP's own GRAIN_PRESETS
 * (SLOOP's set numbers) are not COMPOSER's sounds. */
#define engine_t sloop_engine_t
#define ENG_GRAIN ENG_GRAIN_SLOOP
#include "eng_grain.c"
#undef ENG_GRAIN
#undef engine_t
_Static_assert(sizeof(gr_part_t) <= sizeof(eng_block_t), "GRAIN's state fits a pool block (the pool does not grow)");

static const param_desc_t *grain_desc(const struct track *t, uint32_t k)   /* EDIT k: SLOOP's descriptors */
{
    (void)t;
    return k < 8u ? &ENG_GRAIN_SLOOP.edit[k] : 0;
}
static const engine_t ENG_GRAIN = {
    .name = "GRAIN", .page_title = {"GRAN", "SPRY"},
    .presets = 0, .npresets = 0,                /* (its sounds: sweet.c SW_GRAIN, not in ENGINES[]) */
    .knob = {P_E1, P_E2, P_E3, P_E5}, .poly = GR_POLY,
    .note_on = grain_note_on, .render = grain_render, .desc = grain_desc, .block = grain_block,
    .mem = sizeof(gr_part_t),
};
#include "eng_sing.c"                           /* (US-80) JIANT's singing voices: ENG_SING (its state a pool block) */
_Static_assert(sizeof(sg_part_t) <= sizeof(eng_block_t), "the singer fits a pool block (the pool does not grow)");
#include "synth_tables.h"
#include "piece.h"
#include "sweet.c"                              /* (US-73) the SWEET pack: more presets of these engines, ids from 138;
                                                 * (US-75) SWEET2: VIBES, FLUTE, GRAIN from 175; (US-80) SWEET3: the
                                                 * singing voices from 187 */

/* ---------------------------------------------------------------- the sounds --- */
static const engine_t *const ENGINES[] = {&ENG_KIT, &ENG_ANALOG, &ENG_PHASE, &ENG_TRIO, &ENG_WHEEL, &ENG_LOFI, &ENG_NOISE,
                                          &ENG_DSYN, &ENG_FM6, &ENG_PHYS, &ENG_DIGITAL, &ENG_FORMANT,
                                          &ENG_SAMPLE};   /* (new engines go last: saved sound ids keep their meaning;
                                                 * US-35: PIANO, STRINGS, HORNS are 135-137; US-73: then sweet.c's
                                                 * SWEET[], 138 on; US-75: SWEET2[], 175 on; US-80: SWEET3[], 187 on) */
#define SOUND_MAX 204u                          /* (a piece stores a sound in a byte, 255 = the role's default; US-93: 204) */
typedef struct { const engine_t *e; const preset_t *pr; } sound_t;
static sound_t sounds[SOUND_MAX];
static uint32_t sound_count;

static void sounds_init(void)
{
    uint32_t i, k;
    sloop_presets_init();
    sound_count = 0;
    for (i = 0; i < NELEM(ENGINES); i++)
        for (k = 0; k < ENGINES[i]->npresets && sound_count < SOUND_MAX; k++) {
            sounds[sound_count].e = ENGINES[i];
            sounds[sound_count].pr = &ENGINES[i]->presets[k];
            sound_count++;
        }
    for (i = 0; i < NELEM(SWEET); i++)          /* (US-73) after them all: no older id moves */
        for (k = 0; k < SWEET[i].n && sound_count < SOUND_MAX; k++) {
            sounds[sound_count].e = SWEET[i].e;
            sounds[sound_count].pr = &SWEET[i].pr[k];
            sound_count++;
        }
    for (i = 0; i < NELEM(SWEET2); i++)         /* (US-75) then SWEET pack 2: after them all again */
        for (k = 0; k < SWEET2[i].n && sound_count < SOUND_MAX; k++) {
            sounds[sound_count].e = SWEET2[i].e;
            sounds[sound_count].pr = &SWEET2[i].pr[k];
            sound_count++;
        }
    for (i = 0; i < NELEM(SWEET3); i++)         /* (US-80) then the singing voices */
        for (k = 0; k < SWEET3[i].n && sound_count < SOUND_MAX; k++) {
            sounds[sound_count].e = SWEET3[i].e;
            sounds[sound_count].pr = &SWEET3[i].pr[k];
            sound_count++;
        }
    for (i = 0; i < NELEM(SWEET4); i++)         /* (US-93) then the drones */
        for (k = 0; k < SWEET4[i].n && sound_count < SOUND_MAX; k++) {
            sounds[sound_count].e = SWEET4[i].e;
            sounds[sound_count].pr = &SWEET4[i].pr[k];
            sound_count++;
        }
}

static int snd_eq(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

/* a sound by engine and preset name; sound_count when there is none */
static uint32_t sound_find(const char *engine, const char *preset)
{
    uint32_t i;
    for (i = 0; i < sound_count; i++)
        if (snd_eq(sounds[i].e->name, engine) && snd_eq(sounds[i].pr->name, preset)) return i;
    return sound_count;
}

/* the default sound of a role (piece.h ROLE_*) */
static const char *const ROLE_SOUND[ROLE_COUNT][2] = {
    [ROLE_LEAD] = {"ANALOG", "SAW LEAD"},  [ROLE_COUNTER] = {"TRIO", "SYNC LEAD"}, [ROLE_CHORDS] = {"ANALOG", "SINE KEY"},
    [ROLE_PAD] = {"ANALOG", "SOFT PAD"},    [ROLE_BASS] = {"ANALOG", "SQR BASS"},   [ROLE_DRUMS] = {"KIT", "STD KIT"},
    [ROLE_PERC] = {"KIT", "TIGHT KIT"},     [ROLE_ARP] = {"LOFI", "ARP 8BIT"},      [ROLE_DRONE] = {"ANALOG", "STRINGS"},
    [ROLE_FX] = {"NOISE", "RAIN"},          [ROLE_OTHER] = {"ANALOG", "PLUCK"},
};

static uint32_t sound_default(uint32_t role)
{
    uint32_t s;
    if (role >= ROLE_COUNT) role = ROLE_OTHER;
    s = sound_find(ROLE_SOUND[role][0], ROLE_SOUND[role][1]);
    return s;                                   /* (every default exists: test 4.3) */
}

static const char *sound_name(uint32_t id) { return id < sound_count ? sounds[id].pr->name : "?"; }
static const char *sound_engine(uint32_t id) { return id < sound_count ? sounds[id].e->name : "?"; }

/* ------------------------------------------------------- the sound browser --- */
/* (US-72, decision 99) the sounds by category: PLAYER's ALGORITHM turns the category, PRESETS walks the sounds in it.
 * Every sound is in exactly one, named by engine and preset (ids never move: a piece keeps storing the id); DRUMS is
 * the kits and only they (a drums / perc channel walks DRUMS alone, the rest the eight others). synth_test.c t72_1
 * holds this table to the catalog */
enum { CAT_KEYS, CAT_PADS, CAT_BASS, CAT_LEADS, CAT_BELLS, CAT_STRINGS, CAT_VOICES, CAT_DRONES, CAT_FX, CAT_DRUMS, CAT_N };
#define CAT_NONE 255u
static const char *const CAT_NAME[CAT_N] = {"KEYS", "PADS", "BASS", "LEADS", "BELLS", "STRINGS", "VOICES", "DRONES", "FX",
                                             "DRUMS"};
typedef struct { const char *e, *p; uint8_t c; } sound_cat_t;
static const sound_cat_t SOUND_CAT[] = {
    /* KEYS */
    {"ANALOG", "SINE KEY", CAT_KEYS}, {"PHASE", "ORGAN", CAT_KEYS}, {"WHEEL", "FULL ORGAN", CAT_KEYS},
    {"WHEEL", "JAZZ PERC", CAT_KEYS}, {"WHEEL", "GOSPEL", CAT_KEYS}, {"WHEEL", "ROCK DRIVE", CAT_KEYS},
    {"FM6", "TINE EP", CAT_KEYS}, {"FM6", "DRAWBARS", CAT_KEYS}, {"DIGITAL", "RHODES", CAT_KEYS},
    {"DIGITAL", "DX RHODES", CAT_KEYS}, {"DIGITAL", "WURLI", CAT_KEYS}, {"DIGITAL", "CLAV", CAT_KEYS},
    {"DIGITAL", "M1 PIANO", CAT_KEYS}, {"DIGITAL", "AFRO KEYS", CAT_KEYS}, {"DIGITAL", "FM GRAND", CAT_KEYS},
    {"SAMPLE", "PIANO", CAT_KEYS},
    /* (US-73) SWEET */
    {"PHASE", "SOFT KEYS", CAT_KEYS}, {"WHEEL", "CATHEDRAL", CAT_KEYS}, {"FM6", "VELVET EP", CAT_KEYS},
    {"PHYS", "HARPSICHRD", CAT_KEYS}, {"PHYS", "FELT PNO", CAT_KEYS},
    /* PADS */
    {"ANALOG", "SOFT PAD", CAT_PADS}, {"ANALOG", "PWM STR", CAT_PADS}, {"ANALOG", "WIND", CAT_PADS},
    {"FM6", "SOFT PAD", CAT_PADS}, {"PHYS", "GLASS BOWL", CAT_PADS}, {"DIGITAL", "GLASS PAD", CAT_PADS},
    /* (US-73) SWEET */
    {"ANALOG", "SUNSET PAD", CAT_PADS}, {"PHYS", "GLASS HARP", CAT_PADS},
    /* (US-75) SWEET 2 */
    {"GRAIN", "CLOUD PAD", CAT_PADS}, {"GRAIN", "FROZEN", CAT_PADS}, {"GRAIN", "SHIMMER", CAT_PADS},
    {"GRAIN", "PIANO HAZE", CAT_PADS}, {"GRAIN", "VIBE HAZE", CAT_PADS}, {"GRAIN", "FLUTE DUST", CAT_PADS},
    {"GRAIN", "STR CLOUD", CAT_PADS}, {"GRAIN", "HORN CLOUD", CAT_PADS}, {"GRAIN", "BELL BLOOM", CAT_PADS},
    {"GRAIN", "LOW FLUTES", CAT_PADS},
    /* BASS */
    {"ANALOG", "SQR BASS", CAT_BASS}, {"ANALOG", "ACID", CAT_BASS}, {"ANALOG", "SUB BASS", CAT_BASS},
    {"TRIO", "FAT BASS", CAT_BASS}, {"LOFI", "WAVE BASS", CAT_BASS}, {"FM6", "ROUND BASS", CAT_BASS},
    {"PHYS", "PLUCK BASS", CAT_BASS}, {"DIGITAL", "FM BASS", CAT_BASS}, {"DIGITAL", "BASS GTR", CAT_BASS},
    {"VOICE", "WOW BASS", CAT_BASS},
    /* (US-73) SWEET */
    {"PHYS", "UPRIGHT", CAT_BASS},
    /* LEADS */
    {"ANALOG", "SAW LEAD", CAT_LEADS}, {"ANALOG", "RAVE", CAT_LEADS}, {"ANALOG", "BRASS", CAT_LEADS},
    {"PHASE", "BRASS", CAT_LEADS}, {"PHASE", "RESO", CAT_LEADS}, {"TRIO", "ARP LEAD", CAT_LEADS},
    {"TRIO", "SYNC LEAD", CAT_LEADS}, {"WHEEL", "SOFT FLUTE", CAT_LEADS}, {"LOFI", "PULSE LD", CAT_LEADS},
    {"LOFI", "ARP 8BIT", CAT_LEADS}, {"LOFI", "WAVE LEAD", CAT_LEADS}, {"LOFI", "STEP LEAD", CAT_LEADS},
    {"VOICE", "HARMONICA", CAT_LEADS},
    /* (US-73) SWEET */
    {"ANALOG", "BONE FLUTE", CAT_LEADS}, {"ANALOG", "HERO BRASS", CAT_LEADS}, {"ANALOG", "WAR HORN", CAT_LEADS},
    {"ANALOG", "PAN PIPE", CAT_LEADS}, {"WHEEL", "CLARINET", CAT_LEADS},
    /* (US-75) SWEET 2 */
    {"SAMPLE", "FLUTE", CAT_LEADS},
    /* BELLS */
    {"ANALOG", "PLUCK", CAT_BELLS}, {"PHASE", "BELL", CAT_BELLS}, {"PHASE", "WIRE", CAT_BELLS},
    {"TRIO", "RING BELL", CAT_BELLS}, {"FM6", "GLASS BELL", CAT_BELLS}, {"FM6", "WOOD BARS", CAT_BELLS},
    {"PHYS", "BELL TREE", CAT_BELLS}, {"PHYS", "MODAL BAR", CAT_BELLS}, {"PHYS", "BOWED MTL", CAT_BELLS},
    {"PHYS", "THUMB PNO", CAT_BELLS}, {"PHYS", "CHIMES", CAT_BELLS}, {"PHYS", "BIG BELL", CAT_BELLS},
    {"PHYS", "VIBRA BAR", CAT_BELLS}, {"PHYS", "STEEL PAN", CAT_BELLS}, {"PHYS", "WOOD BLOCK", CAT_BELLS},
    {"DIGITAL", "TRAP BELL", CAT_BELLS}, {"DIGITAL", "MUSIC BOX", CAT_BELLS}, {"DIGITAL", "MARIMBA", CAT_BELLS},
    {"DIGITAL", "KALIMBA", CAT_BELLS}, {"DIGITAL", "PLUGG BELL", CAT_BELLS}, {"DIGITAL", "STEEL DRUM", CAT_BELLS},
    {"DIGITAL", "GLOCKEN", CAT_BELLS}, {"DIGITAL", "CELESTA", CAT_BELLS}, {"DIGITAL", "XYLOPHONE", CAT_BELLS},
    {"DIGITAL", "TUBE BELL", CAT_BELLS}, {"DIGITAL", "FM PLUCK", CAT_BELLS},
    /* (US-73) SWEET */
    {"PHASE", "NEUTRINO", CAT_BELLS}, {"PHASE", "LULLABY", CAT_BELLS}, {"TRIO", "NEON ARP", CAT_BELLS},
    {"TRIO", "COLLIDER", CAT_BELLS}, {"TRIO", "DEW PLUCK", CAT_BELLS}, {"LOFI", "PHOTON", CAT_BELLS},
    {"LOFI", "CHIP BELL", CAT_BELLS}, {"FM6", "GRAVE BELL", CAT_BELLS}, {"FM6", "ISOTOPE", CAT_BELLS},
    {"FM6", "SNOW BELL", CAT_BELLS}, {"PHYS", "TINE BOX", CAT_BELLS}, {"PHYS", "MBIRA", CAT_BELLS},
    /* (US-75) SWEET 2 */
    {"SAMPLE", "VIBES", CAT_BELLS},
    /* STRINGS */
    {"ANALOG", "STRINGS", CAT_STRINGS}, {"PHASE", "STRING", CAT_STRINGS}, {"FM6", "BRASS SECT", CAT_STRINGS},
    {"FM6", "NYLON PICK", CAT_STRINGS}, {"PHYS", "STR PLUCK", CAT_STRINGS}, {"PHYS", "SITAR", CAT_STRINGS},
    {"PHYS", "PHYS HARP", CAT_STRINGS}, {"PHYS", "NYLON GTR", CAT_STRINGS}, {"PHYS", "STEEL GTR", CAT_STRINGS},
    {"PHYS", "MUTED GTR", CAT_STRINGS}, {"PHYS", "KOTO", CAT_STRINGS}, {"PHYS", "BANJO", CAT_STRINGS},
    {"PHYS", "CELLO BOW", CAT_STRINGS}, {"PHYS", "TANPURA", CAT_STRINGS}, {"DIGITAL", "HARP", CAT_STRINGS},
    {"SAMPLE", "STRINGS", CAT_STRINGS}, {"SAMPLE", "HORNS", CAT_STRINGS},
    /* (US-73) SWEET */
    {"ANALOG", "SILK STR", CAT_STRINGS}, {"ANALOG", "DARK STRS", CAT_STRINGS},
    /* VOICES */
    {"TRIO", "CHIP CHOIR", CAT_VOICES}, {"VOICE", "CHOIR AAH", CAT_VOICES}, {"VOICE", "SOUL OOH", CAT_VOICES},
    {"VOICE", "TALKBOX", CAT_VOICES}, {"VOICE", "ROBOT", CAT_VOICES}, {"VOICE", "VOX PAD", CAT_VOICES},
    /* (US-73) SWEET */
    {"VOICE", "VOX LEAD", CAT_VOICES}, {"VOICE", "WHISPER", CAT_VOICES}, {"VOICE", "CRYPT CHR", CAT_VOICES},
    {"VOICE", "MONK CHANT", CAT_VOICES}, {"VOICE", "DREAM CHR", CAT_VOICES}, {"VOICE", "OOH PAD", CAT_VOICES},
    {"VOICE", "CHANT", CAT_VOICES}, {"VOICE", "TALK WAH", CAT_VOICES}, {"VOICE", "WARM CHOIR", CAT_VOICES},
    /* (US-80) the singing voices */
    {"VOICE", "SINGER EN", CAT_VOICES}, {"VOICE", "SCAT EN", CAT_VOICES}, {"VOICE", "UTA JA", CAT_VOICES},
    {"VOICE", "WORD CHOIR", CAT_VOICES}, {"VOICE", "OOH AH", CAT_VOICES},
    /* (US-93) DRONES */
    {"ANALOG", "RAW DRONE", CAT_DRONES}, {"ANALOG", "SUB DRONE", CAT_DRONES}, {"ANALOG", "DIRT DRONE", CAT_DRONES},
    {"ANALOG", "DARK DRONE", CAT_DRONES}, {"ANALOG", "PWM DRONE", CAT_DRONES}, {"ANALOG", "SYNC FIFTH", CAT_DRONES},
    {"ANALOG", "SYNC OCT", CAT_DRONES}, {"ANALOG", "RUMBLE", CAT_DRONES}, {"ANALOG", "BUZZ DRONE", CAT_DRONES},
    {"ANALOG", "WIND DRONE", CAT_DRONES}, {"ANALOG", "RESO DRONE", CAT_DRONES}, {"ANALOG", "TRI DRONE", CAT_DRONES},
    /* FX */
    {"NOISE", "WIND", CAT_FX}, {"NOISE", "RAIN", CAT_FX}, {"NOISE", "ARCADE", CAT_FX}, {"NOISE", "METAL", CAT_FX},
    {"PHYS", "HAND DRUM", CAT_FX}, {"PHYS", "MEMB TOMS", CAT_FX}, {"PHYS", "TABLA", CAT_FX}, {"PHYS", "CONGA", CAT_FX},
    {"PHYS", "TIMPANI", CAT_FX},
    /* (US-73) SWEET */
    {"NOISE", "OCEAN", CAT_FX},
    /* DRUMS */
    {"KIT", "STD KIT", CAT_DRUMS}, {"KIT", "TIGHT KIT", CAT_DRUMS}, {"KIT", "BOOM KIT", CAT_DRUMS},
    {"KIT", "808", CAT_DRUMS}, {"KIT", "909", CAT_DRUMS}, {"KIT", "606", CAT_DRUMS}, {"KIT", "80S", CAT_DRUMS},
    {"KIT", "VINTAGE", CAT_DRUMS}, {"KIT", "TRAP", CAT_DRUMS}, {"KIT", "DRILL", CAT_DRUMS},
    {"KIT", "BOOMBAP", CAT_DRUMS}, {"KIT", "LO-FI", CAT_DRUMS}, {"KIT", "PHONK", CAT_DRUMS},
    {"KIT", "HOUSE", CAT_DRUMS}, {"KIT", "D.HOUSE", CAT_DRUMS}, {"KIT", "TECHNO", CAT_DRUMS},
    {"KIT", "MINIMAL", CAT_DRUMS}, {"KIT", "ELECTRO", CAT_DRUMS}, {"KIT", "DISCO", CAT_DRUMS},
    {"KIT", "GARAGE", CAT_DRUMS}, {"KIT", "JUNGLE", CAT_DRUMS}, {"KIT", "DUBSTEP", CAT_DRUMS},
    {"KIT", "DEMBOW", CAT_DRUMS}, {"KIT", "AMAPIANO", CAT_DRUMS}, {"KIT", "AFRO", CAT_DRUMS},
    {"KIT", "LATIN", CAT_DRUMS}, {"KIT", "TRIBAL", CAT_DRUMS}, {"KIT", "SYNTHWV", CAT_DRUMS},
    {"KIT", "CHIP", CAT_DRUMS}, {"KIT", "ARCADE", CAT_DRUMS}, {"KIT", "GLITCH", CAT_DRUMS},
    {"KIT", "INDUSTR", CAT_DRUMS}, {"KIT", "HYPER", CAT_DRUMS}, {"KIT", "AMBIENT", CAT_DRUMS},
    {"KIT", "JAZZ", CAT_DRUMS},
};
static uint8_t sound_cat[SOUND_MAX];

static void cats_init(void)                     /* each sound's category from the table; one it misses: DRUMS (a kit) or FX */
{
    uint32_t i, s;
    for (i = 0; i < SOUND_MAX; i++) sound_cat[i] = i < sound_count ? (sounds[i].e->oneshot ? CAT_DRUMS : CAT_FX) : CAT_NONE;
    for (i = 0; i < NELEM(SOUND_CAT); i++)
        if ((s = sound_find(SOUND_CAT[i].e, SOUND_CAT[i].p)) < sound_count && (SOUND_CAT[i].c == CAT_DRUMS) == !!sounds[s].e->oneshot)
            sound_cat[s] = SOUND_CAT[i].c;
}

/* (US-86, SPEC decision 111) the loudness pass: a sound's level trim, Q15 (32768 = as it was), applied after the
 * channel's DRIVE / FILTER as part of its volume (the dry mix and the sends): its timbre and its id untouched. Each sound
 * held at C4, velocity 100, 3 s (a kit: its kick, snare and closed hat), the loudest 50 ms RMS; one more than 3 dB off
 * its category's median (DRUMS: the kits') is trimmed to 2.5 dB off it. Rows by id (ids never move), the engine and
 * preset named so sweet_test 86.4 holds each row to its sound; a sound not listed plays at 32768, bit for bit as before */
typedef struct { uint8_t id; uint32_t g; const char *e, *p; } sound_trim_t;
static const sound_trim_t SOUND_TRIM[] = {
    {0, 79515, "KIT", "STD KIT"}, {1, 103622, "KIT", "TIGHT KIT"}, {2, 65381, "KIT", "BOOM KIT"},
    {4, 24714, "ANALOG", "SOFT PAD"}, {5, 23198, "ANALOG", "SQR BASS"}, {6, 25583, "ANALOG", "PWM STR"},
    {7, 26943, "ANALOG", "ACID"}, {8, 28870, "ANALOG", "SINE KEY"}, {13, 18748, "ANALOG", "WIND"},
    {14, 28213, "ANALOG", "STRINGS"}, {15, 27571, "PHASE", "BRASS"}, {16, 18640, "PHASE", "ORGAN"},
    {17, 23198, "PHASE", "STRING"}, {18, 43197, "PHASE", "RESO"}, {20, 20675, "PHASE", "WIRE"},
    {24, 49596, "TRIO", "RING BELL"}, {25, 35314, "TRIO", "CHIP CHOIR"}, {29, 49029, "WHEEL", "SOFT FLUTE"},
    {34, 53759, "LOFI", "WAVE LEAD"}, {36, 46553, "NOISE", "WIND"}, {37, 47092, "NOISE", "RAIN"},
    {39, 42949, "NOISE", "METAL"}, {78, 41252, "FM6", "DRAWBARS"}, {79, 34710, "FM6", "NYLON PICK"},
    {82, 37192, "PHYS", "STR PLUCK"}, {83, 43197, "PHYS", "BOWED MTL"}, {86, 26789, "PHYS", "MEMB TOMS"},
    {87, 13504, "PHYS", "SITAR"}, {88, 28213, "PHYS", "PHYS HARP"}, {91, 45232, "PHYS", "MUTED GTR"},
    {92, 44203, "PHYS", "PLUCK BASS"}, {94, 39396, "PHYS", "BANJO"}, {95, 95598, "PHYS", "CELLO BOW"},
    {96, 16235, "PHYS", "TANPURA"}, {101, 28540, "PHYS", "STEEL PAN"}, {102, 40313, "PHYS", "WOOD BLOCK"},
    {105, 27099, "PHYS", "TIMPANI"}, {117, 29037, "DIGITAL", "GLASS PAD"}, {128, 27099, "VOICE", "CHOIR AAH"},
    {130, 20795, "VOICE", "TALKBOX"}, {131, 19745, "VOICE", "WOW BASS"}, {132, 61017, "VOICE", "HARMONICA"},
    {133, 19184, "VOICE", "ROBOT"}, {136, 26943, "SAMPLE", "STRINGS"}, {138, 28213, "ANALOG", "SILK STR"},
    {139, 24431, "ANALOG", "SUNSET PAD"}, {145, 19973, "PHASE", "SOFT KEYS"}, {146, 17396, "PHASE", "NEUTRINO"},
    {147, 30231, "PHASE", "LULLABY"}, {148, 26029, "TRIO", "NEON ARP"}, {150, 28870, "TRIO", "DEW PLUCK"},
    {151, 47364, "WHEEL", "CATHEDRAL"}, {155, 51045, "NOISE", "OCEAN"}, {164, 27571, "PHYS", "MBIRA"},
    {167, 43949, "VOICE", "WHISPER"}, {169, 17904, "VOICE", "MONK CHANT"}, {172, 22801, "VOICE", "CHANT"},
    {175, 22670, "SAMPLE", "VIBES"}, {187, 22282, "VOICE", "SINGER EN"}, {188, 39170, "VOICE", "SCAT EN"},
    /* (US-93) the drones, each to 72.5 dB: as heavy as LEADS / VOICES (73), the drive's grit kept (a trim is after it) */
    {192, 18153, "ANALOG", "RAW DRONE"}, {193, 20747, "ANALOG", "SUB DRONE"}, {194, 16442, "ANALOG", "DIRT DRONE"},
    {195, 15486, "ANALOG", "DARK DRONE"}, {196, 19451, "ANALOG", "PWM DRONE"}, {197, 20557, "ANALOG", "SYNC FIFTH"},
    {198, 19586, "ANALOG", "SYNC OCT"}, {199, 17863, "ANALOG", "RUMBLE"}, {200, 15397, "ANALOG", "BUZZ DRONE"},
    {201, 16594, "ANALOG", "WIND DRONE"}, {202, 16068, "ANALOG", "RESO DRONE"}, {203, 15829, "ANALOG", "TRI DRONE"},
};
#ifndef SOUND_TRIM_OFF
#define SOUND_TRIM_OFF 0                        /* (a host test defines it as a variable: 1 renders every sound as v34) */
#endif
static uint32_t sound_trim(uint32_t id)
{
    uint32_t i;
    if (SOUND_TRIM_OFF) return 32768u;
    for (i = 0; i < NELEM(SOUND_TRIM); i++) if (SOUND_TRIM[i].id == id) return SOUND_TRIM[i].g;
    return 32768u;
}

static uint32_t cat_of(uint32_t id) { return id < sound_count && id < SOUND_MAX ? sound_cat[id] : CAT_NONE; }   /* (US-80: the catalog full) */
static uint32_t cat_size(uint32_t c)
{
    uint32_t i, n = 0;
    for (i = 0; i < sound_count; i++) n += sound_cat[i] == c;
    return n;
}
static uint32_t cat_pos(uint32_t id)            /* 1..cat_size: its place in its category (0: no such sound) */
{
    uint32_t i, n = 0;
    if (id >= sound_count) return 0;
    for (i = 0; i <= id; i++) n += sound_cat[i] == sound_cat[id];
    return n;
}
static uint32_t cat_first(uint32_t c)           /* its first sound (sound_count: none) */
{
    uint32_t i;
    for (i = 0; i < sound_count && sound_cat[i] != c; i++) {}
    return i;
}
static uint32_t cat_walk(uint32_t s, int32_t d) /* ALGORITHM (US-98): d sounds on in s's category, round at its ends */
{
    int32_t i = (int32_t)s, n = (int32_t)sound_count, step;
    if (s >= sound_count) return s;
    for (; d; d -= step) {
        step = d > 0 ? 1 : -1;
        do i = (i + step + n) % n; while (sound_cat[i] != sound_cat[s]);
    }
    return (uint32_t)i;
}
static uint32_t cat_turn(uint32_t c, int32_t d, uint32_t kit)   /* ALGORITHM: d categories on, round; a kit channel: DRUMS */
{
    int32_t n = (int32_t)CAT_N - 1, i = c < CAT_DRUMS ? (int32_t)c : d > 0 ? n - 1 : 0, step, k;   /* (a kit on a
                                                 * pitched channel: d > 0 lands on KEYS, d < 0 on FX) */
    if (kit) return CAT_DRUMS;
    for (; d; d -= step) {
        step = d > 0 ? 1 : -1;
        for (k = 0; k < n; k++) {               /* (an empty one is passed) */
            i = (i + step + n) % n;
            if (cat_size((uint32_t)i)) break;
        }
    }
    return (uint32_t)i;
}

/* -------------------------------------------------------------- the channels --- */
typedef struct {
    const engine_t *e;
    const preset_t *pr;
    uint32_t sound;
    int32_t gl, gr;                             /* Q15 gains: volume x pan */
    uint8_t vol, pan, cap;
    uint8_t uni;                                /* (US-60) UNISON's voices: UNI_VOICES or the engine's fewer */
    uint32_t trim;                              /* (US-86) the sound's level trim, Q15 (sound_trim) */
} chan_t;
/* (US-89) MIX's VOLUME / PAN turned: the gains / 4 each channel glides from over the next block (bit ch of mx_gl) */
static int16_t mx_og[NPART][2];
static uint8_t mx_gl;
#define UNI_VOICES 4u                           /* (US-60, SPEC decision 89) four parts in UNISON fill the 16 voices */
#define UNI_DETUNE 40                           /* SLOOP params.c P_DETUNE's default: about +-12 cents at the ends */
static chan_t chs[NPART];
static uint8_t ch_role[NPART];                  /* each channel's role (piece.h ROLE_*): its sound when the pool is full */
static uint8_t ch_vm[NPART], ch_vg[NPART];      /* (US-30) each channel's voice mode (VM_*) and glide, as the piece asks */
static uint8_t ch_prio[NPART];                  /* (US-60) the piece's mode as asked (VM_*: its note priority) */
static int32_t vlast[NPART][NVOICE];            /* each voice's amplitude at the end of its last block (Q15) */
static int32_t chlast[NPART], dk[NPART];        /* (US-35) each channel's last sample (before its effects) and its
                                                 * declick: what a cut voice last gave, fading out over ~1.5 ms (a sound
                                                 * changed while it sounds; a sampled voice restarted) */
#include "fx.c"                                 /* SLOOP's effects: per channel, the buses, the limiter */
static uint32_t vage;

static void chan_gains(chan_t *c)
{
    c->gl = (int32_t)VOL_Q15[c->vol] * PAN_L[c->pan] >> 15;
    c->gr = (int32_t)VOL_Q15[c->vol] * PAN_R[c->pan] >> 15;
    if (c->trim && c->trim != 32768u) {         /* (US-86: untrimmed sounds, or none set yet, keep v34's gains exactly) */
        c->gl = (int32_t)((int64_t)c->gl * c->trim >> 15);
        c->gr = (int32_t)((int64_t)c->gr * c->trim >> 15);
    }
}

/* the channel's voice cap and its mode as played: VM_POLY is v8's (the preset's MONO a one-voice cap), AUTO what
 * SLOOP gives the sound (sloop_voice), MONO / LEGATO one voice; a kit (one-shot) always POLY, no glide */
static void voice_apply(uint32_t ch)
{
    chan_t *c = &chs[ch];
    track_t *t = &trk[ch];
    int16_t m = V_POLY, g = (int16_t)ch_vg[ch], gm = 0;
    c->cap = c->pr->mono ? 1u : (c->e->poly && c->e->poly < NVOICE) ? c->e->poly : (uint8_t)NVOICE;
    if (c->e == &ENG_PHYS && c->cap > phys_poly(t)) c->cap = (uint8_t)phys_poly(t);   /* (SYMP: two voices, SLOOP voice.c) */
    if (ch_vm[ch] == VM_AUTO) sloop_voice(c->e, c->pr, &m, &g, &gm);   /* (a preset's UNISON: POLY, as before US-60) */
    else if (ch_vm[ch] == VM_MONO) m = V_MONO;
    else if (ch_vm[ch] == VM_LEGATO) m = V_LEGATO;
    else if (ch_vm[ch] == VM_UNISON) m = V_UNISON;
    if (c->e->oneshot) m = V_POLY, g = 0;
    c->uni = 1u;
    if (m == V_UNISON) {                        /* (the engine's cap, not the preset's MONO: a SAW LEAD stacks too) */
        uint32_t n = c->e->poly && c->e->poly < NVOICE ? c->e->poly : NVOICE;
        if (c->e == &ENG_PHYS && n > phys_poly(t)) n = phys_poly(t);
        c->uni = (uint8_t)(n < UNI_VOICES ? n : UNI_VOICES);
    }
    if (m != V_POLY) c->cap = 1u;               /* (live notes: voice 0 alone, as MONO's) */
    t->p[P_VOICE] = m;
    t->p[P_GLIDE] = g;
    t->p[P_GLMODE] = gm;
    t->p[P_PRIO] = (int16_t)vm_prio(ch_prio[ch]);
    t->p[P_DETUNE] = m == V_UNISON ? UNI_DETUNE : 0;
}

/* (US-101) a part's ENVELOPE page: ATTACK DECAY SUSTAIN RELEASE over its sound's own (0: the sound's, else value + 1),
 * kept when the part's sound changes (as its effects are); an engine with its own envelopes (FM6) or a kit ignores it */
static uint8_t ch_env[NPART][4];
static uint32_t env_v(uint32_t ch, uint32_t k) { return ch_env[ch][k] ? ch_env[ch][k] - 1u : chs[ch].pr->env[k]; }

static void synth_sound(uint32_t ch, uint32_t id)
{
    chan_t *c;
    track_t *t;
    uint32_t k;
    if (ch >= NPART || id >= sound_count) return;
    if (eng_claim(ch, eng_id(sounds[id].e)))    /* no engine block free: the role's default (never a pool engine) */
        id = sound_default(ch_role[ch]);
    c = &chs[ch];
    t = &trk[ch];
    c->sound = id;
    c->e = sounds[id].e;
    c->pr = sounds[id].pr;
    c->trim = sound_trim(id);                   /* (US-86) its level trim, in the gains at once */
    chan_gains(c);
    dk[ch] = chlast[ch];                        /* (US-35) the notes it cuts fade out (0 when it was silent) */
    for (k = 0; k < NVOICE; k++) vlast[ch][k] = 0;
    __builtin_memset(t, 0, sizeof *t);
    for (k = 0; k < 8u; k++) t->p[P_E0 + k] = c->pr->e[k];
    t->p[P_ATK] = (int16_t)env_v(ch, 0);
    t->p[P_REL] = (int16_t)env_v(ch, 3);
    voice_apply(ch);
    eng_loaded(t, c->e);
}

/* (SC_VOICE) channel ch's voice: mode (piece.h VM_*; another value: POLY), glide 0..127; what sounds goes on */
static void synth_voice(uint32_t ch, uint32_t mode, uint32_t glide)
{
    if (ch >= NPART) return;
    ch_vm[ch] = (uint8_t)vm_voice(mode);         /* (US-60: the voice; its priority below; past VM_N: POLY, LAST) */
    ch_prio[ch] = (uint8_t)(mode < VM_N ? mode : VM_POLY);
    ch_vg[ch] = (uint8_t)(glide > PIECE_MAX_GLIDE ? PIECE_MAX_GLIDE : glide);
    voice_apply(ch);
}

static void synth_role(uint32_t ch, uint32_t role)
{
    if (ch < NPART) ch_role[ch] = (uint8_t)(role < ROLE_COUNT ? role : ROLE_OTHER);
}

static void synth_level(uint32_t ch, uint32_t vol, uint32_t pan)
{
    if (ch >= NPART) return;
    chs[ch].vol = (uint8_t)(vol > 127u ? 127u : vol);
    chs[ch].pan = (uint8_t)(pan > 127u ? 127u : pan);
    chan_gains(&chs[ch]);
}

/* (US-89, SC_MIX) MIX's VOLUME / PAN: as synth_level, the gains gliding there over the next block (no click) */
static void synth_mix(uint32_t ch, uint32_t vol, uint32_t pan)
{
    chan_t *c;
    if (ch >= NPART) return;
    c = &chs[ch];
    if (!(mx_gl >> ch & 1u)) mx_og[ch][0] = (int16_t)(c->gl >> 2), mx_og[ch][1] = (int16_t)(c->gr >> 2);
    synth_level(ch, vol, pan);
    mx_gl |= (uint8_t)(1u << ch);
}

/* a channel's effect (FX_REV .. FX_DRIVE, US-89 FX_BASS / FX_TREB), clamped to its range */
static void synth_fx(uint32_t ch, uint32_t par, uint32_t v)
{
    if (ch < NPART && par < FX_N) fxp[ch][par] = (uint8_t)fx_clamp(par, v);
}
static void synth_tempo(uint32_t x10) { fx_tempo_x10 = x10 < 300u ? 300u : x10 > 3000u ? 3000u : x10; }   /* the delay */

static void synth_init(void)
{
    uint32_t ch;
    sounds_init();
    cats_init();
    eng_pool_reset();
    fm6_init();
    vage = 0;
    mx_gl = 0;                                  /* (US-89) no glide pending */
    for (ch = 0; ch < NPART; ch++) {
        chlast[ch] = dk[ch] = 0;
        ch_role[ch] = ROLE_OTHER;
        ch_vm[ch] = ch_prio[ch] = VM_POLY;
        ch_vg[ch] = 0;
        synth_sound(ch, sound_default(ROLE_OTHER));
        synth_level(ch, 100, 64);
    }
    fx_reset();
}

/* voices that count against the budget: starting or held or releasing (a stolen voice, stage 4, does not) */
#ifndef VCHK
#define VCHK(k) (k)                            /* (host tests check every voice index) */
#endif
#ifndef CHCHK
#define CHCHK(c) (c)                           /* (host tests check every channel index) */
#endif
#define SOUNDING(v) ((v).active && (v).stage >= 1u && (v).stage <= 3u)
static int sounding(const voice_t *v) { return SOUNDING(*v); }

#define LIVE_VOICES 4u
static uint8_t vlive[NPART];                    /* bit k: trk[ch].v[k] plays a live note */
static int live_v(uint32_t ch, uint32_t k) { return (vlive[ch] >> k & 1u) && SOUNDING(trk[ch].v[VCHK(k)]); }
static uint32_t synth_live(void)                /* live voices sounding */
{
    uint32_t ch, k, n = 0;
    for (ch = 0; ch < NPART; ch++)
        for (k = 0; k < NVOICE; k++) n += (uint32_t)live_v(ch, k);
    return n;
}

static uint32_t synth_active(void)
{
    uint32_t ch, k, n = 0;
    for (ch = 0; ch < NPART; ch++)
        for (k = 0; k < NVOICE; k++) n += (uint32_t)SOUNDING(trk[ch].v[VCHK(k)]);
    return n;
}

static uint32_t synth_count(uint32_t ch)        /* sounding voices of one channel */
{
    uint32_t k, n = 0;
    if (ch >= NPART) return 0;
    for (k = 0; k < NVOICE; k++) n += (uint32_t)SOUNDING(trk[ch].v[VCHK(k)]);
    return n;
}

/* (US-60) voice k of channel ch is an extra UNISON voice (SLOOP voice_victim's second choice) */
static int uni_extra(uint32_t ch, uint32_t k) { return trk[ch].p[P_VOICE] == V_UNISON && k >= 1u && k < chs[ch].uni; }

/* the voice to give up when over budget: a released one anywhere (oldest), (US-60) else the oldest extra UNISON voice
 * of a channel other than `skip`, else the oldest of channel `pref`, else the oldest anywhere; never a live one; 0 when
 * nothing (else) sounds. soft: the first two only (UNISON's extra voices never cut a held note) */
static voice_t *steal_pick_x(uint32_t pref, uint32_t skip, int soft)
{
    voice_t *best = 0;
    uint32_t ch, k, pass;
    for (pass = 0; pass < (soft ? 2u : 4u) && !best; pass++)
        for (ch = 0; ch < NPART; ch++) {
            if ((pass == 2u && ch != pref) || (pass == 1u && ch == skip)) continue;
            for (k = 0; k < NVOICE; k++) {
                voice_t *v = &trk[ch].v[VCHK(k)];
                if (!sounding(v) || (pass == 0u && v->stage != 3u) || (pass == 1u && !uni_extra(ch, k)) || live_v(ch, k)) continue;
                if (!best || v->age < best->age) best = v;
            }
        }
    return best;
}
static voice_t *steal_pick(uint32_t pref) { return steal_pick_x(pref, NPART, 0); }

/* ---- SLOOP firmware/src/voice.c @ bac9c05 lines 255-281, unchanged (US-30) ---- */
/* glide, in 1/4096 semitone a control tick (pitch_cur . pitch_frac): RATE = GLIDE is the time an octave
 * takes (any interval at that speed), TIME = GLIDE is the time of any glide. A sequencer SLIDE with
 * GLIDE 0 glides in SLIDE_T (TIME), as an acid slide */
#define SLIDE_T 54                                       /* TIME_MS index: ~50 ms */
static int32_t glide_ticks(int32_t g)                    /* control ticks of TIME_MS index g */
{
    int32_t k = (int32_t)ENV_LIN[g & 127];
    return k ? (int32_t)((1u << 24) / (uint32_t)k) : 1;
}
static void glide_set(track_t *t, voice_t *v, int glide)
{
    int32_t d, ticks;
    if (!glide || !v->pitch_cur) {
        v->pitch_cur = v->pitch16;
        v->pitch_frac = 0;
        v->gstep = 0;
        return;
    }
    if (t->p[P_GLMODE] || !t->p[P_GLIDE]) {
        d = (v->pitch16 << 8) - ((v->pitch_cur << 8) + v->pitch_frac);
        d = d < 0 ? -d : d;
        ticks = glide_ticks(t->p[P_GLIDE] ? t->p[P_GLIDE] : SLIDE_T);
        v->gstep = d / ticks > 0 ? d / ticks : 1;
    } else {
        v->gstep = 0;
    }
}
/* ---- end of SLOOP's code ---- */

/* a voice starts (or a sounding one again: its phases and the engine's kept state stay); glide: from its last pitch */
static void voice_start(track_t *t, voice_t *v, uint32_t note, uint32_t vel, int glide)
{
    uint32_t ch = (uint32_t)(t - trk);
    const engine_t *e = chs[ch].e;
    int live = v->active && v->stage != 0u && v->stage != 4u;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2], k;
    int32_t s[8];
    for (k = 0; k < 8u; k++) s[k] = v->s[k];
    if (e->sampled && v->active)                /* (US-35) a sampled voice restarts its recording from the start: what
                                                 * it last gave (eng_sample.c's output, s[7] at its last amplitude) fades
                                                 * out as the channel's declick, no click */
        dk[ch] += mulq15(mulq15(v->s[7], vlast[ch][v - t->v]), VOICE_FS) << 1;
    if (!v->active) {                           /* a fresh voice: its engine state from zero */
        for (k = 0; k < 8u; k++) v->s[k] = 0;
        v->ph[0] = v->ph[1] = v->ph[2] = 0;
        v->env = v->env_out = 0;
        vlast[ch][v - t->v] = 0;
    }
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->gate = 1;
    v->active = 1;
    v->stage = 1;
    v->age = ++vage;
    v->pitch16 = (int32_t)note * 16;
    glide_set(t, v, glide);                     /* (glide 0: pitch_cur = pitch16, as before US-30) */
    if (!live) v->env = 0;
    e->note_on(t, v);
    if (live && !e->oneshot && !e->sampled) {   /* a retrigger keeps the phases, the engine's keep slots (a sampled
                                                 * sound: none, its position and decoder start again) */
        v->ph[0] = ph0; v->ph[1] = ph1; v->ph[2] = ph2;
        for (k = 0; k < 8u; k++)
            if (k != 2u && k != 3u && (e->keep >> k & 1u)) v->s[k] = s[k];
    }
}

/* (US-30) what SLOOP's mono_play needs: room for a voice that does not sound yet (COMPOSER's budget: synth_on's
 * steal), always given for MONO's one voice (and UNISON's first); (US-60) soft, for UNISON's extra voices: only room
 * free, released or another channel's UNISON extra; 0 = none, the voice is left out */
static int voice_room_x(uint32_t ch, int soft)
{
    uint32_t live = synth_live();               /* (while a live note sounds, 4 of the 16 are kept for them) */
    while (synth_active() >= VOICE_BUDGET || (live && synth_active() - live >= VOICE_BUDGET - LIVE_VOICES)) {
        voice_t *s = steal_pick_x(ch, soft ? ch : NPART, soft);
        if (!s) return 0;
        s->stage = 4u;                          /* fade out (env_tick), off the budget */
        s->gate = 0;
    }
    return 1;
}
static void voice_room_make(uint32_t ch) { (void)voice_room_x(ch, 0); }
static int voice_room(track_t *t, int soft) { return soft ? voice_room_x((uint32_t)(t - trk), 1) : (voice_room_make((uint32_t)(t - trk)), 1); }
#define trk_nvoice(t) ((uint32_t)chs[(t) - trk].uni)   /* (US-60) UNISON's voices */
/* (US-60) a UNISON voice's start phases moved by r (Q32 of a turn), as SLOOP's unison_spread: DIGITAL and FM6 by their
 * own (copied with them), the other engines' oscillators together; SAMPLE not (its start stays) */
static void unison_spread(track_t *t, voice_t *v, uint32_t r)
{
    const engine_t *e = chs[t - trk].e;
    if (e == &ENG_DIGITAL) digital_spread(t, v, r);
    else if (e == &ENG_FM6) fm6_spread(t, v, r);
    else if (!e->sampled) { v->ph[0] += r; v->ph[1] += r; v->ph[2] += r; }
}
#define pend side                               /* (SLOOP's pending note-on of a sample voice: never; side is unused) */
#define VP_ON 1u
#define VP_UNI 8u

/* ---- SLOOP firmware/src/voice.c @ bac9c05 lines 390-447, unchanged ---- */
/* MONO / LEGATO / UNISON: one note on one voice (eight for UNISON, or the
 * engine's voice cap, spread by DETUNE over the same width) */
static void mono_play(track_t *t, uint32_t note, uint32_t vel, int retrig, int glide)
{
    uint32_t mode = (uint32_t)t->p[P_VOICE], nv = mode == V_UNISON ? trk_nvoice(t) : 1u, i;
    for (i = 0; i < nv; i++) {
        voice_t *v = &t->v[i];
        int32_t k = 2 * (int32_t)i - (int32_t)(nv - 1u);   /* -7 .. 7 */
        if (nv > 1u && nv < NVOICE)
            k = k * (NVOICE - 1) / (int32_t)(nv - 1u);      /* fewer voices: the outer ones as wide */
        v->fine = nv > 1u ? k * t->p[P_DETUNE] * 56 / 889 : 0;   /* up to ~±40 cents */
        if (retrig || !v->active || !v->gate) {
            int was_sounding = v->active && v->stage != 0;
            if ((!v->active || v->stage == 4u) && !voice_room(t, i > 0))
                continue;                                   /* no room for this extra UNISON voice */
            /* level: about the same sum for 8 or 4 voices at random phases */
            voice_start(t, v, note, nv >= NVOICE ? vel * 36u / 100u : nv > 1u ? vel / 2u : vel, glide);
            if (nv > 1u && i && !was_sounding) {   /* random start phases (SAMPLE: its start; not SLICE): */
                static uint32_t seed = 0x1234567u;          /* in phase they stack, evenly spread they cancel */
                seed = seed * 1664525u + 1013904223u;
                unison_spread(t, v, seed);
            } else if (nv > 1u && i && (v->pend & VP_ON))
                v->pend |= VP_UNI;                          /* (a sample's, after its fade: spread as it starts) */
        } else {                                            /* legato: new pitch, same envelope */
            v->note = (uint8_t)note;
            v->pitch16 = (int32_t)note * 16;
            if (vel > v->vel && nv == 1u)
                v->vel = (uint8_t)vel;
            glide_set(t, v, glide);
        }
    }
    t->mono_note = (uint8_t)note;
}

/* the note the mono stack asks for (PRIO: LAST / LOW / HIGH), 0 = none */
static uint32_t mono_pick(const track_t *t)
{
    uint32_t i, n;
    if (!t->nmono)
        return 0;
    n = t->mono_stack[t->nmono - 1u];
    for (i = 0; i < t->nmono; i++) {
        if (t->p[P_PRIO] == 1 && t->mono_stack[i] < n)
            n = t->mono_stack[i];
        if (t->p[P_PRIO] == 2 && t->mono_stack[i] > n)
            n = t->mono_stack[i];
    }
    return n;
}

static void mono_remove(track_t *t, uint32_t note)
{
    uint32_t j, k = 0;
    for (j = 0; j < t->nmono; j++)
        if (t->mono_stack[j] != note)
            t->mono_stack[k++] = t->mono_stack[j];
    t->nmono = (uint8_t)k;
}
/* ---- end of SLOOP's code ---- */
#undef pend

/* MONO / LEGATO: a note of the piece; SLOOP's trk_note_on, its mono part (voice.c lines 496-509, unchanged) */
static void mono_on(track_t *t, uint32_t note, uint32_t vel)
{
    uint32_t mode = (uint32_t)t->p[P_VOICE];
    {
        uint32_t sounding = t->mono_note && t->v[0].active && t->v[0].gate, want;
        mono_remove(t, note);
        if (t->nmono >= 8u)
            mono_remove(t, t->mono_stack[0]);
        t->mono_stack[t->nmono++] = (uint8_t)note;
        want = mono_pick(t);
        if (sounding && want == t->mono_note)
            return;                                     /* LOW / HIGH priority: this key does not win */
        if (mode == V_MONO)                             /* MONO: always retrigger, glide when GLIDE is set */
            mono_play(t, want, vel, 1, t->p[P_GLIDE] != 0 || t->slide_glide);
        else                                            /* LEGATO / UNISON: glide only between held notes */
            mono_play(t, want, vel, !sounding, sounding && (t->p[P_GLIDE] != 0 || t->slide_glide));
    }
}

/* SLOOP's trk_note_off, its mono part (voice.c lines 536-553, unchanged) */
static void mono_off(track_t *t, uint32_t note)
{
    uint32_t i, mode = (uint32_t)t->p[P_VOICE];
    mono_remove(t, note);                               /* in any mode: a key let go after a VOICE change must
                                                         * not stay in the MONO stack (after Felucca 1.0) */
    if (mode != V_POLY) {
        uint32_t nv = mode == V_UNISON ? trk_nvoice(t) : 1u;
        if (t->mono_note == note) {
            uint32_t next = mono_pick(t);
            if (next) {                                 /* fall back to a held note, legato */
                mono_play(t, next, t->v[0].vel, 0, t->p[P_GLIDE] != 0);
            } else {
                for (i = 0; i < nv; i++)
                    if (t->v[i].gate) {
                        t->v[i].gate = 0;
                        t->v[i].stage = 3;
                    }
                t->mono_note = 0;
            }
        }
    }
}

/* the glide, once a block (SLOOP's track_render, voice.c lines 850-858, unchanged) */
static void glide_tick(const track_t *t, voice_t *v)
{
    const int16_t *p = t->p;
        if (v->pitch_cur != v->pitch16 || v->pitch_frac) {   /* glide, in 1/4096 semitone */
            int32_t q = (v->pitch_cur << 8) + v->pitch_frac, d = (v->pitch16 << 8) - q;
            int32_t st = v->gstep ? v->gstep : (int32_t)((ENV_LIN[p[P_GLIDE] & 127] * 3u) >> 10);   /* RATE: an octave in GLIDE */
            if (st < 1)
                st = 1;
            q += d > 0 ? (d < st ? d : st) : (-d < st ? d : -st);
            v->pitch_cur = q >> 8;
            v->pitch_frac = (uint8_t)(q & 255);
        }
}

/* a SLIDE note just started on channel ch (the player holds it into the next note): the next note glides into;
 * (v9, SPEC decision 54) on POLY too: the voice it started on (the channel's newest) is handed to the next note */
static void synth_slide(uint32_t ch)
{
    track_t *t;
    uint32_t k, n = NVOICE;
    if (ch >= NPART) return;
    t = &trk[CHCHK(ch)];
    t->slide_next = 1;
    for (k = 0; k < NVOICE; k++)
        if (t->v[k].active && t->v[k].gate && !(vlive[ch] >> k & 1u) && (n == NVOICE || t->v[k].age > t->v[n].age)) n = k;
    t->slide_vk = (uint8_t)(n < NVOICE ? n + 1u : 0u);
    t->slide_note = n < NVOICE ? t->v[n].note : 0u;
    t->slide_arm = 0;
}

/* (v9, SPEC decision 54) POLY: a note after a SLIDE note takes its voice, legato, and glides from the slid pitch (as
 * LEGATO does for that pair); 1 = done. Without SLIDE never: POLY as it was */
static int slide_hand(uint32_t ch, track_t *t, uint32_t note, uint32_t vel)
{
    voice_t *v;
    uint32_t k = t->slide_vk;
    if (!k || !t->slide_arm) return 0;          /* (unarmed: a note of the SLIDE note's own tick, a chord) */
    t->slide_vk = t->slide_arm = 0;
    v = &t->v[k - 1u];
    if (chs[ch].e->oneshot || !v->active || !v->gate || v->note != t->slide_note || live_v(ch, k - 1u)) return 0;
    v->note = (uint8_t)note;                    /* (the slid note's late off finds no voice now) */
    v->pitch16 = (int32_t)note * 16;
    if (vel > v->vel) v->vel = (uint8_t)vel;
    glide_set(t, v, 1);
    t->slide_next = 0;
    return 1;
}

/* (US-108) the parts heard now, for the PLAYER's lights: a note started since last asked, or one held */
static volatile uint32_t syn_hit;
static uint32_t synth_activity(void)
{
    uint32_t m = syn_hit, ch, k;
    syn_hit = 0;
    for (ch = 0; ch < NPART; ch++)
        for (k = 0; k < NVOICE && !(m >> ch & 1u); k++)
            if (trk[ch].v[k].active && trk[ch].v[k].gate) m |= 1u << ch;
    return m;
}

static void synth_on(uint32_t ch, uint32_t note, uint32_t vel)
{
    track_t *t;
    voice_t *v = 0;
    uint32_t k, cap;
    if (ch >= NPART || note > 127u || vel > 127u) return;
    if (vel == 0u) return;                      /* (a note-on at velocity 0 is the player's note-off) */
    syn_hit |= 1u << ch;                        /* (US-108) */
    t = &trk[ch];
    cap = chs[ch].cap;
    if (t->p[P_VOICE] != V_POLY) {              /* MONO / LEGATO (SLOOP's); not while its voice plays a live note */
        t->slide_glide = (uint8_t)(t->slide_next && t->mono_note && t->v[0].gate);
        t->slide_next = t->slide_vk = 0;
        if (!live_v(ch, 0)) mono_on(t, note, vel);
        return;
    }
    if (slide_hand(ch, t, note, vel)) return;
    if (cap == 1u) {                            /* MONO: one voice, retriggered; not while it plays a live note */
        if (live_v(ch, 0)) return;
        v = &t->v[0];
    }
    for (k = 0; k < cap && !v; k++)             /* the same note again: retrigger it */
        if (sounding(&t->v[VCHK(k)]) && t->v[VCHK(k)].note == note && !live_v(ch, k)) v = &t->v[VCHK(k)];
    for (k = 0; k < cap && !v; k++)             /* a free voice */
        if (!t->v[VCHK(k)].active) v = &t->v[VCHK(k)];
    for (k = 0; k < cap && !v; k++)             /* a fading one */
        if (t->v[VCHK(k)].stage == 4u) v = &t->v[VCHK(k)];
    if (!v) {                                   /* the channel is full: its oldest, a released one first; not a live one */
        for (k = 0; k < cap; k++) {
            voice_t *c = &t->v[VCHK(k)];
            int crel = c->stage == 3u, vrel = v && v->stage == 3u;
            if (live_v(ch, k)) continue;
            if (!v || (crel != vrel ? crel : c->age < v->age)) v = c;
        }
        if (!v) return;                         /* every voice of the channel plays a live note */
    }
    if (!sounding(v)) voice_room_make(ch);      /* a voice that does not sound yet: is there room? */
    t->nmono = 0;                               /* (SLOOP: no stale mono stack after a mode change) */
    t->mono_note = 0;
    t->slide_next = 0;
    vlive[ch] &= (uint8_t)~(1u << (v - t->v));
    v->fine = 0;                                /* (US-60: a voice UNISON detuned plays in tune again; mono_play sets its own) */
    voice_start(t, v, note, vel, t->p[P_GLIDE] != 0);
}

static void synth_off(uint32_t ch, uint32_t note)   /* a note of the piece ends (not a live one) */
{
    uint32_t k;
    track_t *t;
    if (ch >= NPART || note > 127u || chs[ch].e->oneshot) return;
    t = &trk[ch];
    mono_off(t, note);                          /* (MONO / LEGATO: a held key takes over, legato) */
    for (k = 0; k < NVOICE; k++) {              /* (SLOOP: and POLY voices, also ones left from another mode) */
        voice_t *v = &t->v[VCHK(k)];
        if (v->active && v->gate && v->note == note && !(vlive[ch] >> k & 1u) &&
            (t->p[P_VOICE] == V_POLY || k >= (t->p[P_VOICE] == V_UNISON ? trk_nvoice(t) : 1u) || t->mono_note != note)) {
            v->gate = 0; v->stage = 3u;
        }
    }
}

static void synth_live_off(uint32_t ch, uint32_t note)
{
    uint32_t k;
    if (ch >= NPART || note > 127u || chs[ch].e->oneshot) return;
    for (k = 0; k < NVOICE; k++) {
        voice_t *v = &trk[ch].v[VCHK(k)];
        if (v->active && v->gate && v->note == note && (vlive[ch] >> k & 1u)) { v->gate = 0; v->stage = 3u; }
    }
}

/* a live note on channel ch, in its sound: at most LIVE_VOICES at once (a 5th: the oldest gives way); a voice of the
 * piece makes room for it, never another live one while the channel has one of the piece's */
static void synth_live_on(uint32_t ch, uint32_t note, uint32_t vel)
{
    track_t *t;
    voice_t *v = 0;
    uint32_t k, c, cap;
    if (ch >= NPART || note > 127u || vel > 127u) return;
    if (vel == 0u) { synth_live_off(ch, note); return; }
    t = &trk[ch];
    cap = chs[ch].cap;
    for (k = 0; k < NVOICE && !v; k++)          /* the same live note again: retriggered (on any voice: the cap may
                                                 * have shrunk since it started) */
        if (live_v(ch, k) && t->v[VCHK(k)].note == note) v = &t->v[VCHK(k)];
    if (!v && synth_live() >= LIVE_VOICES) {    /* a 5th: the oldest live note fades out */
        voice_t *o = 0;
        uint32_t oc = 0, ok = 0;
        for (c = 0; c < NPART; c++)
            for (k = 0; k < NVOICE; k++)
                if (live_v(c, k) && (!o || trk[c].v[VCHK(k)].age < o->age)) { o = &trk[c].v[VCHK(k)]; oc = c; ok = k; }
        o->stage = 4u;
        o->gate = 0;
        vlive[oc] &= (uint8_t)~(1u << ok);
    }
    for (k = 0; k < cap && !v; k++)             /* a free voice, else a fading one */
        if (!t->v[VCHK(k)].active) v = &t->v[VCHK(k)];
    for (k = 0; k < cap && !v; k++)
        if (t->v[VCHK(k)].stage == 4u) v = &t->v[VCHK(k)];
    for (c = 0; c < 2u && !v; c++)              /* the piece's oldest on the channel (a released one first), else the
                                                 * oldest live one (a channel of at most 4 voices, all live) */
        for (k = 0; k < cap; k++) {
            voice_t *x = &t->v[VCHK(k)];
            int xrel = x->stage == 3u, vrel = v && v->stage == 3u;
            if ((uint32_t)live_v(ch, k) != c) continue;
            if (!v || (xrel != vrel ? xrel : x->age < v->age)) v = x;
        }
    if (!sounding(v))
        while (synth_active() >= VOICE_BUDGET) {
            voice_t *s = steal_pick(ch);
            if (!s) break;
            s->stage = 4u;
            s->gate = 0;
        }
    if (v == &t->v[0]) t->nmono = t->mono_note = 0;   /* (US-30: MONO's voice is the key's now, the piece's note gone) */
    vlive[ch] |= (uint8_t)(1u << (v - t->v));
    v->fine = 0;
    voice_start(t, v, note, vel, 0);
}

static void synth_ch_off(uint32_t ch)           /* release every held note of the piece on a channel (mute) */
{
    uint32_t k;
    if (ch >= NPART) return;
    for (k = 0; k < NVOICE; k++) {
        voice_t *v = &trk[ch].v[VCHK(k)];
        if (v->active && v->stage != 4u && !(vlive[ch] >> k & 1u)) { v->gate = 0; v->stage = chs[ch].e->oneshot ? 4u : 3u; }
    }
    if (!(vlive[ch] & 1u)) trk[ch].nmono = trk[ch].mono_note = 0;   /* (SLOOP trk_all_off) */
    trk[ch].slide_next = trk[ch].slide_glide = trk[ch].slide_vk = 0;
}

static void synth_hush(void)                    /* every voice fades out within a few ms (stop) */
{
    fx_kill = 1;
    uint32_t ch, k;
    for (ch = 0; ch < NPART; ch++)
        for (k = 0; k < NVOICE; k++)
            if (trk[ch].v[VCHK(k)].active) { trk[ch].v[VCHK(k)].stage = 4u; trk[ch].v[VCHK(k)].gate = 0; }
    for (ch = 0; ch < NPART; ch++) trk[ch].nmono = trk[ch].mono_note = trk[ch].slide_next = trk[ch].slide_glide = trk[ch].slide_vk = 0;
}

static void synth_all_off(void)
{
    uint32_t ch;
    for (ch = 0; ch < NPART; ch++) synth_ch_off(ch);
}

/* the envelope, once a block: Q24 in v->env, returns Q15 */
static int32_t env_tick(uint32_t ch, voice_t *v)
{
    int32_t sus = (int32_t)env_v(ch, 2) << 17;  /* 0..127 -> Q24 (US-101: the part's, else its sound's) */
    switch (v->stage) {
    case 1:
        v->env += ENV_ATK[env_v(ch, 0) & 127u];
        if (v->env >= 1 << 24) { v->env = 1 << 24; v->stage = 2; }
        break;
    case 2:
        v->env = sus + (int32_t)((int64_t)(v->env - sus) * ENV_K[env_v(ch, 1) & 127u] >> 16);
        break;
    case 3:
        v->env = (int32_t)((int64_t)v->env * ENV_K[env_v(ch, 3) & 127u] >> 16);
        if (v->env < (1 << 24) / 2000) { v->env = 0; v->stage = 0; v->active = 0; v->gate = 0; }
        break;
    case 4:
        v->env >>= 1;
        if (v->env < (1 << 24) / 2000) { v->env = 0; v->stage = 0; v->active = 0; v->gate = 0; }
        break;
    default:
        v->active = 0;
        break;
    }
    return v->env >> 9;
}

/* an engine's own envelope (ownenv) after note-off: cut (faded out) at the latest after 4 s, so a patch whose
 * release holds (a DX7 L4 at 99) cannot keep a voice forever: v->env counts it down (Q24, from full) */
#define OWN_REL_STEP ((1 << 24) / (4 * FS / CTL))

/* add n (<= CTL) stereo frames to out (L R L R ...) */
static void synth_render(int32_t *out, uint32_t n)
{
    static int32_t mixl[CTL], mixr[CTL], buf[CTL], sc[CTL], sd[CTL], sr[CTL], wl[CTL], wr[CTL];
    uint32_t ch, k, i, anyv = 0;
    if (n > CTL) n = CTL;
    for (i = 0; i < n; i++) mixl[i] = mixr[i] = sc[i] = sd[i] = sr[i] = 0;
    for (ch = 0; ch < NPART; ch++) {
        track_t *t = &trk[ch];
        const chan_t *c = &chs[ch];
        const engine_t *e = c->e;
        int any = 0;
        if (!e) continue;                       /* (the audio may start before synth_init: silence) */
        if (e->block) e->block(t);
        if (t->slide_vk) t->slide_arm = 1;      /* (v9: a block after the SLIDE note: the next note may take its voice) */
        for (i = 0; i < n; i++) buf[i] = 0;
        for (k = 0; k < NVOICE; k++) {
            voice_t *v = &t->v[VCHK(k)];
            vmod_t m;
            int32_t a;
            uint32_t base;
            if (!v->active) continue;
            if (e->oneshot) {
                a = e->amp(t, v, 0);
                if (v->stage == 4u) { v->s[0] >>= 1; }
            } else if (e->ownenv) {             /* the engine's envelopes are the amplitude (FM6): no ADSR, no velocity */
                if (v->stage == 3u && (v->env -= OWN_REL_STEP) <= 0) { v->stage = 4u; v->env = 1 << 24; }
                if (v->stage != 4u && e->done(t, v)) { v->active = 0; v->gate = 0; v->stage = 0; v->env = 0; }
                if (v->stage == 1u || v->stage == 2u) v->env = 1 << 24;   /* (held: the release timer full) */
                a = v->stage == 4u ? env_tick(ch, v) : 32767;
            } else {
                a = env_tick(ch, v);
                if (e->amp) a = e->amp(t, v, a);
            }
            if (!v->active) { vlast[ch][k] = 0; continue; }
            if (!e->ownenv) a = a * VEL_Q15[v->vel] >> 15;
            if (v->pitch_cur != v->pitch16 || v->pitch_frac) glide_tick(t, v);   /* (US-30; never in POLY without glide) */
            base = pitch_inc((uint32_t)clamp(v->pitch_cur, 0, 2047));
            m.inc = base;
            m.pitch16 = v->pitch_cur;
            m.fine = v->fine;                   /* (US-60) UNISON's detune (0 otherwise) */
            if (v->pitch_frac) m.fine += (v->pitch_frac & 255) * 3792 >> 16;   /* the glide's fraction (SLOOP voice.c 869-872) */
            if (m.fine) m.inc += (uint32_t)((int32_t)(m.inc >> 12) * m.fine);
            m.amp0 = vlast[ch][k];
            m.amp1 = a;
            m.envq15 = v->env >> 9;
            m.cutoff = (int32_t)c->pr->fenv * (v->env >> 9) >> 7;   /* the filter envelope: +-64 steps << 8 */
            m.shape = 64 << 8;
            vlast[ch][k] = a;
            e->render(t, v, buf, n, &m);
            any = 1;
        }
        if (dk[ch]) {                           /* (US-35) a cut voice's last sample fading out */
            for (i = 0; i < n; i++) { buf[i] += dk[ch]; dk[ch] = dk[ch] * 63 / 64; }
            any = 1;
        }
        chlast[ch] = any ? buf[n - 1] : 0;
        if (!any) { mx_gl &= (uint8_t)~(1u << ch); fx_eq(ch, buf, 0); continue; }   /* (US-89: no glide, the EQ at rest) */
        anyv = 1;
        fx_channel(ch, buf, n);                 /* DRIVE, FILTER */
        fx_eq(ch, buf, n);                      /* (US-89) BASS, TREBLE */
        {
            const uint8_t *p = fxp[ch];
            int32_t cg = p[FX_CHO] * 258, dg = p[FX_DLY] * 258, rg = p[FX_REV] * 258, vg = VOL_Q15[c->vol];
            if (c->trim && c->trim != 32768u) vg = (int32_t)((int64_t)vg * c->trim >> 15);   /* (US-86) the sends too */
            /* (perf, 8 parts) the same sums as one loop doing all of it a sample, split: the gains read once, the
             * MIX glide's division only while it glides, a send at 0 skipped (mulq15(x, 0) adds 0) */
            if (mx_gl >> ch & 1u) {             /* (US-89) MIX turned: from the gains before, over this block */
                int32_t ol = mx_og[ch][0] * 4, orr = mx_og[ch][1] * 4, gl1 = c->gl, gr1 = c->gr;
                for (i = 0; i < n; i++) {
                    int32_t gl = ol + (int32_t)((int64_t)(gl1 - ol) * (int32_t)(i + 1u) / (int32_t)n);
                    int32_t gr = orr + (int32_t)((int64_t)(gr1 - orr) * (int32_t)(i + 1u) / (int32_t)n);
                    mixl[i] += (int32_t)((int64_t)buf[i] * gl >> 15);
                    mixr[i] += (int32_t)((int64_t)buf[i] * gr >> 15);
                }
            } else {
                const int32_t gl = c->gl, gr = c->gr;
                for (i = 0; i < n; i++) {
                    mixl[i] += (int32_t)((int64_t)buf[i] * gl >> 15);   /* (64-bit: a loud part, many hits, past 2^31) */
                    mixr[i] += (int32_t)((int64_t)buf[i] * gr >> 15);
                }
            }
            if (cg | dg | rg) {
                for (i = 0; i < n; i++) {       /* the send level (buf is done with: it holds it now) */
                    int64_t x = (int64_t)buf[i] * vg >> 15;   /* (the sends: mulq15 stays in 32 bits) */
                    buf[i] = (int32_t)(x < -65535 ? -65535 : x > 65535 ? 65535 : x);
                }
                if (cg) for (i = 0; i < n; i++) sc[i] += mulq15(buf[i], cg);
                if (dg) for (i = 0; i < n; i++) sd[i] += mulq15(buf[i], dg);
                if (rg) for (i = 0; i < n; i++) sr[i] += mulq15(buf[i], rg);
            }
            mx_gl &= (uint8_t)~(1u << ch);
        }
    }
    fx_buses(sc, sd, sr, wl, wr, n);            /* chorus, delay, reverb: back in stereo */
    if (fx_kill) {                              /* (stop) the return fades out over the first block, then stays shut and the
                                                 * lines empty while the stopped voices fade (they would refill them) */
        for (i = 0; i < n; i++) {
            wl[i] = fx_kill == 1u ? wl[i] * (int32_t)(n - 1u - i) / (int32_t)n : 0;
            wr[i] = fx_kill == 1u ? wr[i] * (int32_t)(n - 1u - i) / (int32_t)n : 0;
        }
        fx_clear();
        fx_kill = anyv ? 2u : 0u;
    }
    for (i = 0; i < n; i++) {                   /* headroom for 16 voices, the DC blocker */
        mixl[i] = dc_block((mixl[i] + wl[i]) >> 1, &dc_l, &dce_l);
        mixr[i] = dc_block((mixr[i] + wr[i]) >> 1, &dc_r, &dce_r);
    }
    lim_block(&lim_dac, mixl, mixr, n);         /* SLOOP's look-ahead limiter (the mix one block late) */
    for (i = 0; i < n; i++) {                   /* then the soft knee, then the hard limit */
        int32_t l = out[2 * i] + softclip(mixl[i]), r = out[2 * i + 1] + softclip(mixr[i]);
        out[2 * i] = clamp(l, -32767, 32767);
        out[2 * i + 1] = clamp(r, -32767, 32767);
    }
}

/* ---------------------------------------------- the main loop's changes --- */
enum { SC_SOUND, SC_LEVEL, SC_CH_OFF, SC_ALL_OFF, SC_NOTE_ON, SC_NOTE_OFF, SC_FX, SC_TEMPO, SC_LIVE_ON, SC_LIVE_OFF, SC_VOICE, SC_MIX, SC_ENV };
typedef struct { uint8_t op, ch, a, b; } synth_cmd_t;
static synth_cmd_t sq[32];
static volatile uint32_t sq_w, sq_r;            /* one writer each: main loop sq_w, audio sq_r */

static int synth_post(uint32_t op, uint32_t ch, uint32_t a, uint32_t b)   /* 0 = queued, -1 = full */
{
    uint32_t w = sq_w;
    if (w - sq_r >= 32u) return -1;
    sq[w % 32u].op = (uint8_t)op; sq[w % 32u].ch = (uint8_t)ch; sq[w % 32u].a = (uint8_t)a; sq[w % 32u].b = (uint8_t)b;
    sq_w = w + 1u;
    return 0;
}

/* (main loop) a channel's effects (US-89: eight) in one queued change: the values wait in fx_stage, the next render takes them
 * (a change made again before then: the render may take some of each, every one a valid value). 0 = queued */
static volatile uint8_t fx_stage[NPART][FX_N];
static int synth_fx_post(uint32_t ch, const uint8_t *v)
{
    uint32_t k;
    if (ch >= NPART) return 0;
    for (k = 0; k < FX_N; k++) fx_stage[ch][k] = v[k];
    return synth_post(SC_FX, ch, 0, 0);
}

/* (US-101, main loop) a part's envelope (4 values, 0: its sound's, else value + 1) in one queued change, as the effects */
static volatile uint8_t env_stage[NPART][4];
static int synth_env_post(uint32_t ch, const uint8_t *v)
{
    uint32_t k;
    if (ch >= NPART) return 0;
    for (k = 0; k < 4u; k++) env_stage[ch][k] = v[k] > 128u ? 128u : v[k];
    return synth_post(SC_ENV, ch, 0, 0);
}
static void synth_env(uint32_t ch)              /* (audio) the staged envelope taken; attack, release as the engines see them */
{
    uint32_t k;
    if (ch >= NPART) return;
    for (k = 0; k < 4u; k++) ch_env[ch][k] = env_stage[ch][k];
    trk[ch].p[P_ATK] = (int16_t)env_v(ch, 0);
    trk[ch].p[P_REL] = (int16_t)env_v(ch, 3);
}

static void synth_apply(void)                   /* in the audio interrupt, before rendering */
{
    uint32_t k;
    while (sq_r != sq_w) {
        const synth_cmd_t *c = &sq[sq_r % 32u];
        switch (c->op) {
        case SC_SOUND: if (c->b) synth_role(c->ch, c->b - 1u); synth_sound(c->ch, c->a); break;   /* b: role + 1, 0 = kept */
        case SC_LEVEL: synth_level(c->ch, c->a, c->b); break;
        case SC_CH_OFF: synth_ch_off(c->ch); break;
        case SC_ALL_OFF: synth_all_off(); break;
        case SC_NOTE_ON: synth_on(c->ch, c->a, c->b); break;
        case SC_NOTE_OFF: synth_off(c->ch, c->a); break;
        case SC_FX: if (c->ch < NPART) for (k = 0; k < FX_N; k++) synth_fx(c->ch, k, fx_stage[c->ch][k]); break;
        case SC_TEMPO: synth_tempo((uint32_t)c->a | (uint32_t)c->b << 8); break;
        case SC_LIVE_ON: synth_live_on(c->ch, c->a, c->b); break;
        case SC_LIVE_OFF: synth_live_off(c->ch, c->a); break;
        case SC_VOICE: synth_voice(c->ch, c->a, c->b); break;
        case SC_MIX: synth_mix(c->ch, c->a, c->b); break;   /* (US-89) */
        case SC_ENV: synth_env(c->ch); break;           /* (US-101) */
        default: break;
        }
        sq_r++;
    }
}
