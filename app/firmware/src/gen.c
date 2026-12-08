/* SPDX-License-Identifier: GPL-3.0-only */
/* US-65: the on-device composer, gen.h. A port of text2midi's t2m-compose (pinned in app/studio/engine), function
 * by function, so that it makes the very notes compose() makes of the brief the knobs describe (tools/t2m_kb.py
 * brief()), then the piece Studio fits them into (t2m-midi's export, studio/src/fit.rs, f1p.rs). The comments name
 * the Rust each part follows. What the FM-1 cannot hold is narrowed, as SPEC decision 93 records:
 *  - the brief is the knobs' (12 styles, 2 moods, 12 keys, every part busy 0.5, no motif); US-70: each part's
 *    articulation and the progression (any of the knowledge base's) are the brief's too, drawn by gen_vary;
 *  - a piece is at most 32 KB (Studio's 292 KB): longer ones are cut at a bar, as fit.rs cuts them;
 *  - the score lives in 32 KB of work memory (5,461 notes): a bigger one is composed again with fewer bars.
 * Memory: the score in o->work (6 bytes a note, per part and section), the chord timeline and every scratch list
 * in buf until the piece is written there; about 400 bytes of statics. */
#include <stdint.h>
#include "piece.h"
#include "gen.h"
#include "t2m_kb.h"

/* (the firmware has no string.h: __builtin_memset / memcpy (libc.c) as elsewhere, the rest here) */
static uint32_t g_len(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static int g_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void g_cat(char *d, const char *s) { d += g_len(d); while ((*d++ = *s++) != 0) {} }
static void g_cpy(char *d, const char *s) { *d = 0; g_cat(d, s); }
static int g_has(const char *s, const char *w)
{
    uint32_t n = g_len(w);
    for (; *s; s++) { uint32_t k = 0; while (k < n && s[k] == w[k]) k++; if (k == n) return 1; }
    return 0;
}

/* ---------------------------------------------------------------------------------------------- time, pitch */
#define G_BAR 3840                              /* t2m's 960 ticks a quarter, 4/4 */
#define G_BEAT 960
#define G_EIGHTH 480
#define G_OCT 1200
#define G_MAXSEC 8u
#define G_MAXSPAN 72u                           /* a chord a bar at most: 64 bars + one per section */
#define G_PEAKS 256u

static int32_t g_mod(int32_t a, int32_t m) { int32_t r = a % m; return r < 0 ? r + m : r; }   /* rem_euclid */
static int32_t g_div(int32_t a, int32_t m) { return (a - g_mod(a, m)) / m; }                    /* div_euclid */
static int32_t g_abs(int32_t a) { return a < 0 ? -a : a; }
static int32_t g_min(int32_t a, int32_t b) { return a < b ? a : b; }
static int32_t g_max(int32_t a, int32_t b) { return a > b ? a : b; }

/* ---------------------------------------------------------------- f64, bit for bit (SoftFloat's algorithms) */
/* expression.rs is the one place text2midi computes in f64 with values that are not constants of the knowledge
 * base: these follow IEEE 754 round-to-nearest-even exactly (Berkeley SoftFloat 3's add / sub / mul, a plain long
 * division), for the finite values it meets. */
typedef uint64_t f64_t;
#define F_SIGN 0x8000000000000000ull
static f64_t f_pack(uint32_t s, int32_t e, uint64_t g) { return ((uint64_t)s << 63) + ((uint64_t)e << 52) + g; }
static uint64_t f_jam(uint64_t a, uint32_t d) { return d < 63 ? a >> d | (uint64_t)((a << (-d & 63)) != 0) : (a != 0); }
static uint32_t f_clz(uint64_t a) { uint32_t n = 0; if (!a) return 64; while (!(a & F_SIGN)) { a <<= 1; n++; } return n; }
static f64_t f_round_pack(uint32_t s, int32_t e, uint64_t g)
{
    uint32_t bits = (uint32_t)(g & 0x3FF);
    g = (g + 0x200) >> 10;
    if (bits == 0x200) g &= ~(uint64_t)1;            /* a tie rounds to even */
    if (!g) e = 0;
    return f_pack(s, e, g);
}
static f64_t f_norm_round_pack(uint32_t s, int32_t e, uint64_t g)
{
    int32_t d = (int32_t)f_clz(g) - 1;
    e -= d;
    if (d >= 10 && (uint32_t)e < 0x7FD) return f_pack(s, g ? e : 0, g << (d - 10));
    return f_round_pack(s, e, g << d);
}
static f64_t f_add_mags(f64_t a, f64_t b, uint32_t s)
{
    int32_t ea = (int32_t)(a >> 52 & 0x7FF), eb = (int32_t)(b >> 52 & 0x7FF), d = ea - eb, e;
    uint64_t ga = a & 0xFFFFFFFFFFFFFull, gb = b & 0xFFFFFFFFFFFFFull, g;
    if (!d) {
        if (!ea) return a + gb;
        e = ea;
        g = (0x0020000000000000ull + ga + gb) << 9;
        return f_round_pack(s, e, g);
    }
    ga <<= 9;
    gb <<= 9;
    if (d < 0) {
        e = eb;
        ga = ea ? ga + 0x2000000000000000ull : ga << 1;
        ga = f_jam(ga, (uint32_t)-d);
    } else {
        e = ea;
        gb = eb ? gb + 0x2000000000000000ull : gb << 1;
        gb = f_jam(gb, (uint32_t)d);
    }
    g = 0x2000000000000000ull + ga + gb;
    if (g < 0x4000000000000000ull) { e--; g <<= 1; }
    return f_round_pack(s, e, g);
}
static f64_t f_sub_mags(f64_t a, f64_t b, uint32_t s)
{
    int32_t ea = (int32_t)(a >> 52 & 0x7FF), eb = (int32_t)(b >> 52 & 0x7FF), d = ea - eb, e;
    uint64_t ga = a & 0xFFFFFFFFFFFFFull, gb = b & 0xFFFFFFFFFFFFFull, g;
    if (!d) {
        int64_t diff = (int64_t)ga - (int64_t)gb;
        int32_t sh;
        if (!diff) return 0;
        if (ea) ea--;
        if (diff < 0) { s = !s; diff = -diff; }
        sh = (int32_t)f_clz((uint64_t)diff) - 11;
        e = ea - sh;
        if (e < 0) { sh = ea; e = 0; }
        return f_pack(s, e, (uint64_t)diff << sh);
    }
    ga <<= 10;
    gb <<= 10;
    if (d < 0) {
        s = !s;
        ga += ea ? 0x4000000000000000ull : ga;
        ga = f_jam(ga, (uint32_t)-d);
        gb |= 0x4000000000000000ull;
        e = eb;
        g = gb - ga;
    } else {
        gb += eb ? 0x4000000000000000ull : gb;
        gb = f_jam(gb, (uint32_t)d);
        ga |= 0x4000000000000000ull;
        e = ea;
        g = ga - gb;
    }
    return f_norm_round_pack(s, e - 1, g);
}
static f64_t f_add(f64_t a, f64_t b) { uint32_t sa = (uint32_t)(a >> 63); return sa == (b >> 63) ? f_add_mags(a, b, sa) : f_sub_mags(a, b, sa); }
static f64_t f_sub(f64_t a, f64_t b) { uint32_t sa = (uint32_t)(a >> 63); return sa == (b >> 63) ? f_sub_mags(a, b, sa) : f_add_mags(a, b, sa); }
static f64_t f_mul(f64_t a, f64_t b)
{
    uint32_t s = (uint32_t)((a ^ b) >> 63);
    int32_t ea = (int32_t)(a >> 52 & 0x7FF), eb = (int32_t)(b >> 52 & 0x7FF), e;
    uint64_t ga = a & 0xFFFFFFFFFFFFFull, gb = b & 0xFFFFFFFFFFFFFull, hi, lo, a0, a1, b0, b1, m, g;
    if (!ea || !eb) return (uint64_t)s << 63;   /* (no subnormals here: zero) */
    e = ea + eb - 0x3FF;
    ga = (ga | 0x0010000000000000ull) << 10;
    gb = (gb | 0x0010000000000000ull) << 11;
    a0 = ga & 0xFFFFFFFFu; a1 = ga >> 32; b0 = gb & 0xFFFFFFFFu; b1 = gb >> 32;
    lo = a0 * b0;
    m = a1 * b0 + (lo >> 32);
    hi = a1 * b1 + (m >> 32);
    m = (m & 0xFFFFFFFFu) + a0 * b1;
    hi += m >> 32;
    lo = (m << 32) | (lo & 0xFFFFFFFFu);
    g = hi | (lo != 0);
    if (g < 0x4000000000000000ull) { e--; g <<= 1; }
    return f_round_pack(s, e, g);
}
static f64_t f_div(f64_t a, f64_t b)
{
    uint32_t s = (uint32_t)((a ^ b) >> 63), k;
    int32_t ea = (int32_t)(a >> 52 & 0x7FF), eb = (int32_t)(b >> 52 & 0x7FF), e;
    uint64_t ga = (a & 0xFFFFFFFFFFFFFull) | 0x0010000000000000ull, gb = (b & 0xFFFFFFFFFFFFFull) | 0x0010000000000000ull, q = 0;
    if (!ea) return (uint64_t)s << 63;
    e = ea - eb + 0x3FE;
    if (ga < gb) { ga <<= 1; e--; }
    for (k = 0; k < 63; k++) {
        q <<= 1;
        if (ga >= gb) { ga -= gb; q |= 1; }
        ga <<= 1;
    }
    return f_round_pack(s, e, q | (ga != 0));
}
static f64_t f_int(int32_t v)
{
    uint32_t s = v < 0, p = 0;
    uint64_t m = (uint64_t)(v < 0 ? -(int64_t)v : v);
    if (!m) return 0;
    while (m >> (p + 1)) p++;
    return ((uint64_t)s << 63) | (uint64_t)(1023 + p) << 52 | ((m << (52 - p)) & 0xFFFFFFFFFFFFFull);
}
static int32_t f_round(f64_t a)                 /* f64::round (half away from zero), small values */
{
    int32_t e = (int32_t)(a >> 52 & 0x7FF), sh = 1075 - e;
    uint64_t m = (a & 0xFFFFFFFFFFFFFull) | 0x0010000000000000ull, n;
    if (e < 1022) return 0;
    if (sh <= 0) n = m << -sh;
    else { n = m >> sh; if ((m & ((1ull << sh) - 1)) >= 1ull << (sh - 1)) n++; }
    return a >> 63 ? -(int32_t)n : (int32_t)n;
}
#define F_ONE 0x3FF0000000000000ull
#define F_TWO 0x4000000000000000ull
#define F_HALF 0x3FE0000000000000ull
#define F_TWELVE 0x4028000000000000ull

/* ------------------------------------------------------------------------- seed.rs: ChaCha8 keyed by FNV-1a */
typedef struct { uint32_t key[8]; uint64_t ctr; uint32_t out[16]; uint32_t at; } rng_t;
#define FNV_OFF 0xcbf29ce484222325ull
#define FNV_PRIME 0x00000100000001b3ull

static uint64_t fnv_raw(uint64_t h, const char *p, uint32_t n) { while (n--) h = (h ^ (uint8_t)*p++) * FNV_PRIME; return h; }
static uint64_t fnv_end(uint64_t h) { return (h ^ 0x1Fu) * FNV_PRIME; }

#define QR(a, b, c, d) (x[a] += x[b], x[d] = (x[d] ^ x[a]) << 16 | (x[d] ^ x[a]) >> 16, x[c] += x[d], \
    x[b] = (x[b] ^ x[c]) << 12 | (x[b] ^ x[c]) >> 20, x[a] += x[b], x[d] = (x[d] ^ x[a]) << 8 | (x[d] ^ x[a]) >> 24, \
    x[c] += x[d], x[b] = (x[b] ^ x[c]) << 7 | (x[b] ^ x[c]) >> 25)
static void rng_block(rng_t *r)
{
    uint32_t s[16], x[16], i;
    s[0] = 0x61707865u; s[1] = 0x3320646eu; s[2] = 0x79622d32u; s[3] = 0x6b206574u;
    for (i = 0; i < 8; i++) s[4 + i] = r->key[i];
    s[12] = (uint32_t)r->ctr; s[13] = (uint32_t)(r->ctr >> 32); s[14] = 0; s[15] = 0;
    for (i = 0; i < 16; i++) x[i] = s[i];
    for (i = 0; i < 4; i++) {
        QR(0, 4, 8, 12); QR(1, 5, 9, 13); QR(2, 6, 10, 14); QR(3, 7, 11, 15);
        QR(0, 5, 10, 15); QR(1, 6, 11, 12); QR(2, 7, 8, 13); QR(3, 4, 9, 14);
    }
    for (i = 0; i < 16; i++) r->out[i] = x[i] + s[i];
    r->ctr++;
    r->at = 0;
}
/* (US-71, decision 98) a new take of one part (gen_part): that track's draws keyed by the seed with the take's salt in
 * its high half (a song's seed is 32 bits: never one of these), every other track's as they were; 0: none */
static uint64_t g_salt;
static const char *g_salt_id;
static const char *g_salt_ids[GEN_MAX_PARTS];   /* (US-77) gen_morph's groove: these tracks' draws salted too */
static uint32_t g_nsalt;
static uint32_t g_cut;                          /* (US-77) write_piece cut the piece shorter to fit */
/* sub_rng(seed, track, label + section, reroll 0) */
static void rng_init(rng_t *r, uint64_t seed, const char *track, const char *label, const char *section)
{
    uint8_t sb[8];
    uint32_t d, k;
    if (g_salt && track == g_salt_id) seed ^= g_salt;
    for (k = 0; k < g_nsalt; k++) if (track == g_salt_ids[k]) { seed ^= g_salt; break; }
    for (k = 0; k < 8; k++) sb[k] = (uint8_t)(seed >> (8 * k));
    for (d = 0; d < 4; d++) {
        uint64_t h = fnv_end(fnv_raw(FNV_OFF, (const char *)sb, 8));
        char dd = (char)d;
        h = fnv_end(fnv_raw(h, track, (uint32_t)g_len(track)));
        h = fnv_raw(h, label, (uint32_t)g_len(label));
        h = fnv_end(fnv_raw(h, section, (uint32_t)g_len(section)));
        h = fnv_end(fnv_raw(h, "\0\0\0\0", 4));
        h = fnv_end(fnv_raw(h, &dd, 1));
        r->key[2 * d] = (uint32_t)h;
        r->key[2 * d + 1] = (uint32_t)(h >> 32);
    }
    r->ctr = 0;
    r->at = 16;
}
static int g_salted(const char *track)         /* (US-79) its draws salted (a GROOVE morph, a new take) */
{
    uint32_t k;
    if (!g_salt) return 0;
    if (track == g_salt_id) return 1;
    for (k = 0; k < g_nsalt; k++) if (track == g_salt_ids[k]) return 1;
    return 0;
}
static uint64_t rng_u64(rng_t *r)
{
    uint64_t v;
    if (r->at >= 16) rng_block(r);
    v = (uint64_t)r->out[r->at] | (uint64_t)r->out[r->at + 1] << 32;
    r->at += 2;
    return v;
}
static uint32_t mod64(uint64_t a, uint32_t n)   /* a % n without a 64-bit division (the firmware links no libgcc) */
{
    uint32_t r = (uint32_t)(a >> 32) % n, lo = (uint32_t)a, k;
    for (k = 0; k < 32; k++) {                  /* r < n: r * 2 + bit < 2n, fits 33 bits */
        uint64_t x = (uint64_t)r << 1 | (lo >> 31);
        lo <<= 1;
        r = (uint32_t)(x >= n ? x - n : x);
    }
    return r;
}
static uint32_t rng_below(rng_t *r, uint32_t n)
{
    uint64_t limit, v;
    if (!n) return 0;
    limit = ~0ull - mod64(~0ull, n);
    do v = rng_u64(r); while (v >= limit);
    return mod64(v, n);
}
static int32_t rng_between(rng_t *r, int32_t lo, int32_t hi) { return hi <= lo ? lo : lo + (int32_t)rng_below(r, (uint32_t)(hi - lo + 1)); }
static int rng_chance(rng_t *r, uint32_t permille) { return rng_below(r, 1000) < permille; }

