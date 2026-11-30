/* SPDX-License-Identifier: GPL-3.0-only */
/* US-65: the on-device composer. text2midi's composer (app/studio/engine/crates/t2m-compose) ported to C, with the
 * knowledge it reads for the 12 styles of the STYLE knob (firmware/gen/t2m_kb.h, made by tools/t2m_kb.py), then
 * Studio's MIDI -> piece fitting (studio/src/fit.rs), so a song made here is the song Studio makes of the same brief:
 * the same notes, byte for byte, when it fits 32 KB (tools/tests/test_gen.py proves it against studio-cli).
 * No malloc, no float (the few f64 steps are done in integers, bit for bit), fixed buffers only. */
#ifndef GEN_H
#define GEN_H
#include <stdint.h>

#define GEN_MAX_PARTS 8u
#define GEN_MAX_BARS 64u
#define GEN_MIN_TEMPO 30u
#define GEN_MAX_TEMPO 300u
#define GEN_MIN_CAP 32768u                      /* buf is also the composer's scratch: at least 32 KB */
#define GEN_WORK 32768u                          /* the work area the score is kept in (xfer.c's xf_buf when idle) */

enum { GEN_MAJ, GEN_MIN };
enum { GEN_ART_NORMAL, GEN_ART_LEGATO, GEN_ART_STACCATO, GEN_NART };
enum { GEN_EARG = -1, GEN_ESPACE = -2, GEN_EFULL = -3, GEN_EEMPTY = -4 };

typedef struct {
    uint8_t style;                              /* 0 .. GEN_NSTYLE-1 (gen_style_name) */
    uint8_t mood;                               /* GEN_MAJ, GEN_MIN */
    uint8_t key;                                /* tonic 0..11 = C..B */
    uint16_t tempo;                             /* BPM, GEN_MIN_TEMPO .. GEN_MAX_TEMPO */
    uint16_t bars;                              /* 1 .. GEN_MAX_BARS (at least the style's sections: fewer play that many) */
    uint8_t parts;                              /* 1 .. GEN_MAX_PARTS */
    uint8_t role[GEN_MAX_PARTS];                /* piece.h ROLE_*, part by part */
    uint8_t art[GEN_MAX_PARTS];                 /* (US-70) the brief's articulation, part by part: GEN_ART_* */
    uint8_t prog;                               /* (US-70) the brief's progression: 0 the style's own (in the mood),
                                                 * k: the knowledge base's k-th (gen_prog_name(k - 1)) */
    const char *name;                           /* the piece's name; 0 or "" = "<STYLE> <seed % 10000>" */
    uint8_t *work;                              /* GEN_WORK bytes of scratch, kept only while composing */
    uint32_t work_len;
} gen_opts_t;

/* A piece (.f1p, piece_check passes, at most min(cap, 32 KB)) composed from o and seed into buf; its length, or
 * GEN_E* (nothing past cap is ever written; buf's contents are then undefined). A score too big for the work area
 * is composed again with fewer bars; *bars_used (when given) says how many the piece has. */
int gen_song_bars(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap, uint32_t *bars_used);
int gen_song(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap);
uint32_t gen_nstyles(void);
const char *gen_style_name(uint32_t style);     /* "POP" .. "CINEMA"; 0 past the last */
uint32_t gen_style_tempo(uint32_t style);       /* the style's own tempo (BPM) */
uint32_t gen_style_mood(uint32_t style);        /* the style's own mood */
uint32_t gen_style_sections(uint32_t style);    /* how many sections its form has (the fewest bars it plays) */
uint32_t gen_nprogs(void);
/* (US-70, decision 97) a brief's own variety, drawn from seed: each part's articulation and the progression (the
 * style's own half the time, else another of the mood's). Same seed, same choices; a piece is still exactly what
 * text2midi makes of the brief these choices give (test_gen.py) */
void gen_vary(gen_opts_t *o, uint32_t seed);

#endif
