/* SPDX-License-Identifier: GPL-3.0-only */
/* US-65: the on-device composer. text2midi's composer (app/studio/engine/crates/t2m-compose) ported to C, with the
 * knowledge it reads for the 12 styles of the STYLE knob (US-79: and the FM-1's own 6 after them) (firmware/gen/t2m_kb.h, made by tools/t2m_kb.py), then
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
#define GEN_PART_MIN 16384u                     /* (US-71) gen_part's buf: at least 16 KB */
#define GEN_MAX_ENERGY 2                        /* (US-77) gen_opts_t.energy: -2 .. +2 */
#define GEN_MORPH_GROOVES 8u                    /* (US-77) gen_morph's grooves: 0 (as composed) .. 7 */

enum { GEN_MAJ, GEN_MIN };
enum { GEN_ART_NORMAL, GEN_ART_LEGATO, GEN_ART_STACCATO, GEN_NART };
#include "idea.h"                              /* (US-82) gen_idea_t */

enum { GEN_EARG = -1, GEN_ESPACE = -2, GEN_EFULL = -3, GEN_EEMPTY = -4, GEN_ENOPART = -5 };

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
    int8_t energy;                              /* (US-77) MORPH's DENSITY -GEN_MAX_ENERGY..+: 0 = text2midi's own; else
                                                 * the drum pattern band, chord stabs / comping, the arp's rate and the
                                                 * lead's note lengths and rests move busier (+) or sparser (-) */
    uint8_t flow;                               /* (US-77) MORPH's CHORDS: 1 = the progression flows on from one section
                                                 * into the next (0: each section starts it again, as text2midi) */
    const gen_idea_t *idea;                     /* (US-82) 0 (or no notes): text2midi's own; else the lead (or the first
                                                 * melodic part) states it at the start of each of its sections but a
                                                 * bridge / break, then varies and answers it; every other part as 0 */
} gen_opts_t;

/* A piece (.f1p, piece_check passes, at most min(cap, 32 KB)) composed from o and seed into buf; its length, or
 * GEN_E* (nothing past cap is ever written; buf's contents are then undefined). A score too big for the work area
 * is composed again with fewer bars; *bars_used (when given) says how many the piece has. */
int gen_song_bars(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap, uint32_t *bars_used);
int gen_song(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap);
uint32_t gen_nstyles(void);
const char *gen_style_name(uint32_t style);     /* "POP" .. "CINEMA", (US-79) "AMBIENT" .. "CHIP"; 0 past the last */
uint32_t gen_style_tempo(uint32_t style);       /* the style's own tempo (BPM) */
uint32_t gen_style_mood(uint32_t style);        /* the style's own mood */
uint32_t gen_style_sections(uint32_t style);    /* how many sections its form has (the fewest bars it plays) */
uint32_t gen_nprogs(void);
/* (US-70, decision 97) a brief's own variety, drawn from seed: each part's articulation and the progression (the
 * style's own half the time, else another of the mood's). Same seed, same choices; a piece is still exactly what
 * text2midi makes of the brief these choices give (test_gen.py) */
void gen_vary(gen_opts_t *o, uint32_t seed);
/* (US-71, decision 98) a new take of one part of the song o, seed made in bars bars (gen_song_bars' *bars_used): the
 * part that piece's channel record chrec (piece.h: role, sound, src) was written from, composed alone, its draws
 * salted by take (1, 2 ..: each its own take, the same take the same notes) and its articulation drawn again; every
 * other part, the chords and the form are not composed. Written to buf as a piece of that one channel (piece_check
 * passes); its length, or GEN_E* (GEN_ENOPART: no part of the song wrote such a channel; GEN_EFULL: too many notes
 * for buf; GEN_EEMPTY: this take has none). buf (cap >= GEN_PART_MIN) is all its memory: o->work is not used */
int gen_part(const gen_opts_t *o, uint32_t seed, uint32_t bars, const uint8_t *chrec, uint32_t take, uint8_t *buf, uint32_t cap);

/* (US-77, decision 104) MORPH: the whole song o, seed in bars bars (gen_song_bars' *bars_used), composed again in buf
 * alone (cap >= GEN_MIN_CAP; o->work not used: the score in buf's first half, the piece in the other), named name.
 * groove 0 and o as composed: gen_song_bars' very bytes; groove g (1 .. GEN_MORPH_GROOVES-1): the bass and lead parts'
 * draws salted by g (a new bass line and lead, each groove its own), every other part as o makes it. Its length, or
 * GEN_E* (GEN_EFULL: the score or the piece does not fit buf whole: never a piece cut shorter) */
int gen_morph(const gen_opts_t *o, uint32_t seed, uint32_t bars, uint32_t groove, const char *name, uint8_t *buf, uint32_t cap);
/* (US-77) MORPH's CHORDS: the steps o's style and mood can take, and step k into o (0, or past the last: o as it is;
 * then the mood's other progressions, the knowledge base's order, never o's own; last o's own; each flowing on across
 * sections, o->flow, where text2midi starts it again in each) */
uint32_t gen_morph_nchords(const gen_opts_t *o);
void gen_morph_chords(gen_opts_t *o, uint32_t k);

/* (US-82) the key an idea was played in, as key * 2 + mood (NEW SONG's km): its notes' pitch classes, weighted by
 * length (and extra[12], when given: the weight of notes played but not kept, a chord's lower notes), against each
 * major / minor scale, the tonic and its fifth weighing more, the last note's bass on the tonic more still; a tie with
 * km (the key set now) keeps km. No notes: km */
uint32_t gen_idea_key(const gen_idea_t *d, const uint8_t *extra, uint32_t km);

#endif