/* ---------------------------------------------------------------------------------------------- the plan */
typedef struct { int32_t start, dur; int16_t cents; uint8_t vel, pad; } gn_t;   /* a t2m Note (no bend) */
typedef struct { gn_t *v; uint32_t n, cap; int err; } nl_t;
typedef struct { int32_t start, end; int16_t root, tone[6], voice[4]; uint8_t nt, nv; } span_t;
typedef struct {
    char id[16];                                /* "lead", "lead_2" .. */
    uint8_t role, inst, pattern, kit;           /* t2m role (piece.h ROLE_* 0..9), instrument, family */
    uint8_t art;                                /* (US-70) GEN_ART_*: how much of a note sounds (expression.rs) */
    int32_t low, high;                          /* cents above the tonic (kits: MIDI x 100) */
} trk_t;
typedef struct { int32_t start, end; uint16_t bars; uint8_t form, transition, entered_by, active; } sec_t;
typedef struct { uint16_t off, n; } cell_t;

static struct {
    uint64_t seed;
    int32_t tonic_midi;
    uint16_t tempo;
    uint8_t style, sys, groove, ntr, nsec, nspan, prog;
    int8_t energy;                              /* (US-77) MORPH's DENSITY: 0 = text2midi's own */
    uint8_t flow;                               /* (US-77) MORPH's CHORDS: the progression carries on across sections */
    trk_t tr[GEN_MAX_PARTS];
    sec_t sec[G_MAXSEC];
    uint8_t span0[G_MAXSEC + 1];                /* sec s has spans span0[s] .. span0[s+1]-1 */
    cell_t cell[GEN_MAX_PARTS][G_MAXSEC];
} P;
static span_t *S;                               /* the chord timeline (in buf while composing) */
static uint8_t *A;                              /* the score: 6 bytes a note (o->work) */
static uint32_t A_cap, A_n;
static uint32_t g_only = GEN_MAX_PARTS;         /* (US-71) the one track composed (gen_part); GEN_MAX_PARTS: all */

enum { TR_NONE, TR_FILL_LIGHT, TR_FILL_HEAVY, TR_CRASH, TR_RISER, TR_IMPACT, TR_BREAK };
enum { BF_ROOT_HOLD, BF_ROOT_EIGHTHS, BF_KICK_LOCK, BF_WALKING, BF_OCTAVE_BOUNCE, BF_SYNCOPATED, BF_TUMBAO };
enum { CF_SUSTAIN, CF_STABS, CF_STRUM, CF_COMPING, CF_BROKEN, CF_DRONE };
enum { AS_UP, AS_DOWN, AS_UPDOWN, AS_RANDOM };

static const char *const g_ROLE_NAME[ROLE_COUNT] = {"lead", "counter", "chords", "pad", "bass", "drums", "percussion",
                                                  "arp", "drone", "fx", "other"};

static const t2m_style_t *sty(void) { return &T2M_STYLE[P.style]; }
static const t2m_groove_t *grv(void) { return &T2M_GROOVE[P.groove]; }
static const t2m_form_t *frm(const sec_t *s) { return &T2M_FORM[s->form]; }
static int is_kit_role(uint32_t r) { return r == ROLE_DRUMS || r == ROLE_PERC; }

/* TonalSystem::pitch, nearest_degree (12-TET: a step is 100 cents) */
static int32_t sys_pitch(int32_t degree) { return g_div(degree, 7) * G_OCT + T2M_SYS[P.sys].steps[g_mod(degree, 7)] * 100; }
static int32_t nearest_degree(int32_t cents)
{
    int32_t lowest = g_div(cents, G_OCT) * 7 - 1, best = lowest, k;
    uint32_t bd = 0xFFFFFFFFu;
    for (k = 0; k <= 8; k++) {
        uint32_t d = (uint32_t)g_abs(sys_pitch(lowest + k) - cents);
        if (d < bd) { bd = d; best = lowest + k; }
    }
    return best;
}
/* PlanTrack::place: the octave of cents in the track's range nearest near; 0 when none (*ok) */
static int place(const trk_t *t, int32_t cents, int32_t near, int32_t *out)
{
    int32_t c = t->low + g_mod(g_mod(cents, G_OCT) - t->low, G_OCT);
    int found = 0;
    for (; c <= t->high; c += G_OCT)
        if (!found || g_abs(c - near) < g_abs(*out - near)) { *out = c; found = 1; }
    return found;
}
static int32_t center(const trk_t *t) { return t->low + (t->high - t->low) / 2; }

static void nl_push(nl_t *l, int32_t start, int32_t dur, int32_t cents, int32_t vel)
{
    gn_t *n;
    if (l->n >= l->cap) { l->err = 1; return; }
    n = &l->v[l->n++];
    n->start = start; n->dur = dur; n->cents = (int16_t)cents; n->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel); n->pad = 0;
}
static int by_start_pitch(const gn_t *a, const gn_t *b) { return a->start != b->start ? a->start > b->start : a->cents > b->cents; }
static int by_start(const gn_t *a, const gn_t *b) { return a->start > b->start; }
static void nl_sort(nl_t *l, int (*gt)(const gn_t *, const gn_t *))   /* stable (sort_by_key) */
{
    uint32_t i, j;
    for (i = 1; i < l->n; i++) {
        gn_t x = l->v[i];
        for (j = i; j > 0 && gt(&l->v[j - 1], &x); j--) l->v[j] = l->v[j - 1];
        l->v[j] = x;
    }
}
static void nl_retain_sounding(nl_t *l) { uint32_t i, k = 0; for (i = 0; i < l->n; i++) if (l->v[i].dur > 0) l->v[k++] = l->v[i]; l->n = k; }

/* parts/mod.rs tidy: inside the section, sorted, the earlier of one pitch gives way */
static void tidy(nl_t *l, const sec_t *s)
{
    uint32_t i, k;
    for (i = 0; i < l->n; i++) {
        gn_t *n = &l->v[i];
        n->start = g_min(g_max(n->start, s->start), s->end - 1);
        n->dur = g_min(n->dur, s->end - n->start);
    }
    nl_sort(l, by_start_pitch);
    for (i = 1; i < l->n; i++)
        for (k = i; k-- > 0;)
            if (l->v[k].cents == l->v[i].cents) {
                if (l->v[k].start + l->v[k].dur > l->v[i].start) l->v[k].dur = l->v[i].start - l->v[k].start;
                break;
            }
    nl_retain_sounding(l);
}
/* parts/mod.rs single_line */
static void single_line(nl_t *l)
{
    uint32_t i, k = 0;
    nl_sort(l, by_start);
    for (i = 0; i < l->n; i++) if (!k || l->v[k - 1].start != l->v[i].start) l->v[k++] = l->v[i];
    l->n = k;
    for (i = 1; i < l->n; i++) l->v[i - 1].dur = g_min(l->v[i - 1].dur, l->v[i].start - l->v[i - 1].start);
}

/* harmony.rs chord_at */
static const span_t *chord_at(uint32_t si, int32_t tick)
{
    uint32_t k;
    for (k = P.span0[si]; k < P.span0[si + 1]; k++) if (S[k].start <= tick && tick < S[k].end) return &S[k];
    return 0;
}

/* ---------------------------------------------------------------------------------------- plan.rs resolve */
static void allocate(const uint8_t *w, uint32_t n, uint32_t total, uint16_t *bars)
{
    uint32_t sum = 0, i, j, handed = 0, order[G_MAXSEC];
    for (i = 0; i < n; i++) sum += w[i];
    for (i = 0; i < n; i++) { bars[i] = (uint16_t)(total * w[i] / sum); handed += bars[i]; order[i] = i; }
    for (i = 1; i < n; i++)                     /* largest remainder first, earliest on a tie (stable) */
        for (j = i; j > 0 && total * w[order[j - 1]] % sum < total * w[order[j]] % sum; j--) {
            uint32_t t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }
    for (i = 0; i < total - handed && i < n; i++) bars[order[i]]++;
    for (;;) {                                  /* no empty section: a bar from the longest */
        uint32_t e = n, lg = n;
        for (i = 0; i < n; i++) if (!bars[i]) { e = i; break; }
        if (e == n) break;
        for (i = 0; i < n; i++) if (bars[i] > 1 && (lg == n || bars[i] > bars[lg])) lg = i;
        if (lg == n) break;
        bars[lg]--;
        bars[e]++;
    }
}

static int resolve(const gen_opts_t *o, uint32_t bars)
{
    const t2m_style_t *st = &T2M_STYLE[o->style];
    uint8_t w[G_MAXSEC] = {0};                  /* (all set below: gcc -O2 cannot tell, US-71) */
    uint16_t nb[G_MAXSEC];
    uint32_t i, k;
    int32_t start = 0;
    uint8_t entered = TR_NONE;
    P.style = o->style;
    P.sys = st->sys[o->mood];
    P.groove = st->groove;
    P.tempo = o->tempo;
    P.tonic_midi = 12 + o->key;
    P.prog = o->prog ? (uint8_t)(o->prog - 1u) : st->prog[o->mood];
    P.energy = o->energy;
    P.flow = o->flow;
    P.ntr = o->parts;
    P.nsec = st->nform;
    for (i = 0; i < o->parts; i++) {           /* the brief's tracks (t2m_kb.brief), plan_track */
        trk_t *t = &P.tr[i];
        uint32_t r = o->role[i], role = r == ROLE_OTHER ? ROLE_LEAD : r, n = 2, j;
        const t2m_pal_t *pal = &st->pal[r];
        const t2m_inst_t *in = &T2M_INST[pal->inst];
        static const int8_t REG[10][2] = {{60, 88}, {55, 79}, {48, 76}, {48, 76}, {28, 52}, {0, 127}, {0, 127},
                                          {60, 96}, {36, 60}, {60, 96}};
        int32_t lo = REG[role][0] + pal->shift, hi = REG[role][1] + pal->shift;
        g_cpy(t->id, g_ROLE_NAME[r]);
        for (j = 0; j < i; j++)                 /* unique_ids: a repeat gets _2, _3 .. */
            if (g_eq(P.tr[j].id, t->id)) {
                char *p = t->id + g_len(g_ROLE_NAME[r]);
                p[0] = '_';
                if (n >= 10) { p[1] = (char)('0' + n / 10); p[2] = (char)('0' + n % 10); p[3] = 0; }
                else { p[1] = (char)('0' + n); p[2] = 0; }
                n++;
                j = (uint32_t)-1;              /* (again from the first) */
            }
        t->role = (uint8_t)role;
        t->art = o->art[i];
        t->inst = pal->inst;
        t->pattern = pal->pattern;
        t->kit = in->kit;
        lo = g_max(lo, in->low);
        hi = g_min(hi, in->high);
        if (lo > hi) { lo = in->low; hi = in->high; }
        t->low = (lo - P.tonic_midi) * 100;
        t->high = (hi - P.tonic_midi) * 100;
    }
    for (i = 0; i < P.nsec; i++) w[i] = T2M_FORM[st->form0 + i].bars;
    if (bars < P.nsec) bars = P.nsec;          /* total_bars: at least a bar a section */
    allocate(w, P.nsec, bars, nb);
    P.nspan = 0;
    for (i = 0; i < P.nsec; i++) {
        sec_t *s = &P.sec[i];
        const t2m_form_t *f = &T2M_FORM[st->form0 + i];
        s->form = (uint8_t)(st->form0 + i);
        s->bars = nb[i];
        s->start = start;
        s->end = start + (int32_t)nb[i] * G_BAR;
        s->transition = f->transition;
        s->entered_by = entered;
        s->active = 0;
        for (k = 0; k < P.ntr; k++)
            if (!f->roles || f->roles >> P.tr[k].role & 1u) s->active |= (uint8_t)(1u << k);
        start = s->end;
        entered = f->transition;
    }
    return 0;
}

/* harmony.rs: the chords of each section, voiced */
static void voice(const span_t *chord, const span_t *prev, int32_t low, int32_t high, span_t *out)
{
    int32_t cls[6], best[4], cand[4], cost, bestc = 0;
    uint32_t n = 0, i, j, rot, found = 0;
    int32_t ctr = low + (high - low) / 2;
    for (i = 0; i < chord->nt; i++) {           /* voiced_classes */
        int32_t c = g_mod(chord->tone[i], G_OCT);
        for (j = 0; j < n && cls[j] != c; j++) {}
        if (j == n) cls[n++] = c;
    }
    {
        static const uint8_t DROP[2] = {2, 0};
        for (i = 0; i < 2; i++)
            if (n > 4 && DROP[i] < chord->nt) {
                int32_t tg = g_mod(chord->tone[DROP[i]], G_OCT);
                uint32_t k = 0;
                for (j = 0; j < n; j++) if (cls[j] != tg) cls[k++] = cls[j];
                n = k;
            }
    }
    if (n > 4) n = 4;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && cls[j - 1] > cls[j]; j--) { int32_t t = cls[j]; cls[j] = cls[j - 1]; cls[j - 1] = t; }
    for (rot = 0; rot < n; rot++) {             /* candidates, in order; the cheapest first found wins */
        int32_t stack[4], shift;
        for (i = 0; i < n; i++) {
            int32_t c = cls[(rot + i) % n];
            stack[i] = i ? stack[i - 1] + g_mod(c - stack[i - 1], G_OCT) : c;
        }
        shift = g_div(low - stack[0], G_OCT) * G_OCT;
        if (stack[0] + shift < low) shift += G_OCT;
        while (stack[n - 1] + shift <= high) {
            for (i = 0; i < n; i++) cand[i] = stack[i] + shift;
            if (prev) {                         /* motion */
                cost = 0;
                for (i = 0; i < n; i++) {
                    int32_t m = 0x7FFFFFFF;
                    for (j = 0; j < prev->nv; j++) m = g_min(m, g_abs(prev->voice[j] - cand[i]));
                    cost += prev->nv ? m : 0;
                }
                for (j = 0; j < prev->nv; j++) {
                    int32_t m = 0x7FFFFFFF;
                    for (i = 0; i < n; i++) m = g_min(m, g_abs(cand[i] - prev->voice[j]));
                    cost += n ? m : 0;
                }
            } else {
                cost = 0;
                for (i = 0; i < n; i++) cost += g_abs(cand[i] - ctr);
            }
            if (!found || cost < bestc) { bestc = cost; for (i = 0; i < n; i++) best[i] = cand[i]; found = 1; }
            shift += G_OCT;
        }
    }
    if (!found)
        for (i = 0; i < n; i++) best[i] = low + g_mod(cls[i] - low, G_OCT);
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && best[j - 1] > best[j]; j--) { int32_t t = best[j]; best[j] = best[j - 1]; best[j - 1] = t; }
    for (i = 0; i < n; i++) out->voice[i] = (int16_t)best[i];
    out->nv = (uint8_t)n;
}

