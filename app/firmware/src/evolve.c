/* SPDX-License-Identifier: GPL-3.0-only */
/* evolve.c (US-87, decision 112): EVOLVE. A playing piece grows forever from itself, one change at a time, at a phrase
 * boundary. Rule-based musical development, not AI: every note comes from the piece's own notes, chords, rhythm and
 * sounds; the walker that picks the moves is seeded by a hash of the piece's notes (no outside randomness).
 *
 * A move is ONE of: the notes of one part (a transformation), the sound of one part (re-orchestration), one part
 * thinned out or brought back, the key lifted (rarely, and back home), or a chapter step (the palette the parts
 * migrate to). Moves are cumulative from what plays now; the melody's opening (the motif) is kept in the call half of
 * each phrase and brought home whenever it has been gone too long, so the song stays recognisable.
 *   melody: a step up / down (sequence), upside down (diatonic inversion around the motif's first note), backwards
 *     (retrograde of the answer's pitches), stretched (augmentation: the call slowed into the answer), doubled up
 *     (diminution: the call twice as fast), the hook chopped (fragmentation), ornaments (passing / neighbour tones on
 *     weak beats), the theme comes home. Always in key, in the part's register, leaps folded to an octave at most.
 *   other parts: answer / echo the melody's call an octave away (call and response), chords grow a 7th / 9th / sus,
 *     borrow a iv / IV / bVII, find closer voicings (nearest voicing, at most 7 semitones of movement per change),
 *     busier / thinner, pushed a 16th early (syncopation), phasing (a short loop length, US-25), back to the part as
 *     the song had it (from the original, when kept).
 *   drums (never transposed): half-time, double-time hats, accents on the melody's rhythm, fills at phrase ends.
 *   sounds: a neighbour of the part's sound (evolve_prof.h: same role, brightness +-2, family same or adjacent, never a
 *     sound another part uses, LEAD and CHORDS in different categories, loudness matched by the channel level, only
 *     sounds of the style's palettes and its related styles' (feel.c FEEL_PAL), the engine pool permitting).
 * Personalities weigh the moves: GROW, DREAM, REMIX, JAZZ, CINEMA, MINIMAL; AUTO turns from one to the next every two
 * chapters. RAM: ev_t (~200 B, the caller's); notes are worked on in the caller's out buffer (its top), never more. */
#include <stdint.h>
#include "piece.h"
#include "evolve.h"
#ifdef __clang__
#pragma clang attribute push (__attribute__((minsize)), apply_to = function)   /* (US-88: the smallest code; it runs
                                                 * once a phrase, in the UI loop, never in the audio interrupt) */
#endif

/* ---- (US-88) TUNE BY EAR: each personality's constants, in one place ----
 * every: bars between moves (a move lands on the next phrase line after it); chap: moves between chapters;
 * fav: the chapter it turns to first (when the style has it); w: how much each move is wanted (0 never, 1 rare, 7 a lot;
 * a part or move heard just before is wanted less, evolve.c ev_choose). Changing a number changes the moves: the 88.2
 * digest (tests/evolve_test.c) then says so, and EV_DIGEST is recorded again once the change is heard and kept. */
enum { CH_WARM, CH_DREAMY, CH_ELECTRIC, CH_CINEMATIC, CH_BRIGHT, CH_N };
typedef struct { uint8_t every, chap, fav, w[EK_N]; } ev_tune_t;
static const ev_tune_t EV_TUNE[EP_N] = {
    /*                         - SEQ INV RET AUG DIM FRG ORN HOM CAL EXT VOI BOR DUP DDN SYN HLF DBL ACC FIL RES THN BLD LFT PHS SND CHP */
    /*AUTO*/   {8, 6, CH_N,         {0, 3,  2,  1,  2,  2,  2,  2,  0,  5,  4,  3,  1,  3,  2,  2,  2,  2,  2,  3,  2,  2,  3,  1,  1,  5,  0}},
    /*GROW*/   {8, 6, CH_BRIGHT,    {0, 4,  2,  1,  1,  2,  1,  2,  0,  7,  6,  3,  1,  5,  0,  1,  0,  4,  3,  4,  2,  0,  6,  2,  0,  5,  0}},
    /*DREAM*/  {8, 5, CH_DREAMY,    {0, 2,  2,  2,  7,  0,  1,  1,  0,  5,  3,  3,  1,  0,  5,  0,  3,  0,  0,  0,  3,  3,  2,  0,  1,  6,  0}},
    /*REMIX*/  {4, 8, CH_ELECTRIC,  {0, 2,  1,  1,  0,  5,  7,  0,  0,  2,  1,  1,  0,  5,  2,  4,  4,  4,  3,  5,  2,  4,  4,  1,  0,  4,  0}},
    /*JAZZ*/   {8, 6, CH_WARM,      {0, 3,  2,  2,  1,  2,  1,  6,  0,  6,  6,  4,  3,  1,  1,  6,  1,  1,  3,  2,  2,  1,  1,  0,  0,  4,  0}},
    /*CINEMA*/ {8, 5, CH_CINEMATIC, {0, 3,  3,  1,  5,  0,  1,  1,  0,  4,  4,  4,  2,  1,  2,  0,  3,  0,  0,  2,  2,  2,  4,  2,  0,  7,  0}},
    /*MINIMAL*/{12, 5, CH_DREAMY,   {0, 2,  1,  2,  1,  1,  5,  0,  0,  2,  1,  2,  0,  1,  4,  2,  1,  1,  1,  0,  2,  3,  3,  0,  6,  3,  0}}};

#define EVP(r, f, b, a, g, l, e, p) {r, (uint8_t)((f) | (g) << 4), (uint8_t)((b) | (a) << 4), l}
#include "evolve_prof.h"
#undef EVP

#define EV_BAR (4u * PIECE_PPQ)
#define EV_CB 64u                               /* chord masks kept for bars 0..63 (bar % 64 past it) */
#define EV_MAXN 4096u
#ifdef __clang__                                /* (US-88) one copy, called, is smaller than many inlined; the
                                                 * composer's EVOLVE hooks the smallest code too */
#define EV_NI __attribute__((noinline, minsize))
#else
#define EV_NI __attribute__((noinline))
#endif
enum { EV_RB = 1, EV_RC = 2, EV_RL = 4, EV_RP = 8, EV_RA = 16, EV_RCO = 32, EV_RPE = 64, EV_RD = 128 };
typedef struct { uint32_t t; uint16_t d; uint8_t p, v; } ev_note_t;

static uint32_t ev_r16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static EV_NI uint32_t ev_r32(const uint8_t *p) { return ev_r16(p) | ev_r16(p + 2) << 16; }
static void ev_w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static EV_NI void ev_w32(uint8_t *p, uint32_t v) { ev_w16(p, v & 0xFFFFu); ev_w16(p + 2, v >> 16); }
static uint32_t ev_mix(uint32_t h) { h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16; return h; }
static uint32_t ev_rand(ev_t *e)                /* xorshift32: full period over the nonzero words */
{
    uint32_t x = e->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return e->rng = x;
}

/* SLOOP's scales (piece.h's scale field), as live.c's SCALE_MASK */
static const uint16_t EV_SCALE[16] = {0xFFF, 0xAB5, 0x5AD, 0x6AD, 0x6B5, 0x295, 0x4A9, 0x9AD, 0x5AB, 0xAD5, 0x56B, 0xAAD,
                                      0x4E9, 0x555, 0x6DB, 0xB6D};
/* families adjacent to each family, as bits */
static const uint16_t EV_ADJ[EV_F_N] = {
    1u << EV_F_KEYS | 1u << EV_F_EKEYS | 1u << EV_F_MALLETS | 1u << EV_F_STRINGS,
    1u << EV_F_EKEYS | 1u << EV_F_KEYS | 1u << EV_F_SYNTH | 1u << EV_F_MALLETS | 1u << EV_F_PAD,
    1u << EV_F_MALLETS | 1u << EV_F_KEYS | 1u << EV_F_EKEYS | 1u << EV_F_SYNTH,
    1u << EV_F_STRINGS | 1u << EV_F_KEYS | 1u << EV_F_PAD | 1u << EV_F_BRASS | 1u << EV_F_VOICE,
    1u << EV_F_BRASS | 1u << EV_F_STRINGS | 1u << EV_F_VOICE | 1u << EV_F_SYNTH,
    1u << EV_F_VOICE | 1u << EV_F_PAD | 1u << EV_F_STRINGS | 1u << EV_F_BRASS,
    1u << EV_F_SYNTH | 1u << EV_F_EKEYS | 1u << EV_F_PAD | 1u << EV_F_BRASS | 1u << EV_F_MALLETS,
    1u << EV_F_PAD | 1u << EV_F_STRINGS | 1u << EV_F_VOICE | 1u << EV_F_SYNTH | 1u << EV_F_EKEYS,
    1u << EV_F_FX, 1u << EV_F_DRUMS};

/* chapters: palettes the parts migrate to, each a family preference (0..3) and a brightness */
static const char *const EV_CHAP_NAME[CH_N] = {"WARM", "DREAMY", "ELECTRIC", "CINEMATIC", "BRIGHT"};
static const uint8_t EV_CHAP_FAM[CH_N][EV_F_N] = {
    {3, 3, 1, 2, 2, 1, 0, 1, 0, 2}, {1, 2, 3, 1, 0, 2, 1, 3, 0, 2}, {0, 2, 1, 0, 0, 1, 3, 2, 0, 2},
    {1, 0, 1, 3, 3, 3, 0, 2, 0, 2}, {2, 2, 3, 1, 2, 1, 2, 0, 0, 2}};
static const uint8_t EV_CHAP_BRI[CH_N] = {3, 2, 5, 3, 6};
/* by gen.c's style: its chapters in order, and the styles whose palettes it may borrow (so LOFI never goes CHIP) */
#define EV_NSTYLE 18u
static const uint8_t EV_CHAP[EV_NSTYLE][4] = {
    {CH_WARM, CH_DREAMY, CH_ELECTRIC, CH_CINEMATIC}, {CH_WARM, CH_BRIGHT, CH_CINEMATIC, CH_DREAMY},
    {CH_ELECTRIC, CH_DREAMY, CH_WARM, CH_BRIGHT}, {CH_ELECTRIC, CH_DREAMY, CH_BRIGHT, CH_CINEMATIC},
    {CH_DREAMY, CH_CINEMATIC, CH_ELECTRIC, CH_WARM}, {CH_WARM, CH_DREAMY, CH_CINEMATIC, CH_BRIGHT},
    {CH_WARM, CH_DREAMY, CH_CINEMATIC, CH_DREAMY}, {CH_WARM, CH_BRIGHT, CH_ELECTRIC, CH_DREAMY},
    {CH_WARM, CH_DREAMY, CH_CINEMATIC, CH_BRIGHT}, {CH_WARM, CH_BRIGHT, CH_DREAMY, CH_ELECTRIC},
    {CH_WARM, CH_DREAMY, CH_CINEMATIC, CH_BRIGHT}, {CH_CINEMATIC, CH_DREAMY, CH_WARM, CH_BRIGHT},
    {CH_DREAMY, CH_CINEMATIC, CH_WARM, CH_ELECTRIC}, {CH_ELECTRIC, CH_DREAMY, CH_CINEMATIC, CH_BRIGHT},
    {CH_WARM, CH_DREAMY, CH_ELECTRIC, CH_CINEMATIC}, {CH_WARM, CH_BRIGHT, CH_ELECTRIC, CH_DREAMY},
    {CH_ELECTRIC, CH_DREAMY, CH_BRIGHT, CH_CINEMATIC}, {CH_BRIGHT, CH_ELECTRIC, CH_DREAMY, CH_BRIGHT}};
