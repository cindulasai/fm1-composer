/* SPDX-License-Identifier: GPL-3.0-only */
/* sweet.c: (US-73, SPEC decision 100) the SWEET pack: 37 more sounds on the engines COMPOSER already has, as preset
 * rows only (no engine code). 24 from Skiff by illuminus5 (GPL-3.0), 3 from JIANT by Juan Ignacio Antonucci
 * (GPL-3.0), both built on Felucca (Leo Kuroshita, Hügelton Instruments); 10 original (fm1-composer). Each row: source,
 * file, original name and what changed in firmware/SWEET-PROVENANCE.md.
 *
 * What a row keeps: EDIT 1-8 (e[]), the ADSR, ENV -> FILTER and MONO, as the source has them (the engines' EDIT
 * parameters are the same, in the same order, in all three repos). Dropped (COMPOSER does not play them): the FX
 * sends and the pattern hint (the piece's effects are its own), Skiff's `more[]` (LFO, glide, ENV -> PITCH) and type
 * tag, JIANT's tag bits in MONO and its `xp` (VOICE words).
 *
 * Included by synth.c after the engines: the rows are COMPOSER's preset_t, const, in flash (not SLOOP's tables,
 * which sloop_presets_init copies into RAM). synth.c's sounds_init appends them after every engine's own presets, in
 * SWEET[] order: their ids start at 138 and no older id moves (a saved piece keeps its sounds). A sound here plays its
 * engine as any other (sounds[].e is the engine itself: the FM6 / PHYS pool, the voice caps, UNISON's spread). */