static int timeline(uint32_t mood)
{
    const t2m_prog_t *pg = &T2M_PROG[P.prog];
    int32_t low = (48 - P.tonic_midi) * 100, high = (76 - P.tonic_midi) * 100, len = (int32_t)(pg->bpc ? pg->bpc : 1) * G_BAR;
    uint32_t si, k, carry = 0;
    P.nspan = 0;
    for (si = 0; si < P.nsec; si++) {
        const sec_t *s = &P.sec[si];
        int32_t start = s->start;
        P.span0[si] = P.nspan;
        for (k = P.flow ? carry : 0u; start < s->end; k = (k + 1) % pg->n) {
            const t2m_chord_t *c = &T2M_CHORD[pg->first + k];
            span_t *sp;
            int32_t root;
            uint32_t i;
            if (P.nspan >= G_MAXSPAN) return GEN_EFULL;
            sp = &S[P.nspan];
            root = c->acc ? g_mod(((const int32_t[7]){0, 200, 400, 500, 700, 900, 1100})[c->degree] + c->acc * 100, G_OCT)
                          : g_mod(sys_pitch(c->degree), G_OCT);
            sp->root = (int16_t)root;
            sp->nt = c->n;
            for (i = 0; i < c->n; i++) sp->tone[i] = (int16_t)(root + c->iv[i] * 100);
            voice(sp, P.nspan > P.span0[si] ? &S[P.nspan - 1] : 0, low, high, sp);
            sp->start = start;
            sp->end = g_min(start + len, s->end);
            start = sp->end;
            P.nspan++;
            carry = (k + 1) % pg->n;            /* (US-77: where a flowing progression goes on) */
        }
    }
    P.span0[P.nsec] = P.nspan;
    return 0;
}

/* ------------------------------------------------------------------------------------------ parts/drums.rs */
static uint32_t lane_hit(const t2m_lane_t *l, uint32_t step) { return l->hits >> (2 * step) & 3u; }   /* 0 . 1 X 2 x 3 g */
static uint32_t swing_ratio(const t2m_groove_t *g, uint32_t bpm)
{
    uint32_t i, n = g->nswing;
    if (!n) return 1000;
    if (bpm <= g->swing_bpm[0]) return g->swing_ratio[0];
    if (bpm >= g->swing_bpm[n - 1]) return g->swing_ratio[n - 1];
    for (i = 0; i + 1 < n; i++) {
        uint32_t sb = g->swing_bpm[i], fb = g->swing_bpm[i + 1];
        if (bpm >= sb && bpm <= fb && fb > sb) {
            int32_t r = (int32_t)g->swing_ratio[i] + ((int32_t)g->swing_ratio[i + 1] - (int32_t)g->swing_ratio[i]) * (int32_t)(bpm - sb) / (int32_t)(fb - sb);
            return (uint32_t)r;   /* (small: 32 bits are plenty) */
        }
    }
    return g->swing_ratio[n - 1];
}
typedef struct { int32_t step_ticks, swing_ticks; uint32_t spb; } dshape_t;
static void drum_lane(const dshape_t *sh, const t2m_lane_t *l, uint32_t from, uint32_t to, int32_t bar_start,
                      const t2m_inst_t *kit, rng_t *r, nl_t *out)
{
    const t2m_groove_t *g = grv();
    uint32_t step, note = kit->note[l->piece];
    if (!note) return;
    for (step = 0; step < g->steps; step++) {
        uint32_t hit = lane_hit(l, step), within = step % sh->spb;
        int32_t accent = g->accent[step], metric = within == 0 ? 4 : within * 2 == sh->spb ? 0 : -6, human, vel, off;
        if (!hit) continue;
        human = rng_between(r, -3, 3);          /* drawn for every written hit, played or not */
        vel = hit == 1 ? 112 + accent + metric + human : hit == 2 ? 92 + accent + metric + human : g_min(34 + accent + human, 50);
        if (step < from || step >= to) continue;          /* (ghosts: every part is busy 0.5 >= 0.35) */
        off = (step % g->swing_steps == g->swing_steps / 2u ? sh->swing_ticks : 0) + g->timing[step] + l->late;
        nl_push(out, bar_start + (int32_t)step * sh->step_ticks + off, g_max(sh->step_ticks / 2, 1), (int32_t)note * 100, vel);
    }
}
static void drums(uint32_t ti, uint32_t si, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    const t2m_form_t *f = frm(s);
    const t2m_groove_t *g = grv();
    const t2m_inst_t *kit = &T2M_INST[t->inst];
    rng_t r;
    uint32_t bar, i;
    rng_init(&r, P.seed, t->id, "", f->id);
    if (g->npat) {                              /* from_patterns */
        uint32_t near = 99, nch = 0, main, var, fill = 0xFF;
        const t2m_pat_t *choice[16];
        dshape_t sh;
        int32_t pair;
        uint32_t ratio;
        uint64_t roll;
        int32_t band = P.energy ? g_max(0, g_min(2, (int32_t)f->band + P.energy)) : (int32_t)f->band;   /* (US-77) */
        for (i = 0; i < g->npat; i++) near = (uint32_t)g_min((int32_t)near, g_abs((int32_t)T2M_PAT[g->pat0 + i].band - band));
        for (i = 0; i < g->npat; i++)
            if ((uint32_t)g_abs((int32_t)T2M_PAT[g->pat0 + i].band - band) == near) choice[nch++] = &T2M_PAT[g->pat0 + i];
        main = rng_below(&r, nch);
        var = rng_below(&r, nch);
        roll = rng_u64(&r);
        if (s->transition == TR_FILL_LIGHT || s->transition == TR_FILL_HEAVY) {   /* fill_for */
            uint32_t heavy = s->transition == TR_FILL_HEAVY, nsized = 0, cnt, k = 0;
            for (i = 0; i < g->nfill; i++) nsized += T2M_FILL[g->fill0 + i].heavy == heavy;
            cnt = nsized ? nsized : g->nfill;
            if (cnt) {
                uint32_t want = mod64(roll, cnt);
                for (i = 0; i < g->nfill; i++)
                    if (!nsized || T2M_FILL[g->fill0 + i].heavy == heavy) { if (k++ == want) { fill = g->fill0 + i; break; } }
            }
        }
        sh.step_ticks = G_BAR / g->steps;
        pair = sh.step_ticks * g->swing_steps;
        ratio = swing_ratio(g, P.tempo);
        sh.swing_ticks = pair * (int32_t)ratio / ((int32_t)ratio + 1000) - pair / 2;
        sh.spb = g->steps / 4u ? g->steps / 4u : 1u;
        for (bar = 0; bar < s->bars; bar++) {
            int32_t bs = s->start + (int32_t)bar * G_BAR;
            int last = bar + 1 == s->bars;
            const t2m_pat_t *p = choice[bar % 4 == 3 ? var : main];
            uint32_t from = fill != 0xFF && last ? T2M_FILL[fill].step : g->steps;
            for (i = 0; i < p->n; i++) drum_lane(&sh, &T2M_LANE[p->first + i], 0, from, bs, kit, &r, out);
            if (fill != 0xFF && last)
                for (i = 0; i < T2M_FILL[fill].n; i++) drum_lane(&sh, &T2M_LANE[T2M_FILL[fill].first + i], from, g->steps, bs, kit, &r, out);
        }
    } else {                                    /* from_meter: 4/4, strong 0 and 2, every beat a group */
        static const uint8_t PIECE_KICK = T2M_KICK;
        int fillb = s->transition == TR_FILL_LIGHT || s->transition == TR_FILL_HEAVY;
        uint32_t kick = kit->note[PIECE_KICK], snare = 0, hat = 0;
        for (i = 0; i < T2M_NPIECE; i++) {
            if (g_eq(T2M_PIECE[i], "snare")) snare = kit->note[i];
            if (g_eq(T2M_PIECE[i], "closed_hat")) hat = kit->note[i];
        }
        for (bar = 0; bar < s->bars; bar++) {
            int32_t bs = s->start + (int32_t)bar * G_BAR, at;
            int filling = fillb && bar + 1 == s->bars;
            uint32_t pos;
            for (pos = 0; pos < 4; pos++) {
                uint32_t pc = pos == 0 || pos == 2 ? kick : snare;
                if (!(filling && pos >= 3) && pc) nl_push(out, bs + (int32_t)pos * G_BEAT, G_BEAT / 2, (int32_t)pc * 100, 112 + rng_between(&r, -3, 3));
            }
            for (at = 0; at < G_BAR; at += G_BEAT) {
                if (filling && at >= 3 * G_BEAT) { if (snare) nl_push(out, bs + at, G_BEAT / 2, (int32_t)snare * 100, 100 + rng_between(&r, -3, 3)); }
                else if (hat && !P.energy) nl_push(out, bs + at, G_BEAT / 2, (int32_t)hat * 100, 92 + rng_between(&r, -3, 3));
                else if (hat) {                 /* (US-77) DENSITY: hats on every other beat / none, or 8ths / 16ths */
                    int32_t v = 92 + rng_between(&r, -3, 3), sub = P.energy > 1 ? 4 : 2, x;
                    if (P.energy > 0 || (P.energy == -1 && at % (2 * G_BEAT) == 0))
                        nl_push(out, bs + at, P.energy > 0 ? G_BEAT / sub : G_BEAT / 2, (int32_t)hat * 100, v);
                    for (x = 1; P.energy > 0 && x < sub; x++)
                        nl_push(out, bs + at + x * G_BEAT / sub, G_BEAT / sub, (int32_t)hat * 100, x * 2 == sub ? 76 : 64);
                }
            }
        }
    }
    if ((s->entered_by == TR_CRASH || s->entered_by == TR_FILL_HEAVY) && kit->note[T2M_CRASH])
        nl_push(out, s->start, G_BAR / 4, kit->note[T2M_CRASH] * 100, 110);
    if (s->transition == TR_BREAK) {
        uint32_t k = 0;
        for (i = 0; i < out->n; i++) if (out->v[i].start < s->end - G_BEAT) out->v[k++] = out->v[i];
        out->n = k;
    }
    tidy(out, s);
}

/* ------------------------------------------------------------------------------------------- parts/bass.rs */
typedef struct { const trk_t *t; nl_t *l; int32_t last; } line_t;
static void line_push(line_t *ln, int32_t start, int32_t until, int32_t pitch, int32_t vel) { nl_push(ln->l, start, until - start, pitch, vel); ln->last = pitch; }
static void line_play(line_t *ln, int32_t start, int32_t until, int32_t cents, int32_t vel)
{
    int32_t p;
    if (until <= start) return;
    if (place(ln->t, cents, ln->last, &p)) line_push(ln, start, until, p, vel);
}
static void line_exact(line_t *ln, int32_t start, int32_t until, int32_t pitch, int32_t vel)
{
    if (until > start && pitch >= ln->t->low && pitch <= ln->t->high) line_push(ln, start, until, pitch, vel);
}
static void line_jump(line_t *ln, int32_t at, int32_t until, int32_t vel)   /* the last note played, an octave up */
{
    int32_t up;
    if (!ln->l->n) return;
    up = ln->l->v[ln->l->n - 1].cents + G_OCT;
    if (up <= ln->t->high) { ln->l->n--; line_exact(ln, at, until, up, vel); }
}
static uint32_t span_bars(const span_t *sp) { int32_t b = (sp->end - sp->start + G_BAR - 1) / G_BAR; return (uint32_t)(b < 1 ? 1 : b); }

static void bass(uint32_t ti, uint32_t si, const int32_t *kicks, uint32_t nk, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    uint32_t fam = t->pattern != 255 ? t->pattern : grv()->bass, k;
    line_t ln = {t, out, t->low + (t->high - t->low) / 3};
    rng_t r;
    if (P.style >= T2M_NSTYLE_T2M && g_salted(t->id)                  /* (US-79) the FM-1's styles: a GROOVE morph or */
        && (fam == BF_ROOT_HOLD || fam == BF_ROOT_EIGHTHS || fam == BF_OCTAVE_BOUNCE))   /* a new take of a line */
        fam = (uint32_t)(g_salt >> 32) & 2u ? BF_KICK_LOCK : BF_SYNCOPATED;   /* that draws nothing gets one that does */
    rng_init(&r, P.seed, t->id, "", frm(s)->id);
    for (k = P.span0[si]; k < P.span0[si + 1]; k++) {
        const span_t *sp = &S[k], *next = k + 1 < P.span0[si + 1] ? &S[k + 1] : 0;
        int32_t root = sp->root, at;
        uint32_t b, i;
        switch (fam) {
        case BF_ROOT_HOLD: line_play(&ln, sp->start, sp->end, root, 100); break;
        case BF_ROOT_EIGHTHS:                   /* (busy 0.5: eighths) */
            for (at = sp->start; at < sp->end; at += G_EIGHTH)
                line_play(&ln, at, g_min(at + G_EIGHTH, sp->end), root, (at - sp->start) % G_BAR == 0 ? 100 : 86);
            break;
        case BF_KICK_LOCK: {
            int32_t on[72];                    /* a span is at most 4 bars of 16 steps */
            uint32_t n = 0;
            for (i = 0; i < nk && n < sizeof on / sizeof on[0] - 1; i++) if (kicks[i] >= sp->start && kicks[i] < sp->end) on[1 + n++] = kicks[i];
            if (n && on[1] == sp->start) { for (i = 0; i < n; i++) on[i] = on[i + 1]; }
            else { on[0] = sp->start; n++; }
            for (i = 0; i < n; i++) {
                int32_t until = i + 1 < n ? on[i + 1] : sp->end, vel = i == 0 ? 100 : 86;
                int jump = i > 0 && rng_chance(&r, 250);
                line_play(&ln, on[i], until, root, vel);
                if (jump) line_jump(&ln, on[i], until, vel);
            }
            break;
        }
        case BF_WALKING: {
            uint32_t beats = (uint32_t)g_max((sp->end - sp->start + G_BEAT - 1) / G_BEAT, 1);
            for (i = 0; i < beats; i++) {
                int32_t a = sp->start + (int32_t)i * G_BEAT, until = g_min(a + G_BEAT, sp->end), vel = i == 0 ? 100 : 86;
                if (i == 0) line_play(&ln, a, until, root, vel);
                else if (i == beats - 1) {      /* approach */
                    int32_t goal, tg = next ? next->root : root;
                    static const int32_t STEPS[3] = {-100, 100, -200};
                    if (place(t, tg, ln.last, &goal)) {
                        uint32_t first = rng_below(&r, 3), o, done = 0;
                        for (o = 0; o < 3 && !done; o++) {
                            int32_t st = STEPS[(first + o) % 3];
                            if (goal + st >= t->low && goal + st <= t->high) { line_exact(&ln, a, until, goal + st, vel); done = 1; }
                        }
                        if (!done) line_exact(&ln, a, until, goal, vel);
                    }
                } else {
                    uint32_t pk = rng_below(&r, sp->nt);
                    line_play(&ln, a, until, pk < sp->nt ? sp->tone[pk] : root, vel);
                }
            }
            break;
        }
        case BF_OCTAVE_BOUNCE: {
            int high = 0;
            for (at = sp->start; at < sp->end; at += G_EIGHTH) {
                int32_t until = g_min(at + G_EIGHTH, sp->end), vel = high ? 86 : 100;
                line_play(&ln, at, until, root, vel);
                if (high) line_jump(&ln, at, until, vel);
                high = !high;
            }
            break;
        }
        case BF_SYNCOPATED: {                   /* (busy 0.5: level 1, eighths 0 3 6) */
            static const int32_t POS[3] = {0, 3, 6};
            int32_t fifth = sp->nt > 2 ? sp->tone[2] : root;
            for (b = 0; b < span_bars(sp); b++) {
                int32_t bs = sp->start + (int32_t)b * G_BAR;
                for (i = 0; i < 3; i++) {
                    int32_t a = bs + POS[i] * G_EIGHTH, until;
                    int use5;
                    if (a >= sp->end) break;
                    until = g_min(i + 1 < 3 ? bs + POS[i + 1] * G_EIGHTH : bs + G_BAR, sp->end);
                    use5 = i > 0 && rng_chance(&r, 200);
                    line_play(&ln, a, until, use5 ? fifth : root, i == 0 ? 100 : 86);
                }
            }
            break;
        }
        case BF_TUMBAO:
            for (b = 0; b < span_bars(sp); b++) {
                int32_t bs = sp->start + (int32_t)b * G_BAR, be = bs + G_BAR, early = be - G_EIGHTH;
                int lastbar = be >= sp->end, ant = bs == sp->start && k != P.span0[si];
                int has;
                int32_t tg;
                if (!ant) line_play(&ln, bs, g_min(bs + 3 * G_EIGHTH, sp->end), root, 100);
                line_play(&ln, bs + 3 * G_EIGHTH, g_min(be - G_EIGHTH, sp->end), root, 86);
                has = lastbar ? next != 0 : 1;
                tg = lastbar ? (next ? next->root : 0) : root;
                if (has && early >= bs && early < sp->end) line_play(&ln, early, lastbar ? be + 3 * G_EIGHTH : be, tg, 100);
            }
            break;
        }
    }
    single_line(out);
    tidy(out, s);
}

