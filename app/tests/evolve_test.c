/* SPDX-License-Identifier: GPL-3.0-only */
/* US-87: EVOLVE's engine (firmware/src/evolve.c) on songs composed as the FM-1 composes them (gen.c, feel.c).
 *   87.1 [unit] melody moves: every changed note in key, leaps <= 12, mostly steps / skips (<= 4)
 *   87.2 [unit] chord moves: voicings move by <= 7 semitones in all per change; borrowed chords only iv / IV / bVII
 *   87.3 [unit] no two parts share a sound, LEAD and CHORDS in different categories, drums never transposed
 *   87.4 [property] 10,000 moves on each of 20 songs (all 18 styles): every piece checks, no note out of its range,
 *        no window of 16 move states twice, the motif's pitch classes back at least every 64 bars
 *   87.5 [unit] sound moves: brightness +-2, family same or adjacent, loudness jump <= 3 dB, the engine pool obeyed
 *   87.6 [hostile] a 1-channel piece, an EMPTY one, drums only, a 32 KB one, one with no key or style (Studio's)
 *   87.7 [unit] the profile table is the sounds' (names; loudness measured again within 1.5 dB)
 *   87.8 [unit] the personalities make different moves; the same song, the same moves (no outside randomness)
 *   95.1 [unit] (US-95) a part whose sound was picked by hand (ev_t.hand): no sound move, no chapter's sound there */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define EV_LOUD_NOMAIN
#include "../tests/evolve_loud.c"
#include "gen.c"
#include "feel.c"
#include "song.c"
#include "evolve.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint8_t work[GEN_WORK], sng[PIECE_MAX_BYTES], cur[PIECE_MAX_BYTES], orig[PIECE_MAX_BYTES];
static uint8_t xf[PIECE_MAX_BYTES] __attribute__((aligned(8)));
static const uint8_t SET4[4] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD};
static const uint8_t SET8[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC};

static int mksong(uint32_t style, uint32_t seed, int eight, uint32_t bars, uint8_t *buf)
{
    gen_opts_t o;
    uint32_t i;
    int n;
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)style; o.mood = (uint8_t)gen_style_mood(style); o.key = (uint8_t)(seed % 12u);
    o.tempo = (uint16_t)gen_style_tempo(style); o.bars = (uint16_t)bars; o.parts = eight ? 8u : 4u;
    for (i = 0; i < o.parts; i++) o.role[i] = eight ? SET8[i] : SET4[i];
    o.work = work; o.work_len = sizeof work;
    gen_vary(&o, seed);
    n = gen_song(&o, seed, buf, PIECE_MAX_BYTES);
    if (n > 0) feel_apply(buf, style, seed);
    return n;
}

typedef struct { uint32_t t; uint8_t p; } tp_t;
static uint32_t notes_of(const uint8_t *b, uint32_t ch, tp_t *o, uint32_t max)
{
    piece_view_t v;
    piece_cur_t c;
    piece_note_t n;
    uint32_t k = 0;
    piece_view(b, &v);
    if (ch >= v.nch) return 0;
    piece_cursor(&v.ch[ch], &c);
    while (piece_next(&c, &n) && k < max) { o[k].t = n.tick; o[k].p = n.pitch; k++; }
    return k;
}
static tp_t TA[8000], TB[8000];
static int has(const tp_t *x, uint32_t n, tp_t y) { uint32_t i; for (i = 0; i < n; i++) if (x[i].t == y.t && x[i].p == y.p) return 1; return 0; }
static int fits_all(uint32_t ch, uint32_t s) { (void)ch; (void)s; return 1; }
static int fits_no_fm6(uint32_t ch, uint32_t s) { (void)ch; return s < sound_count && sounds[s].e != &ENG_FM6; }