static const preset_t SW_ANALOG[] = {
    /* Skiff firmware/src/eng_analog.c */
    {"SILK STR", {4, 6, 64, 0, 92, 8, 0, 48}, {48, 90, 118, 72}, 6, 0},   /* STRINGS */
    {"SUNSET PAD", {4, 9, 55, 0, 74, 15, 0, 48}, {78, 90, 115, 92}, 10, 0},
    {"DARK STRS", {1, 4, 64, 6, 40, 34, 22, 40}, {100, 90, 120, 105}, 10, 0},   /* DARK STRINGS */
    {"BONE FLUTE", {2, 3, 30, 22, 84, 15, 0, 64}, {56, 80, 110, 64}, 6, 1},
    {"HERO BRASS", {0, 16, 64, 0, 50, 18, 8, 56}, {50, 75, 95, 55}, 44, 0},
    {"WAR HORN", {0, 5, 64, 4, 42, 12, 20, 64}, {72, 80, 110, 80}, 30, 1},
    /* original (fm1-composer): a breathy pan pipe, two sines a hair apart over a little filtered noise (the chiff) */
    {"PAN PIPE", {3, 4, 64, 26, 74, 8, 0, 48}, {14, 70, 104, 40}, 14, 0},
};
static const preset_t SW_PHASE[] = {
    /* Skiff firmware/src/eng_phase.c */
    {"SOFT KEYS", {3, 0, 30, 60, 6, 0, 0, 0}, {0, 85, 30, 60}, 0, 0},
    {"NEUTRINO", {3, 0, 20, 70, 0, 0, 0, 0}, {0, 80, 0, 75}, 0, 0},
    /* original (fm1-composer): a round lullaby bell, a resonant triangle ringing a double sine, a slow decay */
    {"LULLABY", {6, 4, 30, 70, 0, 1, 0, 0}, {0, 95, 0, 85}, 0, 0},
};
static const preset_t SW_TRIO[] = {
    /* Skiff firmware/src/eng_trio.c */
    {"NEON ARP", {1, 12, 0, 5, 0, 70, 35, 40}, {0, 66, 0, 45}, 36, 0},
    {"COLLIDER", {13, 0, 23, 9, 2, 60, 50, 64}, {0, 70, 0, 55}, 0, 0},
    /* original (fm1-composer): a dreamy pluck, three soft triangles an octave apart, the low-pass closing */
    {"DEW PLUCK", {4, 12, 0, 8, 0, 60, 20, 64}, {0, 75, 0, 70}, 30, 0},
};
static const preset_t SW_WHEEL[] = {
    /* Skiff firmware/src/eng_wheel.c */
    {"CATHEDRAL", {12, 2, 0, 0, 0, 6, 0, 0}, {48, 64, 127, 72}, 0, 0},
    {"CLARINET", {9, 0, 2, -5, 0, 0, 14, 1}, {24, 64, 120, 45}, 0, 1},
};
static const preset_t SW_LOFI[] = {
    /* Skiff firmware/src/eng_lofi.c */
    {"PHOTON", {2, 1, 64, 0, 16, 0, 0, 120}, {0, 70, 0, 40}, 0, 0},
    {"CHIP BELL", {2, 0, 20, 0, 30, 0, 0, 110}, {0, 70, 0, 50}, 0, 0},
};
static const preset_t SW_NOISE[] = {
    /* Skiff firmware/src/eng_noise.c */
    {"OCEAN", {NZ_ANLG, 50, 60, 20, 0, 0, 40, 0}, {100, 90, 120, 110}, 0, 0},
};
static const preset_t SW_FM6[] = {
    /* Skiff firmware/src/eng_fm6.c (the factory slot F2: COMPOSER's felucca_fm6.h has the same eight) */
    {"GRAVE BELL", {0, 0, 6, 0, 20, 0, 30, 1}, {0, 0, 127, 0}, 0, 0},
    {"ISOTOPE", {0, 0, 14, 3, -10, 0, 50, 1}, {0, 0, 127, 0}, 0, 0},   /* (MRAT +2: ~110 cents flat here) */
    /* original (fm1-composer): the tine EP softened, less index and a shorter one, a touch of detune */
    {"VELVET EP", {0, 0, -36, 0, -20, 0, 8, 0}, {0, 0, 127, 0}, 0, 0},
    /* original (fm1-composer): a celesta, the wooden bars made metal (the modulators a ratio up), softly struck */
    {"SNOW BELL", {0, 0, -20, 3, -24, 0, 4, 5}, {0, 0, 127, 0}, 0, 0},
};
static const preset_t SW_PHYS[] = {
    /* Skiff firmware/src/eng_phys.c */
    {"HARPSICHRD", {PM_STRING, 38, 112, 76, 10, 127, 0, 24}, {0, 100, 127, 50}, 0, 0},   /* HARPSICHORD; STRC 44: flat */
    {"UPRIGHT", {PM_STRING, 40, 60, 90, 20, 127, 0, 60}, {0, 100, 127, 40}, 0, 1},   /* (STRC 60: a semitone flat) */
    /* original (fm1-composer): a music box, bright harmonic tines ringing on, a small click */
    {"TINE BOX", {PM_MODAL, 36, 112, 104, 8, 96, 0, 20}, {0, 100, 127, 80}, 0, 0},
    /* original (fm1-composer): a felt piano, a string struck soft and dark near its end, the felt's thump */
    {"FELT PNO", {PM_STRING, 36, 30, 90, 12, 90, 0, 40}, {0, 100, 127, 46}, 0, 0},
    /* original (fm1-composer): a kalimba / mbira, a bright tine struck hard near its end, its click */
    {"MBIRA", {PM_MODAL, 36, 80, 76, 30, 110, 0, 50}, {0, 100, 127, 56}, 0, 0},
    /* original (fm1-composer): a glass harp, rubbed rims: the modal bank bowed, bright, ringing on */
    {"GLASS HARP", {PM_MODAL, 34, 100, 112, 25, 90, 70, 0}, {40, 90, 127, 80}, 0, 0},
};
static const preset_t SW_VOICE[] = {
    /* Skiff firmware/src/eng_formant.c */
    {"VOX LEAD", {32, 0, 0, 2, 90, 8, 72, 0}, {6, 70, 105, 55}, 0, 1},
    {"WHISPER", {0, 95, 88, 3, 50, 120, 50, 0}, {50, 90, 110, 90}, 0, 0},
    {"CRYPT CHR", {112, 0, 0, -3, 34, 30, 64, 14}, {90, 90, 118, 100}, 0, 0},   /* CRYPT CHOIR */
    {"MONK CHANT", {95, 0, 96, -5, 80, 12, 80, 0}, {50, 80, 115, 85}, 0, 1},
    {"DREAM CHR", {0, 20, 0, 3, 55, 45, 55, 8}, {80, 90, 118, 95}, 0, 0},      /* DREAM CHOIR */
    /* JIANT firmware/src/eng_formant.c */
    {"OOH PAD", {80, 100, 50, 0, 55, 25, 55, 0}, {70, 90, 115, 95}, 0, 0},
    {"CHANT", {20, 60, 100, -12, 70, 15, 65, 10}, {30, 90, 110, 80}, 0, 0},
    {"TALK WAH", {10, 110, 40, 0, 110, 4, 85, 0}, {2, 65, 95, 40}, 0, 1},      /* TALK BOX */
    /* original (fm1-composer): a warm choir pad, an "oh" turning slowly to "ah", formants a little low, some breath */
    {"WARM CHOIR", {85, 60, 30, -2, 45, 35, 50, 6}, {90, 90, 118, 100}, 0, 0},
};