/* ----------------------------------------------------------------------------------------- parts/chords.rs */
static void chord_hit(nl_t *out, const span_t *sp, const int32_t *pp, uint32_t np, int32_t at, int32_t until, int32_t vel)
{
    uint32_t i;
    until = g_min(until, sp->end);
    if (until > at) for (i = 0; i < np; i++) nl_push(out, at, until - at, pp[i], vel);
}
static void chords(uint32_t ti, uint32_t si, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    const t2m_form_t *f = frm(s);
    uint32_t fam, k, i, j;
    rng_t r;
    rng_init(&r, P.seed, t->id, "", f->id);
    if (t->role == ROLE_DRONE && P.span0[si] == P.span0[si + 1]) fam = CF_DRONE;
    else if (t->pattern != 255 && t->pattern != CF_DRONE) fam = t->pattern;
    else fam = t->role == ROLE_DRONE ? CF_DRONE : t->role == ROLE_PAD ? CF_SUSTAIN : grv()->chords;
    if (fam == CF_DRONE) {                      /* drone: under chords it holds the tonic */
        int32_t p;
        if (place(t, sys_pitch(0), center(t), &p)) nl_push(out, s->start, s->end - s->start, p, 78);
    } else
        for (k = P.span0[si]; k < P.span0[si + 1]; k++) {
            const span_t *sp = &S[k];
            int32_t pp[4], at, b;
            uint32_t np = 0, nb = span_bars(sp);
            for (i = 0; i < sp->nv; i++) {      /* placed: sorted, deduplicated */
                int32_t p;
                if (place(t, sp->voice[i], sp->voice[i], &p)) pp[np++] = p;
            }
            for (i = 1; i < np; i++)
                for (j = i; j > 0 && pp[j - 1] > pp[j]; j--) { int32_t x = pp[j]; pp[j] = pp[j - 1]; pp[j - 1] = x; }
            for (i = 0, j = 0; i < np; i++) if (!j || pp[j - 1] != pp[i]) pp[j++] = pp[i];
            np = j;
            switch (fam) {
            case CF_SUSTAIN:
                if (P.energy > 0)               /* (US-77) DENSITY: hit again each half bar / beat */
                    for (at = sp->start; at < sp->end; at += P.energy > 1 ? G_BEAT : 2 * G_BEAT)
                        chord_hit(out, sp, pp, np, at, g_min(at + (P.energy > 1 ? G_BEAT : 2 * G_BEAT), sp->end), at == sp->start ? 92 : 80);
                else chord_hit(out, sp, pp, np, sp->start, sp->end, 92);
                break;
            case CF_STABS:
                for (b = 0; b < (int32_t)nb; b++) {
                    int32_t bs = sp->start + b * G_BAR, x;
                    int32_t stabs = P.energy ? g_max(1, g_min(4, (int32_t)f->stabs + P.energy)) : (int32_t)f->stabs;   /* (US-77) */
                    for (x = 0; x < stabs; x++) {
                        at = bs + x * G_BEAT;
                        if (at >= bs + G_BAR) break;
                        chord_hit(out, sp, pp, np, at, at + G_EIGHTH, x == 0 ? 92 : 78);
                    }
                }
                break;
            case CF_STRUM: {
                int32_t ms = rng_between(&r, 10, 30), gap = g_max(ms * (int32_t)P.tempo * 16 / 1000, 1);
                for (b = 0; b < (int32_t)nb; b++) {
                    int32_t bs = sp->start + b * G_BAR, until = g_min(bs + G_BAR, sp->end);
                    for (i = 0; i < np; i++) {
                        at = bs + (int32_t)i * gap;
                        if (at < until) nl_push(out, at, until - at, pp[i], 92);
                    }
                }
                break;
            }
            case CF_COMPING: {
                static const int32_t ORDER[8] = {0, 3, 6, 2, 5, 4, 7, 1};
                int32_t pos[8];
                uint32_t want = f->comping < 8 ? f->comping : 8, n;
                if (P.energy) want = (uint32_t)g_max(1, g_min(8, (int32_t)want + P.energy));   /* (US-77) */
                for (n = 0; n < want; n++) pos[n] = ORDER[n];
                for (i = 1; i < n; i++)
                    for (j = i; j > 0 && pos[j - 1] > pos[j]; j--) { int32_t x = pos[j]; pos[j] = pos[j - 1]; pos[j - 1] = x; }
                for (b = 0; b < (int32_t)nb; b++) {
                    int32_t bs = sp->start + b * G_BAR;
                    for (i = 0; i < n; i++) {
                        int32_t a = bs + pos[i] * G_EIGHTH, nx = i + 1 < n ? bs + pos[i + 1] * G_EIGHTH : bs + G_BAR;
                        chord_hit(out, sp, pp, np, a, a + g_max((nx - a) / 2, g_min(G_EIGHTH, nx - a)), pos[i] == 0 ? 92 : 78);
                    }
                }
                break;
            }
            case CF_BROKEN: {
                int32_t bk = P.energy > 1 ? G_EIGHTH / 2 : P.energy < 0 ? G_BEAT : G_EIGHTH;   /* (US-77) DENSITY */
                if (!np) break;
                for (at = sp->start, i = 0; at < sp->end; at += bk, i++)
                    nl_push(out, at, g_min(at + bk, sp->end) - at, pp[i % np], i == 0 ? 92 : 78);
                break;
            }
            }
        }
    tidy(out, s);
}

/* ----------------------------------------------------------------------------------------- motif.rs (invent) */
typedef struct { int32_t deg[8], dur[8]; uint32_t n; } cellm_t;
static void motif(uint32_t ti, cellm_t *c)
{
    static const int32_t CH[5] = {G_EIGHTH, G_EIGHTH, G_BEAT, G_BEAT, G_BEAT + G_EIGHTH};
    static const int32_t START[3] = {0, 2, 4};
    rng_t r;
    int32_t used = 0, d;
    uint32_t i;
    rng_init(&r, P.seed, P.tr[ti].id, "", "~motif");
    c->n = 3 + rng_below(&r, 2);
    for (i = 0; i < c->n; i++) {
        int32_t left = (int32_t)(c->n - 1 - i), room = 2 * G_BEAT - used - left * G_EIGHTH;
        c->dur[i] = g_max(g_min(CH[rng_below(&r, 5)], room), 1);
        used += c->dur[i];
    }
    d = START[rng_below(&r, 3)];
    for (i = 0; i < c->n; i++) {
        c->deg[i] = d;
        d = g_min(g_max(d + rng_between(&r, -2, 2), -3), 8);
    }
}

/* ----------------------------------------------------------------------------------------- parts/melody.rs */
typedef struct {
    trk_t w;                                    /* the working range: the top 500 cents left for the peak */
    int32_t top, last;
    uint32_t si;
    nl_t *l;
    uint16_t peak[G_PEAKS];
    uint32_t npeak;
} singer_t;
static int strong_at(const sec_t *s, int32_t at) { int32_t b = g_mod(at - s->start, G_BAR); return b == 0 || b == G_BAR / 2; }
static uint32_t classes_at(uint32_t si, int32_t at, int32_t *cls)
{
    const span_t *sp = chord_at(si, at);
    uint32_t i;
    if (sp) { for (i = 0; i < sp->nt; i++) cls[i] = g_mod(sp->tone[i], G_OCT); return sp->nt; }
    cls[0] = g_mod(sys_pitch(0), G_OCT); cls[1] = g_mod(sys_pitch(2), G_OCT); cls[2] = g_mod(sys_pitch(4), G_OCT);
    return 3;
}
/* options sorted by (distance to near, pitch), deduplicated; the first two */
static uint32_t nearest_two(int32_t *opt, uint32_t n, int32_t near)
{
    uint32_t i, j, k = 0;
    for (i = 1; i < n; i++)
        for (j = i; j > 0; j--) {
            int32_t a = opt[j - 1], b = opt[j];
            if (g_abs(a - near) > g_abs(b - near) || (g_abs(a - near) == g_abs(b - near) && a > b)) { opt[j - 1] = b; opt[j] = a; }
            else break;
        }
    for (i = 0; i < n; i++) if (!k || opt[k - 1] != opt[i]) opt[k++] = opt[i];
    return k < 2 ? k : 2;
}
static int32_t chord_tone(singer_t *g, int32_t at, int32_t near, rng_t *r, int root)
{
    int32_t cls[6], opt[6];
    uint32_t n = classes_at(g->si, at, cls), i, no = 0;
    if (root) n = 1;
    for (i = 0; i < n; i++) if (place(&g->w, cls[i], near, &opt[no])) no++;
    no = nearest_two(opt, no, near);
    return no == 0 ? near : no == 1 ? opt[0] : opt[rng_below(r, 2)];
}
static int32_t melody_step(singer_t *g, int32_t from, rng_t *r)
{
    int32_t here = nearest_degree(from), c = center(&g->w), pull = from > c ? 1 : from < c ? -1 : 0, size, dir;
    int32_t mv[4] = {-2, -1, 1, 2}, key[4];
    uint32_t i, j;
    size = rng_below(r, 10) < 6 ? 1 : 2;
    dir = rng_below(r, 2) == 0 ? -1 : 1;
    if (g_abs(from - c) > 700 && rng_below(r, 4) != 0) dir = -pull;
    for (i = 0; i < 4; i++) key[i] = (mv[i] * dir != size) * 10 + (g_abs(mv[i]) != size);
    for (i = 1; i < 4; i++)
        for (j = i; j > 0 && key[j - 1] > key[j]; j--) {
            int32_t x = key[j]; key[j] = key[j - 1]; key[j - 1] = x;
            x = mv[j]; mv[j] = mv[j - 1]; mv[j - 1] = x;
        }
    for (i = 0; i < 4; i++) {
        int32_t p;
        if (place(&g->w, sys_pitch(here + mv[i]), from, &p) && g_abs(p - from) <= 500) return p;
    }
    return from;
}
static void sing(singer_t *g, int32_t start, int32_t dur, int32_t pitch, int32_t vel)
{
    if (dur <= 0) return;
    if (vel == 98 && g->npeak < G_PEAKS) g->peak[g->npeak++] = (uint16_t)g->l->n;
    nl_push(g->l, start, dur, pitch, vel);
    g->last = pitch;
}
static void phrase_rest(singer_t *g, const sec_t *s, int32_t at, int32_t cadence, int32_t end, int lastp, rng_t *r);
static void phrase(singer_t *g, const sec_t *s, int32_t start, int32_t end, const cellm_t *idea, int lastp, rng_t *r)
{
    int32_t cadence = g_max(end - 2 * G_BEAT, start), at = start, opening = sys_pitch(idea->deg[0]), first = 0;
    int have = 0;
    uint32_t i;
    for (i = 0; i < idea->n; i++) {
        int32_t dur, base, pitch;
        int st;
        if (at + g_min(G_EIGHTH, idea->dur[i]) > cadence) break;
        dur = g_min(idea->dur[i], cadence - at);
        base = sys_pitch(idea->deg[i]);
        st = strong_at(s, at);
        if (st) pitch = chord_tone(g, at, g->last, r, 0);
        else if (have) {
            int32_t want = first + (base - opening);
            if (!place(&g->w, g_mod(want, G_OCT), want, &pitch)) pitch = g->last;
        } else pitch = g->last;
        if (!have) { first = pitch; have = 1; }
        sing(g, at, dur, pitch, st ? 98 : 84);
        at += dur;
    }
    phrase_rest(g, s, at, cadence, end, lastp, r);
}
/* the phrase from at on: the composer's own notes to the cadence, then its note (melody.rs) */
static void phrase_rest(singer_t *g, const sec_t *s, int32_t at, int32_t cadence, int32_t end, int lastp, rng_t *r)
{
    while (at < cadence) {
        uint32_t pick = rng_below(r, 1000);     /* duration (busy 0.5: an eighth below 450, a half above 875) */
        uint32_t e8 = (uint32_t)(450 + 100 * P.energy), h2 = (uint32_t)(875 + 50 * P.energy);   /* (US-77: busier, sparser) */
        int32_t dur = g_max(g_min(pick < e8 ? G_EIGHTH : pick > h2 ? 2 * G_BEAT : G_BEAT, cadence - at), 1), pitch;
        int st = strong_at(s, at);
        pitch = st ? chord_tone(g, at, g->last, r, 0) : melody_step(g, g->last, r);
        sing(g, at, dur, pitch, st ? 98 : 84);
        at += dur;
        if (at < cadence && rng_below(r, 1000) < (uint32_t)(75 - 25 * P.energy)) at += g_min(G_EIGHTH, cadence - at);   /* a rest: (1 - 0.5) x 150 */
    }
    sing(g, cadence, g_min(G_BEAT, end - cadence), chord_tone(g, cadence, g->last, r, lastp), 98);
}
/* (US-82, decision 109) the player's idea (gen_opts_t.idea), stated by one track: the lead, else the first melodic part */
static const gen_idea_t *g_idea;                /* 0: none, text2midi's own */
static uint32_t g_idea_ti = GEN_MAX_PARTS;      /* the track stating it */
static const uint8_t G_ISCALE[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};
static int16_t g_uc[GEN_IDEA_MAX];              /* its notes in the song: cents, in the track's range */
static uint32_t idea_track(void)
{
    static const uint8_t PREF[7] = {ROLE_LEAD, ROLE_COUNTER, ROLE_OTHER, ROLE_ARP, ROLE_CHORDS, ROLE_PAD, ROLE_DRONE};
    uint32_t k, ti;
    for (k = 0; k < 7u; k++) for (ti = 0; ti < P.ntr; ti++) if (P.tr[ti].role == PREF[k]) return ti;
    return GEN_MAX_PARTS;
}
static int idea_section(const sec_t *s) { return !g_has(frm(s)->id, "bridge") && !g_has(frm(s)->id, "break"); }
/* its notes as the song's: degree for degree from the key it was played in to the song's key and mode (a note off
 * that scale as far above the degree below it), then whole octaves so its middle sits mid-range, a note still
 * outside the range (low .. top) folded in */