static const uint8_t EV_REL[EV_NSTYLE][3] = {   /* POP ROCK HOUSE TECHNO TRAP BOOMBAP LOFI FUNK JAZZ REGGAE BOSSA CINEMA
                                                 * AMBIENT DNB RNB AFRO SYNTHWV CHIP */
    {14, 16, 11}, {7, 0, 11}, {3, 0, 13}, {2, 13, 16}, {5, 14, 12}, {6, 8, 7}, {5, 8, 12}, {15, 14, 8}, {10, 14, 6},
    {15, 7, 10}, {8, 6, 9}, {12, 0, 8}, {11, 6, 10}, {3, 2, 12}, {5, 8, 0}, {7, 9, 10}, {0, 3, 17}, {16, 3, 0}};

/* personalities: their names, (their numbers: EV_TUNE at the top) */
static const char *const EV_PERS_NAME[EP_N] = {"AUTO", "GROW", "DREAM", "REMIX", "JAZZ", "CINEMA", "MINIMAL"};
static const uint8_t EV_AUTO_ORDER[6] = {EP_GROW, EP_DREAM, EP_JAZZ, EP_CINEMA, EP_REMIX, EP_MINIMAL};
static const int8_t EV_PERS_FAM[EP_N][EV_F_N] = {   /* a personality's taste in families, added to the chapter's */
    {0}, {0}, {0, 0, 2, 0, 0, 1, 0, 2, 0, 0}, {0, 1, 0, 0, 0, 0, 2, 0, 0, 0}, {1, 2, 1, 0, 2, 0, 0, 0, 0, 0},
    {0, 0, 0, 3, 2, 2, 0, 0, 0, 0}, {0, 1, 2, 0, 0, 0, 1, 0, 0, 0}};
/* the chapter after chapter c-1: the style's next, the personality's favourite first when the style has it */
static uint32_t ev_chap_of(const ev_t *e, uint32_t c)
{
    uint32_t off = 0, i, id;
    if (e->style >= EV_NSTYLE) return c % CH_N;
    for (i = 1; i < 4u; i++) if (EV_CHAP[e->style][i] == EV_TUNE[e->cur].fav) { off = i - 1u; break; }
    id = EV_CHAP[e->style][c ? (c + off) % 4u : 0u];
    if (c && id == e->chap_id) id = EV_CHAP[e->style][(c + off + 1u) % 4u];
    return id;
}
static const uint8_t EV_SND_ROLE[ROLE_COUNT] = {EV_RL, EV_RCO, EV_RC, EV_RP, EV_RB, EV_RD, EV_RPE, EV_RA, EV_RP, 0, 0};
static const char *const EV_ROLE_WORD[ROLE_COUNT] = {"LEAD", "COUNTER", "CHORDS", "PAD", "BASS", "DRUMS", "PERC", "ARP",
                                                     "DRONE", "FX", "PART"};

static EV_NI uint32_t ev_fam(uint32_t s) { return s < EV_NPROF ? EV_PROF[s].fam_reg & 15u : EV_F_FX; }
static uint32_t ev_bri(uint32_t s) { return s < EV_NPROF ? EV_PROF[s].bri_att & 15u : 3u; }
static EV_NI uint32_t ev_kit(const ev_t *e, uint32_t ch) { return e->role[ch] == ROLE_DRUMS || e->role[ch] == ROLE_PERC || ev_fam(e->snd[ch]) == EV_F_DRUMS; }
static uint32_t ev_smask(const ev_t *e) { return (uint32_t)e->smask_lo | (uint32_t)e->smask_hi << 8; }
static EV_NI int ev_in(const ev_t *e, int32_t p) { return (int)(ev_smask(e) >> (uint32_t)((p - (int32_t)e->key + 120) % 12) & 1u); }
static int32_t ev_snap(const ev_t *e, int32_t p)   /* the nearest note of the scale (down first) */
{
    int32_t k;
    for (k = 0; k < 6; k++) { if (ev_in(e, p - k)) return p - k; if (ev_in(e, p + k)) return p + k; }
    return p;
}
static int32_t ev_dstep(const ev_t *e, int32_t p, int32_t k)   /* k steps of the scale up (down: k < 0) */
{
    p = ev_snap(e, p);
    while (k > 0) { p++; if (ev_in(e, p)) k--; }
    while (k < 0) { p--; if (ev_in(e, p)) k++; }
    return p;
}
static int32_t ev_deg(const ev_t *e, int32_t p)   /* p's place in the scale (a degree counted from the key's C-1) */
{
    int32_t d = 0, q;
    p = ev_snap(e, p);
    for (q = (int32_t)e->key; q < p; q++) if (ev_in(e, q + 1)) d++;
    for (q = (int32_t)e->key; q > p; q--) if (ev_in(e, q)) d--;
    return d;
}
static int32_t ev_undeg(const ev_t *e, int32_t d) { return ev_dstep(e, (int32_t)e->key, d); }
static int32_t ev_fold(const ev_t *e, uint32_t ch, int32_t p)   /* into the part's register (an octave at least) */
{
    int32_t lo = e->lo[ch], hi = e->hi[ch];
    if (hi - lo < 12) { int32_t m = (lo + hi) / 2; lo = m - 6; hi = m + 6; }
    while (p > hi + 2) p -= 12;
    while (p < lo - 2) p += 12;
    return p < 0 ? 0 : p > 127 ? 127 : p;
}

/* ---- notes: a channel decoded, worked on, put back ---- */
typedef struct {
    ev_t *e;
    const uint8_t *cur, *orig;
    uint32_t olen, len, P, nph;                 /* the piece's length, a phrase (ticks), phrases */
    uint16_t cm[EV_CB];                         /* the pitch classes of the chords sounding in each bar */
    int8_t param;
    uint8_t kind, ch;
} ev_ctx_t;

static uint32_t ev_decode(const uint8_t *b, uint32_t ch, ev_note_t *n, uint32_t max)   /* (max + 1: too many) */
{
    const uint8_t *r = b + PIECE_HDR + ch * PIECE_CHREC, *p = b + ev_r32(r + 12);
    uint32_t k, cnt = ev_r32(r + 8), t = 0, c = 0;
    for (k = 0; k < cnt; k++, p += PIECE_EV) {
        t += ev_r16(p);
        if (p[4] == PIECE_REST) continue;
        if (c >= max) return max + 1u;
        n[c].t = t; n[c].d = (uint16_t)ev_r16(p + 2); n[c].p = p[4]; n[c].v = p[5];
        c++;
    }
    return c;
}

/* time order, inside the piece, at least a tick, no note twice, a pitch never over itself */
static uint32_t ev_norm(ev_note_t *n, uint32_t c, uint32_t len)
{
    uint32_t i, j, w = 0;
    for (i = 1; i < c; i++) {
        ev_note_t x = n[i];
        for (j = i; j > 0 && (n[j - 1].t > x.t || (n[j - 1].t == x.t && n[j - 1].p > x.p)); j--) n[j] = n[j - 1];
        n[j] = x;
    }
    for (i = 0; i < c; i++) {
        ev_note_t x = n[i];
        if (x.t >= len || x.p > 127u || !(x.v & 127u)) continue;
        if (w && n[w - 1].t == x.t && n[w - 1].p == x.p) continue;
        if (!x.d) x.d = 1;
        if (x.t + x.d > len) x.d = (uint16_t)(len - x.t);
        n[w++] = x;
    }
    for (i = 0; i < w; i++)                      /* (the same pitch again: the first ends there) */
        for (j = i + 1; j < w && n[j].t < n[i].t + n[i].d; j++)
            if (n[j].p == n[i].p) { n[i].d = (uint16_t)(n[j].t - n[i].t ? n[j].t - n[i].t : 1u); break; }
    return w;
}

typedef int (*ev_fn_t)(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max);

/* the piece again in out, the channels in mask through fn (each its notes in out's top, then written below);
 * its length, or -1 (it does not fit, fn refused, or nothing changed) */
static int ev_x_lift(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max);
/* (US-88) the one guard every move passes: a pitched part's notes folded by octaves into its register (as the
 * key stands after this move), however the move or a chain of moves got them there */
static void ev_guard(const ev_ctx_t *x, ev_fn_t fn, uint32_t ch, ev_note_t *n, uint32_t c)
{
    const ev_t *e = x->e;
    int32_t L = (int32_t)e->lift + (fn == ev_x_lift ? x->param : 0), lo = (int32_t)e->lo[ch] + L - 12, hi = (int32_t)e->hi[ch] + L + 12;
    uint32_t i;
    if (ev_kit(e, ch)) return;
    for (i = 0; i < c; i++) {
        int32_t p = n[i].p;
        while (p < lo && p + 12 <= 127) p += 12;
        while (p > hi && p - 12 >= 0) p -= 12;
        n[i].p = (uint8_t)p;
    }
}
static int ev_build(ev_ctx_t *x, uint32_t mask, ev_fn_t fn, uint8_t *out, uint32_t cap, int *changed)
{
    const uint8_t *b = x->cur;
    uint32_t nch = b[5], blen = ev_r32(b + 40), head = ev_r32(b + PIECE_HDR + 12), j, k, w, max, lim;
    ev_note_t *n;
    if (cap < blen + 1024u) return -1;
    max = (cap - blen - 512u) / (sizeof(ev_note_t) + 2u * PIECE_EV);
    if (max > EV_MAXN) max = EV_MAXN;
    n = (ev_note_t *)(void *)((uintptr_t)(out + cap - max * sizeof(ev_note_t)) & ~(uintptr_t)7u);   /* (aligned) */
    lim = (uint32_t)((uint8_t *)n - out);
    for (k = 0; k < head; k++) out[k] = b[k];
    w = head;
    for (j = 0; j < nch; j++) {
        const uint8_t *r = b + PIECE_HDR + j * PIECE_CHREC;
        uint32_t cnt = ev_r32(r + 8), off = ev_r32(r + 12), ne = 0;
        ev_w32(out + PIECE_HDR + j * PIECE_CHREC + 12, w);
        if (mask >> j & 1u) {
            uint32_t c = ev_decode(b, j, n, max), last = 0, i;
            int r2;
            if (c > max) return -1;
            r2 = fn(x, j, n, c, max);
            if (r2 < 0) return -1;
            ev_guard(x, fn, j, n, (uint32_t)r2);
            c = ev_norm(n, (uint32_t)r2, x->len);
            for (i = 0; i < c; i++) {
                while (n[i].t - last > 65535u) {    /* (a gap longer than a delta: a rest) */
                    if (w + PIECE_EV > lim) return -1;
                    ev_w16(out + w, 65535u); ev_w16(out + w + 2, 1); out[w + 4] = PIECE_REST; out[w + 5] = 0;
                    w += PIECE_EV; ne++; last += 65535u;
                }
                if (w + PIECE_EV > lim) return -1;
                ev_w16(out + w, n[i].t - last); ev_w16(out + w + 2, n[i].d); out[w + 4] = n[i].p; out[w + 5] = n[i].v;
                last = n[i].t; w += PIECE_EV; ne++;
            }
            if (ne != cnt) *changed = 1;
            else for (k = 0; k < ne * PIECE_EV && !*changed; k++) if (out[w - ne * PIECE_EV + k] != b[off + k]) *changed = 1;
        } else {
            if (w + cnt * PIECE_EV > lim) return -1;
            for (k = 0; k < cnt * PIECE_EV; k++) out[w + k] = b[off + k];
            w += cnt * PIECE_EV; ne = cnt;
        }
        ev_w32(out + PIECE_HDR + j * PIECE_CHREC + 8, ne);
    }
    if (w + 4u > lim) return -1;
    ev_w32(out + 40, w + 4u);
    ev_w32(out + w, piece_crc32(out, w));
    return piece_check(out, w + 4u) == PE_OK ? (int)(w + 4u) : -1;
}
static void ev_seal(uint8_t *out) { uint32_t n = ev_r32(out + 40); ev_w32(out + n - 4u, piece_crc32(out, n - 4u)); }

