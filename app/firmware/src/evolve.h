/* SPDX-License-Identifier: GPL-3.0-only */
/* evolve.h (US-87, decision 112): EVOLVE, a playing piece that grows forever from itself. Rule-based musical
 * development (no AI, no outside randomness): the piece is the seed. See evolve.c. */
#ifndef EVOLVE_H
#define EVOLVE_H
#include <stdint.h>

enum { EP_AUTO, EP_GROW, EP_DREAM, EP_REMIX, EP_JAZZ, EP_CINEMA, EP_MINIMAL, EP_N };   /* personalities (KNOB4) */
/* the moves: one part's notes, one part's sound, or a chapter step (each is one change, at a phrase boundary) */
enum { EK_NONE, EK_SEQ, EK_INV, EK_RETRO, EK_AUG, EK_DIM, EK_FRAG, EK_ORN, EK_HOME, EK_CALL, EK_EXT, EK_VOICE,
       EK_BORROW, EK_DUP, EK_DDN, EK_SYNC, EK_HALF, EK_DOUBLE, EK_ACCENT, EK_FILL, EK_RESTORE, EK_THIN, EK_BUILD,
       EK_LIFT, EK_PHASE, EK_SOUND, EK_CHAPTER, EK_N };
enum { EV_F_KEYS, EV_F_EKEYS, EV_F_MALLETS, EV_F_STRINGS, EV_F_BRASS, EV_F_VOICE, EV_F_SYNTH, EV_F_PAD, EV_F_FX,
       EV_F_DRUMS, EV_F_N };                    /* sound families (evolve_prof.h) */
#define EV_MOTIF 12u
#define EV_HIST 16u
#define EV_LABEL 32u
#define EV_NONE 255u

/* a sound's profile: roles it suits (bits: 1 bass, 2 chords, 4 lead, 8 pad, 16 arp, 32 counter, 64 perc, 128 drums),
 * family, brightness 0..7, attack 0..2 (soft, medium, hard), register 0..2 (low, mid, high), loudness (dB) */
typedef struct { uint8_t roles, fam_reg, bri_att; int8_t loud; } ev_prof_t;

typedef struct {
    uint8_t ch, kind, snd, vol;                 /* the part, the move; a sound move: its sound and level (else EV_NONE) */
    uint8_t mute;                               /* EVOLVE's mutes after it (thin / build) */
    int8_t param;
} ev_move_t;

typedef struct {
    uint8_t pers, cur;                          /* the personality chosen (EP_AUTO: rotates), the one at work */
    uint8_t style;                              /* gen.c's style (0..17), EV_NONE: not composed here (no palette filter) */
    uint8_t key, smask_lo, smask_hi;            /* the key's tonic 0..11 (with any lift), its scale as a 12-bit mask */
    uint8_t lift;                               /* semitones the key is lifted now (0: home) */
    uint8_t nch, mel, chords, drums, nmotif;    /* channels; the melody, chords, drums parts (EV_NONE: none) */
    uint8_t chapter, chap_moves, lift_chap, lift_moves, migrate, chap_id;   /* chapters so far; the one now (its palette) */
    uint8_t mute, alive;                        /* parts EVOLVE has thinned out; the piece has notes */
    uint8_t hand;                               /* (US-95) parts whose sound was picked by hand: no sound move there */
    uint8_t lo[8], hi[8], role[8], snd[8], vol[8], pan[8];   /* each part's register, role, sound, level, pan */
    uint8_t mp[EV_MOTIF];                       /* the motif: the melody's first notes (pitch, tick, length) */
    uint16_t md[EV_MOTIF];
    uint32_t mt[EV_MOTIF];
    uint32_t len, rng, moves, since_motif;      /* the piece's length (ticks); the walker; moves made; bars without the motif */
    uint16_t hist[EV_HIST];                     /* recent moves (kind, part, param): never again soon */
    uint8_t hpos, every, steps0;                /* bars between moves (by personality); the melody's % of steps */
    uint8_t next_kind, next_ch, last_kind, last_ch;
    int8_t next_param;
    uint32_t state;                             /* the last move's state (kind, part, param, chapter, personality) */
    int (*fits)(uint32_t ch, uint32_t snd);     /* 1: the synth can switch channel ch to sound snd (engine pool); 0: none */
    char label[EV_LABEL], next_label[EV_LABEL];
} ev_t;

void ev_begin(ev_t *e, const uint8_t *piece, uint32_t style, uint32_t pers, const uint8_t *snd);
void ev_set_pers(ev_t *e, uint32_t pers);
/* the next move, decided (not made): next_kind / next_ch / next_label */
void ev_plan(ev_t *e, const uint8_t *cur);
/* make the planned move (another when it cannot be made). cur: the playing piece; orig (olen B, 0: none): the piece as
 * it was when EVOLVE began; out (cap B): where a new piece is written. Returns its length (a note move), 0 (a sound,
 * mute or chapter move: m says what), or < 0 (nothing could change). Then plans the next one */
int ev_make(ev_t *e, const uint8_t *cur, const uint8_t *orig, uint32_t olen, uint8_t *out, uint32_t cap, ev_move_t *m);
const char *ev_pers_name(uint32_t p);
const char *ev_chapter_name(const ev_t *e);
/* (US-88) what the screen shows: the personality at work, the chapter, the last move made and the next one planned:
 * each its words, the part it changes (MELODY, BASS .., A NEW CHAPTER, THE KEY; "" none), that part, its kind */
typedef struct { const char *pers, *chapter, *last, *next, *last_part, *next_part; uint8_t last_ch, last_kind, next_ch, next_kind; } ev_view_t;
void ev_view(const ev_t *e, ev_view_t *v);
#endif