static void idea_place(const trk_t *t, int32_t top)
{
    const gen_idea_t *d = g_idea;
    int32_t lo = 0x7FFFFFFF, hi = -0x7FFFFFFF, sh, c;
    uint32_t i, k;
    for (i = 0; i < d->n; i++) {
        int32_t rel = (int32_t)d->v[i].pitch - (int32_t)d->key, pc = g_mod(rel, 12);
        for (k = 6; G_ISCALE[d->mood][k] > pc; k--) {}
        c = g_div(rel, 12) * G_OCT + (T2M_SYS[P.sys].steps[k] + pc - G_ISCALE[d->mood][k]) * 100;
        g_uc[i] = (int16_t)c;
        lo = g_min(lo, c);
        hi = g_max(hi, c);
    }
    sh = g_div(center(t) - (lo + hi) / 2 + G_OCT / 2, G_OCT) * G_OCT;
    for (i = 0; i < d->n; i++) {
        c = g_uc[i] + sh;
        while (c > top && c - G_OCT >= t->low) c -= G_OCT;
        while (c < t->low && c + G_OCT <= top) c += G_OCT;
        g_uc[i] = (int16_t)c;
    }
}
/* a note of the idea on a strong beat (1, 3) that clashes with the chord (not one of its tones and a semitone from one,
 * or off the scale): the nearest chord tone in the range (a tie: the lower) */
static int32_t idea_fit(const singer_t *g, const sec_t *s, int32_t at, int32_t c)
{
    int32_t cls[6], best = c, bd = -1;
    uint32_t n, i;
    int clash = g_abs(sys_pitch(nearest_degree(c)) - c) != 0;
    trk_t w = g->w;
    if (!strong_at(s, at)) return c;
    n = classes_at(g->si, at, cls);
    for (i = 0; i < n; i++) {
        int32_t ap = g_mod(c - cls[i], G_OCT);
        if (ap == 0) return c;
        if (ap == 100 || ap == G_OCT - 100) clash = 1;
    }
    if (!clash) return c;
    w.high = g->top;
    for (i = 0; i < n; i++) {
        int32_t p;
        if (place(&w, cls[i], c, &p) && (bd < 0 || g_abs(p - c) < bd || (g_abs(p - c) == bd && p < best))) { best = p; bd = g_abs(p - c); }
    }
    return best;
}
/* a phrase on the idea: op 0 stated as played, 1 a scale step up, 2 a syncopated take (every other note a 16th
 * later), 3 its first half answered by the composer; from: the idea's step it starts at (a section shorter than the
 * idea states the next bar of it each time). Then the composer's own notes and cadence when there is room */
static void idea_phrase(singer_t *g, const sec_t *s, int32_t start, int32_t end, uint32_t op, uint32_t from, int lastp, rng_t *r)
{
    const gen_idea_t *d = g_idea;
    const int32_t q = G_BEAT / 4;
    int32_t cadence = g_max(end - 2 * G_BEAT, start), at = start;
    uint32_t i, n = op == 3u ? (d->n + 1u) / 2u : d->n;
    for (i = 0; i < n; i++) {
        int32_t on, len = d->v[i].len * q, c = g_uc[i];
        if (d->v[i].step < from) continue;
        on = start + (int32_t)(d->v[i].step - from) * q;
        if (op == 2u && (i & 1u) && len > q && (i + 1u >= d->n || d->v[i + 1u].step > d->v[i].step + 1u)) { on += q; len -= q; }
        if (on >= end) break;
        if (op == 1u) {
            int32_t dg = nearest_degree(c);
            c += sys_pitch(dg + 1) - sys_pitch(dg);
            if (c > g->top && c - G_OCT >= g->w.low) c -= G_OCT;
        }
        len = g_min(len, end - on);
        c = idea_fit(g, s, on, c);
        sing(g, on, len, c, strong_at(s, on) ? 96 : 84);
        at = g_max(at, on + len);
    }
    if (at <= cadence) phrase_rest(g, s, at, cadence, end, lastp, r);
}

static void develop(const cellm_t *c, uint32_t op, cellm_t *o)
{
    uint32_t i;
    *o = *c;
    if (op == 1) for (i = 0; i < o->n; i++) o->deg[i] += 1;                 /* Sequence(1) */
    else if (op == 2) for (i = 0; i < o->n; i++) o->deg[i] = c->deg[0] * 2 - c->deg[i];   /* Invert */
    else if (op == 3) {                         /* AnswerTo(0) */
        int32_t last = o->deg[o->n - 1], base = g_div(last, 7) * 7, cand[3] = {base - 7, base, base + 7}, best = cand[0];
        for (i = 1; i < 3; i++) if (g_abs(cand[i] - last) < g_abs(best - last)) best = cand[i];
        o->deg[o->n - 1] = best;
    }
}
static void lead(uint32_t ti, uint32_t si, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    static singer_t g;                          /* (static: 600 bytes off the stack) */
    cellm_t idea, dev;
    rng_t r;
    int32_t start = s->start, len = (s->bars >= 4 && s->bars % 4 == 0 ? 4 : 2) * G_BAR, middle;
    uint32_t idx = 0, i;
    int user = g_idea && ti == g_idea_ti && idea_section(s);   /* (US-82) the player's idea */
    uint32_t from = 0;
    rng_init(&r, P.seed, t->id, "", frm(s)->id);
    motif(ti, &idea);
    g.w = *t;
    g.w.high = g_max(t->high - 500, t->low);
    g.top = t->high;
    g.last = center(t);
    g.si = si;
    g.l = out;
    g.npeak = 0;
    if (user) {
        uint32_t bars = g_idea->v[g_idea->n - 1u].step >= GEN_IDEA_STEPS / 2u ? 2u : 1u, k, before = 0;
        idea_place(t, t->high);
        for (k = 0; k < si; k++) before += (P.sec[k].active >> ti & 1u) && idea_section(&P.sec[k]);
        if ((uint32_t)(s->end - s->start) < bars * G_BAR) from = before % bars * (GEN_IDEA_STEPS / 2u);
    }
    while (start < s->end) {
        int32_t end = g_min(start + len, s->end);
        if (user) idea_phrase(&g, s, start, end, idx ? rng_below(&r, 4) : 0u, idx ? 0u : from, end >= s->end, &r);
        else {
            develop(&idea, idx % 4, &dev);
            phrase(&g, s, start, end, &dev, end >= s->end, &r);
        }
        start = end;
        idx++;
    }
    middle = s->start + (s->end - s->start) / 2;   /* raise_peak */
    {
        int32_t chosen = -1, ceiling = -0x7FFFFFFF - 1, topp, lifted = 0, cls[6];
        int have = 0;
        uint32_t nc, k = 0;
        for (i = 0; i < g.npeak; i++)
            if (out->v[g.peak[i]].start >= middle && (chosen < 0 || out->v[g.peak[i]].cents >= out->v[chosen].cents)) chosen = g.peak[i];
        if (chosen >= 0 && !out->err) {
            for (i = 0; i < out->n; i++) if ((int32_t)i != chosen) ceiling = g_max(ceiling, out->v[i].cents);
            nc = classes_at(si, out->v[chosen].start, cls);
            for (i = 0; i < nc; i++) {
                int32_t o;
                for (o = -8; o < 16; o++) {
                    int32_t p = cls[i] + o * G_OCT;
                    if (p > ceiling && p <= g.top && p >= g.w.low && (!have || p < lifted)) { lifted = p; have = 1; }
                }
            }
            topp = have ? lifted : out->v[chosen].cents;
            out->v[chosen].cents = (int16_t)topp;
            for (i = 0; i < out->n; i++) {
                gn_t n = out->v[i];
                int mine = (int32_t)i == chosen;
                while (!mine && n.cents >= topp) n.cents = (int16_t)(n.cents - G_OCT);
                if (mine || n.cents >= g.w.low) out->v[k++] = n;
            }
            out->n = k;
        }
    }
    single_line(out);
    tidy(out, s);
}

/* ---------------------------------------------------------------------------------------- parts/counter.rs */
static void counter(uint32_t ti, uint32_t si, const gn_t *ld, uint32_t nld, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    int32_t last = center(t), at = s->start;
    rng_t r;
    rng_init(&r, P.seed, t->id, "", frm(s)->id);
    while (at < s->end) {
        uint32_t i, n = 0, no = 0;
        int above = 0;
        int32_t lp = 0, cls[6], opt[12];
        const span_t *sp;
        for (i = 0; i < nld && ld[i].start != at; i++) {}
        if (i < nld) { at += G_EIGHTH; continue; }          /* the lead speaks here */
        for (i = 0; i < nld && !(ld[i].start < at && at < ld[i].start + ld[i].dur); i++) {}
        if (i < nld) {
            if (ld[i].dur < G_BEAT) { at += G_EIGHTH; continue; }
            above = 1;
            lp = ld[i].cents;
        }
        if (rng_below(&r, 1000) >= 400) { at += G_EIGHTH; continue; }   /* 150 + 500 x 0.5 */
        sp = chord_at(si, at);
        if (sp) { for (i = 0; i < sp->nt; i++) cls[i] = g_mod(sp->tone[i], G_OCT); n = sp->nt; }
        else { cls[0] = 0; cls[1] = 400; cls[2] = 700; n = 3; }
        for (i = 0; i < n; i++) if (place(t, cls[i], last, &opt[no])) no++;
        for (i = 0; i < n; i++) if (place(t, cls[i], last - G_OCT, &opt[no])) no++;
        if (above) {
            uint32_t k = 0;
            for (i = 0; i < no; i++) if (opt[i] < lp && g_mod(opt[i], G_OCT) != g_mod(lp, G_OCT)) opt[k++] = opt[i];
            no = k;
        }
        no = nearest_two(opt, no, last);
        if (no) {
            int32_t p = opt[rng_below(&r, no)], until = s->end;
            for (i = 0; i < nld; i++) if (ld[i].start > at) { until = ld[i].start; break; }
            until = g_min(until, at + 2 * G_BEAT);
            if (until > at) { nl_push(out, at, until - at, p, 80); last = p; at = until; continue; }
        }
        at += G_EIGHTH;
    }
    single_line(out);
    tidy(out, s);
}

/* -------------------------------------------------------------------------------------------- parts/arp.rs */
static void arp(uint32_t ti, uint32_t si, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    uint32_t shape = t->pattern != 255 ? t->pattern : AS_UP, k;
    int32_t step = P.energy >= 0 ? G_BEAT / 4 : P.energy == -1 ? G_BEAT / 2 : G_BEAT;   /* (US-77: sparser, slower) */
    rng_t r;
    rng_init(&r, P.seed, t->id, "", frm(s)->id);
    for (k = P.span0[si]; k < P.span0[si + 1]; k++) {
        const span_t *sp = &S[k];
        int32_t cls[4], pool[8], oc, at;
        uint32_t nc = 0, np = 0, i, j, idx;
        for (i = 0; i < sp->nv; i++) cls[nc++] = g_mod(sp->voice[i], G_OCT);
        for (i = 1; i < nc; i++)
            for (j = i; j > 0 && cls[j - 1] > cls[j]; j--) { int32_t x = cls[j]; cls[j] = cls[j - 1]; cls[j - 1] = x; }
        for (i = 0, j = 0; i < nc; i++) if (!j || cls[j - 1] != cls[i]) cls[j++] = cls[i];
        nc = j;
        for (oc = g_div(t->low, G_OCT) * G_OCT; oc <= t->high && np < 8; oc += G_OCT)
            for (i = 0; i < nc && np < 8; i++) if (oc + cls[i] >= t->low && oc + cls[i] <= t->high) pool[np++] = oc + cls[i];
        if (!np) continue;
        for (at = sp->start, idx = 0; at < sp->end; at += step, idx++) {   /* (busy 0.5: sixteenths) */
            uint32_t w, cyc = 2 * np > 2 ? 2 * np - 2 : 1;
            switch (shape) {
            case AS_DOWN: w = np - 1 - idx % np; break;
            case AS_UPDOWN: w = idx % cyc; w = w < np ? w : cyc - w; break;
            case AS_RANDOM: w = rng_below(&r, np); break;
            default: w = idx % np; break;
            }
            nl_push(out, at, g_min(at + step, sp->end) - at, pool[w < np ? w : np - 1], (at - sp->start) % G_BEAT == 0 ? 90 : 76);
        }
    }
    tidy(out, s);
}

/* --------------------------------------------------------------------------------------------- parts/fx.rs */
static void g_fx(uint32_t ti, uint32_t si, nl_t *out)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    int32_t p;
    if (s->transition == TR_RISER && s->end - G_BAR >= s->start && place(t, 0, center(t), &p))
        nl_push(out, s->end - G_BAR, G_BAR, p, 84);              /* (its bend: dropped by the MIDI export) */
    if (s->entered_by == TR_IMPACT && place(t, 0, t->low, &p)) nl_push(out, s->start, g_min(2 * G_BEAT, s->end - s->start), p, 118);
    tidy(out, s);
}

/* --------------------------------------------------------------------------------------------- expression.rs */
static void express(uint32_t ti, uint32_t si, nl_t *l)
{
    const trk_t *t = &P.tr[ti];
    const sec_t *s = &P.sec[si];
    f64_t scale = frm(s)->scale, phrase_f = f_int(4 * G_BAR);
    int32_t reach = grv()->human;
    int kit = is_kit_role(t->role);
    uint32_t i, k;
    rng_t r;
    rng_init(&r, P.seed, t->id, "~human:", frm(s)->id);
    for (i = 0; i < l->n; i++) {
        gn_t *n = &l->v[i];
        f64_t loud = f_mul(f_int(n->vel), scale);
        int32_t v;
        if (!kit) {
            f64_t place_f = f_div(f_int((n->start - s->start) % (4 * G_BAR)), phrase_f), x;
            int32_t end = n->start + n->dur, moved;
            x = f_sub(f_mul(F_TWO, place_f), F_ONE) & ~F_SIGN;
            x = f_mul(f_mul(f_sub(f_sub(F_ONE, x), F_HALF), F_TWO), F_TWELVE);
            loud = f_add(loud, x);
            if (t->art == GEN_ART_NORMAL) n->dur = g_max(n->dur * 9 / 10, 1);   /* length_share: 9/10, legato */
            else if (t->art == GEN_ART_STACCATO) n->dur = g_max(n->dur / 2, 1);  /* all of it, staccato half */
            moved = g_min(g_max(n->start + rng_between(&r, -reach, reach), s->start), end - 1);
            n->dur = g_max(n->dur - (moved - n->start), 1);
            n->start = moved;
        }
        v = f_round(loud);
        n->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
    }
    nl_sort(l, by_start_pitch);
    for (i = 1; i < l->n; i++)
        for (k = i; k-- > 0;)
            if (l->v[k].cents == l->v[i].cents && l->v[k].start + l->v[k].dur > l->v[i].start) {
                l->v[k].dur = g_max(l->v[i].start - l->v[k].start, 1);
                break;
            }
    for (i = 0, k = 0; i < l->n; i++) if (l->v[i].dur > 0 && l->v[i].start + l->v[i].dur <= s->end) l->v[k++] = l->v[i];
    l->n = k;
}