/* ---- what the song is made of ---- */
static uint32_t ev_top(const ev_note_t *n, uint32_t c, uint8_t *pc, uint32_t max)   /* the top voice's pitches */
{
    uint32_t i, k = 0;
    for (i = 0; i < c; i++) {
        if (k && n[i].t <= n[i - 1].t + 6u && i) { if (n[i].p > pc[k - 1]) pc[k - 1] = n[i].p; continue; }
        if (k >= max) break;
        pc[k++] = n[i].p;
    }
    return k;
}
static int ev_has_motif(const ev_t *e, const uint8_t *b)
{
    piece_view_t v;
    piece_cur_t cu;
    piece_note_t pn;
    uint8_t win[EV_MOTIF];
    uint32_t i, k = 0, lt = 0xFFFFFFFFu;
    if (e->mel == EV_NONE || e->nmotif < 3u) return 1;
    piece_view(b, &v);
    piece_cursor(&v.ch[e->mel], &cu);
    while (piece_next(&cu, &pn)) {               /* (the top voice, a window of the motif's length sliding on) */
        if (lt != 0xFFFFFFFFu && pn.tick <= lt + 6u) { if (pn.pitch > win[(k - 1u) % e->nmotif]) win[(k - 1u) % e->nmotif] = pn.pitch; }
        else { win[k % e->nmotif] = pn.pitch; k++; lt = pn.tick; }
        if (k >= e->nmotif) {
            for (i = 0; i < e->nmotif && (win[(k - e->nmotif + i) % e->nmotif] + 120u - e->lift) % 12u == e->mp[i] % 12u; i++) {}
            if (i == e->nmotif) {
                /* (checked against the window as it is now: a later top-voice note at the same onset could still
                 * change the last one, so it is checked again then) */
                return 1;
            }
        }
    }
    return 0;
}

void ev_set_pers(ev_t *e, uint32_t pers)
{
    e->pers = (uint8_t)(pers < EP_N ? pers : EP_AUTO);
    e->cur = e->pers == EP_AUTO ? EV_AUTO_ORDER[(e->chapter / 2u) % 6u] : e->pers;
    e->every = EV_TUNE[e->cur].every;
}

void ev_begin(ev_t *e, const uint8_t *b, uint32_t style, uint32_t pers, const uint8_t *snd)
{
    piece_view_t v;
    uint32_t ch, h = 0x9E3779B9u, best = 0, k, m;
    int (*fits)(uint32_t, uint32_t) = e->fits;
    __builtin_memset(e, 0, sizeof *e);
    e->fits = fits;
    piece_view(b, &v);
    e->style = (uint8_t)(style < EV_NSTYLE ? style : EV_NONE);
    e->chap_id = e->style < EV_NSTYLE ? EV_CHAP[e->style][0] : CH_WARM;
    e->nch = v.nch;
    e->len = v.len_ticks;
    e->mel = e->chords = e->drums = EV_NONE;
    e->next_kind = EK_NONE;
    e->last_ch = EV_NONE;
    for (ch = 0; ch < v.nch; ch++) {
        piece_cur_t cu;
        piece_note_t pn;
        uint32_t lo = 127, hi = 0, n = 0;
        e->role[ch] = v.ch[ch].role;
        e->snd[ch] = snd ? snd[ch] : v.ch[ch].sound;
        e->vol[ch] = v.ch[ch].vol;
        e->pan[ch] = v.ch[ch].pan;
        piece_cursor(&v.ch[ch], &cu);
        while (piece_next(&cu, &pn)) {
            if (pn.pitch < lo) lo = pn.pitch;
            if (pn.pitch > hi) hi = pn.pitch;
            h = ev_mix(h ^ (pn.tick * 131u + pn.pitch * 7u + pn.dur + ch));
            n++;
        }
        e->lo[ch] = (uint8_t)(n ? lo : 60u); e->hi[ch] = (uint8_t)(n ? hi : 72u);
        if (n) e->alive = 1;
        if (!n) continue;
        if (ev_kit(e, ch)) { if (e->drums == EV_NONE) e->drums = (uint8_t)ch; continue; }
        if (e->role[ch] == ROLE_CHORDS && e->chords == EV_NONE) e->chords = (uint8_t)ch;
        if (e->role[ch] == ROLE_LEAD && e->mel == EV_NONE) e->mel = (uint8_t)ch;
    }
    for (ch = 0; e->chords == EV_NONE && ch < v.nch; ch++) if (e->role[ch] == ROLE_PAD && !ev_kit(e, ch) && v.ch[ch].nev) e->chords = (uint8_t)ch;
    for (k = 0; e->mel == EV_NONE && k < 5u; k++)   /* (no LEAD: a COUNTER, an ARP, an OTHER, else the highest line) */
        for (ch = 0; ch < v.nch && e->mel == EV_NONE; ch++)
            if (!ev_kit(e, ch) && v.ch[ch].nev >= 4u && (k < 3u ? e->role[ch] == (k == 0 ? ROLE_COUNTER : k == 1 ? ROLE_ARP : ROLE_OTHER)
                                                       : ch != e->chords && (k == 3u ? (e->hi[ch] > best && (best = e->hi[ch], 0)) : best && e->hi[ch] == best)))
                e->mel = (uint8_t)ch;
    if (v.key) {                                /* the key: the piece's own, else the best fit of its notes */
        e->key = (uint8_t)(v.key - 1u);
        m = EV_SCALE[v.scale & 15u];
    } else {
        uint32_t w[12] = {0}, t, bs = 0, s;
        for (ch = 0; ch < v.nch; ch++) {
            piece_cur_t cu;
            piece_note_t pn;
            if (ev_kit(e, ch)) continue;
            piece_cursor(&v.ch[ch], &cu);
            while (piece_next(&cu, &pn)) w[pn.pitch % 12u] += pn.dur;
        }
        m = EV_SCALE[1];
        for (t = 0; t < 24u; t++) {
            uint32_t mk = EV_SCALE[1u + t / 12u], sc = 0;
            for (s = 0; s < 12u; s++) if (mk >> s & 1u) sc += w[(s + t) % 12u];
            if (sc > bs) { bs = sc; e->key = (uint8_t)(t % 12u); m = mk; }
        }
    }
    e->smask_lo = (uint8_t)m; e->smask_hi = (uint8_t)(m >> 8);
    e->steps0 = 100;
    if (e->mel != EV_NONE) {                    /* the melody's top voice: the motif, its first notes in its first 2 bars;
                                                 * how singable it is (moves keep it so) */
        piece_cur_t cu;
        piece_note_t pn;
        uint32_t k2 = 0, s2 = 0, lt = 0xFFFFFFFFu, t0 = 0, mdone = 0;
        int32_t prev = -1, top = -1;
        piece_cursor(&v.ch[e->mel], &cu);
        for (;;) {
            int more = piece_next(&cu, &pn);
            if (more && lt != 0xFFFFFFFFu && pn.tick <= lt + 6u) {
                if ((int32_t)pn.pitch > top) top = pn.pitch;
                if (!mdone && pn.pitch > e->mp[e->nmotif - 1u]) e->mp[e->nmotif - 1u] = pn.pitch;
                continue;
            }
            if (top >= 0 && prev >= 0) { k2++; s2 += (top > prev ? top - prev : prev - top) <= 4; }
            if (!more) break;
            if (top >= 0) prev = top;
            top = pn.pitch; lt = pn.tick;
            if (!e->nmotif) t0 = pn.tick;
            if (e->nmotif >= EV_MOTIF || pn.tick >= t0 + 2u * EV_BAR) mdone = 1;
            if (!mdone) { e->mp[e->nmotif] = pn.pitch; e->mt[e->nmotif] = pn.tick; e->md[e->nmotif] = pn.dur; e->nmotif++; }
        }
        if (e->nmotif < 3u) e->nmotif = 0;
        if (k2) e->steps0 = (uint8_t)(s2 * 100u / k2);
    }
    e->rng = h | 1u;
    ev_set_pers(e, pers);
    for (k = 0; k < EV_LABEL - 1u && "EVOLVING FROM THE SONG"[k]; k++) e->label[k] = "EVOLVING FROM THE SONG"[k];
    e->label[k] = 0;
}

static void ev_ctx(ev_ctx_t *x, ev_t *e, const uint8_t *cur, const uint8_t *orig, uint32_t olen)
{
    piece_view_t v;
    uint32_t ch, pb, ph, i;
    __builtin_memset(x, 0, sizeof *x);
    x->e = e; x->cur = cur; x->orig = orig; x->olen = olen;
    piece_view(cur, &v);
    x->len = v.len_ticks;
    pb = (x->len + EV_BAR - 1u) / EV_BAR;
    ph = pb >= 4u && pb % 4u == 0 ? 4u : pb % 2u == 0 ? 2u : pb;
    x->P = ph * EV_BAR;
    x->nph = (x->len + x->P - 1u) / x->P;
    for (ch = 0; ch < v.nch; ch++) {             /* the chords: what the chords, pad and bass parts sound in each bar */
        piece_cur_t cu;
        piece_note_t pn;
        if (ev_kit(e, ch) || ch == e->mel || !(e->role[ch] == ROLE_CHORDS || e->role[ch] == ROLE_PAD || e->role[ch] == ROLE_BASS)) continue;
        piece_cursor(&v.ch[ch], &cu);
        while (piece_next(&cu, &pn))
            for (i = pn.tick / EV_BAR; i * EV_BAR < pn.tick + pn.dur && i < pb; i++)
                if (pn.tick < i * EV_BAR + EV_BAR / 2u) x->cm[i % EV_CB] |= (uint16_t)(1u << (pn.pitch % 12u));
    }
}