/* one move made on cur (as the composer applies it): the new bytes, or the sound / level / mutes */
static uint32_t said_n, said_kept;              /* (88.5) the part the screen named before a move, and the move's part */
static int step(ev_t *e, ev_move_t *m)
{
    uint32_t pk = e->next_kind, pc = e->next_ch;
    int n;
    n = ev_make(e, cur, orig, pc_u32(orig + 40), xf, sizeof xf, m);
    if (n > 0) { CHECK(piece_check(xf, (uint32_t)n) == PE_OK, "move %u kind %u: piece_check", e->moves, m->kind); memcpy(cur, xf, (size_t)n); }
    if (n == 0 && m->snd != EV_NONE) { cur[PIECE_HDR + m->ch * PIECE_CHREC + 1] = m->snd; cur[PIECE_HDR + m->ch * PIECE_CHREC + 2] = m->vol; }
    if (n >= 0 && pk != EK_NONE && pk != EK_CHAPTER && m->kind != EK_CHAPTER) { said_n++; said_kept += m->ch == pc; }
    return n;
}

static uint32_t top_line(const uint8_t *b, uint32_t ch, int32_t *p, uint32_t max)
{
    uint32_t c = notes_of(b, ch, TA, 8000), i, k = 0;
    for (i = 0; i < c; i++) {
        if (k && TA[i].t <= TA[i - 1].t + 6u) { if (TA[i].p > p[k - 1]) p[k - 1] = TA[i].p; continue; }
        if (k < max) p[k++] = TA[i].p;
    }
    return k;
}
static uint32_t step_share(const uint8_t *b, uint32_t ch)   /* % of the melody's intervals <= 4 semitones */
{
    static int32_t p[8000];
    uint32_t k = top_line(b, ch, p, 8000), i, s = 0;
    if (k < 2u) return 100;
    for (i = 1; i < k; i++) s += abs(p[i] - p[i - 1]) <= 4;
    return s * 100u / (k - 1u);
}
static uint32_t max_leap(const uint8_t *b, uint32_t ch)
{
    static int32_t p[8000];
    uint32_t k = top_line(b, ch, p, 8000), i, m = 0;
    for (i = 1; i < k; i++) if ((uint32_t)abs(p[i] - p[i - 1]) > m) m = (uint32_t)abs(p[i] - p[i - 1]);
    return m;
}

/* chord groups of channel ch in onset order: the largest movement between consecutive same-size voicings */
static uint32_t worst_voice_move(const uint8_t *b, uint32_t ch)
{
    uint32_t c = notes_of(b, ch, TA, 8000), i = 0, worst = 0, pk = 0, k, j;
    int32_t prev[8], g[8];
    while (i < c) {
        for (j = i, k = 0; j < c && TA[j].t <= TA[i].t + 6u; j++) if (k < 8u) g[k++] = TA[j].p;
        for (uint32_t a = 1; a < k; a++) for (uint32_t z = a; z > 0 && g[z - 1] > g[z]; z--) { int32_t t = g[z]; g[z] = g[z - 1]; g[z - 1] = t; }
        if (k >= 2u && k == pk) {
            uint32_t mv = 0;
            for (uint32_t a = 0; a < k; a++) mv += (uint32_t)abs(g[a] - prev[a]);
            if (mv > worst) worst = mv;
            if (mv > 7u && getenv("EVDBG")) { printf("  t %u:", TA[i].t); for (uint32_t a = 0; a < k; a++) printf(" %d>%d", prev[a], g[a]); printf("\n"); }
        }
        if (k >= 2u) { memcpy(prev, g, sizeof g); pk = k; }
        i = j;
    }
    return worst;
}