/* ------------------------------------------------------------------------------------- the score (o->work) */
/* a note of the score: start in its section (17 bits), dur (17), MIDI note (7), velocity (7) */
static uint64_t a_get(uint32_t i) { const uint8_t *p = A + 6u * i; return (uint64_t)p[0] | (uint64_t)p[1] << 8 | (uint64_t)p[2] << 16 | (uint64_t)p[3] << 24 | (uint64_t)p[4] << 32 | (uint64_t)p[5] << 40; }
static void a_set(uint32_t i, uint64_t v) { uint8_t *p = A + 6u * i; uint32_t k; for (k = 0; k < 6; k++) p[k] = (uint8_t)(v >> (8 * k)); }
static int32_t midi_of(const trk_t *t, int32_t cents) { return t->kit ? cents / 100 : P.tonic_midi + g_div(cents, 100); }
static int32_t cents_of(const trk_t *t, int32_t midi) { return t->kit ? midi * 100 : (midi - P.tonic_midi) * 100; }
static void a_note(uint32_t ti, uint32_t si, uint32_t i, gn_t *n)
{
    uint64_t v = a_get(i);
    n->start = P.sec[si].start + (int32_t)(v & 0x1FFFF);
    n->dur = (int32_t)(v >> 17 & 0x1FFFF);
    n->cents = (int16_t)cents_of(&P.tr[ti], (int32_t)(v >> 34 & 0x7F));
    n->vel = (uint8_t)(v >> 41 & 0x7F);
}
static void a_put(uint32_t ti, uint32_t si, uint32_t i, const gn_t *n)
{
    int32_t m = midi_of(&P.tr[ti], n->cents);
    m = m < 0 ? 0 : m > 127 ? 127 : m;          /* (never: every range lies inside MIDI) */
    a_set(i, (uint64_t)(uint32_t)(n->start - P.sec[si].start) | (uint64_t)(uint32_t)n->dur << 17 | (uint64_t)m << 34 | (uint64_t)n->vel << 41);
}

/* one cell (lib.rs play), as written: before expression */
static int write_cell(uint32_t ti, uint32_t si, nl_t *l, uint8_t *scratch_end)
{
    const trk_t *t = &P.tr[ti];
    uint32_t j;
    if (ti == g_idea_ti && t->role != ROLE_LEAD) { lead(ti, si, l); return l->err ? GEN_EFULL : 0; }   /* (US-82) */
    switch (t->role) {
    case ROLE_DRUMS: case ROLE_PERC: drums(ti, si, l); break;
    case ROLE_BASS: {                           /* the first drum part's kicks in this section */
        int32_t *kicks = (int32_t *)(void *)l->v;
        uint32_t nk = 0, kn = 0, i;
        nl_t d;
        for (j = 0; j < P.ntr && P.tr[j].role != ROLE_DRUMS; j++) {}
        if (j < P.ntr && P.sec[si].active >> j & 1u) {
            d = *l;
            drums(j, si, &d);
            if (d.err) return GEN_EFULL;
            kn = T2M_INST[P.tr[j].inst].note[T2M_KICK] * 100u;
            for (i = 0; kn && i < d.n; i++) if (d.v[i].cents == (int32_t)kn) kicks[nk++] = d.v[i].start;   /* (never overtakes) */
        }
        l->v = (gn_t *)(void *)(kicks + nk);
        l->cap = (uint32_t)((scratch_end - (uint8_t *)l->v) / sizeof(gn_t));
        bass(ti, si, kicks, nk, l);
        break;
    }
    case ROLE_CHORDS: case ROLE_PAD: case ROLE_DRONE: chords(ti, si, l); break;
    case ROLE_LEAD: lead(ti, si, l); break;
    case ROLE_COUNTER: {                        /* the first lead part's notes in this section */
        nl_t m = *l;
        uint32_t nld = 0;
        for (j = 0; j < P.ntr && P.tr[j].role != ROLE_LEAD; j++) {}
        if (j < P.ntr && P.sec[si].active >> j & 1u) {
            lead(j, si, &m);
            if (m.err) return GEN_EFULL;
            nld = m.n;
        }
        l->v = m.v + nld;
        l->cap -= nld;
        counter(ti, si, m.v, nld, l);
        break;
    }
    case ROLE_ARP: arp(ti, si, l); break;
    case ROLE_FX: g_fx(ti, si, l); break;
    }
    return l->err ? GEN_EFULL : 0;
}

/* the tracks in mask, each into the score after what is there (its sections one after another) */
static int compose_tracks(uint32_t mask, uint8_t *scratch, uint8_t *scratch_end)
{
    static const uint8_t ORDER[11] = {ROLE_DRUMS, ROLE_PERC, ROLE_BASS, ROLE_CHORDS, ROLE_PAD, ROLE_DRONE, ROLE_LEAD,
                                      ROLE_COUNTER, ROLE_ARP, ROLE_FX, ROLE_OTHER};
    uint32_t o, ti, si, i;
    for (o = 0; o < (g_idea ? 11u : 10u); o++)  /* (US-82: OTHER only when it states an idea) */
        for (ti = 0; ti < P.ntr; ti++) {
            if (P.tr[ti].role != ORDER[o] || !(mask >> ti & 1u)) continue;
            for (si = 0; si < P.nsec; si++) {
                nl_t l;
                int e;
                P.cell[ti][si].off = (uint16_t)A_n;
                P.cell[ti][si].n = 0;
                if (!(P.sec[si].active >> ti & 1u) || (g_only < GEN_MAX_PARTS && ti != g_only)) continue;
                l.v = (gn_t *)(void *)scratch;
                l.n = 0;
                l.cap = (uint32_t)((scratch_end - scratch) / sizeof(gn_t));
                l.err = 0;
                e = write_cell(ti, si, &l, scratch_end);
                if (e) return e;
                express(ti, si, &l);
                if (A_n + l.n > A_cap) return GEN_EFULL;
                for (i = 0; i < l.n; i++) a_put(ti, si, A_n + i, &l.v[i]);
                P.cell[ti][si].n = (uint16_t)l.n;
                A_n += l.n;
            }
        }
    return 0;
}
static int compose(uint8_t *scratch, uint8_t *scratch_end) { A_n = 0; return compose_tracks(0xFFu, scratch, scratch_end); }

/* -------------------------------------------------------------------------------------- critic.rs polish */
static int pitched(uint32_t role) { return !(role == ROLE_DRUMS || role == ROLE_PERC || role == ROLE_FX); }
static int near_class(int32_t cents, const span_t *sp)
{
    int32_t c = g_mod(cents, G_OCT);
    uint32_t i;
    for (i = 0; sp && i < sp->nt; i++) { int32_t ap = g_mod(c - g_mod(sp->tone[i], G_OCT), G_OCT); if (g_min(ap, G_OCT - ap) <= 30) return 1; }
    return 0;
}
static int in_system(uint32_t si, const gn_t *n)
{
    return g_abs(sys_pitch(nearest_degree(n->cents)) - n->cents) <= 30 || near_class(n->cents, chord_at(si, n->start));
}
static int32_t nearest_in(const span_t *sp, int32_t cents)
{
    int32_t oc = g_div(cents, G_OCT) * G_OCT, best = cents, bd = 0;
    uint32_t i, k;
    int have = 0;
    for (i = 0; i < sp->nt; i++)
        for (k = 0; k < 3; k++) {
            int32_t p = oc + ((int32_t)k - 1) * G_OCT + g_mod(sp->tone[i], G_OCT), d = g_abs(p - cents);
            if (!have || d < bd || (d == bd && p < best)) { best = p; bd = d; have = 1; }
        }
    return best;
}
static int32_t fit_range(int32_t c, const trk_t *t)
{
    while (c > t->high && c - G_OCT >= t->low) c -= G_OCT;
    while (c < t->low && c + G_OCT <= t->high) c += G_OCT;
    return c;
}
static int is_strong(int32_t tick) { int32_t b = g_mod(tick, G_BAR); return b == 0 || b == G_BAR / 2; }
static int doubled(uint32_t si, const gn_t *n)  /* a lead note starts while n sounds the same pitch */
{
    uint32_t lt, i;
    for (lt = 0; lt < P.ntr; lt++) {
        const cell_t *c = &P.cell[lt][si];
        if (P.tr[lt].role != ROLE_LEAD) continue;
        for (i = 0; i < c->n; i++) {
            gn_t l;
            a_note(lt, si, c->off + i, &l);
            if (l.cents == n->cents && n->start <= l.start && l.start < n->start + n->dur) return 1;
        }
    }
    return 0;
}
static int lead_doubled(uint32_t si, const gn_t *l)   /* some other pitched part sounds the lead's pitch as it starts */
{
    uint32_t ot, i;
    for (ot = 0; ot < P.ntr; ot++) {
        const cell_t *c = &P.cell[ot][si];
        if (!pitched(P.tr[ot].role) || P.tr[ot].role == ROLE_LEAD) continue;
        for (i = 0; i < c->n; i++) {
            gn_t o;
            a_note(ot, si, c->off + i, &o);
            if (o.cents == l->cents && o.start <= l->start && l->start < o.start + o.dur) return 1;
        }
    }
    return 0;
}
static uint32_t g_pmask = 0xFFu;               /* (US-82) the tracks polish looks at and moves */
static void polish(uint8_t *flags, uint32_t flen)
{
    uint32_t pass, ti, si, i;
    for (pass = 0; pass < 3; pass++) {
        uint32_t out = 0, good = 0, total = 0, leads = 0, dbl = 0;
        int need_out, need_agree, need_reg;
        for (ti = 0; ti < P.ntr; ti++) if (g_pmask >> ti & 1u)
            for (si = 0; si < P.nsec; si++) {
                const cell_t *c = &P.cell[ti][si];
                const trk_t *t = &P.tr[ti];
                for (i = 0; i < c->n; i++) {
                    gn_t n;
                    a_note(ti, si, c->off + i, &n);
                    if (pitched(t->role) && !in_system(si, &n)) out++;
                    if (t->role == ROLE_LEAD) {
                        const span_t *sp = chord_at(si, n.start);
                        if (is_strong(n.start) && sp) { total++; good += near_class(n.cents, sp); }
                        leads++;
                        dbl += lead_doubled(si, &n);
                    }
                }
            }
        need_out = out != 0;
        need_agree = total && 20u * good < 17u * total;       /* good / total < 0.85 */
        need_reg = leads && 20u * dbl > 3u * leads;           /* doubled / leads > 0.15 */
        if (!need_out && !need_agree && !need_reg) return;
        if (need_reg)                           /* doublings, before anything moves */
            for (ti = 0; ti < P.ntr; ti++) if (g_pmask >> ti & 1u)
                for (si = 0; si < P.nsec; si++) {
                    const cell_t *c = &P.cell[ti][si];
                    for (i = 0; i < c->n && c->off + i < 8u * flen; i++) {
                        uint32_t k = c->off + i;
                        gn_t n;
                        int d = 0;
                        if (pitched(P.tr[ti].role) && P.tr[ti].role != ROLE_LEAD) { a_note(ti, si, k, &n); d = doubled(si, &n); }
                        flags[k / 8] = (uint8_t)(d ? flags[k / 8] | 1u << (k % 8) : flags[k / 8] & ~(1u << (k % 8)));
                    }
                }
        for (ti = 0; ti < P.ntr; ti++) if (g_pmask >> ti & 1u)          /* the moves, each from the note's own pitch */
            for (si = 0; si < P.nsec; si++) {
                const cell_t *c = &P.cell[ti][si];
                const trk_t *t = &P.tr[ti];
                for (i = 0; i < c->n; i++) {
                    gn_t n;
                    const span_t *sp;
                    int32_t to;
                    int moved = 0;
                    a_note(ti, si, c->off + i, &n);
                    sp = chord_at(si, n.start);
                    to = n.cents;
                    if (pitched(t->role) && !in_system(si, &n)) {      /* mend */
                        int32_t sc = sys_pitch(nearest_degree(n.cents));
                        to = sc;
                        if (sp) { int32_t tone = nearest_in(sp, n.cents); if (g_abs(tone - n.cents) <= g_abs(sc - n.cents)) to = tone; }
                        moved = 1;
                    }
                    if (t->role == ROLE_LEAD && g_pmask == 0xFFu && is_strong(n.start) && sp && !near_class(n.cents, sp)) {
                        to = nearest_in(sp, n.cents);   /* (US-82: not over an idea: idea_fit placed its strong beats) */
                        moved = 1;
                    }
                    if (moved) { n.cents = (int16_t)fit_range(to, t); a_put(ti, si, c->off + i, &n); }
                }
            }
        if (need_reg)                           /* a part sounding the lead's own pitch steps out of the way */
            for (ti = 0; ti < P.ntr; ti++) if (g_pmask >> ti & 1u)
                for (si = 0; si < P.nsec; si++) {
                    const cell_t *c = &P.cell[ti][si];
                    const trk_t *t = &P.tr[ti];
                    for (i = 0; i < c->n; i++) {
                        uint32_t k = c->off + i;
                        gn_t n;
                        if (!(flags[k / 8] >> (k % 8) & 1u)) continue;
                        a_note(ti, si, k, &n);
                        if (n.cents - G_OCT >= t->low) n.cents = (int16_t)(n.cents - G_OCT);
                        else if (n.cents + G_OCT <= t->high) n.cents = (int16_t)(n.cents + G_OCT);
                        a_put(ti, si, k, &n);
                    }
                }
        for (ti = 0; ti < P.ntr; ti++) if (g_pmask >> ti & 1u)          /* trim_overlaps (no note crosses a section's end) */
            for (si = 0; si < P.nsec; si++) {
                cell_t *c = &P.cell[ti][si];
                uint32_t k, w = 0;
                for (i = 1; i < c->n; i++) {
                    gn_t cur;
                    a_note(ti, si, c->off + i, &cur);
                    for (k = i; k-- > 0;) {
                        gn_t e;
                        a_note(ti, si, c->off + k, &e);
                        if (e.cents == cur.cents && e.start + e.dur > cur.start) {
                            e.dur = cur.start - e.start;
                            a_put(ti, si, c->off + k, &e);
                            break;
                        }
                    }
                }
                for (i = 0; i < c->n; i++) {
                    uint64_t v = a_get(c->off + i);
                    if (v >> 17 & 0x1FFFF) a_set(c->off + w++, v);
                }
                c->n = (uint16_t)w;
            }
    }
}