/* a melody note after a change: in key, on a chord tone on the strong beats when one is near, in its register */
static int32_t ev_place(ev_ctx_t *x, uint32_t ch, uint32_t t, int32_t p)
{
    ev_t *e = x->e;
    uint32_t cm = x->cm[(t / EV_BAR) % EV_CB];
    p = ev_snap(e, p);
    if (t % (2u * PIECE_PPQ) < 4u && __builtin_popcount(cm) >= 3 && !(cm >> (p % 12) & 1u)) {
        int32_t d;
        for (d = 1; d <= 2; d++) {
            if (cm >> ((p - d + 120) % 12) & 1u && ev_in(e, p - d)) { p -= d; break; }
            if (cm >> ((p + d) % 12) & 1u && ev_in(e, p + d)) { p += d; break; }
        }
    }
    return ev_fold(e, ch, p);
}
static EV_NI int ev_scope(const ev_ctx_t *x, uint32_t t, uint32_t scope);
/* the melody sung: a changed note nearer the one before (within a fifth, by octaves, inside its register), and no
 * leap past an octave anywhere (a chord moves as one, by its top note); n in time order */
static void ev_leaps(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t sc)
{
    ev_t *e = x->e;
    uint32_t i = 0, j, k;
    int32_t prev = -1, lo = e->lo[ch], hi = e->hi[ch];
    if (hi - lo < 12) { int32_t m = (lo + hi) / 2; lo = m - 6; hi = m + 6; }
    while (i < c) {
        int32_t top = 0, d = 0, low = 127;
        for (j = i; j < c && n[j].t <= n[i].t + 6u; j++) { if (n[j].p > top) top = n[j].p; if (n[j].p < low) low = n[j].p; }
        if (prev >= 0) {
            if (sc != 9u && ev_scope(x, n[i].t, sc)) {
                if (top - prev > 7 && top - 12 >= lo - 2) d = -12;
                else if (prev - top > 7 && top + 12 <= hi + 2) d = 12;
            }
            while (top + d - prev > 12) d -= 12;
            while (prev - (top + d) > 12) d += 12;
            while (top + d < lo - 12 || low + d < lo - 14) d += 12;   /* (never out of its register by more than an octave) */
            while (top + d > hi + 12) d -= 12;
        }
        for (k = i; k < j; k++) { int32_t p = (int32_t)n[k].p + d; n[k].p = (uint8_t)(p < 0 ? p + 12 : p > 127 ? p - 12 : p); }
        prev = top + d;
        i = j;
    }
}
static int ev_scope(const ev_ctx_t *x, uint32_t t, uint32_t scope)   /* the notes a melody move works on */
{
    uint32_t in = t % x->P, ph = t / x->P;
    if (scope == 2u) return t >= x->P / 2u;      /* (deep: all but the first call, where the motif lives) */
    if (in < x->P / 2u) return 0;
    return scope == 1u && x->nph >= 2u ? (int)(ph & 1u) : 1;
}

static uint32_t ev_steps(const ev_note_t *n, uint32_t c, uint32_t *maxleap)   /* % of the top line's intervals <= 4
                                                                                * semitones; its widest leap */
{
    uint32_t i = 0, j, k = 0, s = 0, m = 0;
    int32_t prev = -1;
    while (i < c) {
        int32_t top = 0;
        for (j = i; j < c && n[j].t <= n[i].t + 6u; j++) if (n[j].p > top) top = n[j].p;
        if (prev >= 0) {
            uint32_t d = (uint32_t)(top > prev ? top - prev : prev - top);
            k++; s += d <= 4u;
            if (d > m) m = d;
        }
        prev = top;
        i = j;
    }
    *maxleap = m;
    return k ? s * 100u / k : 100u;
}

/* ---- the melody's moves ---- */
static int ev_x_mel(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max)
{
    ev_t *e = x->e;
    uint32_t i, j, sc = ((uint32_t)x->param >> 1) & 3u, P = x->P, h = P / 2u, w;
    int32_t ax = e->nmotif ? (int32_t)e->mp[0] + e->lift : (c ? n[0].p : 60);
    if (!c) return -1;
    switch (x->kind) {
    case EK_SEQ: for (i = 0; i < c; i++) if (ev_scope(x, n[i].t, sc)) n[i].p = (uint8_t)ev_place(x, ch, n[i].t, ev_dstep(e, n[i].p, x->param & 1 ? -1 : 1)); break;
    case EK_INV:
        for (i = 0; i < c; i++) if (ev_scope(x, n[i].t, sc)) n[i].p = (uint8_t)ev_place(x, ch, n[i].t, ev_undeg(e, 2 * ev_deg(e, ax) - ev_deg(e, n[i].p)));
        break;
    case EK_RETRO:                              /* each answer's pitches backwards, its rhythm kept */
        for (i = 0; i < c;) {
            uint32_t ph = n[i].t / P;
            if (!ev_scope(x, n[i].t, sc)) { i++; continue; }
            for (j = i; j < c && n[j].t / P == ph && ev_scope(x, n[j].t, sc); j++) {}
            { uint32_t a = i, b = j - 1u; while (a < b) { uint8_t t = n[a].p; n[a].p = n[b].p; n[b].p = t; a++; b--; } }
            for (; i < j; i++) n[i].p = (uint8_t)ev_place(x, ch, n[i].t, n[i].p);
        }
        break;
    case EK_AUG: case EK_DIM: case EK_FRAG: {   /* the answer made again from the call: slowed, twice as fast, its head */
        uint32_t ph;
        w = 0;
        for (i = 0; i < c; i++) if (!ev_scope(x, n[i].t, sc == 2u ? 0u : sc)) n[w++] = n[i];   /* (the answers out) */
        c = w;
        for (ph = 0; ph < x->nph; ph++) {
            uint32_t s0 = ph * P, cnt = 0, base = c, k, hn = 0;
            if (!ev_scope(x, s0 + h, sc == 2u ? 0u : sc)) continue;
            for (i = 0; i < base; i++) {
                uint32_t r = n[i].t - s0;
                if (n[i].t < s0 || r >= h) continue;
                if (x->kind == EK_AUG) {         /* (the call's first half, at half speed: fills the answer) */
                    if (r >= h / 2u || c >= max) continue;
                    n[c] = n[i]; n[c].t = s0 + h + 2u * r; n[c].d = (uint16_t)(n[i].d * 2u > 0xFFFFu ? 0xFFFFu : n[i].d * 2u);
                    c++; cnt++;
                } else if (x->kind == EK_DIM) {  /* (the call at double speed, twice) */
                    for (k = 0; k < 2u && c < max; k++) {
                        n[c] = n[i]; n[c].t = s0 + h + k * (h / 2u) + r / 2u; n[c].d = (uint16_t)(n[i].d / 2u ? n[i].d / 2u : 1u);
                        c++; cnt++;
                    }
                } else {                         /* (its first 3 onsets, each half bar of the answer, rising a step) */
                    uint32_t z, first = 0;
                    if (hn >= 3u) continue;
                    for (z = 0; z < base; z++) if (n[z].t >= s0 && n[z].t < s0 + h) { first = n[z].t - s0; break; }
                    if (r - first >= EV_BAR / 2u) continue;
                    hn++;
                    for (k = 0; k * (EV_BAR / 2u) < h && c < max; k++) {
                        n[c] = n[i]; n[c].t = s0 + h + k * (EV_BAR / 2u) + (r - first);
                        n[c].d = (uint16_t)(n[i].d > EV_BAR / 4u ? EV_BAR / 4u : n[i].d);
                        n[c].p = (uint8_t)ev_dstep(e, n[i].p, (int32_t)(k / 2u));
                        c++; cnt++;
                    }
                }
            }
            for (i = base; i < c; i++) n[i].p = (uint8_t)ev_place(x, ch, n[i].t, n[i].p);
            (void)cnt;
        }
        break;
    }
    case EK_ORN:                                /* a passing tone between thirds, a neighbour between repeats */
        for (i = 0, w = c; i + 1u < w && c < max; i++) {
            int32_t a = n[i].p, b = n[i + 1u].p, d = b - a;
            if (!ev_scope(x, n[i].t, sc) || n[i].d < PIECE_PPQ / 2u || n[i + 1u].t < n[i].t + n[i].d / 2u + 12u) continue;
            if (n[i + 1u].t <= n[i].t + 6u) continue;
            if ((d >= 3 && d <= 4) || (d <= -3 && d >= -4) || (d == 0 && n[i].d >= PIECE_PPQ)) {
                n[c] = n[i]; n[c].t = n[i].t + n[i].d / 2u; n[c].d = (uint16_t)(n[i].d - n[i].d / 2u);
                n[c].p = (uint8_t)ev_dstep(e, a, d < 0 ? -1 : 1); n[c].v = (uint8_t)((n[i].v & 128u) | ((n[i].v & 127u) > 20u ? (n[i].v & 127u) - 14u : 6u));
                n[i].d = (uint16_t)(n[i].d / 2u); c++;
            }
        }
        if (c == w) return -1;
        break;
    case EK_HOME: {                             /* the motif back where it was (with the key as it is now) */
        uint32_t a, z;
        if (!e->nmotif) return -1;
        a = e->mt[0]; z = e->mt[e->nmotif - 1u] + e->md[e->nmotif - 1u];
        for (i = 0, w = 0; i < c; i++) if (n[i].t < a || n[i].t >= z) n[w++] = n[i];
        c = w;
        for (i = 0; i < e->nmotif && c < max; i++) {
            n[c].t = e->mt[i]; n[c].d = e->md[i]; n[c].p = (uint8_t)(e->mp[i] + e->lift); n[c].v = 100; c++;
        }
        return (int)c;                          /* (as the song had it: no folding, no leap rule) */
    }
    default: return -1;
    }
    c = ev_norm(n, c, x->len);
    ev_leaps(x, ch, n, c, x->kind == EK_AUG || x->kind == EK_DIM || x->kind == EK_FRAG ? (sc == 2u ? 0u : sc) : sc);
    {   /* singable: mostly steps and skips (<= 4 semitones): at least 70%, or the song's own share less 5 */
        uint32_t ml, sh = ev_steps(n, c, &ml), need = e->steps0 < 75u ? e->steps0 - 5u : 70u;
        if (sh < need || ml > 12u) return -1;
    }
    return (int)c;
}