static void t87_1_2_3_4(void)
{
    uint32_t sg, tot_moves = 0, kinds[EK_N] = {0}, sounds_moved = 0, melmoves = 0, chordmoves = 0;
    for (sg = 0; sg < 20u; sg++) {
        uint32_t style = sg % 18u, seed = 1000u + sg * 7919u, mv, ch, w;
        int n = mksong(style, seed, sg >= 18u, sg % 3u == 2u ? 16u : 8u, sng);
        static ev_t e;
        static uint32_t states[10000];
        uint32_t lo[8], hi[8], dpitch[8][4] = {{0}}, gap = 0, maxgap = 0, mstep0, orig_ratio;
        uint8_t dset[8][128];
        piece_view_t v;
        CHECK(n > 0, "song %u composed", sg);
        if (n <= 0) continue;
        memcpy(cur, sng, (size_t)n); memcpy(orig, sng, (size_t)n);
        e.fits = fits_all;
        ev_begin(&e, cur, style, EP_AUTO, 0);
        piece_view(sng, &v);
        memset(dset, 0, sizeof dset);
        for (ch = 0; ch < v.nch; ch++) {
            uint32_t c = notes_of(sng, ch, TA, 8000), i;
            lo[ch] = 127; hi[ch] = 0;
            for (i = 0; i < c; i++) { if (TA[i].p < lo[ch]) lo[ch] = TA[i].p; if (TA[i].p > hi[ch]) hi[ch] = TA[i].p; dset[ch][TA[i].p] = 1; }
        }
        (void)dpitch;
        CHECK(e.mel != EV_NONE && e.nmotif >= 3u, "song %u (%s): a melody and a motif", sg, gen_style_name(style));
        orig_ratio = e.mel != EV_NONE ? step_share(sng, e.mel) : 100u;
        mstep0 = orig_ratio;
        for (mv = 0; mv < 10000u; mv++) {
            ev_move_t m;
            static uint8_t before[PIECE_MAX_BYTES];
            int r;
            uint32_t bl = pc_u32(cur + 40);
            memcpy(before, cur, bl);
            r = step(&e, &m);
            CHECK(r >= 0, "song %u move %u: a move is always found (%d)", sg, mv, r);
            if (r < 0) break;
            states[mv] = e.state;
            kinds[m.kind]++;
            tot_moves++;
            piece_view(cur, &v);
            for (ch = 0; ch < v.nch; ch++) {            /* 87.4 ranges; 87.3 drums never transposed */
                uint32_t c = notes_of(cur, ch, TA, 8000), i, kit = e.role[ch] == ROLE_DRUMS || e.role[ch] == ROLE_PERC;
                for (i = 0; i < c; i++) {
                    if (kit) { if (!dset[ch][TA[i].p]) { CHECK(0, "song %u move %u (%u): drum pitch %u is new", sg, mv, m.kind, TA[i].p); break; } }
                    else if (TA[i].p + 14u < lo[ch] + e.lift || TA[i].p > hi[ch] + e.lift + 14u) {
                        CHECK(0, "song %u move %u kind %u ch %u: pitch %u out of %u..%u", sg, mv, m.kind, ch, TA[i].p, lo[ch], hi[ch]); break;
                    }
                }
            }
            for (ch = 0; ch < v.nch; ch++) for (w = ch + 1u; w < v.nch; w++)   /* 87.3 sounds */
                if (e.snd[ch] == e.snd[w] && m.snd != EV_NONE && (m.ch == ch || m.ch == w)) CHECK(0, "song %u move %u: ch %u and %u share sound %u", sg, mv, ch, w, e.snd[ch]);
            if (m.snd != EV_NONE) {
                uint32_t j;
                sounds_moved++;
                for (j = 0; j < v.nch; j++)
                    if ((e.role[m.ch] == ROLE_LEAD && e.role[j] == ROLE_CHORDS) || (e.role[m.ch] == ROLE_CHORDS && e.role[j] == ROLE_LEAD))
                        CHECK(cat_of(e.snd[j]) != cat_of(e.snd[m.ch]), "song %u move %u: LEAD and CHORDS in one category", sg, mv);
            }
            if (r > 0 && m.kind != EK_HOME && m.kind != EK_RESTORE && m.kind != EK_LIFT && m.kind != EK_PHASE && !(e.role[m.ch] == ROLE_DRUMS || e.role[m.ch] == ROLE_PERC)) {
                uint32_t cb = notes_of(before, m.ch, TB, 8000), ca = notes_of(cur, m.ch, TA, 8000), i;   /* 87.1 changed notes in key */
                for (i = 0; i < ca; i++) {
                    uint32_t pc = (TA[i].p + 12u - e.key) % 12u;
                    { uint32_t z, seen = 0; for (z = 0; z < cb && !seen; z++) seen = TB[z].p % 12u == TA[i].p % 12u; if (seen || (ev_smask(&e) >> pc & 1u)) continue; }
                    if (m.kind == EK_BORROW && (pc == 8u || pc == 9u || pc == 10u || pc == 3u || pc == 2u)) continue;
                    CHECK(0, "song %u move %u kind %u: new note %u out of key", sg, mv, m.kind, TA[i].p); break;
                }
            }
            if (r > 0 && m.ch == e.mel && m.kind >= EK_SEQ && m.kind <= EK_ORN) {   /* 87.1 the melody singable */
                uint32_t ml = max_leap(cur, e.mel), ss = step_share(cur, e.mel);
                melmoves++;
                CHECK(ml <= 12u, "song %u move %u kind %u: leap %u", sg, mv, m.kind, ml);
                CHECK(ss >= 70u || ss + 10u >= mstep0, "song %u move %u kind %u: steps %u%% (song %u%%)", sg, mv, m.kind, ss, mstep0);
            }
            if (r > 0 && (m.kind == EK_EXT || m.kind == EK_VOICE || m.kind == EK_BORROW)) {   /* 87.2 */
                uint32_t wv = worst_voice_move(cur, m.ch);
                chordmoves++;
                CHECK(wv <= 7u, "song %u move %u kind %u: a voicing moves %u semitones", sg, mv, m.kind, wv);
            }
            if (ev_has_motif(&e, cur)) { if (gap > maxgap) maxgap = gap; gap = 0; }   /* 87.4 recognisable */
            else gap += e.every;
        }
        if (gap > maxgap) maxgap = gap;
        CHECK(maxgap <= 64u, "song %u (%s): the motif gone %u bars", sg, gen_style_name(style), maxgap);
        {                                               /* 87.4 no 16-state window twice */
            static uint64_t hs[10000];
            uint32_t i, j, nw = mv >= 16u ? mv - 15u : 0u, dup = 0;
            for (i = 0; i < nw; i++) {
                uint64_t h = 1469598103934665603ull;
                for (j = 0; j < 16u; j++) h = (h ^ states[i + j]) * 1099511628211ull;
                hs[i] = h;
            }
            for (i = 0; i < nw && !dup; i++) for (j = i + 1u; j < nw; j++) if (hs[i] == hs[j] && !memcmp(&states[i], &states[j], 16u * sizeof states[0])) { dup = 1; break; }
            CHECK(!dup, "song %u: a window of 16 moves repeated", sg);
        }
        printf("song %2u %-8s moves %u, melody steps %u%% -> %u%%, motif gap max %u bars, chapter %u, lift %u\n", sg, gen_style_name(style),
               mv, orig_ratio, e.mel != EV_NONE ? step_share(cur, e.mel) : 0u, maxgap, e.chapter, e.lift);
    }
    printf("87.4: %u moves; kinds:", tot_moves);
    for (uint32_t k = 1; k < EK_N; k++) printf(" %u", kinds[k]);
    printf("; %u sound, %u melody, %u chord moves\n", sounds_moved, melmoves, chordmoves);
    CHECK(sounds_moved > 1000u && melmoves > 1000u && chordmoves > 500u, "every kind of move made");
}