typedef struct { const engine_t *e; const preset_t *pr; uint8_t n; } sweet_t;
static const sweet_t SWEET[] = {               /* (the ids' order: never insert, only append) */
    {&ENG_ANALOG, SW_ANALOG, NELEM(SW_ANALOG)}, {&ENG_PHASE, SW_PHASE, NELEM(SW_PHASE)},
    {&ENG_TRIO, SW_TRIO, NELEM(SW_TRIO)},       {&ENG_WHEEL, SW_WHEEL, NELEM(SW_WHEEL)},
    {&ENG_LOFI, SW_LOFI, NELEM(SW_LOFI)},       {&ENG_NOISE, SW_NOISE, NELEM(SW_NOISE)},
    {&ENG_FM6, SW_FM6, NELEM(SW_FM6)},          {&ENG_PHYS, SW_PHYS, NELEM(SW_PHYS)},
    {&ENG_FORMANT, SW_VOICE, NELEM(SW_VOICE)},
};
#define SWEET_FIRST 138u                        /* the first SWEET id: every sound before it as v25 had it */

/* (US-75, SPEC decision 102) SWEET pack 2: two more sample sets and SLOOP's GRAIN engine (synth.c, eng_grain.c).
 * SAMPLE: VIBES (VCSL) and FLUTE (VSCO-2 CE), SLOOP's CC0 sets (assets/samples-cc0, tools/gen_samples.py writes their
 * rows: SMP_PRESET_TABLE2). GRAIN: four rows from Skiff by illuminus5 (GPL-3.0, from Felucca), four from SLOOP (GPL-3.0-only,
 * Leo Kuroshita, Hügelton Instruments), two original (fm1-composer); each row's source, original name and what changed
 * in firmware/SWEET-PROVENANCE.md. SRC is COMPOSER's set: 0 PIANO, 1 STRGS, 2 HORNS, 3 VIBES, 4 FLUTE (the sources
 * number their own sets otherwise: renumbered). Kept: EDIT 1-8, ADSR, ENV -> FILTER, MONO; dropped: sends, pattern,
 * tags, as SWEET. Left out on purpose (near a row here by ear: the same set, the same idea): SLOOP's PNO FREEZE (as
 * FROZEN), SHIMMER (as Skiff's SHIMMER), LOFI CLOUD (as PIANO HAZE), DRONE (a dark horn drone, not sweet). */