/* the melody's call, answered by another part in its register an octave or two away */
static int ev_x_call(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max)
{
    ev_t *e = x->e;
    piece_view_t v;
    piece_cur_t cu;
    piece_note_t pn;
    uint32_t i, w = 0, h = x->P / 2u, base, sum = 0, cnt = 0, bass = e->role[ch] == ROLE_BASS, lastt = 0xFFFFFFFFu;
    int32_t shift, mid = ((int32_t)e->lo[ch] + e->hi[ch]) / 2;
    for (i = 0; i < c; i++) if (n[i].t % x->P < h) n[w++] = n[i];   /* (its own answers out) */
    c = base = w;
    piece_view(x->cur, &v);
    piece_cursor(&v.ch[e->mel], &cu);
    while (piece_next(&cu, &pn)) {
        if (pn.tick % x->P >= h || c >= max) continue;
        if (pn.tick <= lastt + (bass ? PIECE_PPQ / 2u : 6u) && lastt != 0xFFFFFFFFu) continue;   /* (one line; a bass in 8ths at most) */
        lastt = pn.tick;
        n[c].t = pn.tick + h; n[c].d = pn.dur; n[c].p = pn.pitch; n[c].v = (uint8_t)(pn.vel > 12u ? pn.vel - 8u : pn.vel);
        sum += pn.pitch; cnt++; c++;
    }
    if (!cnt) return -1;
    shift = (mid - (int32_t)(sum / cnt) + (mid > (int32_t)(sum / cnt) ? 6 : -6)) / 12 * 12;
    if (!shift) shift = bass ? -24 : -12;
    for (i = base; i < c; i++) n[i].p = (uint8_t)ev_fold(e, ch, ev_snap(e, (int32_t)n[i].p + shift));
    c = ev_norm(n, c, x->len);
    ev_leaps(x, ch, n, c, 9u);
    for (i = 0; i < c; i++) {                   /* (never more than an octave out of its register) */
        while ((int32_t)n[i].p < (int32_t)e->lo[ch] - 12 && n[i].p + 12u <= 127u) n[i].p = (uint8_t)(n[i].p + 12u);
        while ((int32_t)n[i].p > (int32_t)e->hi[ch] + 12 && n[i].p >= 12u) n[i].p = (uint8_t)(n[i].p - 12u);
    }
    return (int)c;
}

/* ---- chords ---- */
static uint32_t ev_root(const ev_t *e, uint32_t pcs)   /* the pitch class the set is a triad on (best fit) */
{
    uint32_t r, best = 0, br = 0;
    for (r = 0; r < 12u; r++) {
        uint32_t s;
        if (!(pcs >> r & 1u)) continue;
        s = 4u + (pcs >> ((r + 3u) % 12u) & 1u) * 2u + (pcs >> ((r + 4u) % 12u) & 1u) * 2u + (pcs >> ((r + 7u) % 12u) & 1u) * 3u +
            ((r + 12u - e->key) % 12u == 0);
        if (s > best) { best = s; br = r; }
    }
    return br;
}
static int32_t ev_close(const int32_t *pv, uint32_t pn, const uint8_t *pc, uint32_t k, int32_t lo, int32_t hi, int32_t *out)
{   /* the close voicing of the pitch classes pc (k) nearest the voicing pv (pn); its movement */
    int32_t best = 0x7FFF, cand[6], inv, o, i, j;
    for (inv = 0; inv < (int32_t)k; inv++)
        for (o = lo - 12; o <= hi; o++) {
            int32_t cost = 0, prev;
            if ((o % 12 + 12) % 12 != pc[inv]) continue;
            cand[0] = o; prev = o;
            for (i = 1; i < (int32_t)k; i++) {
                int32_t q = pc[(inv + i) % (int32_t)k];
                int32_t p = prev + ((q - prev % 12 + 24) % 12);
                if (p == prev) p += 12;
                cand[i] = prev = p;
            }
            if (cand[0] < lo - 7 || cand[k - 1u] > hi + 7) continue;
            if (pn) {
                uint32_t m = pn < k ? pn : k;
                for (i = 0; i < (int32_t)m; i++) cost += cand[i] > pv[i] ? cand[i] - pv[i] : pv[i] - cand[i];
                cost += (int32_t)(pn > k ? pn - k : k - pn) * 2;
            } else {                            /* (the first chord: near the register's middle) */
                int32_t mid = (lo + hi) / 2, mean = 0;
                for (i = 0; i < (int32_t)k; i++) mean += cand[i];
                mean /= (int32_t)k;
                cost = mean > mid ? mean - mid : mid - mean;
            }
            if (cost < best) { best = cost; for (j = 0; j < (int32_t)k; j++) out[j] = cand[j]; }
        }
    return best;
}
static int ev_x_chords(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max)
{
    ev_t *e = x->e;
    uint32_t i = 0, w = c, groups = 0, changed = 0, major = ev_smask(e) == EV_SCALE[1];
    if (x->kind == EK_BORROW && ev_smask(e) != EV_SCALE[1] && ev_smask(e) != EV_SCALE[2]) return -1;   /* (major, minor only) */
    int32_t pv[6], pn = 0, lo = e->lo[ch], hi = e->hi[ch];
    if (hi - lo < 12) hi = lo + 12;
    while (i < w) {
        uint32_t j, pcs = 0, r, third, fifth, sev, k = 0, t0 = n[i].t, rd;
        uint8_t pc[6];
        int32_t vo[6], cost;
        ev_note_t f = n[i];
        for (j = i; j < w && n[j].t <= t0 + 6u; j++) pcs |= 1u << (n[j].p % 12u);
        if (__builtin_popcount(pcs) < 2) { i = j; continue; }   /* (a single note: a broken chord, left as it is) */
        groups++;
        r = ev_root(e, pcs);
        third = ev_in(e, (int32_t)r + 4) ? r + 4u : r + 3u;
        if (!(pcs >> (third % 12u) & 1u) && (pcs >> ((r + 3u) % 12u) & 1u)) third = r + 3u;
        fifth = ev_in(e, (int32_t)r + 7) || (pcs >> ((r + 7u) % 12u) & 1u) ? r + 7u : ev_in(e, (int32_t)r + 6) ? r + 6u : r + 8u;
        sev = ev_in(e, (int32_t)r + 11) ? r + 11u : r + 10u;
        rd = (r + 12u - e->key) % 12u;
        switch (x->kind) {
        case EK_EXT:
            pc[k++] = (uint8_t)r;
            if (x->param == 2 && ev_in(e, (int32_t)r + 2)) pc[k++] = (uint8_t)((r + 2u) % 12u);
            else if (x->param == 3 && ev_in(e, (int32_t)r + 5)) pc[k++] = (uint8_t)((r + 5u) % 12u);
            else pc[k++] = (uint8_t)(third % 12u);
            pc[k++] = (uint8_t)(fifth % 12u);
            if (x->param == 0) pc[k++] = (uint8_t)(sev % 12u);
            if (x->param == 1 && ev_in(e, (int32_t)r + 2)) pc[k++] = (uint8_t)((r + 2u) % 12u);
            break;
        case EK_BORROW:
            if (major && rd == 5u) { pc[k++] = (uint8_t)r; pc[k++] = (uint8_t)((r + 3u) % 12u); pc[k++] = (uint8_t)((r + 7u) % 12u); }
            else if (!major && rd == 5u) { pc[k++] = (uint8_t)r; pc[k++] = (uint8_t)((r + 4u) % 12u); pc[k++] = (uint8_t)((r + 7u) % 12u); }
            else if (major && rd == 11u) { uint32_t b7 = (e->key + 10u) % 12u; pc[k++] = (uint8_t)b7; pc[k++] = (uint8_t)((b7 + 4u) % 12u); pc[k++] = (uint8_t)((b7 + 7u) % 12u); }
            break;
        default: {                              /* EK_VOICE: the same chord, nearer the last (root, third, fifth first) */
            uint32_t z, rest = pcs;
            pc[k++] = (uint8_t)r; rest &= ~(1u << r);
            if (rest >> (third % 12u) & 1u) { pc[k++] = (uint8_t)(third % 12u); rest &= ~(1u << (third % 12u)); }
            if (rest >> (fifth % 12u) & 1u) { pc[k++] = (uint8_t)(fifth % 12u); rest &= ~(1u << (fifth % 12u)); }
            for (z = 0; z < 12u && k < 5u; z++) if (rest >> z & 1u) pc[k++] = (uint8_t)z;
            break;
        }
        }
        if (!k) {                               /* (nothing borrowed here: its notes, but voiced on) */
            for (r = 0; r < 12u && k < 5u; r++) if (pcs >> r & 1u) pc[k++] = (uint8_t)r;
        } else changed |= x->kind != EK_BORROW || (pcs != ((1u << pc[0]) | (1u << pc[1]) | (1u << pc[2])));
        cost = ev_close(pv, (uint32_t)pn, pc, k, lo, hi, vo);
        if (cost > 7 && k > 3u && pn) { k = 3u; cost = ev_close(pv, (uint32_t)pn, pc, k, lo, hi, vo); }   /* (too far: the triad) */
        if (cost == 0x7FFF) cost = ev_close(pv, (uint32_t)pn, pc, k, 12, 115, vo);   /* (no room in its register: anywhere) */
        if (cost == 0x7FFF) { i = j; continue; }
        for (r = 0; r < k; r++) {                /* the group's notes give way to the voicing */
            uint32_t at = r < j - i ? i + r : c;
            if (at >= max) break;
            if (at == c) c++;
            n[at] = f; n[at].t = t0; n[at].p = (uint8_t)vo[r];
            pv[r] = vo[r];
        }
        for (r = k; r < j - i; r++) n[i + r].v = 0;   /* (left over: dropped by ev_norm) */
        pn = (int32_t)k;
        i = j;
    }
    if (!groups || (!changed && x->kind != EK_VOICE)) return -1;
    c = ev_norm(n, c, x->len);
    {   /* voice-led: consecutive chords of one size move by 7 semitones at most in all */
        uint32_t a = 0, b2, q, pk = 0;
        int32_t pg[8], g[8];
        while (a < c) {
            uint32_t kk = 0, mv = 0;
            for (b2 = a; b2 < c && n[b2].t <= n[a].t + 6u; b2++) if (kk < 8u) g[kk++] = n[b2].p;   /* (sorted: ev_norm) */
            if (kk >= 2u && kk == pk) { for (q = 0; q < kk; q++) mv += (uint32_t)(g[q] > pg[q] ? g[q] - pg[q] : pg[q] - g[q]); if (mv > 7u) return -1; }
            if (kk >= 2u) { for (q = 0; q < kk; q++) pg[q] = g[q]; pk = kk; }
            a = b2;
        }
    }
    return (int)c;
}