static void t87_5_sounds(void)
{
    uint32_t sg, n5 = 0;
    for (sg = 0; sg < 18u; sg++) {
        static ev_t e;
        uint32_t i;
        int n = mksong(sg, 77u + sg, 1, 8, sng);
        if (n <= 0) continue;
        memcpy(cur, sng, (size_t)n); memcpy(orig, sng, (size_t)n);
        e.fits = sg % 2u ? fits_no_fm6 : fits_all;
        ev_begin(&e, cur, sg, EP_CINEMA, 0);
        for (i = 0; i < 400u; i++) {
            ev_move_t m;
            uint8_t was[8], wv[8];
            memcpy(was, e.snd, 8); memcpy(wv, e.vol, 8);
            if (step(&e, &m) < 0) break;
            if (m.snd == EV_NONE) continue;
            {
                uint32_t a = was[m.ch], b = m.snd;
                double da = EV_PROF[a].loud + 20.0 * log10((double)VOL_Q15[wv[m.ch]]), db = EV_PROF[b].loud + 20.0 * log10((double)VOL_Q15[m.vol]);
                n5++;
                CHECK(abs((int)ev_bri(a) - (int)ev_bri(b)) <= 2, "%s: brightness %u -> %u", gen_style_name(sg), ev_bri(a), ev_bri(b));
                CHECK(EV_ADJ[ev_fam(a)] >> ev_fam(b) & 1u, "%s: family %u -> %u", gen_style_name(sg), ev_fam(a), ev_fam(b));
                CHECK(fabs(da - db) <= 3.0, "%s: %s -> %s jumps %.1f dB", gen_style_name(sg), sound_name(a), sound_name(b), db - da);
                CHECK(EV_PROF[b].roles & EV_SND_ROLE[e.role[m.ch]], "%s: %s suits the part", gen_style_name(sg), sound_name(b));
                CHECK(ev_style_has(sg, b, ev_kit(&e, m.ch)), "%s: %s is of the style's palettes", gen_style_name(sg), sound_name(b));
                if (sg % 2u) CHECK(sounds[b].e != &ENG_FM6, "%s: the pool refused FM6, %s picked", gen_style_name(sg), sound_name(b));
            }
        }
    }
    printf("87.5: %u sound moves checked\n", n5);
    CHECK(n5 > 200u, "sound moves made");
    {                                                   /* LOFI never picks a CHIP-only sound */
        uint32_t s;
        for (s = 0; s < EV_NPROF; s++) {
            uint32_t k, chip = 0;
            for (k = 0; k < FS_N; k++) for (uint32_t i = 0; i < FEEL_PER; i++) chip |= FEEL_PAL[17][k][i].id == s;
            if (chip && (s == 31u || s == 33u || s == 35u || s == 154u || s == 153u)) CHECK(!ev_style_has(6, s, 0), "LOFI may pick %s", sound_name(s));
        }
    }
}