static const preset_t SW_GRAIN[] = {
    /* name, {SRC, POS, SIZE, DENS, PTCH, SPRD, RAND, TONE}, {A D S R}, fenv, mono */
    /* Skiff firmware/src/eng_grain.c */
    {"CLOUD PAD", {4, 50, 92, 88, 0, 40, 14, 100}, {70, 90, 120, 90}, 0, 0},     /* (Skiff SRC 2: its FLUTE) */
    {"FROZEN", {0, 40, 108, 72, 0, 0, 10, 92}, {50, 100, 127, 100}, 0, 0},
    {"SHIMMER", {0, 30, 70, 100, 12, 30, 24, 110}, {30, 90, 110, 90}, 0, 0},
    {"PIANO HAZE", {0, 20, 100, 80, 0, 50, 20, 90}, {70, 90, 120, 100}, 0, 0},
    /* SLOOP firmware/src/eng_grain.c */
    {"VIBE HAZE", {3, 30, 100, 90, 0, 25, 10, 90}, {50, 100, 120, 95}, 0, 0},    /* (SLOOP SRC 2) */
    {"FLUTE DUST", {4, 50, 108, 72, 0, 10, 10, 85}, {50, 100, 127, 100}, 0, 0},  /* (SLOOP SRC 5) */
    {"STR CLOUD", {1, 40, 100, 90, 0, 30, 12, 80}, {70, 100, 120, 95}, 0, 0},    /* (SLOOP SRC 4) */
    {"HORN CLOUD", {2, 30, 100, 90, 0, 30, 15, 90}, {70, 100, 120, 95}, 0, 0},   /* (SLOOP SRC 3) */
    /* original (fm1-composer): a vibraphone's strike an octave up, short dense grains near the mallet: a blooming bell pad */
    {"BELL BLOOM", {3, 12, 80, 104, 12, 18, 6, 104}, {40, 100, 118, 96}, 0, 0},
    /* original (fm1-composer): flutes an octave down, long soft grains over the breath, the top rolled off */
    {"LOW FLUTES", {4, 45, 116, 96, -12, 28, 8, 70}, {80, 100, 124, 100}, 0, 0},
};
static const sweet_t SWEET2[] = {              /* (the ids' order: never insert, only append) */
    {&ENG_SAMPLE, SMP_PRESET_TABLE2, NELEM(SMP_PRESET_TABLE2)}, {&ENG_GRAIN, SW_GRAIN, NELEM(SW_GRAIN)},
};
#define SWEET2_FIRST 175u                       /* the first SWEET 2 id: every sound before it as v27 had it */

/* (US-80, SPEC decision 107) the singing voices: JIANT's VOICE in WORDS mode (engines/eng_sing.c, JIANT's sing.c and
 * formant_word_render), five sounds in VOICES. Four of JIANT's (firmware/src/eng_formant.c, by Juan Ignacio Antonucci,
 * GPL-3.0), one original (fm1-composer); each row's source, original name and what changed in
 * firmware/SWEET-PROVENANCE.md. EDIT 2 (JIANT's THEME) is WORDS here: the lyric (engines/sing_words.h, from
 * assets/sing/lyrics.txt) and its language, what JIANT's WORDS(LANG, LYRIC) gave; the rest as JIANT has it. */
static const preset_t SW_SING[] = {
    /* name, {POS, WORDS, ARTIC, SHIFT, BUZZ, BRTH, Q, LOOP}, {A D S R}, fenv, mono */
    /* JIANT firmware/src/eng_formant.c */
    {"SINGER EN", {0, 0, 0, 0, 84, 6, 72, 0}, {24, 70, 112, 72}, 0, 1},      /* WORDS LOVE (JIANT: W3, the dice) */
    {"SCAT EN", {0, 1, 0, 0, 96, 4, 76, 0}, {16, 60, 100, 60}, 0, 1},        /* WORDS SCAT (JIANT: S1, the dice) */
    {"UTA JA", {0, 2, 0, 5, 76, 8, 74, 0}, {24, 70, 112, 70}, 0, 1},         /* WORDS UTA (JIANT: W4) */
    {"WORD CHOIR", {0, 3, 16, 0, 45, 20, 62, 0}, {60, 90, 115, 85}, 0, 0},   /* WORDS CORO (JIANT: W5) */
    /* original (fm1-composer): a lullaby choir, "u a lu la" sung soft and breathy, the consonants slurred */
    {"OOH AH", {0, 4, 40, 2, 40, 30, 58, 0}, {70, 90, 118, 95}, 0, 0},
};
static const sweet_t SWEET3[] = {              /* (the ids' order: never insert, only append) */
    {&ENG_SING, SW_SING, NELEM(SW_SING)},
};
#define SWEET3_FIRST 187u                       /* the first singing voice's id: every sound before it as v32 had it */