/* ------------------------------------------------- t2m-midi export + studio fit.rs + f1p.rs: the piece */
typedef struct { int32_t st, end; uint16_t j; uint8_t p, v; } fe_t;
typedef struct { uint8_t ti, role, sound, src; uint32_t n, at; } part_t;
static const uint8_t PRIO[ROLE_COUNT] = {2, 5, 3, 4, 1, 0, 7, 6, 8, 9, 10};   /* fit.rs PRIORITY, by ROLE_* */
static const uint8_t PITCHED_CH[15] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15};

/* fit.rs role_of for "<id> – <instrument>" (text2midi's track name) */
static uint32_t role_of(const trk_t *t, uint32_t src)
{
    static const char *const KW[15][2] = {{"counter", "counter"}, {"drum", "drums"}, {"kit", "drums"}, {"perc", "percussion"},
        {"bass", "bass"}, {"chord", "chords"}, {"comp", "chords"}, {"pad", "pad"}, {"string", "pad"}, {"arp", "arp"},
        {"drone", "drone"}, {"fx", "fx"}, {"effect", "fx"}, {"lead", "lead"}, {"melody", "lead"}};
    char name[48];
    uint32_t i, r;
    if (src == 9) return ROLE_DRUMS;
    for (r = 0; r < ROLE_COUNT; r++) if (g_eq(t->id, g_ROLE_NAME[r])) return r;
    g_cpy(name, t->id);
    g_cat(name, " \xE2\x80\x93 ");
    g_cat(name, T2M_INST[t->inst].id);
    for (i = 0; i < 15; i++)
        if (g_has(name, KW[i][0])) for (r = 0; r < ROLE_COUNT; r++) if (g_eq(KW[i][1], g_ROLE_NAME[r])) return r;
    return T2M_INST[t->inst].role;
}
static int32_t tick96(int32_t t) { return (t * 96 + 480) / 960; }
static int fe_gt_poly(const fe_t *a, const fe_t *b)   /* (tick, -vel, pitch), then as the MIDI ended them */
{
    int32_t ta = tick96(a->st), tb = tick96(b->st);
    if (ta != tb) return ta > tb;
    if (a->v != b->v) return a->v < b->v;
    if (a->p != b->p) return a->p > b->p;
    if (a->end != b->end) return a->end > b->end;
    return a->j > b->j;
}
static int fe_gt_note(const fe_t *a, const fe_t *b)   /* f1p.rs Note's order: tick, pitch, dur, vel */
{
    if (a->st != b->st) return a->st > b->st;
    if (a->p != b->p) return a->p > b->p;
    if (a->end != b->end) return a->end > b->end;
    return a->v > b->v;
}
static void fe_sort(fe_t *f, uint32_t n, int (*gt)(const fe_t *, const fe_t *))
{
    uint32_t i, j;
    for (i = 1; i < n; i++) {
        fe_t x = f[i];
        for (j = i; j > 0 && gt(&f[j - 1], &x); j--) f[j] = f[j - 1];
        f[j] = x;
    }
}
/* one part: the MIDI's notes as smf.rs pairs them, fitted (fold, 96 ppq, at most cap at once), sorted, packed into
 * the part's own place in the score; returns how many */
static int fit_part(part_t *pt, fe_t *f, uint32_t fcap, uint32_t cap)
{
    const trk_t *t = &P.tr[pt->ti];
    uint32_t si, i, k, n = 0, nd = 0, nsound = 0;
    int32_t sounding[8];
    uint8_t bad[16];
    int32_t lastend[128];
    for (si = 0; si < P.nsec; si++) {
        const cell_t *c = &P.cell[pt->ti][si];
        for (i = 0; i < c->n; i++) {
            gn_t g;
            int32_t key;
            if (n >= fcap) return GEN_EFULL;
            a_note(pt->ti, si, c->off + i, &g);
            key = t->kit ? g.cents / 100 : P.tonic_midi + g_div(g.cents, 100);
            f[n].st = g.start;
            f[n].end = g.start + g_max(g.dur, 1);
            f[n].j = (uint16_t)n;
            f[n].p = (uint8_t)(key < 0 ? 0 : key > 127 ? 127 : key);
            f[n].v = g.vel;
            n++;
        }
    }
    __builtin_memset(bad, 0, sizeof bad);                 /* note-off k of a key closes its note-on k (FIFO) */
    for (i = 0; i < 128; i++) lastend[i] = -1;
    for (i = 0; i < n; i++) {
        if (f[i].end < lastend[f[i].p]) bad[f[i].p / 8] |= (uint8_t)(1u << (f[i].p % 8));
        lastend[f[i].p] = g_max(lastend[f[i].p], f[i].end);
    }
    for (i = 0; i < n; i++) {
        if (!(bad[f[i].p / 8] >> (f[i].p % 8) & 1u)) continue;
        for (k = i; k > 0;) {                   /* the ends of this key in their (tick, order) order */
            uint32_t q = k;
            while (q > 0 && f[q - 1].p != f[i].p) q--;
            if (!q) break;
            q--;
            if (f[q].end > f[k].end || (f[q].end == f[k].end && f[q].j > f[k].j)) {
                int32_t e = f[q].end; uint16_t jj = f[q].j;
                f[q].end = f[k].end; f[q].j = f[k].j; f[k].end = e; f[k].j = jj;
                k = q;
            } else break;
        }
    }
    for (i = 0; i < n; i++)
        if (pt->role != ROLE_DRUMS) { while (f[i].p < 24) f[i].p += 12; while (f[i].p > 96) f[i].p -= 12; }
    fe_sort(f, n, fe_gt_poly);
    for (i = 0; i < n; i++) {                   /* cap_poly */
        int32_t tk = tick96(f[i].st), d = tick96(f[i].end) - tk;
        uint32_t w = 0;
        d = d < 1 ? 1 : d > 65535 ? 65535 : d;
        for (k = 0; k < nsound; k++) if (sounding[k] > tk) sounding[w++] = sounding[k];
        nsound = w;
        if (nsound >= cap) continue;
        sounding[nsound++] = tk + d;
        f[nd].st = tk;
        f[nd].end = d;
        f[nd].p = f[i].p;
        f[nd].v = f[i].v;
        nd++;
    }
    fe_sort(f, nd, fe_gt_note);
    pt->at = P.cell[pt->ti][0].off;
    for (i = 0; i < nd; i++)
        a_set(pt->at + i, (uint64_t)(uint32_t)f[i].st | (uint64_t)(uint32_t)f[i].end << 16 | (uint64_t)f[i].p << 32 | (uint64_t)f[i].v << 39);
    pt->n = nd;
    return 0;
}

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