static void pc_w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void pc_w32(uint8_t *p, uint32_t v) { pc_w16(p, v & 0xFFFFu); pc_w16(p + 2, v >> 16); }
static int build(uint8_t *b, uint32_t nch, const uint8_t *roles, const uint8_t *snd, uint32_t bars, uint32_t notes, int key)
{   /* a plain piece: nch channels of `notes` quarter notes each (drums 36 / 42), v2 with a key when key >= 0 */
    uint32_t w = PIECE_HDR + nch * PIECE_CHREC, ch, i;
    memset(b, 0, PIECE_MAX_BYTES);
    memcpy(b, "F1P1", 4); b[4] = key >= 0 ? 2 : 1; b[5] = (uint8_t)nch; pc_w16(b + 8, 1200); pc_w16(b + 10, 96); pc_w32(b + 12, bars * 384u);
    memcpy(b + 16, "TEST", 4);
    if (key >= 0) { b[w] = 1; b[w + 1] = (uint8_t)(key + 1); b[w + 2] = 1; memcpy(b + w + 8, "A", 1); w += 4 + 12; }
    for (ch = 0; ch < nch; ch++) {
        uint8_t *r = b + PIECE_HDR + ch * PIECE_CHREC;
        uint32_t kit = roles[ch] == ROLE_DRUMS, n = notes < bars * 4u ? notes : bars * 4u;
        r[0] = roles[ch]; r[1] = snd[ch]; r[2] = 100; r[3] = 64; r[4] = (uint8_t)ch;
        pc_w32(r + 8, n); pc_w32(r + 12, w);
        for (i = 0; i < n; i++, w += 6) {
            static const uint8_t MEL[8] = {60, 62, 64, 65, 67, 65, 64, 62};
            pc_w16(b + w, i ? 96 : 0); pc_w16(b + w + 2, 90);
            b[w + 4] = kit ? (i % 4u == 0 ? 36 : i % 4u == 2u ? 38 : 42) : (uint8_t)(MEL[i % 8u] - (roles[ch] == ROLE_BASS ? 24 : 0));
            b[w + 5] = 100;
        }
    }
    pc_w32(b + 40, w + 4); pc_w32(b + w, piece_crc32(b, w));
    return piece_check(b, w + 4u) == PE_OK ? (int)(w + 4u) : -1;
}