/* (US-93, SPEC decision 120) DRONES: twelve heavy analog drones, all original (fm1-composer), on the ANALOG engine as
 * preset rows only: long swells, full sustain, long tails; detuned oscillators beating, the sub, hard sync, drive and
 * resonance for the raw weight. A category of their own (synth.c CAT_DRONES); EVOLVE never picks them (a part keeps
 * one only when you choose it). Ids from 192, after everything: no older id moves. */
static const preset_t SW_DRONE[] = {
    /* name, {WAVE, DTN, MIX, NOISE, CUT, RES, DRIVE, KTRK}, {A D S R}, fenv, mono */
    {"RAW DRONE", {0, 14, 64, 0, 72, 30, 64, 32}, {44, 90, 127, 110}, 8, 0},     /* two saws 14 cents apart, driven */
    {"SUB DRONE", {AW_SUB, 6, 104, 0, 56, 22, 52, 16}, {40, 90, 127, 106}, 6, 0}, /* a saw over its octave-down square */
    {"DIRT DRONE", {0, 22, 64, 12, 82, 40, 100, 32}, {32, 90, 127, 100}, 4, 0},   /* saws wide, a hiss, the drive full */
    {"DARK DRONE", {1, 16, 30, 0, 46, 52, 100, 0}, {56, 90, 127, 116}, 12, 0},     /* squares, the filter low and ringing */
    {"PWM DRONE", {4, 18, 50, 0, 66, 26, 46, 32}, {44, 90, 127, 110}, 6, 0},      /* pulse widths drifting apart */
    {"SYNC FIFTH", {AW_SYNC, 37, 70, 0, 76, 34, 80, 32}, {40, 90, 127, 106}, 10, 0}, /* OSC 2 synced a fifth up */
    {"SYNC OCT", {AW_SYNC, 64, 60, 0, 70, 30, 76, 32}, {44, 90, 127, 108}, 14, 0},   /* OSC 2 synced an octave up */
    {"RUMBLE", {AW_SUB, 0, 127, 22, 30, 62, 92, 0}, {50, 90, 127, 120}, 0, 0},     /* the sub loud, low, a growl of noise */
    {"BUZZ DRONE", {1, 30, 30, 0, 88, 16, 110, 32}, {28, 90, 127, 92}, 0, 0},     /* squares a third of a semitone apart, clipped */
    {"WIND DRONE", {0, 10, 64, 40, 58, 66, 80, 16}, {64, 90, 127, 122}, 6, 0},   /* saws in a resonant howl of noise */
    {"RESO DRONE", {0, 6, 64, 0, 44, 106, 62, 64}, {48, 90, 127, 112}, 20, 0},   /* the resonance near singing */
    {"TRI DRONE", {2, 13, 52, 0, 92, 10, 104, 32}, {44, 90, 127, 110}, 0, 0},      /* triangles driven into warmth */
};
static const sweet_t SWEET4[] = {              /* (the ids' order: never insert, only append) */
    {&ENG_ANALOG, SW_DRONE, NELEM(SW_DRONE)},
};
#define SWEET4_FIRST 192u                       /* the first drone's id: every sound before it as v44 had it */