/* ---- rhythm ---- */
#define EV_SNARE(p) ((p) - 38u <= 2u)              /* 38 40 39 */
#define EV_HAT(p) ((p) - 42u <= 4u && !((p) & 1u))    /* 42 44 46 */
static int ev_x_rhythm(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max)
{
    ev_t *e = x->e;
    uint32_t i, w, c0 = c, kit = ev_kit(e, ch), q = PIECE_PPQ;
    switch (x->kind) {
    case EK_DUP:                                /* longer notes played again in eighths */
        for (i = 0, w = c; i < w && c < max; i++) {
            uint32_t k, parts = n[i].d >= 4u * q ? 4u : n[i].d >= q ? 2u : 1u;
            if (parts < 2u || (n[i].d / parts) < q / 2u) continue;
            for (k = 1; k < parts && c < max; k++) {
                n[c] = n[i]; n[c].t = n[i].t + k * (q / 2u) * (n[i].d >= 4u * q ? 2u : 1u);
                n[c].d = (uint16_t)(q / 2u - 4u);
                n[c].v = (uint8_t)((n[i].v & 128u) | ((n[i].v & 127u) > 16u ? (n[i].v & 127u) - 10u : 6u));
                c++;
            }
            n[i].d = (uint16_t)(q / 2u - 4u);
        }
        break;
    case EK_DDN:                                /* off-eighth notes out (a kit: its hats only); never below 40% */
        for (i = 0, w = 0; i < c; i++) {
            uint32_t off = n[i].t % (q / 2u) > 4u && n[i].t % (q / 2u) < q / 2u - 4u;
            if (off && (!kit || EV_HAT((uint32_t)n[i].p))) continue;
            n[w++] = n[i];
        }
        if (w == c)
            for (i = 0, w = 0; i < c; i++) {    /* (none: the offbeat eighths) */
                uint32_t r = n[i].t % q;
                if (r > q / 2u - 4u && r < q / 2u + 4u && (!kit || EV_HAT((uint32_t)n[i].p))) continue;
                n[w++] = n[i];
            }
        if (w * 10u < c0 * 4u) return -1;
        c = w;
        break;
    case EK_SYNC:                               /* beats 2 and 4 pushed a 16th early */
        for (i = 0; i < c; i++) {
            uint32_t r = n[i].t % EV_BAR;
            if ((r >= q - 3u && r <= q + 3u) || (r >= 3u * q - 3u && r <= 3u * q + 3u)) n[i].t -= q / 4u;
        }
        break;
    case EK_HALF: {                             /* the backbeat on 3 */
        uint32_t lastbar = 0xFFFFFFFFu, vel = 100, pit = 38;
        for (i = 0, w = 0; i < c; i++) {
            uint32_t r = n[i].t % EV_BAR;
            if (EV_SNARE((uint32_t)n[i].p) && ((r >= q - 6u && r <= q + 6u) || (r >= 3u * q - 6u && r <= 3u * q + 6u))) {
                vel = n[i].v & 127u; pit = n[i].p;
                if (n[i].t / EV_BAR != lastbar && c < max) {
                    lastbar = n[i].t / EV_BAR;
                    n[c] = n[i]; n[c].t = lastbar * EV_BAR + 2u * q; n[c].p = (uint8_t)pit; n[c].v = (uint8_t)vel; c++;
                }
                continue;
            }
            n[w++] = n[i];
        }
        if (lastbar == 0xFFFFFFFFu) return -1;
        for (i = c0; i < c; i++) n[w++] = n[i];   /* (the new ones after the kept) */
        c = w;
        break;
    }
    case EK_DOUBLE:                             /* hats in eighths become sixteenths */
        for (i = 0, w = c; i < w && c < max; i++) {
            uint32_t j;
            if (!EV_HAT((uint32_t)n[i].p)) continue;
            for (j = i + 1u; j < w && !(EV_HAT((uint32_t)n[j].p)); j++) {}
            if (j < w && n[j].t - n[i].t >= q / 2u - 3u && n[j].t - n[i].t <= q / 2u + 3u) {
                n[c] = n[i]; n[c].t = n[i].t + q / 4u; n[c].v = (uint8_t)((n[i].v & 127u) * 2u / 3u + 1u); n[c].d = (uint16_t)(q / 8u); c++;
            } else if (j < w && n[j].t - n[i].t >= q - 3u && n[j].t - n[i].t <= q + 3u) {   /* (quarters: eighths) */
                n[c] = n[i]; n[c].t = n[i].t + q / 2u; n[c].v = (uint8_t)((n[i].v & 127u) * 3u / 4u + 1u); n[c].d = (uint16_t)(q / 8u); c++;
            }
        }
        break;
    case EK_ACCENT: {                           /* a soft kick where the melody's rhythm falls between the drums */
        piece_view_t v;
        piece_cur_t cu;
        piece_note_t pn;
        uint32_t bar = 0xFFFFFFFFu, nb = 0, k, kick = 36;
        for (i = 0; i < c && n[i].p != 36u; i++) {}
        if (i == c) for (i = 0, kick = 127; i < c; i++) if (n[i].p < kick) kick = n[i].p;
        if (!c) return -1;
        piece_view(x->cur, &v);
        piece_cursor(&v.ch[e->mel], &cu);
        while (piece_next(&cu, &pn) && c < max) {
            uint32_t r = pn.tick % (q / 2u), near = 0;
            if ((r > 3u && r < q / 2u - 3u) || pn.tick % q < 4u) continue;
            if (pn.tick / EV_BAR != bar) { bar = pn.tick / EV_BAR; nb = 0; }
            if (nb >= 2u) continue;
            for (k = 0; k < c0; k++) if (n[k].t + 8u > pn.tick && n[k].t < pn.tick + 8u) { near = 1; break; }
            if (near) continue;
            n[c].t = pn.tick - (r <= 3u ? r : 0u); n[c].d = (uint16_t)(q / 4u); n[c].p = (uint8_t)kick; n[c].v = 64; c++; nb++;
        }
        if (c == c0) return -1;
        break;
    }
    case EK_FILL: {                             /* the last beat of each phrase: four 16ths, louder each */
        uint32_t ph, f = 0, k, used[4] = {45, 47, 48, 50};
        for (k = 0; k < 4u && !f; k++) for (i = 0; i < c; i++) if (n[i].p == used[k]) { f = used[k]; break; }
        if (!f) { for (i = 0; i < c && !EV_SNARE((uint32_t)n[i].p); i++) {} f = i < c ? n[i].p : 0u; }
        if (!f) for (i = 0; i < c; i++) if (n[i].p != 36u && !EV_HAT((uint32_t)n[i].p)) { f = n[i].p; break; }
        if (!f) return -1;                      /* (a pitch the part plays: never one it does not) */
        for (ph = 1; ph <= x->nph; ph++) {
            uint32_t end = ph * x->P > x->len ? x->len : ph * x->P, b0 = end >= q ? end - q : 0u, have = 0;
            for (i = 0; i < c; i++) have += n[i].p == f && n[i].t >= b0 && n[i].t < end;
            if (have >= 4u) continue;
            for (i = 0, w = 0; i < c; i++) if (n[i].t < b0 || n[i].t >= end || (n[i].t == b0 && n[i].p == 36u)) n[w++] = n[i];
            c = w;
            for (k = 0; k < 4u && c < max; k++) { n[c].t = b0 + k * (q / 4u); n[c].d = (uint16_t)(q / 4u - 2u); n[c].p = (uint8_t)f; n[c].v = (uint8_t)(72u + 14u * k); c++; }
        }
        break;
    }
    default: return -1;
    }
    return (int)c;
}

/* the part as the song had it (the original, kept by the caller), in the key as it is now */
static int ev_x_restore(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max)
{
    uint32_t i, k;
    (void)c;
    if (!x->orig || ch >= x->orig[5]) return -1;
    k = ev_decode(x->orig, ch, n, max);
    if (k > max) return -1;
    if (!ev_kit(x->e, ch)) for (i = 0; i < k; i++) n[i].p = (uint8_t)(n[i].p + x->e->lift > 127u ? n[i].p : n[i].p + x->e->lift);
    return (int)k;
}
static int ev_x_lift(ev_ctx_t *x, uint32_t ch, ev_note_t *n, uint32_t c, uint32_t max)
{
    uint32_t i;
    int32_t d = x->param;
    (void)max;
    if (ev_kit(x->e, ch)) return (int)c;
    for (i = 0; i < c; i++) { int32_t p = (int32_t)n[i].p + d; if (p >= 0 && p <= 127) n[i].p = (uint8_t)p; }
    return (int)c;
}

/* ---- sounds ---- */
static uint32_t ev_style_has(uint32_t style, uint32_t s, uint32_t kit)   /* s in the style's palettes, or its relatives' */
{
    uint32_t k, sl, i, st;
    if (style >= EV_NSTYLE) return 1;
    for (k = 0; k < 4u; k++) {
        st = k ? EV_REL[style][k - 1u] : style;
        for (sl = kit ? FS_KIT : 0u; sl < (kit ? FS_KIT + 1u : FS_KIT); sl++)
            for (i = 0; i < FEEL_PER; i++) if (FEEL_PAL[st][sl][i].id == s) return 1 + (k == 0);
    }
    return 0;
}
static const uint32_t EV_DB20[31] = {4096, 4596, 5157, 5786, 6492, 7284, 8173, 9170, 10289, 11544, 12953, 14533, 16306,
                                     18296, 20529, 23034, 25844, 28997, 32536, 36506, 40960, 45958, 51566, 57858, 64917,
                                     72838, 81726, 91698, 102887, 115441, 129527};
static uint32_t ev_level(uint32_t vol, int32_t db)   /* the channel level that sounds db louder (VOL_Q15); 0: none */
{
    uint32_t a = (uint32_t)db < 31u ? (uint32_t)db : (uint32_t)-db, tgt, v, best = 0, bd = 0xFFFFFFFFu;
    if (db > 30 || db < -30 || vol > 127u || !vol) return 0;
    tgt = db >= 0 ? (uint32_t)((uint64_t)VOL_Q15[vol] * EV_DB20[a] / 4096u) : (uint32_t)((uint64_t)VOL_Q15[vol] * 4096u / EV_DB20[a]);
    for (v = 1; v < 128u; v++) {
        uint32_t q = (uint32_t)VOL_Q15[v], d = q > tgt ? q - tgt : tgt - q;
        if (d < bd) { bd = d; best = v; }
    }
    if (tgt > (uint32_t)VOL_Q15[127] * 1189u / 1000u) return 0;   /* (out of reach by more than 1.5 dB) */
    return best;
}
static uint32_t ev_pick(ev_t *e, uint32_t ch, uint32_t *vol)   /* a neighbour of the part's sound (EV_NONE: none) */
{
    uint32_t s = e->snd[ch], rb, f, b, s2, best = EV_NONE, bs = 0, chap = e->chap_id;
    uint32_t kit = ev_kit(e, ch), other_cat = 255, j;
    if (s >= EV_NPROF || e->role[ch] >= ROLE_COUNT || !(rb = EV_SND_ROLE[e->role[ch]])) return EV_NONE;
    f = ev_fam(s); b = ev_bri(s);
    for (j = 0; j < e->nch; j++)                 /* (LEAD and CHORDS never in one category: feel.c's rule) */
        if (j != ch && ((e->role[ch] == ROLE_LEAD && e->role[j] == ROLE_CHORDS) || (e->role[ch] == ROLE_CHORDS && e->role[j] == ROLE_LEAD)))
            other_cat = cat_of(e->snd[j]);
    for (s2 = 0; s2 < EV_NPROF && s2 < sound_count; s2++) {
        uint32_t f2 = ev_fam(s2), b2 = ev_bri(s2), sc, in, v;
        if (s2 == s || !(EV_PROF[s2].roles & rb) || !(EV_ADJ[f] >> f2 & 1u) || (b2 > b ? b2 - b : b - b2) > 2u) continue;
        if ((f2 == EV_F_DRUMS) != (kit != 0)) continue;
        for (j = 0; j < e->nch && (j == ch || e->snd[j] != s2); j++) {}
        if (j < e->nch) continue;               /* (another part's sound) */
        if (other_cat != 255u && cat_of(s2) == other_cat) continue;
        if (!(in = ev_style_has(e->style, s2, kit))) continue;
        if (!(v = ev_level(e->vol[ch], (int32_t)EV_PROF[s].loud - EV_PROF[s2].loud))) continue;   /* (loudness matched) */
        if (v < 12u) continue;
        if (e->fits && !e->fits(ch, s2)) continue;   /* (the engine pool: the nearest that fits) */
        sc = 16u + 3u * EV_CHAP_FAM[chap][f2] * 4u + (uint32_t)(4 + EV_PERS_FAM[e->cur][f2]) * 3u + in * 6u;
        sc -= 2u * (b2 > EV_CHAP_BRI[chap] ? b2 - EV_CHAP_BRI[chap] : EV_CHAP_BRI[chap] - b2);
        if (e->cur == EP_GROW && b2 > b) sc += 4u;
        sc = sc * 8u + (ev_rand(e) & 7u);
        if (sc > bs) { bs = sc; best = s2; *vol = v; }
    }
    return best;
}