static void hostile(const char *what, int n, uint32_t style, int expect_moves, uint32_t only_rhythm)
{
    static ev_t e;
    uint32_t i, made = 0, notes_moves = 0;
    if (n <= 0) { CHECK(0, "%s: built", what); return; }
    memcpy(orig, cur, (size_t)n);
    e.fits = 0;
    ev_begin(&e, cur, style, EP_AUTO, 0);
    for (i = 0; i < 300u; i++) {
        ev_move_t m;
        int r = step(&e, &m);
        if (r < 0) continue;
        made++;
        if (only_rhythm) CHECK(m.kind == EK_HALF || m.kind == EK_DOUBLE || m.kind == EK_FILL || m.kind == EK_DDN || m.kind == EK_RESTORE,
                               "%s: move %u is not a rhythm move", what, m.kind);
        if (r > 0) notes_moves++;
    }
    printf("87.6 %s: %u moves of 300 (%u note moves), last \"%s\"\n", what, made, notes_moves, e.label);
    if (expect_moves) CHECK(made > 100u, "%s: it evolves", what);
    else CHECK(made == 0, "%s: nothing to grow from", what);
}

static void t87_6_hostile(void)
{
    static const uint8_t R1[1] = {ROLE_LEAD}, S1[1] = {3}, RD[2] = {ROLE_DRUMS, ROLE_DRUMS}, SD[2] = {0, 41};
    int n;
    n = build(cur, 1, R1, S1, 4, 16, 0); hostile("1-channel", n, EV_NONE, 1, 0);
    n = build(cur, 1, R1, S1, 4, 0, -1); hostile("EMPTY", n, EV_NONE, 0, 0);
    n = build(cur, 2, RD, SD, 4, 16, -1); hostile("drums only", n, EV_NONE, 1, 1);
    {                                                   /* a 32 KB piece: the moves that need room give way */
        static const uint8_t R4[4] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, S4[4] = {0, 5, 106, 3};
        n = build(cur, 4, R4, S4, 999, 1350, 2);
        CHECK(n > 32000, "a 32 KB piece (%d B)", n);
        hostile("32 KB", n, EV_NONE, 1, 0);
    }
    {                                                   /* Studio-sent: no key, no style */
        static const uint8_t R4[4] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, S4[4] = {0, 5, 106, 3};
        n = build(cur, 4, R4, S4, 8, 32, -1); hostile("no seed (Studio)", n, EV_NONE, 1, 0);
    }
}

static void t87_7_profiles(void)
{
    static const uint8_t SOME[12] = {3, 4, 5, 14, 72, 106, 113, 128, 135, 161, 177, 0};
    uint32_t i, roles = 0;
    CHECK(EV_NPROF == sound_count, "a profile for each of the %u sounds (%u)", sound_count, EV_NPROF);
    for (i = 0; i < 12u; i++) {
        double db = ev_loud_db(SOME[i]);
        CHECK(fabs(db - EV_PROF[SOME[i]].loud) <= 1.5, "%s: measured %.1f dB, the table %d: run tools/gen_evolve_prof.py", sound_name(SOME[i]), db, EV_PROF[SOME[i]].loud);
    }
    synth_init();
    for (i = 0; i < EV_NPROF; i++) {
        CHECK(ev_bri(i) <= 7u && ev_fam(i) < EV_F_N && (EV_PROF[i].bri_att >> 4) <= 2u && (EV_PROF[i].fam_reg >> 4) <= 2u, "profile %u in range", i);
        CHECK((ev_fam(i) == EV_F_DRUMS) == !!sounds[i].e->oneshot, "%s: a kit is DRUMS", sound_name(i));
        roles |= EV_PROF[i].roles;
    }
    CHECK(roles == 255u, "every role has sounds");
}