static int clean_name(const char *in, char *out)   /* f1p.rs clean_name (ASCII; other bytes dropped) */
{
    uint32_t n = 0, sp = 0;
    for (; in && *in; in++) {
        uint8_t c = (uint8_t)*in;
        if (c >= 0x80) continue;
        if (c < 32 || c == 127 || c == ' ') { sp = n > 0; continue; }
        if (sp) { if (n >= PIECE_NAME - 1) break; out[n++] = ' '; sp = 0; }
        if (n >= PIECE_NAME) break;
        out[n++] = (char)c;
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
    return (int)n;
}

static int write_piece(const char *name, uint8_t *buf, uint32_t limit, uint8_t *scratch, uint32_t slen)
{
    part_t pt[GEN_MAX_PARTS];
    uint32_t np = 0, ti, si, i, j, ordinal = 0, fm6 = 0, end = 1, len, ns = 0, total, off, notes;
    uint32_t micros, x10, q, r;
    uint32_t sect_tick[G_MAXSEC];
    char nm[PIECE_NAME + 1];
    uint8_t *b = buf;
    for (ti = 0; ti < P.ntr; ti++) {
        uint32_t n = 0, src;
        for (si = 0; si < P.nsec; si++) n += P.cell[ti][si].n;
        src = P.tr[ti].kit ? 9u : PITCHED_CH[ordinal < 15 ? ordinal : 14];
        if (!P.tr[ti].kit) ordinal++;
        if (!n) continue;                       /* (no note, no part in the MIDI) */
        pt[np].ti = (uint8_t)ti;
        pt[np].src = (uint8_t)src;
        pt[np].role = (uint8_t)role_of(&P.tr[ti], src);
        pt[np].n = n;
        np++;
    }
    if (!np) return GEN_EEMPTY;
    for (i = 1; i < np; i++)                    /* by priority, then the busier first (stable) */
        for (j = i; j > 0 && (PRIO[pt[j - 1].role] > PRIO[pt[j].role] || (PRIO[pt[j - 1].role] == PRIO[pt[j].role] && pt[j - 1].n < pt[j].n)); j--) {
            part_t x = pt[j]; pt[j] = pt[j - 1]; pt[j - 1] = x;
        }
    for (i = 0; i < np; i++) {
        int e = fit_part(&pt[i], (fe_t *)(void *)scratch, slen / sizeof(fe_t), pt[i].role == ROLE_DRUMS ? 8u : 6u);
        uint8_t s = T2M_INST[P.tr[pt[i].ti].inst].sound;
        if (e) return e;
        if (s >= T2M_FM6_FIRST && s < T2M_FM6_FIRST + sizeof T2M_FM6_ALT && ++fm6 > T2M_FM6_POOL) s = T2M_FM6_ALT[s - T2M_FM6_FIRST];
        pt[i].sound = s;
        for (j = 0; j < pt[i].n; j++) { uint64_t v = a_get(pt[i].at + j); end = (uint32_t)g_max((int32_t)end, (int32_t)((v & 0xFFFF) + (v >> 16 & 0xFFFF))); }
    }
    len = (end + 383) / 384 * 384;
    if (len > PIECE_MAX_TICKS) len = PIECE_MAX_TICKS;
    for (si = 0; si < P.nsec; si++) {           /* the markers: a section at each start */
        uint32_t s = (uint32_t)tick96(P.sec[si].start);
        if (s >= len || (ns && sect_tick[ns - 1] == s)) continue;
        sect_tick[ns++] = s;
    }
    for (;;) {                                  /* too big: cut at a bar until it fits */
        uint32_t k = 0;
        notes = 0;
        for (i = 0; i < np; i++) for (j = 0; j < pt[i].n; j++) notes += (a_get(pt[i].at + j) & 0xFFFF) < len;
        for (i = 0; i < ns; i++) k += sect_tick[i] < len;
        total = PIECE_HDR + PIECE_CHREC * np + (k ? 4u + PIECE_SECT * k : 0u) + PIECE_EV * notes + 4u;
        if (total <= limit) { ns = k; break; }
        if (len <= 384) return GEN_ESPACE;
        len -= 384;
        g_cut = 1;
    }
    if (!notes) return GEN_EEMPTY;
    if (!clean_name(name, nm)) g_cpy(nm, "untitled");
    micros = 60000000u / P.tempo;
    q = 600000000u / micros;
    r = 600000000u % micros;
    x10 = q + (2 * r > micros || (2 * r == micros && (q & 1)));
    x10 = x10 < 300 ? 300 : x10 > 3000 ? 3000 : x10;
    __builtin_memset(b, 0, PIECE_HDR);
    __builtin_memcpy(b, "F1P1", 4);
    b[4] = ns ? 2 : 1;
    b[5] = (uint8_t)np;
    put16(b + 8, x10);
    put16(b + 10, PIECE_PPQ);
    put32(b + 12, len);
    __builtin_memcpy(b + 16, nm, g_len(nm));
    put32(b + 40, total);
    {
        uint32_t modes = 0;
        for (i = 0; i < np; i++) modes |= 1u << (4 * i);   /* AUTO: the sound's own voice */
        put32(b + PIECE_VOICES, modes);
    }
    off = PIECE_HDR + PIECE_CHREC * np + (ns ? 4u + PIECE_SECT * ns : 0u);
    for (i = 0; i < np; i++) {
        uint8_t *c = b + PIECE_HDR + PIECE_CHREC * i;
        uint32_t cnt = 0;
        for (j = 0; j < pt[i].n; j++) cnt += (a_get(pt[i].at + j) & 0xFFFF) < len;
        c[0] = pt[i].role; c[1] = pt[i].sound; c[2] = 100; c[3] = 64; c[4] = pt[i].src; c[5] = 0; c[6] = 0; c[7] = 0;
        put32(c + 8, cnt);
        put32(c + 12, off);
        off += PIECE_EV * cnt;
    }
    if (ns) {
        uint8_t *s = b + PIECE_HDR + PIECE_CHREC * np;
        s[0] = (uint8_t)ns; s[1] = (uint8_t)(P.tonic_midi % 12 + 1); s[2] = T2M_SYS[P.sys].sloop; s[3] = 0;
        for (i = 0, j = 0; i < P.nsec && j < ns; i++) {
            uint32_t st = (uint32_t)tick96(P.sec[i].start), k;
            const char *id = T2M_FORM[P.sec[i].form].id;
            uint8_t *e = s + 4 + PIECE_SECT * j;
            if (st != sect_tick[j]) continue;
            put32(e, st);
            __builtin_memset(e + 4, 0, PIECE_SNAME);
            for (k = 0; k < PIECE_SNAME && id[k]; k++) e[4 + k] = (uint8_t)(id[k] >= 'a' && id[k] <= 'z' ? id[k] - 32 : id[k]);
            while (k > 0 && e[4 + k - 1] == ' ') e[4 + --k] = 0;
            j++;
        }
    }
    off = PIECE_HDR + PIECE_CHREC * np + (ns ? 4u + PIECE_SECT * ns : 0u);
    for (i = 0; i < np; i++) {
        uint32_t t = 0;
        for (j = 0; j < pt[i].n; j++) {
            uint64_t v = a_get(pt[i].at + j);
            uint32_t tk = (uint32_t)(v & 0xFFFF);
            uint8_t *e = b + off;
            if (tk >= len) continue;
            put16(e, tk - t);                   /* (a gap is under 65536: 64 bars are 24,576 ticks) */
            put16(e + 2, (uint32_t)(v >> 16 & 0xFFFF));
            e[4] = (uint8_t)(v >> 32 & 0x7F);
            e[5] = (uint8_t)(v >> 39 & 0x7F);
            t = tk;
            off += PIECE_EV;
        }
    }
    put32(b + off, piece_crc32(b, off));
    return (int)(off + 4);
}

/* --------------------------------------------------------------------------------------------------- gen.h */
/* (US-82) gen.h */
uint32_t gen_idea_key(const gen_idea_t *d, const uint8_t *extra, uint32_t km)
{
    int32_t h[12] = {0}, best = 0;
    uint32_t i, k, pc, last = 0, lastp = 0, laststep = 0, out = km;
    if (!d || !d->n || d->n > GEN_IDEA_MAX) return km;
    for (i = 0; i < d->n; i++) {
        h[d->v[i].pitch % 12u] += 2 + (d->v[i].len < 8u ? d->v[i].len : 8) / 2;
        if (!i || d->v[i].step > laststep || (d->v[i].step == laststep && d->v[i].pitch < lastp)) { laststep = d->v[i].step; lastp = d->v[i].pitch; }
    }
    for (pc = 0; extra && pc < 12u; pc++) h[pc] += extra[pc];
    last = lastp % 12u;
    for (k = 0; k < 24u; k++) {                 /* key * 2 + mood: C MAJ, C MIN .. B MIN */
        uint32_t tonic = k / 2u, mood = k & 1u;
        int32_t s = 2 * h[tonic] + h[(tonic + 7u) % 12u] + (last == tonic ? 6 : 0);
        for (pc = 0; pc < 12u; pc++) {
            uint32_t rel = (pc + 12u - tonic) % 12u, j, in = 0;
            for (j = 0; j < 7u; j++) in |= G_ISCALE[mood][j] == rel;
            s += in ? 2 * h[pc] : mood && rel == 11u ? 0 : -3 * h[pc];   /* (minor: its leading note neither) */
        }
        if (!k || s > best || (s == best && k == km)) { best = s; out = k; }
    }
    return out;
}

uint32_t gen_nstyles(void) { return T2M_NSTYLE; }
const char *gen_style_name(uint32_t s) { return s < T2M_NSTYLE ? T2M_STYLE[s].name : 0; }
uint32_t gen_style_tempo(uint32_t s) { return s < T2M_NSTYLE ? T2M_STYLE[s].tdef : 120u; }
uint32_t gen_style_mood(uint32_t s) { return s < T2M_NSTYLE ? T2M_STYLE[s].mood : GEN_MAJ; }
uint32_t gen_style_sections(uint32_t s) { return s < T2M_NSTYLE ? T2M_STYLE[s].nform : 1u; }
uint32_t gen_nprogs(void) { return sizeof T2M_PROG / sizeof T2M_PROG[0]; }   /* (US-79: text2midi's 10, then the FM-1's) */
/* (US-79) the progressions a style's variety draws from: text2midi's for its 12 (so a brief stays one studio-cli
 * knows), every one (text2midi's, then the FM-1's own) for the FM-1's styles */
static uint32_t g_nprogs_for(uint32_t style) { return style < T2M_NSTYLE_T2M ? T2M_NPROG_T2M : (uint32_t)(sizeof T2M_PROG / sizeof T2M_PROG[0]); }

/* (US-70) gen.h. A progression is the mood's when its first chord, the tonic's, is (ii-V-I: major); a part legato a quarter of
 * the time, staccato a quarter, else normal. Its own little generator (murmur3's finaliser over seed and a counter),
 * apart from text2midi's, which the brief then feeds */
static uint32_t vary_mix(uint32_t h)
{
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}
void gen_vary(gen_opts_t *o, uint32_t seed)
{
    uint32_t i, k = 0, n = 0, pick[24], np;
    if (!o || o->style >= T2M_NSTYLE || o->mood > GEN_MIN) return;
    np = g_nprogs_for(o->style);
    for (i = 0; i < np && n < 24u; i++) {
        const t2m_chord_t *c = &T2M_CHORD[T2M_PROG[i].first];
        uint32_t minor = c->degree == 0 && c->acc == 0 && c->n > 1u && c->iv[1] == 3;   /* (i .. : minor; I, ii-V-I: major) */
        if (minor == o->mood) pick[n++] = i;
    }
    o->prog = 0;
    if (n && vary_mix(seed ^ 0x5EEDu) % 2u) o->prog = (uint8_t)(pick[vary_mix(seed + ++k * 0x9E3779B9u) % n] + 1u);
    for (i = 0; i < GEN_MAX_PARTS; i++) {
        uint32_t r = vary_mix(seed + (++k + 16u) * 0x9E3779B9u) % 4u;
        o->art[i] = (uint8_t)(r == 0u ? GEN_ART_LEGATO : r == 1u ? GEN_ART_STACCATO : GEN_ART_NORMAL);
    }
}

/* (US-71) the track a piece's channel record (piece.h: role, sound, src) was written from, as write_piece writes
 * them: role and src (each pitched track its own src); a kit's by its sound too, else the first kit of the role.
 * An empty part can request a role by passing src 255. */
static int g_track(const uint8_t *c)
{
    uint32_t pass, ti, ordinal, src;
    for (pass = 0; pass < 2u; pass++)
        for (ti = 0, ordinal = 0; ti < P.ntr; ti++) {
            const trk_t *t = &P.tr[ti];
            if (c[4] == 255u && t->role == (c[0] == ROLE_OTHER ? ROLE_LEAD : c[0])) return (int)ti;
            src = t->kit ? 9u : PITCHED_CH[ordinal < 15 ? ordinal : 14];
            if (!t->kit) ordinal++;
            if (role_of(t, src) != c[0] || src != c[4]) continue;
            if (!pass && t->kit && T2M_INST[t->inst].sound != c[1]) continue;
            return (int)ti;
        }
    return -1;
}

/* the whole song (chrec 0), or (US-71) only the part chrec names, as take `take` (its draws salted, its articulation
 * drawn again) */
static int gen_once(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap, uint32_t bars, const char *name,
                    const uint8_t *chrec, uint32_t take, uint32_t groove)
{
    uint8_t *base = (uint8_t *)(((uintptr_t)buf + 3u) & ~(uintptr_t)3u), *scratch, *end = buf + cap;
    int e;
    end = (uint8_t *)((uintptr_t)end & ~(uintptr_t)3u);
    __builtin_memset(&P, 0, sizeof P);
    P.seed = seed;
    A = o->work;
    A_cap = o->work_len / 6u;
    g_only = GEN_MAX_PARTS;
    g_salt = 0;
    g_nsalt = 0;
    g_cut = 0;
    resolve(o, bars);
    g_idea = o->idea && o->idea->n ? o->idea : 0;   /* (US-82) */
    g_idea_ti = g_idea ? idea_track() : GEN_MAX_PARTS;
    if (groove) {                               /* (US-77) MORPH's GROOVE: a new bass line and lead */
        uint32_t ti;
        for (ti = 0; ti < P.ntr; ti++) if (P.tr[ti].role == ROLE_BASS || P.tr[ti].role == ROLE_LEAD) g_salt_ids[g_nsalt++] = P.tr[ti].id;
        g_salt_id = 0;
        g_salt = (uint64_t)(vary_mix(groove ^ 0x77A5E5u) | 1u) << 32;
    }
    if (chrec) {
        int ti = g_track(chrec);
        uint32_t r = vary_mix(take * 0x9E3779B9u + 0x71u) % 4u;
        if (ti < 0) return GEN_ENOPART;
        g_only = (uint32_t)ti;
        g_salt_id = P.tr[ti].id;
        g_salt = (uint64_t)(vary_mix(take ^ 0x71A5E5u) | 1u) << 32;
        P.tr[ti].art = (uint8_t)(r == 0u ? GEN_ART_LEGATO : r == 1u ? GEN_ART_STACCATO : GEN_ART_NORMAL);
    }
    S = (span_t *)(void *)base;
    scratch = base + G_MAXSPAN * sizeof(span_t);
    if ((e = timeline(o->mood)) != 0) return e;
    {                                           /* (US-82) the song as without the idea first, so every part that does
                                                 * not follow the lead is note for note that song's; then the idea's
                                                 * track and the counters (they answer the lead) again, polished alone */
        const gen_idea_t *gi = g_idea;
        uint32_t iti = g_idea_ti, mask = 0, ti;
        g_idea = 0;
        g_idea_ti = GEN_MAX_PARTS;
        if ((e = compose(scratch, end)) != 0) return e;
        if ((uint32_t)(end - scratch) < A_n / 8u + 1u) return GEN_ESPACE;
        __builtin_memset(scratch, 0, A_n / 8u + 1u);
        polish(scratch, A_n / 8u + 1u);
        g_idea = gi;
        g_idea_ti = iti;
        for (ti = 0; gi && ti < P.ntr; ti++) if (ti == iti || P.tr[ti].role == ROLE_COUNTER) mask |= 1u << ti;
        if (g_only < GEN_MAX_PARTS) mask &= 1u << g_only;
        if (mask) {
            if ((e = compose_tracks(mask, scratch, end)) != 0) return e;
            if ((uint32_t)(end - scratch) < A_n / 8u + 1u) return GEN_ESPACE;
            __builtin_memset(scratch, 0, A_n / 8u + 1u);
            g_pmask = mask;
            polish(scratch, A_n / 8u + 1u);
            g_pmask = 0xFFu;
        }
    }
    return write_piece(name, buf, cap < PIECE_MAX_BYTES ? cap : PIECE_MAX_BYTES, base, (uint32_t)(end - base));
}

static int g_valid(const gen_opts_t *o)        /* the options' fields in range: 0, else GEN_EARG */
{
    uint32_t i;
    if (o->style >= T2M_NSTYLE || o->mood > GEN_MIN || o->key > 11 || o->tempo < GEN_MIN_TEMPO || o->tempo > GEN_MAX_TEMPO
        || o->bars < 1 || o->bars > GEN_MAX_BARS || o->parts < 1 || o->parts > GEN_MAX_PARTS)
        return GEN_EARG;
    for (i = 0; i < o->parts; i++) if (o->role[i] >= ROLE_COUNT || o->art[i] >= GEN_NART) return GEN_EARG;
    if (o->prog > sizeof T2M_PROG / sizeof T2M_PROG[0]) return GEN_EARG;
    if (o->energy < -GEN_MAX_ENERGY || o->energy > GEN_MAX_ENERGY || o->flow > 1u) return GEN_EARG;
    if (o->idea && o->idea->n) {                /* (US-82) */
        const gen_idea_t *d = o->idea;
        if (d->n > GEN_IDEA_MAX || d->key > 11u || d->mood > GEN_MIN) return GEN_EARG;
        for (i = 0; i < d->n; i++)
            if (d->v[i].step >= GEN_IDEA_STEPS || d->v[i].len < 1u || d->v[i].len > GEN_IDEA_STEPS || d->v[i].pitch > 127u ||
                d->v[i].vel > 127u || (i && d->v[i].step < d->v[i - 1u].step))
                return GEN_EARG;
    }
    return 0;
}

int gen_song_bars(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap, uint32_t *bars_used)
{
    char name[PIECE_NAME + 1];
    uint32_t bars;
    int n;
    if (!o || !buf) return GEN_EARG;
    if (g_valid(o)) return GEN_EARG;
    if (cap < GEN_MIN_CAP || !o->work || o->work_len < GEN_WORK) return GEN_ESPACE;
    {
        const char *sn = T2M_STYLE[o->style].name;
        uint32_t v = seed % 10000u, k = (uint32_t)g_len(sn), d = 1000;
        g_cpy(name, sn);
        name[k++] = ' ';
        while (d > 1 && v < d) d /= 10;
        for (; d; d /= 10) name[k++] = (char)('0' + v / d % 10);
        name[k] = 0;
    }
    bars = o->bars < T2M_STYLE[o->style].nform ? T2M_STYLE[o->style].nform : o->bars;
    for (;;) {                                  /* a score too big for the work area: fewer bars */
        n = gen_once(o, seed, buf, cap, bars, o->name && o->name[0] ? o->name : name, 0, 0, 0);
        if (n != GEN_EFULL || bars <= T2M_STYLE[o->style].nform) break;
        bars = bars > T2M_STYLE[o->style].nform + 4u ? bars - 4u : T2M_STYLE[o->style].nform;
    }
    if (n > 0 && bars_used) *bars_used = bars;
    return n;
}

int gen_song(const gen_opts_t *o, uint32_t seed, uint8_t *buf, uint32_t cap) { return gen_song_bars(o, seed, buf, cap, 0); }

/* (US-71) gen.h. The score in the first third of buf (6 B a note: a part, not a song), the rest the scratch and the
 * piece, which then moves to buf's start */
int gen_part(const gen_opts_t *o, uint32_t seed, uint32_t bars, const uint8_t *chrec, uint32_t take, uint8_t *buf, uint32_t cap)
{
    gen_opts_t v;
    uint32_t w, k;
    int n;
    if (!o || !buf || !chrec || !take || bars < 1 || bars > GEN_MAX_BARS) return GEN_EARG;
    if (g_valid(o)) return GEN_EARG;
    if (cap < GEN_PART_MIN) return GEN_ESPACE;
    w = cap / 3u / 12u * 12u;
    v = *o;
    v.work = buf;
    v.work_len = w;
    if (bars < T2M_STYLE[o->style].nform) bars = T2M_STYLE[o->style].nform;
    n = gen_once(&v, seed, buf + w, cap - w, bars, "PART", chrec, take, 0);
    for (k = 0; n > 0 && k < (uint32_t)n; k++) buf[k] = buf[w + k];   /* (forward: the piece lies above) */
    return n;
}

/* (US-77, decision 104) gen.h. gen_part's memory plan for the whole song: the score in buf's first half (2,730 notes
 * in 32 KB), the scratch and the piece in the other, which then moves to buf's start. groove: the bass and lead
 * tracks' draws salted (each groove its own salt, never a take's: 0x77 in the mix) */
int gen_morph(const gen_opts_t *o, uint32_t seed, uint32_t bars, uint32_t groove, const char *name, uint8_t *buf, uint32_t cap)
{
    gen_opts_t v;
    uint32_t w, k;
    int n;
    if (!o || !buf || bars < 1 || bars > GEN_MAX_BARS || groove >= GEN_MORPH_GROOVES) return GEN_EARG;
    if (g_valid(o)) return GEN_EARG;
    if (cap < GEN_MIN_CAP) return GEN_ESPACE;
    w = cap / 2u / 12u * 12u;
    v = *o;
    v.work = buf;
    v.work_len = w;
    if (bars < T2M_STYLE[o->style].nform) bars = T2M_STYLE[o->style].nform;
    n = gen_once(&v, seed, buf + w, cap - w, bars, name && name[0] ? name : "MORPH", 0, 0, groove);
    if (n > 0 && g_cut) n = GEN_EFULL;          /* (cut shorter to fit: not the song) */
    for (k = 0; n > 0 && k < (uint32_t)n; k++) buf[k] = buf[w + k];
    return n;
}

/* (US-77) gen.h. CHORDS: o as composed; then the mood's other progressions as gen_vary picks among them (o's own,
 * o->prog or the style's when 0, left out), each flowing on across sections; last o's own, flowing */
static uint32_t morph_progs(const gen_opts_t *o, uint8_t *out)
{
    uint32_t i, n = 0, own, np;
    if (!o || o->style >= T2M_NSTYLE || o->mood > GEN_MIN || o->prog > sizeof T2M_PROG / sizeof T2M_PROG[0]) return 0;
    np = g_nprogs_for(o->style);
    own = o->prog ? o->prog - 1u : T2M_STYLE[o->style].prog[o->mood];
    for (i = 0; i < np && n < 15u; i++) {
        const t2m_chord_t *c = &T2M_CHORD[T2M_PROG[i].first];
        uint32_t minor = c->degree == 0 && c->acc == 0 && c->n > 1u && c->iv[1] == 3;
        if (minor == o->mood && i != own) out[n++] = (uint8_t)(i + 1u);
    }
    out[n++] = (uint8_t)(own + 1u);
    return n + 1u;                              /* (+ step 0: as composed) */
}
uint32_t gen_morph_nchords(const gen_opts_t *o) { uint8_t l[16]; return morph_progs(o, l); }
void gen_morph_chords(gen_opts_t *o, uint32_t k)
{
    uint8_t l[16];
    uint32_t n = morph_progs(o, l);
    if (!k || k >= n) return;
    o->prog = l[k - 1u];
    o->flow = 1;
}