/* ---- labels ---- */
static EV_NI void ev_say(char *d, const char *a, const char *b, const char *c)
{
    uint32_t k = 0;
    const char *s[3] = {a, b, c};
    uint32_t i;
    for (i = 0; i < 3u; i++) for (; s[i] && *s[i] && k < EV_LABEL - 1u; s[i]++) d[k++] = *s[i];
    d[k] = 0;
}
static const char *ev_word(const ev_t *e, uint32_t ch)
{
    if (ch == e->mel) return "MELODY";
    return e->role[ch] < ROLE_COUNT ? EV_ROLE_WORD[e->role[ch]] : "PART";
}
/* what each move says, by kind (variants by its param): @ the part's name, ~ / ^ the verb's -S / -ES when one part */
static const uint8_t EV_NV[EK_N] = {1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 4, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 2, 2, 0, 0};
static const char *const EV_SAY[] = {
    "LISTENING", "MELODY CLIMBS A STEP", "MELODY STEPS DOWN", "MELODY TURNS UPSIDE DOWN", "MELODY PLAYS BACKWARDS",
    "MELODY STRETCHES OUT", "MELODY DOUBLES UP", "MELODY CHOPS THE HOOK", "MELODY GETS ORNAMENTS", "THE THEME COMES HOME",
    "@ ANSWER~ THE MELODY", "@ ECHO^ THE MELODY", "@ GROW~ A 7TH", "@ GROW~ A 9TH", "@ OPEN~ TO SUS2", "@ LEAN~ ON SUS4",
    "@ FIND~ CLOSER VOICINGS", "@ BORROW~ A CHORD", "@ GET~ BUSIER", "@ THIN~ OUT", "@ PUSH^ THE BEAT",
    "DRUMS GO HALF-TIME", "DRUMS DOUBLE UP", "DRUMS FOLLOW THE MELODY", "DRUMS FILL EVERY PHRASE",
    "DRUMS FIND THE GROOVE AGAIN", "@ REMEMBER~ THE SONG", "@ STEP~ OUT", "@ COME~ BACK IN",
    "THE KEY LIFTS A STEP", "THE KEY COMES HOME", "@ START~ PHASING", "@ FALL~ BACK IN STEP"};
static void ev_label(const ev_t *e, uint32_t k, uint32_t ch, int32_t prm, uint32_t snd, char *d)
{
    const char *w = ch < 8u ? ev_word(e, ch) : "", *f;
    uint32_t pl = ch < 8u && ch != e->mel && (e->role[ch] == ROLE_CHORDS || e->role[ch] == ROLE_DRUMS), i, v = 0, n = 0;   /* (they) */
    if (k == EK_SOUND) {
        if (ch < 8u && ev_kit(e, ch)) ev_say(d, "DRUMS TURN ", snd < sound_count ? sound_name(snd) : "", 0);
        else ev_say(d, snd < sound_count ? sound_name(snd) : "A NEW SOUND", " TAKES THE ", e->role[ch] == ROLE_LEAD ? "LEAD" : w);
        return;
    }
    if (k == EK_CHAPTER) {
        char nb[4] = {0};
        uint32_t c = e->chapter + 1u;
        nb[0] = (char)('0' + (c + 1u) / 10u % 10u); nb[1] = (char)('0' + (c + 1u) % 10u);
        ev_say(d, "CHAPTER ", nb[0] == '0' ? nb + 1 : nb, ": ");
        ev_say(d + __builtin_strlen(d), EV_CHAP_NAME[ev_chap_of(e, c)], 0, 0);
        return;
    }
    if (k >= EK_N) k = EK_NONE;
    switch (k) {
    case EK_SEQ: v = (uint32_t)prm & 1u; break;
    case EK_CALL: v = !(ch < 8u && (e->role[ch] == ROLE_COUNTER || e->role[ch] == ROLE_ARP)); break;
    case EK_EXT: v = (uint32_t)prm & 3u; break;
    case EK_RESTORE: v = !(ch < 8u && ev_kit(e, ch)); break;
    case EK_LIFT: v = prm <= 0; break;
    case EK_PHASE: v = !prm; break;
    default: break;
    }
    for (i = 0; i < k; i++) n += EV_NV[i];
    for (f = EV_SAY[n + v], i = 0; *f && i < EV_LABEL - 3u; f++) {
        const char *x = *f == '@' ? w : *f == '~' ? (pl ? "" : "S") : *f == '^' ? (pl ? "" : "ES") : 0;
        if (!x) { d[i++] = *f; continue; }
        for (; *x && i < EV_LABEL - 3u; x++) d[i++] = *x;
    }
    d[i] = 0;
}

/* ---- the walker ---- */
static uint32_t ev_audible(const ev_t *e) { uint32_t ch, n = 0; for (ch = 0; ch < e->nch; ch++) n += !(e->mute >> ch & 1u); return n; }
static uint32_t ev_pitched(const ev_t *e) { uint32_t ch, n = 0; for (ch = 0; ch < e->nch; ch++) n += !ev_kit(e, ch); return n; }
static uint32_t ev_ok(const ev_t *e, const ev_ctx_t *x, uint32_t k, uint32_t ch)   /* the move can be tried on ch */
{
    uint32_t kit = ev_kit(e, ch), r = e->role[ch], nopitch = !ev_pitched(e);
    if (nopitch && !(k == EK_HALF || k == EK_DOUBLE || k == EK_FILL || k == EK_DDN || k == EK_RESTORE)) return 0;
    switch (k) {
    case EK_SEQ: case EK_INV: case EK_RETRO: case EK_AUG: case EK_DIM: case EK_FRAG: case EK_ORN:
        return ch == e->mel;
    case EK_HOME: return ch == e->mel && e->nmotif && !ev_has_motif(e, x->cur);
    case EK_CALL: return e->mel != EV_NONE && ch != e->mel && !kit && r != ROLE_CHORDS && ch != e->chords;
    case EK_EXT: case EK_VOICE: case EK_BORROW: return !kit && ch != e->mel && (r == ROLE_CHORDS || r == ROLE_PAD);
    case EK_DUP: case EK_SYNC: return !kit && ch != e->mel;
    case EK_DDN: return ch != e->mel;
    case EK_HALF: case EK_DOUBLE: case EK_FILL: return kit;
    case EK_ACCENT: return kit && e->mel != EV_NONE;
    case EK_RESTORE: return x->orig != 0 && ch < x->orig[5];
    case EK_THIN: return ch != e->mel && !(e->mute >> ch & 1u) && ev_audible(e) >= 3u && (!kit || e->cur == EP_REMIX);
    case EK_BUILD: return (e->mute >> ch & 1u) != 0;
    case EK_LIFT: return ch == (e->mel != EV_NONE ? e->mel : 0u) && !nopitch &&
                         (e->lift ? e->lift_moves >= 4u : e->chapter >= 2u && e->chapter >= e->lift_chap + 3u);
    case EK_PHASE: return !kit && ch != e->mel && (r == ROLE_ARP || r == ROLE_COUNTER || r == ROLE_CHORDS || r == ROLE_PAD) && e->len >= EV_BAR;
    case EK_SOUND: return !(nopitch) && e->snd[ch] < EV_NPROF && r < ROLE_COUNT && EV_SND_ROLE[r] && !(e->hand >> ch & 1u);
    case EK_CHAPTER: return ch == 0 && e->chap_moves >= EV_TUNE[e->cur].chap;
    default: return 0;
    }
}
static uint32_t ev_hkey(uint32_t k, uint32_t ch, int32_t prm) { return k | ch << 5 | ((uint32_t)prm & 7u) << 8; }
static int ev_recent(const ev_t *e, uint32_t key)
{
    uint32_t i;
    for (i = 1; i <= 8u; i++) if ((e->hist[(e->hpos + EV_HIST - i) % EV_HIST] & 255u) == (key & 255u)) return 1;   /* (any param) */
    return 0;
}
static int32_t ev_param(ev_t *e, const ev_ctx_t *x, uint32_t k, uint32_t ch)
{
    uint32_t r = ev_rand(e);
    switch (k) {
    case EK_SEQ: {                              /* up or down, toward the middle of the register; scope by chance */
        int32_t mid = (e->lo[ch] + e->hi[ch]) / 2, up = (int32_t)(r & 1u);
        (void)x;
        return (r >> 8) % 5u == 0 ? 4 + up : (r >> 8) % 3u == 0 ? 2 + up : up ^ (mid > 70);
    }
    case EK_INV: case EK_RETRO: case EK_AUG: case EK_DIM: case EK_FRAG: case EK_ORN: return (r % 4u == 0) ? 2 : (r % 3u == 0) ? 4 : 0;
    case EK_EXT: return (int32_t)(e->cur == EP_JAZZ ? r % 2u : e->cur == EP_CINEMA || e->cur == EP_DREAM ? 1u + r % 3u : r % 4u);
    case EK_LIFT: return e->lift ? -(int32_t)e->lift : 2;
    case EK_PHASE: { static const uint8_t L[4] = {12, 14, 10, 15}; return (int32_t)(x->cur[PIECE_HDR + ch * PIECE_CHREC + PIECE_CH_STEPS] ? 0 : L[r % 4u]); }
    default: return (int32_t)(r % 8u);
    }
}