static void t87_8_personalities(void)
{
    uint32_t p, k, hist[EP_N][EK_N];
    memset(hist, 0, sizeof hist);
    for (p = 1; p < EP_N; p++) {
        static ev_t e;
        uint32_t i;
        int n = mksong(0, 4242u, 1, 8, sng);
        memcpy(cur, sng, (size_t)n); memcpy(orig, sng, (size_t)n);
        e.fits = fits_all;
        ev_begin(&e, cur, 0, p, 0);
        for (i = 0; i < 300u; i++) { ev_move_t m; if (step(&e, &m) >= 0) hist[p][m.kind]++; }
    }
    for (p = 1; p < EP_N; p++) for (k = p + 1u; k < EP_N; k++) {
        uint32_t d = 0, j;
        for (j = 0; j < EK_N; j++) d += hist[p][j] > hist[k][j] ? hist[p][j] - hist[k][j] : hist[k][j] - hist[p][j];
        CHECK(d >= 60u, "%s and %s move alike (%u)", ev_pers_name(p), ev_pers_name(k), d);
    }
    CHECK(hist[EP_DREAM][EK_AUG] > hist[EP_REMIX][EK_AUG] && hist[EP_REMIX][EK_FRAG] > hist[EP_DREAM][EK_FRAG] &&
          hist[EP_JAZZ][EK_ORN] > hist[EP_GROW][EK_ORN] && hist[EP_MINIMAL][EK_PHASE] > hist[EP_GROW][EK_PHASE] &&
          hist[EP_GROW][EK_CALL] > hist[EP_MINIMAL][EK_CALL] && hist[EP_CINEMA][EK_SOUND] > hist[EP_MINIMAL][EK_SOUND], "each its own");
    {                                                   /* the same song: the same moves */
        static ev_t a, b;
        static uint8_t c2[PIECE_MAX_BYTES];
        uint32_t i, same = 1;
        int n = mksong(3, 99u, 0, 8, sng);
        memcpy(cur, sng, (size_t)n); memcpy(c2, sng, (size_t)n); memcpy(orig, sng, (size_t)n);
        a.fits = b.fits = fits_all;
        ev_begin(&a, cur, 3, EP_AUTO, 0); ev_begin(&b, c2, 3, EP_AUTO, 0);
        for (i = 0; i < 200u; i++) {
            ev_move_t m1, m2;
            int r1 = step(&a, &m1);
            memcpy(sng, cur, PIECE_MAX_BYTES); memcpy(cur, c2, PIECE_MAX_BYTES);
            {
                int r2 = step(&b, &m2);
                memcpy(c2, cur, PIECE_MAX_BYTES); memcpy(cur, sng, PIECE_MAX_BYTES);
                if (r1 != r2 || m1.kind != m2.kind || m1.ch != m2.ch || a.state != b.state) same = 0;
            }
        }
        CHECK(same, "the same song evolves the same way");
    }
}


/* (US-88) 88.2 [unit] the leaner engine moves exactly as US-87's: 20 songs (all 18 styles) x 1,500 moves, each song
 * under one of the 7 personalities, with and without the engine pool's refusal, then the hostile pieces: every move's
 * kind, part, param, sound, level, mutes, both labels, the next move, and the bytes of each new piece, in one FNV-1a
 * digest. EV_DIGEST was recorded on US-87's engine (111b994); a different digest means a move changed */
#define EV_DIGEST 0x8424577e51c666c1ull   /* (recorded again on US-88 + main: AUTO-MIX changed the songs, ev_guard folded song 17 ch 2 home, a failed move falls back on the part the screen named (88.5); US-87 111b994 alone: 0xae04c6a6f08cefbf) */
static uint64_t dg;
static void dg_add(const void *p, size_t n) { const uint8_t *b = p; while (n--) { dg ^= *b++; dg *= 0x100000001B3ull; } }
static void dg_move(const ev_t *e, const ev_move_t *m, int r)
{
    dg_add(&r, sizeof r); dg_add(m, sizeof *m); dg_add(e->label, sizeof e->label); dg_add(e->next_label, sizeof e->next_label);
    dg_add(&e->next_kind, 1); dg_add(&e->next_ch, 1); dg_add(&e->next_param, 1); dg_add(&e->chap_id, 1); dg_add(&e->cur, 1);
    if (r > 0) dg_add(xf, (size_t)r);
}
static void t88_2_digest(void)
{
    uint32_t sg, mv, moves = 0;
    static const uint8_t R4[4] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, S4[4] = {0, 5, 106, 3};
    static const uint8_t R1[1] = {ROLE_LEAD}, S1[1] = {3}, RD[2] = {ROLE_DRUMS, ROLE_DRUMS}, SD[2] = {0, 41};
    dg = 0xCBF29CE484222325ull;
    for (sg = 0; sg < 25u; sg++) {
        static ev_t e;
        uint32_t style = sg % 18u, seed = 1000u + sg * 7919u, nm = 1500u;
        int n;
        if (sg < 20u) n = mksong(style, seed, sg >= 18u, sg % 3u == 2u ? 16u : 8u, cur);
        else {
            style = EV_NONE; nm = 300u;
            n = sg == 20u ? build(cur, 1, R1, S1, 4, 16, 0) : sg == 21u ? build(cur, 1, R1, S1, 4, 0, -1) : sg == 22u ? build(cur, 2, RD, SD, 4, 16, -1)
              : sg == 23u ? build(cur, 4, R4, S4, 999, 1350, 2) : build(cur, 4, R4, S4, 8, 32, -1);
        }
        CHECK(n > 0, "88.2 piece %u", sg);
        if (n <= 0) continue;
        memcpy(orig, cur, (size_t)n);
        e.fits = sg % 2u ? fits_no_fm6 : fits_all;
        ev_begin(&e, cur, style, sg % EP_N, 0);
        dg_add(e.label, sizeof e.label); dg_add(e.next_label, sizeof e.next_label);
        ev_plan(&e, cur);
        dg_add(e.next_label, sizeof e.next_label);
        for (mv = 0; mv < nm; mv++) {
            ev_move_t m;
            int r = step(&e, &m);
            dg_move(&e, &m, r);
            moves++;
            if (mv == 700u) { ev_set_pers(&e, (sg + 3u) % EP_N); ev_plan(&e, cur); dg_add(e.next_label, sizeof e.next_label); }
        }
    }
    printf("88.5 the part the screen named is the part that changed: %u of %u moves\n", said_kept, said_n);
    CHECK(said_n > 1000u && said_kept * 1000u >= said_n * 995u, "88.5: the screen named another part (%u of %u kept)", said_kept, said_n);
    printf("88.2 digest %016llx over %u moves (US-87's: %016llx)\n", (unsigned long long)dg, moves, (unsigned long long)EV_DIGEST);
    CHECK(dg == EV_DIGEST, "88.2: the moves are not US-87's");
}

static void t95_1_hand_picked_sounds_stay(void)
{
    static const uint8_t R4[4] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, S4[4] = {0, 5, 106, 3};
    static ev_t e;
    uint32_t hand, i, moved[4], other;
    int n = build(cur, 4, R4, S4, 8, 64, 1);
    CHECK(n > 0, "95.1 built");
    for (hand = 0; hand < 3u; hand++) {
        uint8_t mask = hand == 0 ? 0 : hand == 1 ? 0x0F : (uint8_t)(1u << 2);
        memset(moved, 0, sizeof moved);
        e.fits = 0;
        ev_begin(&e, cur, 3, EP_CINEMA, 0);
        e.hand = mask;
        for (i = 0; i < 3000u; i++) {
            ev_move_t m;
            if (step(&e, &m) < 0) continue;
            if ((m.kind == EK_SOUND || m.kind == EK_CHAPTER) && m.snd != EV_NONE && m.ch < 4u) moved[m.ch]++;
        }
        other = moved[0] + moved[1] + moved[3];
        printf("95.1 hand %02X: sound moves per part %u %u %u %u\n", mask, moved[0], moved[1], moved[2], moved[3]);
        if (mask == 0) CHECK(moved[2] > 0, "95.1 unpicked: the chords' sound moves");
        else if (mask == 0x0F) CHECK(moved[0] + moved[1] + moved[2] + moved[3] == 0, "95.1 all picked: no sound moves");
        else CHECK(moved[2] == 0 && other > 0, "95.1 chords picked: never moved (%u), the others still (%u)", moved[2], other);
    }
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    synth_init();
    if (getenv("EV_ONLY_88")) { t88_2_digest(); printf("%s: %d failures\n", fails ? "FAIL" : "OK", fails); return fails != 0; }   /* (a quick look) */
    t87_7_profiles();
    synth_init();
    t87_1_2_3_4();
    t87_5_sounds();
    t87_6_hostile();
    t87_8_personalities();
    t88_2_digest();
    t95_1_hand_picked_sounds_stay();
    printf("%s: %d failures\n", fails ? "FAIL" : "OK", fails);
    return fails != 0;
}