/* the next move: forced ones first (the theme home, the key home, a chapter), else the personality's weights */
static void ev_choose(ev_t *e, const ev_ctx_t *x, const uint32_t *fail)
{
    uint32_t k, ch, sum = 0, pick, wt[EK_N][8];
    e->next_kind = EK_NONE;
    if (!e->alive) return;                      /* (no notes at all: nothing to grow from) */
    if (e->mel != EV_NONE && !(fail[e->mel] >> EK_HOME & 1u) && e->nmotif && e->since_motif + 2u * e->every >= 64u && ev_ok(e, x, EK_HOME, e->mel)) {
        e->next_kind = EK_HOME; e->next_ch = e->mel; e->next_param = 0; return;
    }
    if (e->lift && e->lift_moves >= 6u && !(fail[e->mel != EV_NONE ? e->mel : 0u] >> EK_LIFT & 1u)) {
        e->next_kind = EK_LIFT; e->next_ch = e->mel != EV_NONE ? e->mel : 0u; e->next_param = -(int8_t)e->lift; return;
    }
    if (ev_ok(e, x, EK_CHAPTER, 0) && !(fail[0] >> EK_CHAPTER & 1u) && ev_pitched(e)) { e->next_kind = EK_CHAPTER; e->next_ch = 0; e->next_param = 0; return; }
    for (k = 1; k < EK_N; k++)
        for (ch = 0; ch < 8u; ch++) {
            uint32_t w = 0;
            if (ch < e->nch && k != EK_CHAPTER && !(fail[ch] >> k & 1u) && ev_ok(e, x, k, ch)) {
                w = EV_TUNE[e->cur].w[k] * 4u;
                if (k == EK_SOUND && e->migrate) w = w * 3u / 2u;
                if (k == EK_RESTORE) w = w * (e->moves > 12u ? 2u : 1u) / 2u;
                if (ch == e->last_ch && e->nch > 1u) w /= 4u;
                if (k == e->last_kind) w /= 4u;
                if (ev_recent(e, ev_hkey(k, ch, 0)))    /* (heard lately: rarely again; */
                    w = k == EK_RETRO || k == EK_INV ? 0u : w / 8u;   /* backwards twice is the song undone) */
                if (k == EK_HOME) w = 3u;
                if (!w && EV_TUNE[e->cur].w[k] && !((k == EK_RETRO || k == EK_INV) && ev_recent(e, ev_hkey(k, ch, 0)))) w = 1u;   /* (rare, never gone) */
            }
            wt[k][ch] = w;
        }
    for (k = 1; k < EK_N; k++) {                /* (a move as likely however many parts could take it) */
        uint32_t cnt = 0;
        for (ch = 0; ch < 8u; ch++) cnt += wt[k][ch] != 0;
        for (ch = 0; ch < 8u; ch++) { if (cnt > 1u) wt[k][ch] = (wt[k][ch] * 2u + cnt - 1u) / cnt; sum += wt[k][ch]; }
    }
    if (!sum) return;
    pick = ev_rand(e) % sum;
    for (k = 1; k < EK_N; k++)
        for (ch = 0; ch < 8u; ch++) {
            if (pick < wt[k][ch]) { e->next_kind = (uint8_t)k; e->next_ch = (uint8_t)ch; e->next_param = (int8_t)ev_param(e, x, k, ch); return; }
            pick -= wt[k][ch];
        }
}

void ev_plan(ev_t *e, const uint8_t *cur)
{
    ev_ctx_t x;
    uint32_t fail[8] = {0};
    ev_ctx(&x, e, cur, 0, 0);
    ev_choose(e, &x, fail);
    ev_label(e, e->next_kind, e->next_ch, e->next_param, EV_NONE, e->next_label);
}

/* (US-88) the screen said the next move's part bars ago: when that move cannot be made, another move on the SAME part
 * first; another part only when that part has none */
static void ev_choose_on(ev_t *e, ev_ctx_t *x, const uint32_t *fail, uint32_t pch)
{
    uint32_t f[8], o;
    if (pch < 8u) {
        for (o = 0; o < 8u; o++) f[o] = o == pch ? fail[o] : 0xFFFFFFFFu;
        ev_choose(e, x, f);
        if (e->next_kind != EK_NONE && e->next_ch == pch) return;
    }
    ev_choose(e, x, fail);
}

int ev_make(ev_t *e, const uint8_t *cur, const uint8_t *orig, uint32_t olen, uint8_t *out, uint32_t cap, ev_move_t *m)
{
    ev_ctx_t x;
    uint32_t fail[8] = {0}, tries, pch;
    int n = -1;
    ev_ctx(&x, e, cur, orig, olen);
    m->ch = m->snd = m->vol = EV_NONE; m->kind = EK_NONE; m->param = 0; m->mute = e->mute;
    pch = e->next_kind != EK_NONE && e->next_kind != EK_CHAPTER ? e->next_ch : 8u;
    if (e->next_kind == EK_NONE || !ev_ok(e, &x, e->next_kind, e->next_ch)) ev_choose_on(e, &x, fail, pch);
    for (tries = 0; tries < 24u && e->next_kind != EK_NONE; tries++) {
        uint32_t k = e->next_kind, ch = e->next_ch, snd = EV_NONE, vol = 0;
        int changed = 0;
        x.kind = (uint8_t)k; x.ch = (uint8_t)ch; x.param = e->next_param;
        n = -1;
        switch (k) {
        case EK_SEQ: case EK_INV: case EK_RETRO: case EK_AUG: case EK_DIM: case EK_FRAG: case EK_ORN: case EK_HOME:
            n = ev_build(&x, 1u << ch, ev_x_mel, out, cap, &changed); break;
        case EK_CALL: n = ev_build(&x, 1u << ch, ev_x_call, out, cap, &changed); break;
        case EK_EXT: case EK_VOICE: case EK_BORROW: n = ev_build(&x, 1u << ch, ev_x_chords, out, cap, &changed); break;
        case EK_DUP: case EK_DDN: case EK_SYNC: case EK_HALF: case EK_DOUBLE: case EK_ACCENT: case EK_FILL:
            n = ev_build(&x, 1u << ch, ev_x_rhythm, out, cap, &changed); break;
        case EK_RESTORE: n = ev_build(&x, 1u << ch, ev_x_restore, out, cap, &changed); break;
        case EK_LIFT: {
            uint32_t mask = 0, j;
            for (j = 0; j < e->nch; j++) if (!ev_kit(e, j)) mask |= 1u << j;
            n = ev_build(&x, mask, ev_x_lift, out, cap, &changed);
            break;
        }
        case EK_PHASE:
            n = ev_build(&x, 0, ev_x_lift, out, cap, &changed);
            if (n > 0 && out[PIECE_HDR + ch * PIECE_CHREC + PIECE_CH_STEPS] != (uint8_t)x.param) {
                out[PIECE_HDR + ch * PIECE_CHREC + PIECE_CH_STEPS] = (uint8_t)x.param;
                ev_seal(out);
                changed = 1;
            }
            break;
        case EK_THIN: e->mute |= (uint8_t)(1u << ch); n = 0; changed = 1; break;
        case EK_BUILD: e->mute &= (uint8_t)~(1u << ch); n = 0; changed = 1; break;
        case EK_SOUND:
            snd = ev_pick(e, ch, &vol);
            if (snd != EV_NONE) { n = 0; changed = 1; }
            break;
        case EK_CHAPTER: {                      /* the palette moves on: heard at once in one part's sound */
            uint32_t j, order[8], no = 0;
            for (j = 0; j < e->nch; j++) if (e->role[j] == ROLE_PAD || e->role[j] == ROLE_CHORDS) order[no++] = j;
            for (j = 0; j < e->nch; j++) if (!(e->role[j] == ROLE_PAD || e->role[j] == ROLE_CHORDS) && j != e->mel) order[no++] = j;
            uint32_t was = e->chap_id;
            e->chap_id = (uint8_t)ev_chap_of(e, e->chapter + 1u);   /* (the new chapter's palette: what the part is picked for) */
            for (j = 0; j < no && snd == EV_NONE; j++) {
                if (!ev_ok(e, &x, EK_SOUND, order[j])) continue;
                snd = ev_pick(e, order[j], &vol);
                if (snd != EV_NONE) { ch = order[j]; x.ch = (uint8_t)ch; }
            }
            e->chap_id = (uint8_t)was;
            n = 0; changed = 1;
            break;
        }
        default: break;
        }
        if (n >= 0 && changed) {
            ev_label(e, k, ch, x.param, snd, e->label);
            m->kind = (uint8_t)k; m->ch = (uint8_t)ch; m->param = x.param;
            if ((k == EK_SOUND || k == EK_CHAPTER) && snd != EV_NONE) {
                m->snd = (uint8_t)snd; m->vol = (uint8_t)vol; e->snd[ch] = (uint8_t)snd; e->vol[ch] = (uint8_t)vol;
                if (e->migrate && k == EK_SOUND) e->migrate--;
            }
            if (k == EK_LIFT) {
                e->lift = (uint8_t)((int32_t)e->lift + x.param);
                e->key = (uint8_t)(((int32_t)e->key + x.param + 12) % 12);
                e->lift_moves = 0;
                if (e->lift) e->lift_chap = e->chapter;
            } else e->lift_moves++;
            if (k == EK_CHAPTER) {
                e->chap_id = (uint8_t)ev_chap_of(e, e->chapter + 1u);
                e->chapter++; e->chap_moves = 0; e->migrate = 2;
                if (e->pers == EP_AUTO && e->chapter % 2u == 0) ev_set_pers(e, EP_AUTO);
            } else e->chap_moves++;
            m->mute = e->mute;
            e->state = k | ch << 5 | ((uint32_t)x.param & 15u) << 8 | (uint32_t)(e->chapter & 15u) << 12 | (uint32_t)e->cur << 16 |
                       (k == EK_SOUND ? snd << 20 : 0u);
            e->hist[e->hpos] = (uint16_t)ev_hkey(k, ch, x.param);
            e->hpos = (uint8_t)((e->hpos + 1u) % EV_HIST);
            e->last_kind = (uint8_t)k; e->last_ch = (uint8_t)ch;
            e->moves++;
            if (ev_has_motif(e, n > 0 ? out : cur)) e->since_motif = 0;
            else e->since_motif += e->every;
            {   /* the next one, decided now (the screen can say it) */
                ev_ctx_t y;
                uint32_t f2[8] = {0};
                ev_ctx(&y, e, n > 0 ? out : cur, orig, olen);
                ev_choose(e, &y, f2);
                ev_label(e, e->next_kind, e->next_ch, e->next_param, EV_NONE, e->next_label);
            }
            return n;
        }
        if (k == EK_THIN || k == EK_BUILD) e->mute = m->mute;
        fail[ch] |= 1u << k;
        ev_choose_on(e, &x, fail, pch);
    }
    e->next_kind = EK_NONE;
    return -1;
}

const char *ev_pers_name(uint32_t p) { return p < EP_N ? EV_PERS_NAME[p] : "?"; }
const char *ev_chapter_name(const ev_t *e) { return EV_CHAP_NAME[e->chap_id % CH_N]; }
static const char *ev_part(const ev_t *e, uint32_t k, uint32_t ch)
{
    return k == EK_NONE || ch >= 8u ? "" : k == EK_CHAPTER ? "A NEW CHAPTER" : k == EK_LIFT ? "THE KEY" : ev_word(e, ch);
}
void ev_view(const ev_t *e, ev_view_t *v)
{
    v->pers = EV_PERS_NAME[e->cur];
    v->chapter = ev_chapter_name(e);
    v->last = e->label;
    v->next = e->next_label;
    v->last_ch = e->last_ch; v->last_kind = e->last_kind;
    v->next_ch = e->next_ch; v->next_kind = e->next_kind;
    v->last_part = ev_part(e, e->last_kind, e->last_ch);
    v->next_part = ev_part(e, e->next_kind, e->next_ch);
}
#ifdef __clang__
#pragma clang attribute pop
#endif
